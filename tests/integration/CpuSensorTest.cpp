// SPDX-License-Identifier: MIT
/// Exercises the real elevated worker on a running PC with a CPU temperature sensor.
#include "platform/CpuReader.h"
#include "platform/ProcessIdentity.h"
#include <cstdio>

/// Require repeated readings above zero to reject the SDK's missing-sensor placeholder.
int main()
{
    if (process::IsElevated() != true)
    {
        std::puts("Administrator privileges required");
        return 2;
    }

    // Allow for slow SDK startup and sample beyond the three-second cache lifetime.
    CpuReader reader;
    reader.Start();
    std::optional<int> first;
    for (int second = 0; second < 20; ++second)
    {
        const auto temperature = reader.Read().celsius;
        if (temperature && *temperature > 0)
        {
            std::printf("%d s: %d C\n", second, *temperature);
            if (!first)
            {
                first = second;
            }
            if (second - *first >= 4)
            {
                return 0;
            }
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    std::puts("No sustained CPU temperature reading");
    return 1;
}
