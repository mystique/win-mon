// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <d2d1.h>

namespace floating
{
inline constexpr float kRingDiameter = 24;
inline constexpr float kChartLeft = 35;
// Keep the ring diameter and chart clip width in the specified 5:8 ratio.
inline constexpr float kChartWidth = kRingDiameter * 8 / 5;
// The original ring was 37 DIP before its 12/11 body transform.
inline constexpr float kContentScale = (37.0f * 12 / 11) / kRingDiameter;
inline constexpr float kRingStroke = (2.5f * 12 / 11) / kContentScale;
inline constexpr float kRingRadius = (kRingDiameter - kRingStroke) / 2;

inline float BodyRight(float progress, float chartProgress) noexcept
{
    const float chartRight = 27 + (kChartLeft + kChartWidth - 20) * kContentScale;
    const float textRight = 27 + (126 - 2 * 1.05f - 20) * kContentScale;
    const float compactRight = chartRight + 23;
    const float textShift = (77 - kChartLeft) * kContentScale;
    return 51 + (compactRight - 51) * chartProgress +
           (textRight + 15 - compactRight + (compactRight - 51 - textShift) * (1 - chartProgress)) *
               progress;
}

using History = std::array<double, 17>;

/// A chart has sixteen visible samples and one outgoing sample for scrolling.
/// The caller keeps history alive and supplies at least two samples and a positive scale.
struct TrendCurve final
{
    const History& history;
    size_t first;
    double maximum;
    float top;
    float bottom;

    [[nodiscard]] D2D1_POINT_2F Point(size_t i) const noexcept
    {
        return D2D1::Point2F(kChartLeft +
                                 kChartWidth * static_cast<float>(static_cast<int>(i) - 1) / 15,
                             bottom - (bottom - top) * static_cast<float>(history[i] / maximum));
    }

    /// Cubic segment ending at i. Both endpoints must be present in the history.
    [[nodiscard]] D2D1_BEZIER_SEGMENT SegmentTo(size_t i) const noexcept
    {
        const auto from = Point(i - 1);
        const auto to = Point(i);
        const float third = (to.x - from.x) / 3;
        return D2D1::BezierSegment(D2D1::Point2F(from.x + third, from.y + Tangent(i - 1) / 3),
                                   D2D1::Point2F(to.x - third, to.y - Tangent(i) / 3), to);
    }

private:
    float Tangent(size_t i) const noexcept
    {
        if (i == first)
        {
            return Point(i + 1).y - Point(i).y;
        }
        if (i == history.size() - 1)
        {
            return Point(i).y - Point(i - 1).y;
        }

        const float before = Point(i).y - Point(i - 1).y;
        const float after = Point(i + 1).y - Point(i).y;
        // Monotone Hermite slopes preserve peaks and valleys without overshoot.
        return before * after > 0 ? 2 * before * after / (before + after) : 0.0f;
    }
};
}
