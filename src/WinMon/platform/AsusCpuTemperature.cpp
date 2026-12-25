// SPDX-License-Identifier: MIT
/// Discovers the ASUS ACPI provider and decodes its CPU temperature status.
#include "platform/AsusCpuTemperature.h"

// Bind the method to the actual ACPI instance because its path varies by firmware.
bool AsusCpuTemperature::Connect()
{
    ATL::CComPtr<IWbemLocator> locator;
    ATL::CComPtr<IWbemServices> service;
    if (FAILED(locator.CoCreateInstance(__uuidof(WbemLocator))) ||
        FAILED(locator->ConnectServer(ATL::CComBSTR(L"ROOT\\WMI"), nullptr, nullptr, nullptr,
                                      WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr,
                                      &service)) ||
        FAILED(CoSetProxyBlanket(service, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                                 RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr,
                                 EOAC_NONE)))
    {
        return false;
    }

    const ATL::CComBSTR provider(L"AsusAtkWmi_WMNB");
    ATL::CComPtr<IWbemClassObject> type;
    ATL::CComPtr<IWbemClassObject> signature;
    ATL::CComPtr<IWbemClassObject> input;
    // DSTS queries device status. 0x00120094 selects CPU temperature, not the GPU or a limit.
    ATL::CComVariant device(0x00120094L);
    if (FAILED(service->GetObject(provider, 0, nullptr, &type, nullptr)) ||
        FAILED(type->GetMethod(L"DSTS", 0, &signature, nullptr)) || !signature ||
        FAILED(signature->SpawnInstance(0, &input)) ||
        FAILED(input->Put(L"Device_ID", 0, &device, 0)))
    {
        return false;
    }

    ATL::CComPtr<IEnumWbemClassObject> instances;
    ATL::CComPtr<IWbemClassObject> instance;
    ULONG count = 0;
    path_.Clear();
    if (FAILED(service->ExecQuery(
            ATL::CComBSTR(L"WQL"), ATL::CComBSTR(L"SELECT * FROM AsusAtkWmi_WMNB"),
            WBEM_FLAG_ENSURE_LOCATABLE | WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
            nullptr, &instances)) ||
        instances->Next(1000, 1, &instance, &count) != S_OK || count != 1 ||
        FAILED(instance->Get(L"__RELPATH", 0, &path_, nullptr, nullptr)) || path_.vt != VT_BSTR)
    {
        return false;
    }

    service_ = service;
    input_ = input;
    return true;
}

// Reuse the request between samples but discard a disconnected proxy after sleep or WMI restart.
std::optional<int> AsusCpuTemperature::Read() noexcept
{
    try
    {
        if (!apartment_.Ready() || (!service_ && !Connect()))
        {
            return {};
        }

        ATL::CComPtr<IWbemClassObject> output;
        ATL::CComVariant status;
        // The native provider can omit ReturnValue even when device_status is valid.
        if (FAILED(service_->ExecMethod(path_.bstrVal, ATL::CComBSTR(L"DSTS"), 0, nullptr, input_,
                                        &output, nullptr)) ||
            !output || FAILED(output->Get(L"device_status", 0, &status, nullptr, nullptr)) ||
            status.vt != VT_I4)
        {
            service_.Release();
            return {};
        }

        // Bit 16 marks a present device. Reject unsupported replies and zero placeholders.
        if (status.lVal > 0x10000L && status.lVal <= 0x10000L + 125)
        {
            return static_cast<int>(status.lVal - 0x10000L);
        }
    }
    catch (const ATL::CAtlException&)
    {
        // ATL allocation failures must leave the SDK fallback available.
    }

    return {};
}
