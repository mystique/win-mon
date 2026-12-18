// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#include "app/WinMonApp.h"
#include "app/PrivilegeRestart.h"
#include "platform/ProcessIdentity.h"
#include "settings/OperatorSettings.h"

namespace
{
constexpr wchar_t kInstanceGuardName[] =
    L"Local\\WinMon.SingleInstance.{12CA7773-CC4F-4EED-9F2E-E534245324F9}";
constexpr wchar_t kProductName[] = L"Win Mon";
}

WinMonApp theApp;

BOOL WinMonApp::InitInstance()
{
    if (!CWinApp::InitInstance())
    {
        return FALSE;
    }

    const auto incoming = privilege::AcceptRestart();
    if (incoming == privilege::IncomingRestart::Cancelled)
    {
        return FALSE;
    }

    instanceGuard_ = CreateMutexExW(nullptr, kInstanceGuardName, 0, SYNCHRONIZE);
    const DWORD guardStatus = GetLastError();
    if (instanceGuard_ == nullptr)
    {
        if (guardStatus != ERROR_ACCESS_DENIED)
        {
            MessageBoxW(nullptr,
                        L"Win Mon could not create its Single Instance guard and will exit.",
                        kProductName, MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
        }

        return FALSE;
    }

    if (guardStatus == ERROR_ALREADY_EXISTS)
    {
        // The existing process owns the surface; this launch exits silently.
        ReleaseInstanceGuard();

        return FALSE;
    }

    if (incoming == privilege::IncomingRestart::Ordinary && settings::IsRunAsAdministrator() &&
        process::IsElevated() != true)
    {
        const auto result = privilege::Restart(true, nullptr, [this] {
            ReleaseInstanceGuard();
        });
        if (result == privilege::RestartResult::Failed)
        {
            MessageBoxW(nullptr,
                        L"Win Mon could not start as administrator for this Windows account.",
                        kProductName, MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
        }
        ReleaseInstanceGuard();

        return FALSE;
    }

    trayWindow_.SetPrivilegeChangeHandler([this](bool elevated) {
        ChangePrivilege(elevated);
    });
    if (!trayWindow_.Initialize())
    {
        MessageBoxW(nullptr, L"Win Mon could not create its Tray Icon and will exit.", kProductName,
                    MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
        trayWindow_.Shutdown();
        ReleaseInstanceGuard();

        return FALSE;
    }

    m_pMainWnd = &trayWindow_;

    return TRUE;
}

int WinMonApp::ExitInstance()
{
    trayWindow_.Shutdown();
    ReleaseInstanceGuard();

    return CWinApp::ExitInstance();
}

void WinMonApp::ChangePrivilege(bool elevated)
{
    const HWND owner = trayWindow_.GetSafeHwnd();
    const auto current = process::IsElevated();
    if (current == elevated)
    {
        if (privilege::SavePreference(elevated))
        {
            return;
        }
    }
    else if (current)
    {
        const auto result = privilege::Restart(elevated, owner, [this] {
            trayWindow_.Shutdown();
            ReleaseInstanceGuard();
            PostQuitMessage(0);
        });
        if (result != privilege::RestartResult::Failed)
        {
            return;
        }
    }
    MessageBoxW(owner, L"Win Mon could not change its permissions or sign-in setting.",
                kProductName, MB_OK | MB_ICONERROR);
}

void WinMonApp::ReleaseInstanceGuard() noexcept
{
    if (instanceGuard_ == nullptr)
    {
        return;
    }

    CloseHandle(instanceGuard_);
    instanceGuard_ = nullptr;
}
