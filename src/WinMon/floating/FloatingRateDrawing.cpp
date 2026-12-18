// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#include "floating/FloatingRateRenderer.h"
#include "floating/LedReadout.h"
#include <algorithm>
#include <cmath>

namespace
{
void Check(HRESULT result)
{
    if (FAILED(result))
    {
        throw result;
    }
}

bool ValidProgress(float progress) noexcept
{
    return std::isfinite(progress) && progress >= 0 && progress <= 1;
}
}

using namespace floating;

struct FloatingRateRenderer::Readouts
{
    std::array<wchar_t, 9> upCells{};
    std::array<wchar_t, 9> downCells{};
    std::array<wchar_t, 9> oldUpCells{};
    std::array<wchar_t, 9> oldDownCells{};
    float lampProgress = 1;

    bool Prepare(const std::wstring& upload, const std::wstring& download,
                 const LedReadoutTransition* transition)
    {
        if (!led::Cells(upload, L'\u2191', upCells) || !led::Cells(download, L'\u2193', downCells))
        {
            return false;
        }

        oldUpCells = upCells;
        oldDownCells = downCells;
        lampProgress = transition ? std::clamp(transition->progress, 0.0f, 1.0f) : 1;
        if (transition)
        {
            if (!led::Cells(transition->upload, L'\u2191', oldUpCells))
            {
                oldUpCells = upCells;
            }
            if (!led::Cells(transition->download, L'\u2193', oldDownCells))
            {
                oldDownCells = downCells;
            }
        }

        return true;
    }
};

bool FloatingRateRenderer::Render(const std::wstring& upload, const std::wstring& download,
                                  UINT dpi, const FloatingFrame& frame) noexcept
{
    if (dpi < 48 || dpi > 768 || !ValidProgress(frame.textProgress) ||
        !ValidProgress(frame.chartProgress) || !ValidProgress(frame.scrollProgress))
    {
        return false;
    }

    try
    {
        Readouts readouts;
        if (!readouts.Prepare(upload, download, frame.transition))
        {
            return false;
        }

        EnsureResources();
        const SIZE size = SizeForDpi(dpi, frame.textProgress, frame.chartProgress);
        const float right = BodyRight(frame.textProgress, frame.chartProgress);
        EnsureTarget(dpi, size);

        if (shadowPixels_.empty())
        {
            DrawShadow(size, right);
        }
        BeginBody(right);
        const double maximum = RecentPeak();
        DrawArc(0, 1, true, 0x46565f);
        DrawArc(1, 1, false, 0x46565f);
        DrawArc(2, upload_ > 0 ? uploadHistory_.back() / maximum : 0, true, 0x61e5b7);
        DrawArc(3, download_ > 0 ? downloadHistory_.back() / maximum : 0, false, 0x32bdeb);
        DrawWater(frame.pulsePhase, frame.waterLevel);
        DrawCharts(frame, maximum);
        DrawReadouts(readouts, right, frame);

        Check(target_->EndDraw());
        CopyPixels(size, bodyPixels_);
        pixelsDirty_ = true;
        size_ = size;

        return true;
    }
    catch (...)
    {
        // A failed geometry sink may have left an incomplete cached path.
        for (auto& path : paths_)
        {
            path.Reset();
        }
        ReleaseTarget();

        return false;
    }
}

void FloatingRateRenderer::EnsureResources()
{
    if (!factory_)
    {
        if (!comInitialized_)
        {
            const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            if (result != RPC_E_CHANGED_MODE)
            {
                Check(result);
            }

            comInitialized_ = SUCCEEDED(result);
        }
        Check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                factory_.ReleaseAndGetAddressOf()));
    }
    if (!imagingFactory_)
    {
        Check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(imagingFactory_.ReleaseAndGetAddressOf())));
    }
    if (!stroke_)
    {
        auto properties = D2D1::StrokeStyleProperties();
        properties.startCap = D2D1_CAP_STYLE_ROUND;
        properties.endCap = D2D1_CAP_STYLE_ROUND;
        properties.lineJoin = D2D1_LINE_JOIN_ROUND;
        Check(
            factory_->CreateStrokeStyle(properties, nullptr, 0, stroke_.ReleaseAndGetAddressOf()));
    }
}

void FloatingRateRenderer::EnsureTarget(UINT dpi, SIZE size)
{
    if (target_ && dpi_ == dpi && size.cx == size_.cx && size.cy == size_.cy)
    {
        return;
    }

    ReleaseTarget();
    Check(imagingFactory_->CreateBitmap(size.cx, size.cy, GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapCacheOnLoad, &bitmap_));
    // UpdateLayeredWindow expects premultiplied BGRA pixels from this target.
    auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        static_cast<float>(dpi), static_cast<float>(dpi));
    Check(factory_->CreateWicBitmapRenderTarget(bitmap_.Get(), properties, &target_));
    Check(target_->CreateSolidColorBrush(D2D1::ColorF(0xffffff), &brush_));
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    const UINT32 colors[]{0x61e5b7, 0x32bdeb, 0x43cfc9};

    for (size_t i = 0; i < gradients_.size(); ++i)
    {
        const D2D1_GRADIENT_STOP stops[]{
            {0, D2D1::ColorF(colors[i], i == 2 ? 0.95f : 0.55f)},
            {1, D2D1::ColorF(i == 2 ? 0x1685b5 : colors[i], i == 2 ? 0.7f : 0.03f)}};
        ComPtr<ID2D1GradientStopCollection> collection;
        Check(target_->CreateGradientStopCollection(stops, 2, &collection));
        Check(target_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 9), D2D1::Point2F(0, 40)),
            collection.Get(), &gradients_[i]));
    }

    dpi_ = dpi;
}

void FloatingRateRenderer::SetColor(UINT32 rgb, float alpha)
{
    brush_->SetColor(D2D1::ColorF(rgb, alpha));
}

void FloatingRateRenderer::CopyPixels(SIZE size, std::vector<DWORD>& pixels)
{
    pixels.resize(static_cast<size_t>(size.cx) * size.cy);
    Check(bitmap_->CopyPixels(nullptr, size.cx * 4, static_cast<UINT>(pixels.size() * 4),
                              reinterpret_cast<BYTE*>(pixels.data())));
}

void FloatingRateRenderer::DrawShadow(SIZE size, float right)
{
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    target_->BeginDraw();
    target_->Clear(D2D1::ColorF(0, 0.0f));
    // The shadow is cached until DPI or canvas size changes.
    SetColor(0x000000, 0.06f);
    target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(1, 1, right + 2, 53), 26, 26),
                                  brush_.Get());
    SetColor(0x000000, 0.10f);
    target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(2, 2, right + 1, 52), 25, 25),
                                  brush_.Get());
    Check(target_->EndDraw());
    CopyPixels(size, shadowPixels_);
}

void FloatingRateRenderer::BeginBody(float right)
{
    target_->BeginDraw();
    target_->Clear(D2D1::ColorF(0, 0.0f));
    // All geometry uses DIP; the render target performs DPI scaling.
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    SetColor(0x222e34, 1);
    target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(3, 3, right, 51), 24, 24),
                                  brush_.Get());
    target_->SetTransform(
        D2D1::Matrix3x2F::Scale(kContentScale, kContentScale, D2D1::Point2F(20, 27)) *
        D2D1::Matrix3x2F::Translation(7, 0));
}

void FloatingRateRenderer::DrawArc(size_t slot, double ratio, bool up, UINT32 rgb)
{
    if (ratio <= 0)
    {
        return;
    }
    // Leave about 2 DIP of clear space after accounting for the round caps.
    constexpr double gapAngle = 0.13;
    const double sweep = std::clamp(ratio, 0.0, 1.0) * (3.141592653589793 - 2 * gapAngle);
    auto& path = paths_[slot];
    if (!path)
    {
        ComPtr<ID2D1GeometrySink> sink;
        Check(factory_->CreatePathGeometry(&path));
        Check(path->Open(&sink));
        const auto point = [&](double angle) {
            return D2D1::Point2F(20 + kRingRadius * static_cast<float>(std::cos(angle)),
                                 27 + (up ? -kRingRadius : kRingRadius) *
                                          static_cast<float>(std::sin(angle)));
        };
        const auto section = [&](double start, double end, bool reverse) {
            sink->BeginFigure(point(start), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddArc(D2D1::ArcSegment(point(end), D2D1::SizeF(kRingRadius, kRingRadius), 0,
                                          (up != reverse) ? D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE
                                                          : D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                          D2D1_ARC_SIZE_SMALL));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        };
        if (ratio >= 1)
        {
            section(gapAngle, 3.141592653589793 - gapAngle, false);
        }
        else
        {
            section(gapAngle, gapAngle + sweep / 2, false);
            section(3.141592653589793 - gapAngle, 3.141592653589793 - gapAngle - sweep / 2, true);
        }
        Check(sink->Close());
    }
    SetColor(rgb, 1);
    target_->DrawGeometry(path.Get(), brush_.Get(), kRingStroke, stroke_.Get());
}

void FloatingRateRenderer::DrawWater(double pulsePhase, float waterLevel)
{
    const float level = std::isfinite(waterLevel) && waterLevel >= 0
                            ? std::clamp(waterLevel, 0.0f, 1.0f)
                            : TargetWaterLevel();
    if (level <= 0)
    {
        return;
    }

    const float phase = static_cast<float>(std::isfinite(pulsePhase) ? pulsePhase : 0.5);
    ComPtr<ID2D1EllipseGeometry> circle;
    Check(
        factory_->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(20, 27), 8.5f, 8.5f), &circle));
    ComPtr<ID2D1PathGeometry> water;
    ComPtr<ID2D1PathGeometry> surface;
    ComPtr<ID2D1GeometrySink> surfaceSink;
    Check(factory_->CreatePathGeometry(&surface));
    Check(surface->Open(&surfaceSink));
    ComPtr<ID2D1GeometrySink> sink;
    Check(factory_->CreatePathGeometry(&water));
    Check(water->Open(&sink));
    sink->BeginFigure(D2D1::Point2F(11, 36), D2D1_FIGURE_BEGIN_FILLED);
    const float amplitude = 1.2f * std::sin(level * 3.14159265f);

    for (int x = 11; x <= 29; ++x)
    {
        const auto point = D2D1::Point2F(
            static_cast<float>(x),
            35.5f - 17 * level + amplitude * std::sin((x - 11) * 0.4f + phase * 6.2831853f));
        sink->AddLine(point);
        if (x == 11)
        {
            surfaceSink->BeginFigure(point, D2D1_FIGURE_BEGIN_HOLLOW);
        }
        else
        {
            surfaceSink->AddLine(point);
        }
    }
    surfaceSink->EndFigure(D2D1_FIGURE_END_OPEN);
    Check(surfaceSink->Close());
    sink->AddLine(D2D1::Point2F(29, 36));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    Check(sink->Close());
    target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), circle.Get()), nullptr);
    target_->FillGeometry(water.Get(), gradients_[2].Get());
    // Soft concentric strokes follow only the waterline, clipped inside the ring.
    SetColor(0x79efe5, 0.06f);
    target_->DrawGeometry(surface.Get(), brush_.Get(), 3.0f, stroke_.Get());
    SetColor(0x79efe5, 0.12f);
    target_->DrawGeometry(surface.Get(), brush_.Get(), 1.6f, stroke_.Get());
    SetColor(0xb4fff2, 0.45f);
    target_->DrawGeometry(surface.Get(), brush_.Get(), 0.45f, stroke_.Get());
    target_->PopLayer();
}

void FloatingRateRenderer::DrawCharts(const FloatingFrame& frame, double maximum)
{
    const float chartProgress = frame.chartProgress;
    if (chartProgress <= 0)
    {
        return;
    }

    target_->PushLayer(
        D2D1::LayerParameters(
            D2D1::RectF(kChartLeft, 15, kChartLeft + kChartWidth * chartProgress, 39), nullptr,
            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), chartProgress),
        nullptr);
    const size_t first = uploadHistory_.size() - count_;
    DrawTrend(4, {uploadHistory_, first, maximum, 15.0f, 26.25f}, 0x61e5b7, frame.scrollProgress);
    DrawTrend(5, {downloadHistory_, first, maximum, 27.75f, 39.0f}, 0x32bdeb, frame.scrollProgress);
    target_->PopLayer();
}

void FloatingRateRenderer::DrawGrid(float top, float bottom)
{
    SetColor(0x93afb9, 0.08f);

    for (int column = 0; column <= 10; ++column)
    {
        const float x = kChartLeft + kChartWidth * column / 10;
        target_->DrawLine(D2D1::Point2F(x, top), D2D1::Point2F(x, bottom), brush_.Get(), 0.5f);
    }
    for (int row = 0; row <= 3; ++row)
    {
        const float y = top + (bottom - top) * row / 3;
        target_->DrawLine(D2D1::Point2F(kChartLeft, y), D2D1::Point2F(kChartLeft + kChartWidth, y),
                          brush_.Get(), 0.5f);
    }
}

void FloatingRateRenderer::DrawTrend(size_t slot, const TrendCurve& curve, UINT32 rgb,
                                     float scrollProgress)
{
    const auto clip = D2D1::RectF(kChartLeft, curve.top, kChartLeft + kChartWidth, curve.bottom);
    target_->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    DrawGrid(curve.top, curve.bottom);
    if (count_ < 2)
    {
        target_->PopAxisAlignedClip();
        return;
    }

    if (!paths_[slot])
    {
        BuildTrendPath(slot, curve);
    }

    gradients_[slot - 4]->SetStartPoint(D2D1::Point2F(0, curve.top));
    gradients_[slot - 4]->SetEndPoint(D2D1::Point2F(0, curve.bottom));
    D2D1_MATRIX_3X2_F transform;
    target_->GetTransform(&transform);
    target_->SetTransform(
        D2D1::Matrix3x2F::Translation(kChartWidth * (1 - scrollProgress) / 15, 0) * transform);
    target_->FillGeometry(paths_[slot + 2].Get(), gradients_[slot - 4].Get());
    SetColor(rgb, 1);
    target_->DrawGeometry(paths_[slot].Get(), brush_.Get(), 1.0f, stroke_.Get());
    target_->SetTransform(transform);
    target_->PopAxisAlignedClip();
}

void FloatingRateRenderer::BuildTrendPath(size_t slot, const TrendCurve& curve)
{
    ComPtr<ID2D1GeometrySink> sink;
    Check(factory_->CreatePathGeometry(&paths_[slot]));
    Check(paths_[slot]->Open(&sink));
    ComPtr<ID2D1GeometrySink> fillSink;
    Check(factory_->CreatePathGeometry(&paths_[slot + 2]));
    Check(paths_[slot + 2]->Open(&fillSink));
    fillSink->BeginFigure(curve.Point(curve.first), D2D1_FIGURE_BEGIN_FILLED);
    sink->BeginFigure(curve.Point(curve.first), D2D1_FIGURE_BEGIN_HOLLOW);

    for (size_t i = curve.first + 1; i < curve.history.size(); ++i)
    {
        const auto segment = curve.SegmentTo(i);
        sink->AddBezier(segment);
        fillSink->AddBezier(segment);
    }

    fillSink->AddLine(D2D1::Point2F(kChartLeft + kChartWidth, curve.bottom));
    fillSink->AddLine(D2D1::Point2F(curve.Point(curve.first).x, curve.bottom));
    fillSink->EndFigure(D2D1_FIGURE_END_CLOSED);
    Check(fillSink->Close());
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    Check(sink->Close());
}

void FloatingRateRenderer::DrawReadouts(const Readouts& readouts, float right,
                                        const FloatingFrame& frame)
{
    const auto textOffset = (77 - kChartLeft) * (1 - frame.chartProgress);
    const auto rightEdge = 20 + (right - 15 - 27) / kContentScale;
    const auto x = 77 - textOffset;
    const auto clip = D2D1::RectF(std::min(x - 0.4f, rightEdge), 15, rightEdge, 39);
    target_->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (frame.textProgress > 0)
    {
        const led::DrawOptions options{.opacity = frame.textProgress,
                                       .progress = readouts.lampProgress,
                                       .lightTheme = false,
                                       .arrowOnRight = false,
                                       .litOnly = false,
                                       .style = {}};
        led::Draw(target_.Get(), brush_.Get(), readouts.upCells, readouts.oldUpCells, x, 23.8f,
                  0x61e5b7, options);
        led::Draw(target_.Get(), brush_.Get(), readouts.downCells, readouts.oldDownCells, x, 36.55f,
                  0x32bdeb, options);
    }
    target_->PopAxisAlignedClip();
}
