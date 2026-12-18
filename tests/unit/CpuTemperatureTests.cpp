#include "HardwareReadings.h"
#include <catch2/catch_test_macros.hpp>

using namespace std::chrono_literals;

TEST_CASE("CPU temperature survives a missed sample and recovers immediately", "[unit][cpu]")
{
    winmon::CpuTemperatureState temperature;
    const winmon::CpuTemperatureState::Clock::time_point start{};

    CHECK_FALSE(temperature.Current(start));

    temperature.Record(48, start);
    temperature.Record(std::nullopt, start + 1s);

    CHECK(temperature.Current(start + 1s) == 48);

    temperature.Record(50, start + 2s);

    CHECK(temperature.Current(start + 2s) == 50);
    CHECK_FALSE(temperature.ShouldRestart(start + 7s));
}

TEST_CASE("CPU temperature expires even when the worker is still busy", "[unit][cpu]")
{
    winmon::CpuTemperatureState temperature;
    const winmon::CpuTemperatureState::Clock::time_point start{};
    temperature.Record(0, start);

    CHECK(temperature.Current(start + 3s) == 0);
    CHECK_FALSE(temperature.Current(start + 3001ms));
    CHECK_FALSE(temperature.ShouldRestart(start + 6s));
}

TEST_CASE("CPU temperature restarts the SDK only after sustained read failures", "[unit][cpu]")
{
    winmon::CpuTemperatureState temperature;
    const winmon::CpuTemperatureState::Clock::time_point start{};
    temperature.Record(std::nullopt, start);
    temperature.Record(std::nullopt, start + 4s);

    CHECK_FALSE(temperature.ShouldRestart(start + 4s));
    CHECK(temperature.ShouldRestart(start + 5s));

    temperature.Record(52, start + 6s);
    temperature.Record(std::nullopt, start + 7s);

    CHECK_FALSE(temperature.ShouldRestart(start + 8s));
    CHECK_FALSE(temperature.Current(start + 10s));
    CHECK(temperature.ShouldRestart(start + 12s));
}
