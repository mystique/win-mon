// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#include "app/TrayMessageWindow.h"
#include "platform/LaunchAtLogin.h"
#include "settings/OperatorSettings.h"

namespace
{
using Kind = winmon::OperatorActionKind;
using Outcome = winmon::OperatorSettingOutcome;

template <class Value, class Apply, class Persist>
Outcome ChangeSetting(Value previous, Value next, Apply apply, Persist persist)
{
    return winmon::OperatorSettingTransaction::Commit(
        [&] {
            return apply(next);
        },
        [&] {
            return persist(next);
        },
        [&] {
            return apply(previous);
        });
}

void ChangeTextVisibility(FloatingRateDisplay& display, bool visible)
{
    const auto outcome = ChangeSetting(
        display.IsTextVisible(), visible,
        [&](bool value) {
            return display.SetTextVisible(value);
        },
        settings::SetFloatingTextVisible);

    if (outcome == Outcome::RecoveryRequired)
    {
        static_cast<void>(display.SetTextVisible(settings::IsFloatingTextVisible()));
    }
}

void ChangeChartVisibility(FloatingRateDisplay& display, bool visible)
{
    const auto outcome = ChangeSetting(
        display.IsChartVisible(), visible,
        [&](bool value) {
            return display.SetChartVisible(value);
        },
        settings::SetFloatingChartsVisible);

    if (outcome == Outcome::RecoveryRequired)
    {
        static_cast<void>(display.SetChartVisible(settings::AreFloatingChartsVisible()));
    }
}
}

void TrayMessageWindow::ChangeTaskbarVisibility(bool visible)
{
    ChangeSetting(
        taskbarTextVisible_, visible,
        [this](bool value) {
            taskbarTextVisible_ = value;
            shellLifecycle_.OnEnvironmentChanged();
            return true;
        },
        settings::SetTaskbarTextVisible);
}

void TrayMessageWindow::ChangeTrayVisibility(bool visible)
{
    ChangeSetting(
        trayIconVisible_, visible,
        [this](bool value) {
            trayIconVisible_ = value;
            return EnsureTrayIcon();
        },
        settings::SetTrayIconVisible);
}

void TrayMessageWindow::ChangeTaskbarContextMenu(bool enabled)
{
    ChangeSetting(
        rateStrip_.IsContextMenuEnabled(), enabled,
        [this](bool value) {
            rateStrip_.SetContextMenuEnabled(value);
            return true;
        },
        settings::SetTaskbarContextMenuEnabled);
}

void TrayMessageWindow::ChangeFloatingVisibility(bool enabled)
{
    const auto apply = [this](bool show) {
        floatingDisplayEnabled_ = show;
        if (show)
        {
            return ShowSavedFloatingDisplay();
        }

        floatingRateDisplay_.Shutdown();
        return true;
    };
    const auto outcome =
        ChangeSetting(floatingDisplayEnabled_, enabled, apply, settings::SetFloatingDisplayEnabled);

    if (outcome == Outcome::Applied)
    {
        SaveFloatingDisplayPosition();
    }
}

void TrayMessageWindow::ChangeSignIn(bool enabled)
{
    const bool administrator = settings::IsRunAsAdministrator();
    const bool changed =
        enabled ? autostart::Enable(administrator) : autostart::Disable(administrator);

    if (!changed)
    {
        MessageBoxW(L"Win Mon could not change its sign-in setting.", L"Win Mon",
                    MB_OK | MB_ICONERROR);
    }
}

void TrayMessageWindow::ChangeTaskbarContent(Kind kind)
{
    auto selection = MenuToggles();
    bool saved;
    if (kind == Kind::ShowTaskbarCpu || kind == Kind::HideTaskbarCpu)
    {
        selection.cpuVisible = kind == Kind::ShowTaskbarCpu;
        saved = settings::SetTaskbarCpuVisible(selection.cpuVisible);
    }
    else if (kind == Kind::ShowTaskbarGpu || kind == Kind::HideTaskbarGpu)
    {
        selection.gpuVisible = kind == Kind::ShowTaskbarGpu;
        saved = settings::SetTaskbarGpuVisible(selection.gpuVisible);
    }
    else if (kind == Kind::ShowTaskbarRates || kind == Kind::HideTaskbarRates)
    {
        selection.taskbarRatesVisible = kind == Kind::ShowTaskbarRates;
        saved = settings::SetTaskbarRatesVisible(selection.taskbarRatesVisible);
    }
    else
    {
        selection.taskbarMemoryVisible = kind == Kind::ShowTaskbarMemory;
        saved = settings::SetTaskbarMemoryVisible(selection.taskbarMemoryVisible);
    }

    if (saved)
    {
        rateStrip_.SetContentVisible({.rates = selection.taskbarRatesVisible,
                                      .memory = selection.taskbarMemoryVisible,
                                      .gpu = selection.gpuVisible,
                                      .cpu = selection.cpuVisible});
        MaintainMenuAccess();
    }
    else
    {
        MessageBoxW(L"Win Mon could not save the taskbar content setting.", L"Win Mon",
                    MB_OK | MB_ICONERROR);
    }
}

void TrayMessageWindow::ChangeTaskbarPosition(bool left)
{
    const bool previous = rateStrip_.IsTaskbarDisplayOnLeft();
    if (previous == left)
    {
        return;
    }

    const auto outcome = ChangeSetting(
        previous, left,
        [this](bool value) {
            return rateStrip_.SetTaskbarDisplayOnLeft(value);
        },
        settings::SetTaskbarDisplayOnLeft);

    if (outcome == Outcome::RecoveryRequired)
    {
        rateStrip_.Shutdown();
        static_cast<void>(rateStrip_.SetTaskbarDisplayOnLeft(settings::IsTaskbarDisplayOnLeft()));
        shellLifecycle_.OnEnvironmentChanged();
    }
    if (outcome != Outcome::Applied)
    {
        MessageBoxW(L"Win Mon could not change the speed text position.", L"Win Mon",
                    MB_OK | MB_ICONERROR);
    }
}

void TrayMessageWindow::ChangeTaskbarStyle(winmon::TaskbarDisplayStyle style)
{
    const auto previous = rateStrip_.GetTaskbarDisplayStyle();
    if (previous == style)
    {
        return;
    }

    const auto outcome = ChangeSetting(
        previous, style,
        [this](winmon::TaskbarDisplayStyle value) {
            return rateStrip_.SetTaskbarDisplayStyle(value);
        },
        settings::SetTaskbarDisplayStyle);

    if (outcome == Outcome::RecoveryRequired)
    {
        rateStrip_.Shutdown();
        static_cast<void>(rateStrip_.SetTaskbarDisplayStyle(settings::GetTaskbarDisplayStyle()));
        shellLifecycle_.OnEnvironmentChanged();
    }

    MaintainMenuAccess();
    if (outcome != Outcome::Applied)
    {
        MessageBoxW(L"Win Mon could not change the taskbar display style.", L"Win Mon",
                    MB_OK | MB_ICONERROR);
    }
}

void TrayMessageWindow::ExecuteOperatorAction(winmon::OperatorAction action)
{
    if (!winmon::CanApplyOperatorAction(action.kind, MenuToggles()))
    {
        return;
    }

    switch (action.kind)
    {
    case Kind::ShowTaskbarText:
    case Kind::HideTaskbarText:
        ChangeTaskbarVisibility(action.kind == Kind::ShowTaskbarText);
        break;
    case Kind::ShowTrayIcon:
    case Kind::HideTrayIcon:
        ChangeTrayVisibility(action.kind == Kind::ShowTrayIcon);
        break;
    case Kind::EnableRunAsAdministrator:
    case Kind::DisableRunAsAdministrator:
        if (privilegeChangeHandler_)
        {
            privilegeChangeHandler_(action.kind == Kind::EnableRunAsAdministrator);
        }
        break;
    case Kind::EnableStartAtSignIn:
    case Kind::DisableStartAtSignIn:
        ChangeSignIn(action.kind == Kind::EnableStartAtSignIn);
        break;
    case Kind::EnableTaskbarContextMenu:
    case Kind::DisableTaskbarContextMenu:
        ChangeTaskbarContextMenu(action.kind == Kind::EnableTaskbarContextMenu);
        break;
    case Kind::ShowFloatingDisplay:
    case Kind::HideFloatingDisplay:
        ChangeFloatingVisibility(action.kind == Kind::ShowFloatingDisplay);
        break;
    case Kind::ShowFloatingText:
    case Kind::HideFloatingText:
        ChangeTextVisibility(floatingRateDisplay_, action.kind == Kind::ShowFloatingText);
        break;
    case Kind::ShowFloatingCharts:
    case Kind::HideFloatingCharts:
        ChangeChartVisibility(floatingRateDisplay_, action.kind == Kind::ShowFloatingCharts);
        break;
    case Kind::SetFloatingDisplayOpacity:
        ChangeSetting(
            floatingRateDisplay_.GetOpacity(), action.opacity,
            [this](int value) {
                return floatingRateDisplay_.SetOpacity(value);
            },
            settings::SetFloatingDisplayOpacity);
        break;
    case Kind::ShowTaskbarCpu:
    case Kind::HideTaskbarCpu:
    case Kind::ShowTaskbarGpu:
    case Kind::HideTaskbarGpu:
    case Kind::ShowTaskbarRates:
    case Kind::HideTaskbarRates:
    case Kind::ShowTaskbarMemory:
    case Kind::HideTaskbarMemory:
        ChangeTaskbarContent(action.kind);
        break;
    case Kind::SetTaskbarDisplayLeft:
    case Kind::SetTaskbarDisplayRight:
        ChangeTaskbarPosition(action.kind == Kind::SetTaskbarDisplayLeft);
        break;
    case Kind::SetTaskbarDisplayStyle:
        ChangeTaskbarStyle(action.taskbarDisplayStyle);
        break;
    case Kind::Exit:
        RequestExit();
        break;
    case Kind::None:
        break;
    }

    MaintainMenuAccess();
}
