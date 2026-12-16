#include "ui/Theme.hpp"

namespace rb::ui {

Theme Theme::darkTheme() {
    Theme t;
    t.isDark = true;
    t.reduceMotion = false;

    // Surfaces: layered neutrals with a slightly lighter card so elevation reads
    // without relying on heavy shadows.
    t.background = Color::hex(0x1C1C1C);
    t.backgroundAlt = Color::hex(0x212121);
    t.layer = Color::hex(0x242424);
    t.card = Color::hex(0x2C2C2C);
    t.cardHover = Color::hex(0x353535);
    t.cardPressed = Color::hex(0x2A2A2A);
    t.subtleHover = Color::white(0.07f);
    t.subtlePressed = Color::white(0.04f);
    t.track = Color::hex(0x3A3A3A);
    t.trackHover = Color::hex(0x474747);
    t.input = Color::hex(0x232323);
    t.scrim = Color::black(0.55f);
    t.toastBackground = Color::hex(0x333333);
    t.tooltipBackground = Color::hex(0x3A3A3A);
    t.tooltipText = Color::hex(0xFFFFFF);

    // Accent: Windows 11 dark accent blue.
    t.accent = Color::hex(0x60CDFF);
    t.accentHover = Color::hex(0x7DD8FF);
    t.accentPressed = Color::hex(0x4EBDE8);
    t.accentSubtle = Color::hex(0x60CDFF, 0.14f);
    t.textOnAccent = Color::hex(0x06141B);

    t.textPrimary = Color::hex(0xFFFFFF);
    t.textSecondary = Color::hex(0xC9C9C9);
    t.textTertiary = Color::hex(0x9B9B9B);
    t.textDisabled = Color::white(0.36f);

    t.stroke = Color::white(0.09f);
    t.strokeStrong = Color::white(0.20f);
    t.divider = Color::white(0.07f);

    t.success = Color::hex(0x6CCB5F);
    t.warning = Color::hex(0xFCE100);
    t.danger = Color::hex(0xFF99A4);
    t.dangerHover = Color::hex(0xFFB3BB);
    t.dangerSubtle = Color::hex(0xFF99A4, 0.14f);

    t.shadow = Color::black(0.42f);
    t.shadowStrong = Color::black(0.60f);
    t.shadowBlur = 20.0f;
    t.shadowOffsetY = 6.0f;
    t.dialogShadowBlur = 48.0f;
    t.dialogShadowOffsetY = 20.0f;

    return t;
}

Theme Theme::lightTheme() {
    Theme t;
    t.isDark = false;
    t.reduceMotion = false;

    t.background = Color::hex(0xF3F3F3);
    t.backgroundAlt = Color::hex(0xF9F9F9);
    t.layer = Color::hex(0xFFFFFF);
    t.card = Color::hex(0xFFFFFF);
    t.cardHover = Color::hex(0xF7F7F7);
    t.cardPressed = Color::hex(0xEFEFEF);
    t.subtleHover = Color::black(0.05f);
    t.subtlePressed = Color::black(0.03f);
    t.track = Color::hex(0xE3E3E3);
    t.trackHover = Color::hex(0xD6D6D6);
    t.input = Color::hex(0xFFFFFF);
    t.scrim = Color::black(0.38f);
    t.toastBackground = Color::hex(0xFFFFFF);
    t.tooltipBackground = Color::hex(0xFFFFFF);
    t.tooltipText = Color::hex(0x1A1A1A);

    // Accent: Windows 11 light accent blue.
    t.accent = Color::hex(0x005FB8);
    t.accentHover = Color::hex(0x1A6FC4);
    t.accentPressed = Color::hex(0x004E99);
    t.accentSubtle = Color::hex(0x005FB8, 0.10f);
    t.textOnAccent = Color::hex(0xFFFFFF);

    t.textPrimary = Color::hex(0x1A1A1A);
    t.textSecondary = Color::hex(0x5C5C5C);
    t.textTertiary = Color::hex(0x8A8A8A);
    t.textDisabled = Color::black(0.36f);

    t.stroke = Color::black(0.09f);
    t.strokeStrong = Color::black(0.20f);
    t.divider = Color::black(0.07f);

    t.success = Color::hex(0x0F7B0F);
    t.warning = Color::hex(0x9D5D00);
    t.danger = Color::hex(0xC42B1C);
    t.dangerHover = Color::hex(0xA82316);
    t.dangerSubtle = Color::hex(0xC42B1C, 0.10f);

    t.shadow = Color::black(0.14f);
    t.shadowStrong = Color::black(0.22f);
    t.shadowBlur = 20.0f;
    t.shadowOffsetY = 6.0f;
    t.dialogShadowBlur = 48.0f;
    t.dialogShadowOffsetY = 20.0f;

    return t;
}

Theme Theme::make(bool dark) {
    return dark ? darkTheme() : lightTheme();
}

} // namespace rb::ui
