// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once
#include <windows.h>
#include <ws2def.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include "WinMonCore.h"
#include <functional>
#include <optional>

struct ClassicConnectionIds final
{
    bool available = false;
    std::vector<GUID> values;
};

/// Shares one classification cache across menu reads and periodic samples.
class NetworkObservationReader final
{
public:
    struct Sources final
    {
        std::function<std::optional<std::vector<MIB_IF_ROW2>>()> rows;
        std::function<ClassicConnectionIds()> classification;
        std::function<std::chrono::steady_clock::time_point()> now;
    };

    NetworkObservationReader();
    explicit NetworkObservationReader(Sources sources);
    /// Enumeration failure returns an empty observation without replacing cached topology.
    /// If classification cannot start, keep all rows and retry after two seconds.
    /// Once started, cache the IDs collected for 30 seconds, even if an entry was unreadable
    /// or enumeration stopped early. A topology change always triggers a fresh lookup.
    [[nodiscard]] winmon::NetworkObservation Read();

private:
    Sources sources_;
    std::vector<GUID> observedInterfaces_;
    ClassicConnectionIds classification_;
    std::chrono::steady_clock::time_point classificationRefreshAt_{};
    bool hasClassification_ = false;
};
