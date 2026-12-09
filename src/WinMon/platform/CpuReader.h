// SPDX-License-Identifier: MIT
#pragma once

#include <windows.h>
#include <pdh.h>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

struct CpuSample
{
    std::optional<unsigned> load;
    std::optional<int> celsius;
};

class CpuReader final
{
public:
    CpuReader() = default;
    CpuReader(const CpuReader&) = delete;
    CpuReader& operator=(const CpuReader&) = delete;
    ~CpuReader();

    // The message thread samples load and requests temperature readings from the worker.
    void Start();
    void Stop() noexcept;
    CpuSample Read();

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
    std::optional<int> celsius_;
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
