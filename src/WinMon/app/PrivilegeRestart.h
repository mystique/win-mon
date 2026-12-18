// SPDX-License-Identifier: MIT
#pragma once

#include <windows.h>
#include <functional>

namespace privilege
{
enum class IncomingRestart
{
    Ordinary,
    Ready,
    Cancelled
};
enum class RestartResult
{
    Restarted,
    Cancelled,
    Failed
};

[[nodiscard]] IncomingRestart AcceptRestart();
[[nodiscard]] RestartResult Restart(bool elevated, HWND owner,
                                    const std::function<void()>& release);
[[nodiscard]] bool SavePreference(bool elevated);
}
