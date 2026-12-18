// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once
#include "WinMonCore.h"
#include <afxwin.h>
#include "HardwareReadings.h"
#include <UIAutomation.h>
#include <atlbase.h>
#include <string>
#include <d2d1.h>
#include <wrl/client.h>

class RateStrip final : public CWnd
{
public:
    RateStrip() = default;
    RateStrip(const RateStrip&) = delete;
    RateStrip& operator=(const RateStrip&) = delete;
    ~RateStrip() override;
    [[nodiscard]] bool Embed(bool shouldShow);
    [[nodiscard]] bool Refresh();
    void Shutdown() noexcept;
    [[nodiscard]] static bool IsPrimaryBottomTaskbarAvailable() noexcept;

    struct Content
    {
        bool rates;
        bool memory;
        bool gpu;
        bool cpu;
    };

    /// Returns the physical pixel bounds for a particular group selection and memory digit count.
    [[nodiscard]] static SIZE SizeForDpi(UINT dpi, Content content, int amountChars,
                                         winmon::TaskbarDisplayStyle style) noexcept;
    [[nodiscard]] bool RenderToDc(HDC dc, SIZE size, bool lightTheme,
                                  bool hitTestableBackground) noexcept;
    void SetRates(const std::wstring& uploadText, const std::wstring& downloadText) noexcept;
    [[nodiscard]] bool SetTaskbarDisplayOnLeft(bool left) noexcept;

    [[nodiscard]] bool IsTaskbarDisplayOnLeft() const noexcept
    {
        return taskbarDisplayOnLeft_;
    }

    [[nodiscard]] bool SetTaskbarDisplayStyle(winmon::TaskbarDisplayStyle style) noexcept;

    [[nodiscard]] winmon::TaskbarDisplayStyle GetTaskbarDisplayStyle() const noexcept
    {
        return taskbarDisplayStyle_;
    }

    [[nodiscard]] bool IsTaskbarSpaceFree(HWND taskbar, RECT screenCandidate) noexcept;

    [[nodiscard]] bool IsDisplayVisible() const noexcept
    {
        return visible_;
    }

    static constexpr int GpuWidth = 74;
    static constexpr int CpuWidth = 74;
    static constexpr int GroupGap = 8; // Extra space around the divider at 96 DPI.

    bool IsRatesVisible() const noexcept
    {
        return content_.rates;
    }

    [[nodiscard]] Content VisibleContent() const noexcept
    {
        return content_;
    }

    void SetContentVisible(Content content) noexcept;

    bool IsMemoryVisible() const noexcept
    {
        return content_.memory;
    }

    bool IsGpuVisible() const noexcept
    {
        return content_.gpu;
    }

    bool IsCpuVisible() const noexcept
    {
        return content_.cpu;
    }

    void SetCpuSample(const winmon::CpuSample& sample);
    void SetGpuSample(std::optional<winmon::GpuSample> sample);
    void SetMemorySample(const MEMORYSTATUSEX& sample);
    void SetContextMenuOwner(HWND owner, UINT notificationMessage) noexcept;
    void SetContextMenuEnabled(bool enabled) noexcept;

    [[nodiscard]] bool IsContextMenuEnabled() const noexcept
    {
        return contextMenuEnabled_;
    }

private:
    [[nodiscard]] bool RefreshLayout() noexcept;
    void ReleaseSurface() noexcept;
    [[nodiscard]] static HWND FindPrimaryBottomTaskbar() noexcept;
    [[nodiscard]] static HWND FindNotificationArea(HWND taskbar) noexcept;
    [[nodiscard]] CSize MeasureSize(HWND taskbar);
    [[nodiscard]] bool PlaceOnTaskbar(HWND taskbar, HWND notificationArea) noexcept;
    [[nodiscard]] bool Render() noexcept;
    [[nodiscard]] bool Relayout(HWND taskbar, HWND notificationArea) noexcept;
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* deviceContext);
    afx_msg int OnMouseActivate(CWnd* desktopWindow, UINT hitTest, UINT message);
    afx_msg LRESULT OnNcHitTest(CPoint point);
    afx_msg void OnRButtonUp(UINT flags, CPoint point);
    DECLARE_MESSAGE_MAP()

    CComPtr<IUIAutomation2> automation_;
    bool apartmentOwned_ = false;
    Microsoft::WRL::ComPtr<ID2D1Factory> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> d2dTarget_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> d2dBrush_;
    HDC surfaceDc_ = nullptr;
    HBITMAP surfaceBitmap_ = nullptr;
    HGDIOBJ surfacePrevious_ = nullptr;
    SIZE surfaceSize_{};
    CSize naturalSize_{};
    CSize size_{};
    std::wstring uploadText_ = L"0.0 K/s";
    std::wstring downloadText_ = L"0.0 K/s";
    int memoryAmountChars_ = 3;
    std::wstring cpuLoad_ = L"--%";
    std::wstring cpuTemperature_ = L"--\u00b0C";
    Content content_{.rates = true, .memory = false, .gpu = false, .cpu = false};
    std::wstring gpuLoad_ = L"--%";
    std::wstring gpuTemperature_ = L"--\u00b0C";
    std::wstring memoryLoad_ = L"--%";
    std::wstring memorySize_ = L"--GB";
    HWND taskbar_ = nullptr; // Borrowed from Explorer; invalidated by shell recovery.
    HWND contextMenuOwner_ = nullptr;
    UINT contextMenuMessage_ = 0;
    bool contextMenuEnabled_ = false;
    bool taskbarDisplayOnLeft_ = false;
    winmon::TaskbarDisplayStyle taskbarDisplayStyle_ = winmon::TaskbarDisplayStyle::Standard;
    bool visible_ = false;
};
