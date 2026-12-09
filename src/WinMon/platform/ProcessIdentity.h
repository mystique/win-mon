// SPDX-License-Identifier: MIT
#pragma once

#include <optional>
#include <string>

namespace process
{
[[nodiscard]] std::optional<bool> IsElevated() noexcept;
[[nodiscard]] std::wstring UserSid();
[[nodiscard]] std::wstring ExecutablePath();
}
