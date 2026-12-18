// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once

#include <chrono>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace winmon
{
enum class RateStripState
{
    Visible,
    Hidden,
    Retry,
};

/// Shell callbacks run on the host thread. Hidden is intentional, Retry requires recovery.
class ShellSurface
{
public:
    virtual ~ShellSurface() = default;
    [[nodiscard]] virtual bool EnsureTrayIcon() = 0;
    virtual void ForgetTrayIcon() noexcept = 0;
    [[nodiscard]] virtual RateStripState RecreateRateStrip() = 0;
    [[nodiscard]] virtual RateStripState RefreshRateStrip() = 0;
    virtual void DestroyRateStrip() noexcept = 0;
    virtual void RemoveTrayIcon() noexcept = 0;
    virtual void ScheduleRecovery() noexcept = 0;
    virtual void CancelRecovery() noexcept = 0;
};

/// Borrows its surface until shutdown. A failed first tray creation aborts startup.
class ShellLifecycle final
{
public:
    explicit ShellLifecycle(ShellSurface& surface) noexcept;
    [[nodiscard]] bool Start();
    void OnShellCreated();
    void OnEnvironmentChanged();
    void OnRateSample();
    void Retry();
    void Shutdown() noexcept;

private:
    void RestoreShellSurface();
    void HandleRateStripState(RateStripState state) noexcept;

    ShellSurface& surface_;
    bool running_ = false;
};

enum class OperatorActionKind
{
    None,
    EnableStartAtSignIn,
    DisableStartAtSignIn,
    EnableRunAsAdministrator,
    DisableRunAsAdministrator,
    EnableTaskbarContextMenu,
    DisableTaskbarContextMenu,
    ShowTaskbarText,
    HideTaskbarText,
    ShowTrayIcon,
    HideTrayIcon,
    ShowFloatingDisplay,
    HideFloatingDisplay,
    ShowFloatingCharts,
    HideFloatingCharts,
    ShowFloatingText,
    HideFloatingText,
    SetFloatingDisplayOpacity,
    ShowTaskbarGpu,
    HideTaskbarGpu,
    ShowTaskbarRates,
    HideTaskbarRates,
    ShowTaskbarMemory,
    HideTaskbarMemory,
    ShowTaskbarCpu,
    HideTaskbarCpu,
    SetTaskbarDisplayLeft,
    SetTaskbarDisplayRight,
    SetTaskbarDisplayStyle,
    Exit,
};

enum class TaskbarDisplayStyle
{
    Standard = 0,
    Compact = 1,
    Condensed = 2,
};

struct OperatorAction final
{
    OperatorActionKind kind = OperatorActionKind::None;
    int opacity = 100;
    TaskbarDisplayStyle taskbarDisplayStyle = TaskbarDisplayStyle::Standard;
};
enum class OperatorSettingOutcome
{
    Applied,
    LiveApplicationFailed,
    RolledBack,
    RecoveryRequired,
};

class OperatorSettingTransaction final
{
public:
    /// Applies before persisting. Either failure invokes rollback exactly once.
    /// RecoveryRequired means the live state could not be restored.
    template <class ApplyFn, class PersistFn, class RollbackFn>
    [[nodiscard]] static OperatorSettingOutcome Commit(ApplyFn&& applyLive, PersistFn&& persist,
                                                       RollbackFn&& rollbackLive)
    {
        if (!applyLive())
        {
            return rollbackLive() ? OperatorSettingOutcome::LiveApplicationFailed
                                  : OperatorSettingOutcome::RecoveryRequired;
        }
        if (persist())
        {
            return OperatorSettingOutcome::Applied;
        }

        return rollbackLive() ? OperatorSettingOutcome::RolledBack
                              : OperatorSettingOutcome::RecoveryRequired;
    }
};

/// Combines operator preferences with live availability for menu and action checks.
struct OperatorMenuToggles final
{
    bool startAtSignInEnabled = false;
    bool taskbarContextMenuEnabled = false;
    bool floatingDisplayEnabled = false;
    bool taskbarDisplayOnLeft = false;
    bool floatingTextVisible = true;
    bool floatingChartsVisible = true;
    int floatingDisplayOpacity = 100;
    bool taskbarTextVisible = true;
    bool trayIconVisible = true;
    bool taskbarDisplayAvailable = true;
    bool floatingDisplayAvailable = true;
    bool taskbarMemoryVisible = true;
    bool taskbarRatesVisible = true;
    bool gpuAvailable = false;
    bool gpuVisible = false;
    bool cpuVisible = false;
    bool runAsAdministrator = false;
    TaskbarDisplayStyle taskbarDisplayStyle = TaskbarDisplayStyle::Standard;
};

[[nodiscard]] bool CanApplyOperatorAction(OperatorActionKind action,
                                          const OperatorMenuToggles& toggles) noexcept;
[[nodiscard]] bool HasConfiguredMenuAccess(const OperatorMenuToggles& toggles) noexcept;
[[nodiscard]] bool ShouldShowTrayIcon(const OperatorMenuToggles& toggles) noexcept;

struct NicSnapshot final
{
    std::string stableId;
    std::wstring friendlyName;
    std::wstring description;
    std::wstring name;
    bool loopback = false;
    bool up = false;
    bool hardwareInterface = false;
    bool visibleInClassicConnections = true;
    std::uint64_t inOctets = 0;
    std::uint64_t outOctets = 0;
};

struct NetworkObservation final
{
    std::vector<NicSnapshot> snapshots;
    bool classicClassificationAvailable = false;
    std::chrono::steady_clock::time_point sampledAt{};
};

struct OperatorMenuItem final
{
    std::wstring label;
    std::uint32_t choiceToken = 0;
    bool checked = false;
    bool radio = false;
    bool enabled = true;
    bool separator = false;
    std::vector<OperatorMenuItem> children;
};

struct RateDisplay final
{
    std::uint64_t networkGeneration = 0;
    double uploadBytesPerSecond = 0.0;
    double downloadBytesPerSecond = 0.0;
    std::wstring uploadText;
    std::wstring downloadText;
    std::array<wchar_t, 9> uploadCells{};
    std::array<wchar_t, 9> downloadCells{};
};

/// Single-threaded network session. Selection lasts until a new choice or loss of the NIC.
class WinMonCore final
{
public:
    /// Replaces the latest observation. An empty snapshot also resets selection to All.
    void ObserveNetwork(NetworkObservation observation);
    /// Computes bytes per second and advances the counter baseline, including on zero rates.
    RateDisplay Sample();
    /// Opens one menu at a time. Returns nullopt while a prior menu is open.
    /// Choice tokens are valid only until completion or cancellation of this menu.
    std::optional<std::vector<OperatorMenuItem>> BeginOperatorMenu(
        const OperatorMenuToggles& toggles);
    /// Closes the menu. Network tokens update selection directly. Zero, invalid or absent
    /// choices produce None. Other actions must be rechecked against live availability.
    OperatorAction CompleteOperatorMenu(std::uint32_t choiceToken) noexcept;
    /// Discards all pending choices without applying an action. Safe when already closed.
    void CancelOperatorMenu() noexcept;
    /// Formats decimal K/s, M/s or G/s with a locale-independent decimal point.
    static std::wstring FormatRate(double bytesPerSecond);
    /// Includes the arrow and unit. The numeric part saturates at 999.9 in the selected unit.
    static std::array<wchar_t, 9> FormatRateCells(double bytesPerSecond, wchar_t arrow) noexcept;

private:
    struct PreviousSample final
    {
        std::string stableId;
        std::uint64_t inOctets = 0;
        std::uint64_t outOctets = 0;
    };

    /// Computes bytes per second and advances the counter baseline, including on zero rates.
    RateDisplay SampleObserved(const std::vector<NicSnapshot>& snapshots,
                               std::chrono::steady_clock::time_point sampledAt);
    std::vector<OperatorMenuItem> BuildOperatorMenu(const std::vector<NicSnapshot>& snapshots,
                                                    const OperatorMenuToggles& toggles);
    void SelectAll() noexcept;
    void SelectNic(const std::string& stableId) noexcept;
    static std::wstring DisplayName(const NicSnapshot& snapshot);

    struct PendingMenuChoice final
    {
        OperatorAction action;
        std::string selectedNicId;
        bool selectAll = false;
    };

    void AddChoice(OperatorMenuItem& item, PendingMenuChoice choice);
    std::vector<PreviousSample> previous_;
    std::chrono::steady_clock::time_point previousTime_{};
    bool hasPrevious_ = false;
    void ReconcileSelection(const std::vector<NicSnapshot>& snapshots) noexcept;
    std::vector<NicSnapshot> snapshots_;
    std::vector<PendingMenuChoice> pendingMenuChoices_;
    bool classicClassificationAvailable_ = false;
    std::chrono::steady_clock::time_point sampledAt_{};
    bool menuOpen_ = false;
    std::string selectedNicId_;
    // Selection changes tell the display layer to clear history tied to the previous network.
    std::uint64_t networkGeneration_ = 0;
};
}
