#pragma once

// Fluent 3 (Windows 11) theme tokens for RasterBeat.
//
// Two palettes are provided: dark (default) and light. Accent colors follow the
// Windows 11 accent blue: dark #60CDFF, light #005FB8. Radii use the Fluent 3
// scale 4 / 8 / 12 / 16 and typography is a 12 / 15 / 17 / 21 / 28 logical-pixel
// hierarchy. All colors are straight-alpha RGBA; translucent tokens (stroke,
// subtleHover, accentSubtle, shadow, scrim, ...) are meant to be layered over
// the surfaces.
//
// Usage:
//   rb::ui::Theme theme = rb::ui::Theme::darkTheme();
//   theme.isDark = false; // or theme = rb::ui::Theme::lightTheme();
//   // theme switch: update the clear color, title bar and UI input:
//   renderer.setClearColor(theme.background);
//   rb::platform::setDarkTitleBar(window, theme.isDark);
//   ui.beginFrame(input, theme);
//
// The app owns the Theme; UiContext keeps a pointer to it for the current frame.
// `reduceMotion` (set from platform::systemPrefersReducedMotion()) collapses all
// control animations to 0 ms; the motion curves themselves come from
// src/core/Motion.hpp (Windows 11 official reference values).

#include "render/Types.hpp"

namespace rb::ui {

struct Theme {
    bool isDark = true;
    // When true, every UiContext animation duration becomes 0 (instant state
    // changes). Optional accessibility / reduced-motion toggle.
    bool reduceMotion = false;

    // ---- surfaces ---------------------------------------------------------
    Color background;       // window base, painted by Renderer::beginFrame(theme.background)
    Color backgroundAlt;    // secondary base: top bars, page headers, non-card panels
    Color layer;            // sidebar / navigation surface, raised panels
    Color card;             // cards, dialogs, secondary buttons
    Color cardHover;        // hovered cards / secondary buttons
    Color cardPressed;      // pressed cards / secondary buttons
    Color subtleHover;      // translucent hover for subtle buttons, nav items, icon buttons
    Color subtlePressed;    // translucent pressed state
    Color track;            // toggle off track, segmented track, slider track
    Color trackHover;       // hovered track
    Color input;            // input wells / recessed areas
    Color scrim;            // modal scrim (alpha included)
    Color toastBackground;  // toast / tooltip surface
    Color tooltipBackground;
    Color tooltipText;

    // ---- accent -----------------------------------------------------------
    Color accent;           // primary action / selection
    Color accentHover;
    Color accentPressed;
    Color accentSubtle;     // translucent accent tint (selected nav/card, hover halos)
    Color textOnAccent;     // text/icon color on accent fills

    // ---- text -------------------------------------------------------------
    Color textPrimary;
    Color textSecondary;
    Color textTertiary;
    Color textDisabled;

    // ---- strokes ----------------------------------------------------------
    Color stroke;           // subtle 1px border
    Color strokeStrong;     // emphasized border / hover border
    Color divider;          // horizontal dividers

    // ---- semantic ---------------------------------------------------------
    Color success;
    Color warning;
    Color danger;
    Color dangerHover;
    Color dangerSubtle;

    // ---- shadows ----------------------------------------------------------
    Color shadow;           // ambient shadow for cards
    Color shadowStrong;     // dialog / elevated shadow
    float shadowBlur = 20.0f;
    float shadowOffsetY = 6.0f;
    float dialogShadowBlur = 48.0f;
    float dialogShadowOffsetY = 20.0f;

    // ---- shape tokens -----------------------------------------------------
    float radiusSmall = 4.0f;
    float radiusMedium = 8.0f;
    float radiusLarge = 12.0f;
    float radiusXLarge = 16.0f;
    float controlHeight = 36.0f; // default button / input height

    // ---- typography tokens (logical px) -----------------------------------
    float fontCaption = 12.0f;
    float fontBody = 15.0f;
    float fontSubtitle = 17.0f;
    float fontTitle = 21.0f;
    float fontDisplay = 28.0f;

    [[nodiscard]] static Theme darkTheme();
    [[nodiscard]] static Theme lightTheme();
    [[nodiscard]] static Theme make(bool dark);
};

} // namespace rb::ui
