#include "stdafx.h"
#include "InterfaceStyle.h"
#include "WorldLayout.h"
#include <algorithm>
#include <array>

namespace ui
{
    using prototype::layout::C;

    const Theme& ForRealm(bool lumia)
    {
        static constexpr Theme city{0x101E2C, 0x142433, 0x263847, 0x658296,
                                    0xF3C38C, 0xA4C9E2, 0xF3F1EA, 0xACC2D1, false};
        static constexpr Theme virtualWorld{0x0D172C, 0x18223A, 0x1A3A4E, 0x7794C8,
                                            0x97F3DD, 0xBAACFA, 0xECF6FF, 0xB0C6DB, true};
        return lumia ? virtualWorld : city;
    }

    void Frame(Renderer& draw, const Theme& theme, float x, float y, float w, float h,
               float opacity, float intensity)
    {
        const float cut = theme.hologram ? 12.0f : 7.0f;
        const float stroke = std::min(w * .25f, 88.0f);
        const std::array<Vec2, 6> corners = {
            Vec2(x + cut, y), Vec2(x + w, y), Vec2(x + w, y + h - cut),
            Vec2(x + w - cut, y + h), Vec2(x, y + h), Vec2(x, y + cut)};

        draw.Polygon({corners[0], corners[1], corners[2], corners[3], corners[4], corners[5]},
                     C(theme.surface, opacity));
        for (size_t i = 0; i < corners.size(); ++i)
        {
            draw.Line(corners[i], corners[(i + 1) % corners.size()], 1.0f,
                      C(theme.outline, opacity * .55f));
        }

        draw.Line(corners[5], corners[0], 2.0f, C(theme.accent, intensity * .85f));
        draw.Rect(x + cut, y, stroke, 2, C(theme.accent, intensity * .85f));
        draw.Rect(x + w - cut - stroke * .6f, y + h - 1, stroke * .6f, 2,
                  C(theme.signal, intensity * .64f));

        if (theme.hologram)
        {
            draw.Rect(x + cut + 3, y + 2, stroke - 3, 5, C(theme.accent, intensity * .12f));
            draw.Rect(x + cut + 5, y - 4, stroke * .62f, 1,
                      C(theme.accent, intensity * .42f));
            draw.Line(corners[2], corners[3], 2.0f, C(theme.signal, intensity * .74f));
            draw.Rect(x + w + 3, y + h - cut - 15, 1, 14, C(theme.signal, intensity * .46f));
        }
    }

    void Field(Renderer& draw, const Theme& theme, float x, float y, float w, float h, bool active)
    {
        const float cut = theme.hologram ? 7.0f : 4.0f;
        draw.Polygon({{x, y}, {x + w, y}, {x + w, y + h - cut},
                      {x + w - cut, y + h}, {x, y + h}},
                     C(active ? theme.selected : theme.inset, active ? .95f : .75f));
        draw.Rect(x, y + h - 1, w - cut, 1, C(theme.outline, active ? .65f : .28f));
        if (active)
        {
            draw.Rect(x, y + 1, 2, h - 2, C(theme.accent, .78f));
        }
    }

    void Rule(Renderer& draw, const Theme& theme, float x, float y, float w)
    {
        draw.Rect(x, y, w, 1, C(theme.outline, .42f));
    }

    void Meter(Renderer& draw, const Theme& theme, float x, float y, float w, float h,
               float fraction, unsigned color)
    {
        draw.Rect(x, y, w, h, C(theme.outline, .27f));
        draw.Rect(x, y, w * std::clamp(fraction, 0.0f, 1.0f), h, C(color));
    }

    void Scrim(Renderer& draw, const Theme& theme, float opacity)
    {
        draw.Rect(0, 0, 1440, 900, C(theme.hologram ? 0x070B21 : 0x060E18, opacity));
    }
} // namespace ui
