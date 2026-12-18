// SPDX-License-Identifier: MIT
#pragma once

#include "HardwareReadings.h"
#include <windows.h>
#include <optional>

class NvidiaGpuReader final
{
public:
    NvidiaGpuReader() = default;
    NvidiaGpuReader(const NvidiaGpuReader&) = delete;
    NvidiaGpuReader& operator=(const NvidiaGpuReader&) = delete;
    ~NvidiaGpuReader();
    std::optional<winmon::GpuSample> Probe();
    std::optional<winmon::GpuSample> Read() const;

    bool Available() const
    {
        return gpu_ != nullptr;
    }

private:
    struct Thermal;
    struct Pstates;
    HMODULE module_ = nullptr;
    void* gpu_ = nullptr;
    int (*unload_)() = nullptr;
    int (*thermal_)(void*, unsigned, Thermal*) = nullptr;
    int (*pstates_)(void*, Pstates*) = nullptr;
};
