// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#include "WinMonCore.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace winmon
{
ShellLifecycle::ShellLifecycle(ShellSurface& surface) noexcept : surface_(surface) {}

bool ShellLifecycle::Start()
{
    if (!surface_.EnsureTrayIcon())
    {
        return false;
    }

    running_ = true;
    HandleRateStripState(surface_.RecreateRateStrip());

    return true;
}

void ShellLifecycle::OnShellCreated()
{
    if (!running_)
    {
        return;
    }

    surface_.ForgetTrayIcon();
    RestoreShellSurface();
}

void ShellLifecycle::OnEnvironmentChanged()
{
    if (!running_)
    {
        return;
    }

    HandleRateStripState(surface_.RecreateRateStrip());
}

void ShellLifecycle::OnRateSample()
{
    if (!running_)
    {
        return;
    }

    HandleRateStripState(surface_.RefreshRateStrip());
}

void ShellLifecycle::Retry()
{
    if (!running_)
    {
        return;
    }

    RestoreShellSurface();
}

void ShellLifecycle::Shutdown() noexcept
{
    if (!running_)
    {
        return;
    }

    running_ = false;
    surface_.CancelRecovery();
    surface_.DestroyRateStrip();
    surface_.RemoveTrayIcon();
}

void ShellLifecycle::RestoreShellSurface()
{
    if (!surface_.EnsureTrayIcon())
    {
        // Restore the tray entry first; without it the strip has no usable operator entry.
        surface_.ScheduleRecovery();
        return;
    }

    HandleRateStripState(surface_.RecreateRateStrip());
}

void ShellLifecycle::HandleRateStripState(RateStripState state) noexcept
{
    if (state == RateStripState::Retry)
    {
        surface_.ScheduleRecovery();
    }
    else
    {
        surface_.CancelRecovery();
    }
}

void WinMonCore::ObserveNetwork(NetworkObservation observation)
{
    snapshots_ = std::move(observation.snapshots);
    classicClassificationAvailable_ = observation.classicClassificationAvailable;
    sampledAt_ = observation.sampledAt;
    ReconcileSelection(snapshots_);
}

RateDisplay WinMonCore::Sample()
{
    return SampleObserved(snapshots_, sampledAt_);
}

std::optional<std::vector<OperatorMenuItem>> WinMonCore::BeginOperatorMenu(
    const OperatorMenuToggles& toggles)
{
    if (menuOpen_)
    {
        return std::nullopt;
    }

    menuOpen_ = true;
    pendingMenuChoices_.clear();

    auto menuSnapshots = snapshots_;
    if (!classicClassificationAvailable_)
    {
        for (auto& snapshot : menuSnapshots)
        {
            snapshot.visibleInClassicConnections = true;
        }
    }

    return BuildOperatorMenu(menuSnapshots, toggles);
}

OperatorAction WinMonCore::CompleteOperatorMenu(std::uint32_t choiceToken) noexcept
{
    if (!menuOpen_)
    {
        return {};
    }

    menuOpen_ = false;
    if (choiceToken == 0 || choiceToken > pendingMenuChoices_.size())
    {
        pendingMenuChoices_.clear();
        return {};
    }

    const PendingMenuChoice choice = pendingMenuChoices_[choiceToken - 1];
    pendingMenuChoices_.clear();
    if (choice.selectAll)
    {
        SelectAll();
    }
    else if (!choice.selectedNicId.empty())
    {
        SelectNic(choice.selectedNicId);
    }

    return choice.action;
}

void WinMonCore::CancelOperatorMenu() noexcept
{
    menuOpen_ = false;
    pendingMenuChoices_.clear();
}

void WinMonCore::AddChoice(OperatorMenuItem& item, PendingMenuChoice choice)
{
    if (!item.enabled)
    {
        return;
    }

    pendingMenuChoices_.push_back(std::move(choice));
    item.choiceToken = static_cast<std::uint32_t>(pendingMenuChoices_.size());
}

bool CanApplyOperatorAction(OperatorActionKind action, const OperatorMenuToggles& toggles) noexcept
{
    bool taskbar = toggles.taskbarTextVisible && toggles.taskbarContextMenuEnabled &&
                   toggles.taskbarDisplayAvailable;
    bool tray = toggles.trayIconVisible;
    bool floating = toggles.floatingDisplayEnabled && toggles.floatingDisplayAvailable;
    const bool gpuShown = toggles.gpuAvailable && toggles.gpuVisible;
    switch (action)
    {
    case OperatorActionKind::HideTaskbarCpu:
        return toggles.taskbarRatesVisible || toggles.taskbarMemoryVisible || gpuShown;
    case OperatorActionKind::ShowTaskbarGpu:
        return toggles.gpuAvailable;
    case OperatorActionKind::HideTaskbarGpu:
        return toggles.gpuAvailable &&
               (toggles.taskbarRatesVisible || toggles.taskbarMemoryVisible || toggles.cpuVisible);
    case OperatorActionKind::HideTaskbarRates:
        return toggles.taskbarMemoryVisible || gpuShown || toggles.cpuVisible;
    case OperatorActionKind::HideTaskbarMemory:
        return toggles.taskbarRatesVisible || gpuShown || toggles.cpuVisible;
    case OperatorActionKind::HideTaskbarText:
    case OperatorActionKind::DisableTaskbarContextMenu:
        taskbar = false;
        break;
    case OperatorActionKind::HideTrayIcon:
        tray = false;
        break;
    case OperatorActionKind::HideFloatingDisplay:
        floating = false;
        break;
    default:
        return true;
    }

    return taskbar || tray || floating;
}

bool HasConfiguredMenuAccess(const OperatorMenuToggles& toggles) noexcept
{
    return toggles.trayIconVisible || toggles.floatingDisplayEnabled ||
           (toggles.taskbarTextVisible && toggles.taskbarContextMenuEnabled);
}

bool ShouldShowTrayIcon(const OperatorMenuToggles& toggles) noexcept
{
    return toggles.trayIconVisible ||
           !CanApplyOperatorAction(OperatorActionKind::HideTrayIcon, toggles);
}

RateDisplay WinMonCore::SampleObserved(const std::vector<NicSnapshot>& snapshots,
                                       std::chrono::steady_clock::time_point sampledAt)
{
    ReconcileSelection(snapshots);

    RateDisplay display;
    display.networkGeneration = networkGeneration_;
    const double elapsed = std::chrono::duration<double>(sampledAt - previousTime_).count();
    const bool validElapsed = hasPrevious_ && elapsed > 0.0;
    if (validElapsed)
    {
        for (const auto& current : snapshots)
        {
            const bool excludedFromAll =
                selectedNicId_.empty() &&
                (!current.hardwareInterface ||
                 (classicClassificationAvailable_ && !current.visibleInClassicConnections));
            if (!current.up || current.loopback || excludedFromAll ||
                (!selectedNicId_.empty() && current.stableId != selectedNicId_))
            {
                continue;
            }

            const auto previous = std::find_if(previous_.begin(), previous_.end(),
                                               [&current](const PreviousSample& sample) {
                                                   return sample.stableId == current.stableId;
                                               });
            if (previous == previous_.end())
            {
                continue;
            }

            if (current.inOctets >= previous->inOctets)
            {
                display.downloadBytesPerSecond +=
                    static_cast<double>(current.inOctets - previous->inOctets) / elapsed;
            }
            if (current.outOctets >= previous->outOctets)
            {
                display.uploadBytesPerSecond +=
                    static_cast<double>(current.outOctets - previous->outOctets) / elapsed;
            }
        }
    }

    previous_.clear();
    previous_.reserve(snapshots.size());

    for (const auto& snapshot : snapshots)
    {
        previous_.push_back({snapshot.stableId, snapshot.inOctets, snapshot.outOctets});
    }

    previousTime_ = sampledAt;
    hasPrevious_ = true;

    display.uploadText = FormatRate(display.uploadBytesPerSecond);
    display.downloadText = FormatRate(display.downloadBytesPerSecond);
    display.uploadCells = FormatRateCells(display.uploadBytesPerSecond, L'\u2191');
    display.downloadCells = FormatRateCells(display.downloadBytesPerSecond, L'\u2193');

    return display;
}

std::wstring WinMonCore::DisplayName(const NicSnapshot& snapshot)
{
    if (!snapshot.friendlyName.empty())
    {
        return snapshot.friendlyName;
    }
    if (!snapshot.name.empty())
    {
        return snapshot.name;
    }

    return snapshot.description;
}

std::vector<OperatorMenuItem> WinMonCore::BuildOperatorMenu(
    const std::vector<NicSnapshot>& snapshots, const OperatorMenuToggles& toggles)
{
    ReconcileSelection(snapshots);
    std::vector<OperatorMenuItem> menu;

    OperatorMenuItem monitoredNetwork;
    monitoredNetwork.label = L"Monitored Network";
    OperatorMenuItem all;
    all.label = L"All";
    all.checked = selectedNicId_.empty();
    all.radio = true;
    AddChoice(all, {{}, {}, true});
    monitoredNetwork.children.push_back(std::move(all));

    for (const auto& snapshot : snapshots)
    {
        if (snapshot.loopback || !snapshot.visibleInClassicConnections)
        {
            continue;
        }
        OperatorMenuItem nic;
        nic.label = DisplayName(snapshot);
        nic.checked = snapshot.stableId == selectedNicId_;
        nic.radio = true;
        AddChoice(nic, {{}, snapshot.stableId, false});
        monitoredNetwork.children.push_back(std::move(nic));
    }
    menu.push_back(std::move(monitoredNetwork));
    menu.push_back({.separator = true});

    OperatorMenuItem taskbarText;
    taskbarText.label = L"Show Taskbar Text";
    taskbarText.checked = toggles.taskbarTextVisible;
    taskbarText.enabled = !taskbarText.checked ||
                          CanApplyOperatorAction(OperatorActionKind::HideTaskbarText, toggles);
    AddChoice(taskbarText, {{taskbarText.checked ? OperatorActionKind::HideTaskbarText
                                                 : OperatorActionKind::ShowTaskbarText}});
    menu.push_back(std::move(taskbarText));
    if (toggles.taskbarTextVisible)
    {
        OperatorMenuItem content;
        content.label = L"Taskbar Display Content";
        OperatorMenuItem rates;
        rates.label = L"Network Speed";
        rates.checked = toggles.taskbarRatesVisible;
        rates.enabled =
            !rates.checked || CanApplyOperatorAction(OperatorActionKind::HideTaskbarRates, toggles);
        AddChoice(rates, {{rates.checked ? OperatorActionKind::HideTaskbarRates
                                         : OperatorActionKind::ShowTaskbarRates}});
        content.children.push_back(std::move(rates));

        OperatorMenuItem cpu;
        cpu.label = L"CPU";
        cpu.checked = toggles.cpuVisible;
        const auto cpuAction =
            cpu.checked ? OperatorActionKind::HideTaskbarCpu : OperatorActionKind::ShowTaskbarCpu;
        cpu.enabled = CanApplyOperatorAction(cpuAction, toggles);
        AddChoice(cpu, {{cpuAction}});
        content.children.push_back(std::move(cpu));

        if (toggles.gpuAvailable)
        {
            OperatorMenuItem gpu;
            gpu.label = L"GPU";
            gpu.checked = toggles.gpuVisible;
            const auto action = gpu.checked ? OperatorActionKind::HideTaskbarGpu
                                            : OperatorActionKind::ShowTaskbarGpu;
            gpu.enabled = CanApplyOperatorAction(action, toggles);
            AddChoice(gpu, {{action}});
            content.children.push_back(std::move(gpu));
        }
        OperatorMenuItem memory;
        memory.label = L"Memory";
        memory.enabled = !toggles.taskbarMemoryVisible ||
                         CanApplyOperatorAction(OperatorActionKind::HideTaskbarMemory, toggles);
        memory.checked = toggles.taskbarMemoryVisible;
        AddChoice(memory, {{memory.checked ? OperatorActionKind::HideTaskbarMemory
                                           : OperatorActionKind::ShowTaskbarMemory}});
        content.children.push_back(std::move(memory));
        menu.push_back(std::move(content));

        OperatorMenuItem taskbarDisplayPosition;
        taskbarDisplayPosition.label = L"Taskbar Display Position";

        for (bool left : {true, false})
        {
            OperatorMenuItem side;
            side.label = left ? L"Left" : L"Right";
            side.checked = toggles.taskbarDisplayOnLeft == left;
            side.radio = true;
            AddChoice(side, {{left ? OperatorActionKind::SetTaskbarDisplayLeft
                                   : OperatorActionKind::SetTaskbarDisplayRight}});
            taskbarDisplayPosition.children.push_back(std::move(side));
        }
        menu.push_back(std::move(taskbarDisplayPosition));

        OperatorMenuItem taskbarDisplayStyle;
        taskbarDisplayStyle.label = L"Taskbar Display Style";
        const auto addStyle = [&](TaskbarDisplayStyle style, const wchar_t* label) {
            OperatorMenuItem item;
            item.label = label;
            item.checked = toggles.taskbarDisplayStyle == style;
            item.radio = true;
            AddChoice(item, {{.kind = OperatorActionKind::SetTaskbarDisplayStyle,
                              .taskbarDisplayStyle = style}});
            taskbarDisplayStyle.children.push_back(std::move(item));
        };
        addStyle(TaskbarDisplayStyle::Standard, L"Standard");
        addStyle(TaskbarDisplayStyle::Compact, L"Compact");
        addStyle(TaskbarDisplayStyle::Condensed, L"Condensed");
        menu.push_back(std::move(taskbarDisplayStyle));

        OperatorMenuItem taskbarContextMenu;
        taskbarContextMenu.label = L"Enable Taskbar Context Menu";
        taskbarContextMenu.checked = toggles.taskbarContextMenuEnabled;
        taskbarContextMenu.enabled =
            !taskbarContextMenu.checked ||
            CanApplyOperatorAction(OperatorActionKind::DisableTaskbarContextMenu, toggles);
        AddChoice(taskbarContextMenu, {{toggles.taskbarContextMenuEnabled
                                            ? OperatorActionKind::DisableTaskbarContextMenu
                                            : OperatorActionKind::EnableTaskbarContextMenu}});
        menu.push_back(std::move(taskbarContextMenu));
    }
    menu.push_back({.separator = true});

    OperatorMenuItem trayIcon;
    trayIcon.label = L"Show Tray Icon";
    trayIcon.checked = toggles.trayIconVisible;
    trayIcon.enabled =
        !trayIcon.checked || CanApplyOperatorAction(OperatorActionKind::HideTrayIcon, toggles);
    AddChoice(trayIcon, {{trayIcon.checked ? OperatorActionKind::HideTrayIcon
                                           : OperatorActionKind::ShowTrayIcon}});
    menu.push_back(std::move(trayIcon));
    menu.push_back({.separator = true});

    OperatorMenuItem floatingDisplay;
    floatingDisplay.label = L"Show Floating Display";
    floatingDisplay.checked = toggles.floatingDisplayEnabled;
    floatingDisplay.enabled =
        !floatingDisplay.checked ||
        CanApplyOperatorAction(OperatorActionKind::HideFloatingDisplay, toggles);
    AddChoice(floatingDisplay,
              {{toggles.floatingDisplayEnabled ? OperatorActionKind::HideFloatingDisplay
                                               : OperatorActionKind::ShowFloatingDisplay}});
    menu.push_back(std::move(floatingDisplay));
    if (toggles.floatingDisplayEnabled)
    {
        OperatorMenuItem floatingText;
        floatingText.label = L"Show Floating Text";
        floatingText.checked = toggles.floatingTextVisible;
        AddChoice(floatingText,
                  {{toggles.floatingTextVisible ? OperatorActionKind::HideFloatingText
                                                : OperatorActionKind::ShowFloatingText}});
        menu.push_back(std::move(floatingText));

        OperatorMenuItem floatingCharts;
        floatingCharts.label = L"Show Floating Charts";
        floatingCharts.checked = toggles.floatingChartsVisible;
        AddChoice(floatingCharts,
                  {{toggles.floatingChartsVisible ? OperatorActionKind::HideFloatingCharts
                                                  : OperatorActionKind::ShowFloatingCharts}});
        menu.push_back(std::move(floatingCharts));

        OperatorMenuItem floatingDisplayOpacity;
        floatingDisplayOpacity.label = L"Floating Display Opacity";

        for (int percent = 10; percent <= 100; percent += 10)
        {
            OperatorMenuItem level;
            level.label = std::to_wstring(percent) + L"%";
            level.checked = percent == toggles.floatingDisplayOpacity;
            level.radio = true;
            AddChoice(level, {{OperatorActionKind::SetFloatingDisplayOpacity, percent}});
            floatingDisplayOpacity.children.push_back(std::move(level));
        }
        menu.push_back(std::move(floatingDisplayOpacity));
    }
    menu.push_back({.separator = true});

    OperatorMenuItem administrator;
    administrator.label = L"Run as administrator";
    administrator.checked = toggles.runAsAdministrator;
    AddChoice(administrator,
              {{administrator.checked ? OperatorActionKind::DisableRunAsAdministrator
                                      : OperatorActionKind::EnableRunAsAdministrator}});
    menu.push_back(std::move(administrator));

    OperatorMenuItem startAtSignIn;
    startAtSignIn.label = L"Start at Sign-in";
    startAtSignIn.checked = toggles.startAtSignInEnabled;
    AddChoice(startAtSignIn,
              {{toggles.startAtSignInEnabled ? OperatorActionKind::DisableStartAtSignIn
                                             : OperatorActionKind::EnableStartAtSignIn}});
    menu.push_back(std::move(startAtSignIn));

    menu.push_back({.separator = true});

    OperatorMenuItem exit;
    exit.label = L"Exit";
    AddChoice(exit, {{OperatorActionKind::Exit}});
    menu.push_back(std::move(exit));

    return menu;
}

void WinMonCore::SelectAll() noexcept
{
    SelectNic({});
}

void WinMonCore::SelectNic(const std::string& stableId) noexcept
{
    if (selectedNicId_ != stableId)
    {
        selectedNicId_ = stableId;
        ++networkGeneration_;
    }
}

void WinMonCore::ReconcileSelection(const std::vector<NicSnapshot>& snapshots) noexcept
{
    if (selectedNicId_.empty())
    {
        return;
    }

    const auto selected =
        std::find_if(snapshots.begin(), snapshots.end(), [this](const NicSnapshot& snapshot) {
            return !snapshot.loopback && snapshot.stableId == selectedNicId_;
        });
    if (selected == snapshots.end())
    {
        SelectAll();
    }
}

std::wstring WinMonCore::FormatRate(double bytesPerSecond)
{
    const double magnitude = std::max(0.0, bytesPerSecond);
    const wchar_t* suffix = L"K/s";
    double scaled = magnitude / 1000.0;
    if (magnitude >= 1'000'000'000.0)
    {
        suffix = L"G/s";
        scaled = magnitude / 1'000'000'000.0;
    }
    else if (magnitude >= 1'000'000.0)
    {
        suffix = L"M/s";
        scaled = magnitude / 1'000'000.0;
    }

    std::wostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(1) << scaled << L' ' << suffix;
    return text.str();
}

std::array<wchar_t, 9> WinMonCore::FormatRateCells(double bytesPerSecond, wchar_t arrow) noexcept
{
    const double magnitude =
        std::isfinite(bytesPerSecond) && bytesPerSecond > 0.0 ? bytesPerSecond : 0.0;
    wchar_t unit = L'K';
    double scaled = magnitude / 1000.0;
    if (magnitude >= 1'000'000'000.0)
    {
        unit = L'G';
        scaled = magnitude / 1'000'000'000.0;
    }
    else if (magnitude >= 1'000'000.0)
    {
        unit = L'M';
        scaled = magnitude / 1'000'000.0;
    }
    const long long tenths = std::min<long long>(9999, std::llround(scaled * 10.0));
    long long whole = tenths / 10;
    std::array<wchar_t, 9> out{arrow, L' ', L' ',
                               L'0',  L'.', static_cast<wchar_t>(L'0' + (tenths % 10)),
                               unit,  L'/', L's'};

    for (size_t pos = 3; whole > 0 && pos >= 1; --pos, whole /= 10)
    {
        out[pos] = static_cast<wchar_t>(L'0' + (whole % 10));
    }

    return out;
}
}
