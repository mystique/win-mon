// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#include "floating/FloatingRateRenderer.h"
#include <algorithm>
#include <cmath>

namespace
{
double Rate(double value) noexcept
{
    return std::isfinite(value) && value > 0 ? value : 0;
}
}

void VisibilityTransition::Begin(bool show, ULONGLONG now) noexcept
{
    visible = show;
    start = progress;
    tick = now;
    // Scale duration to the remaining distance so reversing mid-transition stays continuous.
    duration = (show ? 180.0f : 220.0f) * std::abs((show ? 1.0f : 0.0f) - progress);
}

void VisibilityTransition::Advance(ULONGLONG now) noexcept
{
    if (duration <= 0)
    {
        return;
    }

    const float t = std::clamp(static_cast<float>(now - tick) / duration, 0.0f, 1.0f);
    const float eased = 1 - (1 - t) * (1 - t) * (1 - t);
    const float target = visible ? 1.0f : 0.0f;
    progress = start + (target - start) * eased;
    if (t >= 1)
    {
        Finish();
    }
}

void VisibilityTransition::Finish() noexcept
{
    progress = visible ? 1.0f : 0.0f;
    duration = 0;
}

FloatingRateRenderer::~FloatingRateRenderer()
{
    ReleaseTarget();

    for (auto& path : paths_)
    {
        path.Reset();
    }

    stroke_.Reset();
    imagingFactory_.Reset();
    factory_.Reset();
    if (comInitialized_)
    {
        CoUninitialize();
    }
}

SIZE FloatingRateRenderer::SizeForDpi(UINT dpi, float textProgress, float chartProgress) noexcept
{
    return {
        static_cast<LONG>(std::lround((floating::BodyRight(std::clamp(textProgress, 0.0f, 1.0f),
                                                           std::clamp(chartProgress, 0.0f, 1.0f)) +
                                       3) *
                                      dpi / 96)),
        MulDiv(54, static_cast<int>(dpi), 96)};
}

bool FloatingRateRenderer::HitTest(POINT client, UINT dpi, float textProgress,
                                   float chartProgress) noexcept
{
    if (!dpi)
    {
        return false;
    }

    const float x = client.x * 96.0f / dpi - 3;
    const float y = client.y * 96.0f / dpi - 27;
    const float dx = x - std::clamp(x, 24.0f,
                                    floating::BodyRight(std::clamp(textProgress, 0.0f, 1.0f),
                                                        std::clamp(chartProgress, 0.0f, 1.0f)) -
                                        27);
    return dx * dx + y * y <= 24 * 24;
}

bool FloatingRateRenderer::IsPositionVisible(RECT body, RECT workArea) noexcept
{
    RECT visible{};
    return IntersectRect(&visible, &body, &workArea) &&
           visible.right - visible.left >= std::min<LONG>(48, body.right - body.left) &&
           visible.bottom - visible.top >= std::min<LONG>(48, body.bottom - body.top);
}

void FloatingRateRenderer::ResetHistory() noexcept
{
    for (size_t i = 2; i < paths_.size(); ++i)
    {
        paths_[i].Reset();
    }

    count_ = 0;
    upload_ = 0;
    download_ = 0;
    uploadHistory_.fill(0);
    downloadHistory_.fill(0);
    waterLevel_ = 0;
    pulsePhase_ = 0;
    chartScrollProgress_ = 1;
}

void FloatingRateRenderer::AddSample(double upload, double download) noexcept
{
    for (size_t i = 2; i < paths_.size(); ++i)
    {
        paths_[i].Reset();
    }

    upload_ = Rate(upload);
    download_ = Rate(download);
    const double up = count_ ? uploadHistory_.back() * 0.65 + upload_ * 0.35 : upload_;
    const double down = count_ ? downloadHistory_.back() * 0.65 + download_ * 0.35 : download_;
    std::rotate(uploadHistory_.begin(), uploadHistory_.begin() + 1, uploadHistory_.end());
    std::rotate(downloadHistory_.begin(), downloadHistory_.begin() + 1, downloadHistory_.end());
    uploadHistory_.back() = up;
    downloadHistory_.back() = down;
    count_ = std::min(count_ + 1, uploadHistory_.size());
}

double FloatingRateRenderer::RecentPeak() const noexcept
{
    double peak = 1000;

    for (size_t i = 17 - std::min<size_t>(count_, 16); i < 17; ++i)
    {
        peak = std::max({peak, uploadHistory_[i], downloadHistory_[i]});
    }

    return peak;
}

double FloatingRateRenderer::Activity() const noexcept
{
    if (upload_ == 0 && download_ == 0)
    {
        return 0;
    }

    const double peak = RecentPeak();

    return std::clamp(std::max(uploadHistory_.back(), downloadHistory_.back()) / peak, 0.0, 1.0);
}

bool FloatingRateRenderer::HasScrollingTrend() const noexcept
{
    for (size_t i = 17 - count_ + 1; i < 17; ++i)
    {
        if (std::abs(uploadHistory_[i] - uploadHistory_[i - 1]) > 0.5 ||
            std::abs(downloadHistory_[i] - downloadHistory_[i - 1]) > 0.5)
        {
            return true;
        }
    }

    return false;
}

float FloatingRateRenderer::TargetWaterLevel() const noexcept
{
    const double activity = Activity();

    return activity > 0 ? 0.15f + 0.65f * static_cast<float>(activity) : 0.0f;
}

void FloatingRateRenderer::SetRates(const std::wstring& upload, const std::wstring& download,
                                    double uploadBytesPerSecond, double downloadBytesPerSecond,
                                    ULONGLONG now) noexcept
{
    if (uploadText_ != upload || downloadText_ != download)
    {
        readoutTransition_ = {uploadText_, downloadText_, 0};
        readoutTick_ = now;
    }

    uploadText_ = upload;
    downloadText_ = download;
    AddSample(uploadBytesPerSecond, downloadBytesPerSecond);
    chartSampleTick_ = now;
    chartScrollProgress_ = 0;
    if (pulseTick_ == 0)
    {
        pulseTick_ = now;
    }
}

void FloatingRateRenderer::BeginVisibility(bool text, bool visible, ULONGLONG now,
                                           bool windowVisible, bool animationsEnabled) noexcept
{
    expandingVisibility_ = false;
    auto& transition = text ? textTransition_ : chartTransition_;
    if (visible != transition.visible)
    {
        transition.Begin(visible, now);
    }
    if (!windowVisible || !animationsEnabled)
    {
        transition.Finish();
    }
}

VisibilityCycleStep FloatingRateRenderer::NextVisibilityCycleStep() const noexcept
{
    const bool changeText =
        textTransition_.visible || (chartTransition_.visible && expandingVisibility_);
    const bool visible = changeText ? !textTransition_.visible : !chartTransition_.visible;
    return {changeText, visible, expandingVisibility_};
}

void FloatingRateRenderer::CommitVisibilityCycleStep(bool applied, bool visible,
                                                     bool previousDirection) noexcept
{
    expandingVisibility_ = applied ? visible : previousDirection;
}

void FloatingRateRenderer::FinishTransitions(bool resetWater) noexcept
{
    if (resetWater)
    {
        pulsePhase_ = 0;
        waterLevel_ = 0;
    }
    readoutTransition_.progress = 1;
    chartScrollProgress_ = 1;
    textTransition_.Finish();
    chartTransition_.Finish();
}

bool FloatingRateRenderer::SyncAnimationState(bool windowVisible, bool animationsEnabled) noexcept
{
    const float targetLevel = TargetWaterLevel();
    if (!windowVisible || !textTransition_.visible)
    {
        readoutTransition_.progress = 1;
    }
    if (!windowVisible || !chartTransition_.visible || !HasScrollingTrend())
    {
        chartScrollProgress_ = 1;
    }
    if (!animationsEnabled)
    {
        readoutTransition_.progress = 1;
        chartScrollProgress_ = 1;
        waterLevel_ = targetLevel;
        textTransition_.Finish();
        chartTransition_.Finish();
    }

    return windowVisible && animationsEnabled &&
           (targetLevel > 0 || waterLevel_ != targetLevel || HasActiveVisibilityTransition() ||
            readoutTransition_.progress < 1 || chartScrollProgress_ < 1);
}

bool FloatingRateRenderer::StepAnimation(ULONGLONG now, bool windowVisible,
                                         bool animationsEnabled) noexcept
{
    if (windowVisible && animationsEnabled)
    {
        const ULONGLONG elapsed = pulseTick_ > 0 && now >= pulseTick_ ? now - pulseTick_ : 0;
        chartScrollProgress_ = std::min(1.0f, static_cast<float>(now - chartSampleTick_) / 1000.0f);
        textTransition_.Advance(now);
        chartTransition_.Advance(now);
        readoutTransition_.progress =
            std::min(1.0f, static_cast<float>(now - readoutTick_) / 180.0f);
        const float targetLevel = TargetWaterLevel();
        const float step = static_cast<float>(elapsed) / 450.0f;
        waterLevel_ += std::clamp(targetLevel - waterLevel_, -step, step);
        const double period = 2200 - 1200 * Activity();
        pulsePhase_ = std::fmod(pulsePhase_ + elapsed / period, 1.0);
    }

    pulseTick_ = now;

    return SyncAnimationState(windowVisible, animationsEnabled);
}

bool FloatingRateRenderer::RenderCurrent(UINT dpi, bool pulseActive) noexcept
{
    const FloatingFrame frame{.pulsePhase = pulseActive ? pulsePhase_ : 0.5,
                              .waterLevel = waterLevel_,
                              .textProgress = textTransition_.progress,
                              .transition = &readoutTransition_,
                              .chartProgress = chartTransition_.progress,
                              .scrollProgress = chartScrollProgress_};

    return Render(uploadText_, downloadText_, dpi, frame);
}

void FloatingRateRenderer::ReleaseTarget() noexcept
{
    if (surfacePrevious_)
    {
        SelectObject(surfaceDc_, surfacePrevious_);
    }
    if (surfaceBitmap_)
    {
        DeleteObject(surfaceBitmap_);
    }
    if (surfaceDc_)
    {
        DeleteDC(surfaceDc_);
    }

    surfaceDc_ = nullptr;
    surfaceBitmap_ = nullptr;
    surfacePrevious_ = nullptr;
    surfaceBits_ = nullptr;
    presentedShadow_ = nullptr;
    shadowPixels_.clear();
    bodyPixels_.clear();
    pixels_.clear();
    pixelsDirty_ = true;

    for (auto& gradient : gradients_)
    {
        gradient.Reset();
    }

    brush_.Reset();
    target_.Reset();
    bitmap_.Reset();
    dpi_ = 0;
}

bool FloatingRateRenderer::Present(HWND window, HWND shadow, BYTE opacity) noexcept
{
    if (bodyPixels_.empty())
    {
        return false;
    }
    if (!surfaceDc_)
    {
        surfaceDc_ = CreateCompatibleDC(nullptr);
        if (!surfaceDc_)
        {
            return false;
        }
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size_.cx, -size_.cy, 1, 32, BI_RGB};
        surfaceBitmap_ =
            CreateDIBSection(surfaceDc_, &info, DIB_RGB_COLORS, &surfaceBits_, nullptr, 0);
        if (!surfaceBitmap_ || !surfaceBits_)
        {
            ReleaseTarget();

            return false;
        }

        surfacePrevious_ = SelectObject(surfaceDc_, surfaceBitmap_);
        if (!surfacePrevious_ || surfacePrevious_ == HGDI_ERROR)
        {
            surfacePrevious_ = nullptr;
            ReleaseTarget();

            return false;
        }
    }
    POINT source{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA};
    if (shadow && (shadow != presentedShadow_ || opacity != presentedOpacity_))
    {
        RECT rect{};
        if (!GetWindowRect(window, &rect))
        {
            return false;
        }
        POINT position{rect.left, rect.top};
        memcpy(surfaceBits_, shadowPixels_.data(), shadowPixels_.size() * sizeof(DWORD));
        if (!UpdateLayeredWindow(shadow, nullptr, &position, &size_, surfaceDc_, &source, 0, &blend,
                                 ULW_ALPHA))
        {
            return false;
        }

        presentedShadow_ = shadow;
        presentedOpacity_ = opacity;
    }
    memcpy(surfaceBits_, bodyPixels_.data(), bodyPixels_.size() * sizeof(DWORD));

    return UpdateLayeredWindow(window, nullptr, nullptr, &size_, surfaceDc_, &source, 0, &blend,
                               ULW_ALPHA) != FALSE;
}

const std::vector<DWORD>& FloatingRateRenderer::Pixels() const
{
    if (pixelsDirty_)
    {
        pixels_.resize(bodyPixels_.size());

        for (size_t i = 0; i < pixels_.size(); ++i)
        {
            const DWORD body = bodyPixels_[i];
            const DWORD alpha =
                (body >> 24) + (shadowPixels_[i] >> 24) * (255 - (body >> 24)) / 255;
            pixels_[i] = (body & 0x00ffffff) | (alpha << 24);
        }

        pixelsDirty_ = false;
    }

    return pixels_;
}
