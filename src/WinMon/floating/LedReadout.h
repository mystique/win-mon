// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mk2.app

#pragma once
#include "floating/PunctumGlyphs.h"
#include <d2d1.h>
#include <array>
#include <string>
#include <algorithm>
#include <cmath>

namespace led
{
inline bool Cells(const std::wstring& text, wchar_t arrow, std::array<wchar_t, 9>& out)
{
    const auto dot = text.find(L'.');
    if (dot == std::wstring::npos || dot == 0 || text.size() != dot + 6 || text[dot + 1] < L'0' ||
        text[dot + 1] > L'9' || text[dot + 2] != L' ' ||
        (text[dot + 3] != L'K' && text[dot + 3] != L'M' && text[dot + 3] != L'G') ||
        text.substr(dot + 4) != L"/s")
    {
        return false;
    }
    for (size_t i = 0; i < dot; ++i)
    {
        if (text[i] < L'0' || text[i] > L'9')
        {
            return false;
        }
    }
    out = {arrow, L' ', L' ', L' ', L'.', text[dot + 1], text[dot + 3], L'/', L's'};
    const auto first = text.find_first_not_of(L'0');
    const size_t digits = first < dot ? dot - first : 1;
    if (digits > 3)
    {
        out = {arrow, L'9', L'9', L'9', L'.', L'9', text[dot + 3], L'/', L's'};
    }
    else
    {
        for (size_t i = 0; i < digits; ++i)
        {
            out[4 - digits + i] = text[dot - digits + i];
        }
    }

    return true;
}

struct LampStyle final
{
    float width = 1;
    bool rectangular = false;

    // Reserve the wider dark-theme pitch so a theme change never moves the groups.
    float Advance() const noexcept
    {
        return 1 - 0.8f * (1 - width);
    }

    float ColumnPitch(float pitch, float radius) const noexcept
    {
        return pitch - 2 * radius * (1 - width);
    }

    void DrawLamp(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush, D2D1_POINT_2F point,
                  float radius) const noexcept
    {
        const float halfWidth = radius * width;
        if (rectangular)
        {
            target->FillRectangle(D2D1::RectF(point.x - halfWidth, point.y - radius,
                                              point.x + halfWidth, point.y + radius),
                                  brush);
            return;
        }
        target->FillEllipse(D2D1::Ellipse(point, halfWidth, radius), brush);
    }
};

inline UINT32 CellColor(size_t source, UINT32 rgb, bool lightTheme, bool litOnly)
{
    if (source >= 6)
    {
        if (litOnly)
        {
            return lightTheme ? 0x18212a : 0x9aa5af;
        }

        return lightTheme ? 0x405560 : 0x849da9;
    }

    const bool upload = rgb == 0x61e5b7;
    if (lightTheme)
    {
        if (litOnly)
        {
            return upload ? 0x003923 : 0x003452;
        }

        return upload ? 0x006b49 : 0x00668b;
    }
    if (source == 0)
    {
        return rgb;
    }

    return upload ? 0x9affd4 : 0x80e4ff;
}

struct DrawOptions final
{
    float opacity;
    float progress;
    bool lightTheme;
    bool arrowOnRight;
    bool litOnly;
    LampStyle style;
};

/// Draws one fixed-width readout. Progress and opacity are fractions in [0, 1].
inline void Draw(ID2D1RenderTarget* target, ID2D1SolidColorBrush* brush,
                 const std::array<wchar_t, 9>& characters, const std::array<wchar_t, 9>& previous,
                 float x, float baseline, UINT32 rgb, const DrawOptions& options)
{
    const auto& [opacity, progress, lightTheme, arrowOnRight, litOnly, style] = options;
    const float stripRadius = lightTheme ? 0.46f : 0.4f;
    const auto dark = D2D1::ColorF(lightTheme ? 0xb4bfc4 : 0x34424a, opacity);

    for (size_t cell = 0; cell < characters.size(); ++cell)
    {
        const size_t source = arrowOnRight ? (cell + 1) % 9 : cell;
        if (litOnly && arrowOnRight && source == 0)
        {
            x += 4;
        }
        if (litOnly && !arrowOnRight && source == 1)
        {
            x += 3.2f;
        }

        const float pitch = source < 6 ? 1.05f : 0.8f;
        const LampStyle lamps = source == 0 ? LampStyle{} : style;
        const float radius = pitch * (litOnly ? stripRadius : 0.36f);
        const float columnPitch = lamps.ColumnPitch(pitch, radius);
        const bool changing = characters[source] != previous[source];
        const auto* glyph =
            punctum::Find(changing && progress < 0.5f ? previous[source] : characters[source]);
        const float lamp = changing ? std::abs(2 * progress - 1) : 1;
        const bool decimal = characters[source] == L'.';
        const int columns = decimal ? 3 : 5;
        const UINT32 cellColor = CellColor(source, rgb, lightTheme, litOnly);

        for (int row = 0; row < 7; ++row)
        {
            for (int column = 0; column < columns; ++column)
            {
                const bool lit = glyph && (glyph->rows[row] & (1 << (column + (decimal ? 1 : 0))));
                if (litOnly && !lit)
                {
                    continue;
                }

                auto color = D2D1::ColorF(cellColor, litOnly ? opacity * lamp : opacity);
                if (!litOnly)
                {
                    const float intensity = lit ? lamp : 0;
                    color.r = dark.r + (color.r - dark.r) * intensity;
                    color.g = dark.g + (color.g - dark.g) * intensity;
                    color.b = dark.b + (color.b - dark.b) * intensity;
                }

                brush->SetColor(color);
                const auto point =
                    D2D1::Point2F(x + column * columnPitch, baseline - (6 - row) * pitch);
                lamps.DrawLamp(target, brush, point, radius);
            }
        }

        const float spacing = (source == 0 || source == 5) ? 2 * 1.05f : 1.5f * pitch;
        x += ((columns - 1) * pitch + spacing) * lamps.Advance();
    }
}
}
