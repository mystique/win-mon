// SPDX-License-Identifier: MIT
#pragma once

#include <windows.h>
#include <objbase.h>

/// Keeps COM available on the calling thread. An existing incompatible apartment stays
/// owned by its original caller and must not be uninitialized here.
class ComApartment final
{
public:
    ComApartment() = default;
    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;

    ~ComApartment()
    {
        if (SUCCEEDED(result_))
        {
            CoUninitialize();
        }
    }

    [[nodiscard]] bool Ready() const noexcept
    {
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }

private:
    const HRESULT result_ = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
};
