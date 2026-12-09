// SPDX-License-Identifier: MIT
#pragma once

#include <optional>

namespace autostart::administrator
{
[[nodiscard]] std::optional<bool> Query();
[[nodiscard]] bool Enable();
[[nodiscard]] bool Disable();
}
