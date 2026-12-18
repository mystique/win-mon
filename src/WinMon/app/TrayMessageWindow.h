// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once

#include <afxwin.h>
#include <functional>
#include <string>
#include <vector>

#include "taskbar/RateStrip.h"
#include "floating/FloatingRateDisplay.h"
#include "platform/CpuReader.h"
#include "platform/NvidiaGpuReader.h"
#include "platform/NetworkObservationReader.h"
#include "WinMonCore.h"

/// A hidden top-level window receives shell broadcasts and owns their recovery lifecycle.
class TrayMessageWindow final : public CWnd, private winmon::ShellSurface
{
public:
    TrayMessageWindow() noexcept;
    [[nodiscard]] bool Initialize();
    void Shutdown() noexcept;
    void SetPrivilegeChangeHandler(std::function<void(bool)> handler);
    /// Rechecks current access before applying an action. Call only on the message thread.
    void ExecuteOperatorAction(winmon::OperatorAction action);
    [[nodiscard]] winmon::OperatorMenuToggles MenuToggles() const;

private:
    [[nodiscard]] bool EnsureTrayIcon() override;
    void ForgetTrayIcon() noexcept override;
    [[nodiscard]] winmon::RateStripState RecreateRateStrip() override;
    [[nodiscard]] winmon::RateStripState RefreshRateStrip() override;
    void DestroyRateStrip() noexcept override;
    void RemoveTrayIcon() noexcept override;
    void ScheduleRecovery() noexcept override;
    void CancelRecovery() noexcept override;
    [[nodiscard]] HICON LoadTrayIcon() const noexcept;
    void UpdateTrayIconTheme() noexcept;
    [[nodiscard]] bool ShowSavedFloatingDisplay();
    void SaveFloatingDisplayPosition();
    void MaintainMenuAccess();

    [[nodiscard]] winmon::OperatorAction ShowOperatorMenu();
    void ChangeTaskbarVisibility(bool visible);
    void ChangeTrayVisibility(bool visible);
    void ChangeTaskbarContextMenu(bool enabled);
    void ChangeFloatingVisibility(bool enabled);
    void ChangeSignIn(bool enabled);
    void ChangeTaskbarContent(bool RateStrip::Content::* group, bool visible,
                              bool (*persist)(bool) noexcept);
    void ChangeTaskbarPosition(bool left);
    void ChangeTaskbarStyle(winmon::TaskbarDisplayStyle style);
    void RequestExit();
    void SampleRates();
    afx_msg LRESULT OnTrayNotification(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnDisplayContextMenu(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnFloatingRateDisplayMoved(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnTaskbarCreated(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnDpiChanged(WPARAM wParam, LPARAM lParam);
    afx_msg void OnDisplayChange(UINT bitsPerPixel, int horizontalPixels, int verticalPixels);
    afx_msg void OnSettingChange(UINT flags, LPCTSTR section);
    afx_msg LRESULT OnThemeChanged();
    afx_msg void OnTimer(UINT_PTR timerId);

    DECLARE_MESSAGE_MAP()

    CpuReader cpuReader_;
    NvidiaGpuReader gpuReader_;
    RateStrip rateStrip_;
    FloatingRateDisplay floatingRateDisplay_;
    winmon::ShellLifecycle shellLifecycle_;
    winmon::WinMonCore core_;
    NetworkObservationReader networkReader_;
    std::function<void(bool)> privilegeChangeHandler_;
    std::uint64_t displayedNetworkGeneration_ = 0;
    bool trayIconAdded_ = false;
    bool taskbarTextVisible_ = true;
    bool trayIconVisible_ = true;
    bool floatingDisplayEnabled_ = false;
    bool shellRecoveryTimerActive_ = false;
    bool shuttingDown_ = false;
};
