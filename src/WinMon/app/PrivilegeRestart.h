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
/// Invokes release on handoff to the replacement process. The caller retains the instance
/// guard if the launch is cancelled before handoff.
[[nodiscard]] RestartResult Restart(bool elevated, HWND owner,
                                    const std::function<void()>& release);
/// Migrates an existing sign-in registration and attempts rollback on write failure.
[[nodiscard]] bool SavePreference(bool elevated);
}
