#pragma once

class Renderer;

namespace ui
{
    struct Theme
    {
        unsigned surface;
        unsigned inset;
        unsigned selected;
        unsigned outline;
        unsigned accent;
        unsigned signal;
        unsigned text;
        unsigned muted;
        bool hologram;
    };

    const Theme& ForRealm(bool lumia);
    void Frame(Renderer& draw, const Theme& theme, float x, float y, float w, float h,
               float opacity = .90f, float intensity = 1.0f);
    void Field(Renderer& draw, const Theme& theme, float x, float y, float w, float h,
               bool active = false);
    void Rule(Renderer& draw, const Theme& theme, float x, float y, float w);
    void Meter(Renderer& draw, const Theme& theme, float x, float y, float w, float h,
               float fraction, unsigned color);
    void Scrim(Renderer& draw, const Theme& theme, float opacity);
} // namespace ui
