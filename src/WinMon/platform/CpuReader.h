// SPDX-License-Identifier: MIT
#pragma once

#include <windows.h>
#include <pdh.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

struct CpuSample
{
    std::optional<unsigned> load;
    std::optional<int> celsius;
};

class CpuTemperatureState final
{
public:
    using Clock = std::chrono::steady_clock;

    void Record(std::optional<int> celsius, Clock::time_point now) noexcept
    {
        if (celsius)
        {
            celsius_ = celsius;
            lastReading_ = now;
            firstFailure_.reset();
        }
        else if (!firstFailure_)
        {
            firstFailure_ = now;
        }
    }

    std::optional<int> Current(Clock::time_point now) const noexcept
    {
        // Expire on the message thread even if the SDK is still sampling.
        if (!celsius_ || now - lastReading_ > std::chrono::seconds(3))
        {
            return {};
        }

        return celsius_;
    }

    bool ShouldRestart(Clock::time_point now) const noexcept
    {
        return firstFailure_ && now - *firstFailure_ >= std::chrono::seconds(5);
    }

private:
    std::optional<int> celsius_;
    Clock::time_point lastReading_{};
    std::optional<Clock::time_point> firstFailure_;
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
    CpuTemperatureState temperature_;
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
