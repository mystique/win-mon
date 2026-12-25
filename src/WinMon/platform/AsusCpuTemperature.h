// SPDX-License-Identifier: MIT
/// Read-only access to the ASUS firmware CPU sensor through WMI.
#pragma once

#include "platform/ComApartment.h"
#include <windows.h>
#include <atlbase.h>
#include <atlcomcli.h>
#include <wbemidl.h>
#include <optional>

/// Keeps the WMI connection and DSTS request on the worker's COM apartment.
class AsusCpuTemperature final
{
public:
    /// Connects lazily. Missing devices and invalid firmware replies yield no sample.
    std::optional<int> Read() noexcept;

private:
    bool Connect();

    // Destroy the WMI proxies before uninitializing COM on the worker.
    ComApartment apartment_;
    ATL::CComPtr<IWbemServices> service_;
    ATL::CComVariant path_;
    ATL::CComPtr<IWbemClassObject> input_;
};
