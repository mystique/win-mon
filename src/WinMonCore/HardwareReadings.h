// SPDX-License-Identifier: MIT
#pragma once
#include <chrono>
#include <optional>

namespace winmon
{
/// Load is a percentage. Load and temperature may be unavailable independently.
struct CpuSample
{
    std::optional<unsigned> load;
    std::optional<int> celsius;
};

/// Both readings must be available for a GPU sample. Load is a percentage.
struct GpuSample
{
    unsigned load;
    unsigned celsius;
};

/// Holds the last temperature for three seconds and requests a retry after five seconds
/// of failures. The caller synchronizes reads and updates across threads.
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

}
