// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once

#include <optional>

namespace autostart
{
// An empty result means the selected sign-in registration could not be read.
[[nodiscard]] std::optional<bool> Query(bool elevated);
[[nodiscard]] bool IsEnabled(bool elevated = false);
[[nodiscard]] bool Enable(bool elevated = false);
[[nodiscard]] bool Disable(bool elevated = false);
}
