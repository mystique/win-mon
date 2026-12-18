// SPDX-License-Identifier: MIT
#pragma once

#include "HardwareReadings.h"
#include <windows.h>
#include <pdh.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

class CpuReader final
{
public:
    CpuReader() = default;
    CpuReader(const CpuReader&) = delete;
    CpuReader& operator=(const CpuReader&) = delete;
    ~CpuReader();

    void Start();
    void Stop() noexcept;
    /// Samples load on the message thread and requests the next temperature asynchronously.
    winmon::CpuSample Read();

private:
    void Run();
    bool InitializeTemperatureSdk();
    std::optional<unsigned> ReadLoad();
    void CloseLoadQuery() noexcept;
    void UnloadTemperatureSdk() noexcept;
    std::optional<int> ReadTemperature() const;

    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable readyToRead_;
    winmon::CpuTemperatureState temperature_;
    bool stopRequested_ = false;
    bool readRequested_ = false;

    // The SDK is initialized, sampled and unloaded on the temperature worker.
    HMODULE sdkModule_ = nullptr;
    HMODULE module_ = nullptr;
    int (*freeSdk_)() = nullptr;
    int (*update_)() = nullptr;
    const char* (*getData_)() = nullptr;
    PDH_HQUERY loadQuery_ = nullptr;
    PDH_HCOUNTER loadCounter_ = nullptr;
};
