#pragma once

// Text and icon description types. The drawing entry points live on rb::Renderer
// (render/Renderer.hpp): drawText / measureText / drawIcon / measureIcon.
//
// Fonts are loaded from the Windows system font directory at Renderer::init():
//   Regular : segoeui.ttf  (fallback: msyh.ttc, simhei.ttf, simsun.ttc)
//   SemiBold: seguisb.ttf  (fallback: segoeuib.ttf, msyhbd.ttc, msyh.ttc, ...)
//   Bold    : segoeuib.ttf (fallback: msyhbd.ttc, msyh.ttc, ...)
//   Icons   : segmdl2.ttf  (Segoe MDL2 Assets)
// Missing font files are skipped; Chinese falls back to Microsoft YaHei / SimHei /
// SimSun automatically. Characters missing from every font are skipped (never
// rendered as tofu boxes). Missing icons draw a small neutral placeholder dot.

#include "render/Types.hpp"

#include <cstdint>
#include <string_view>

namespace rb {

enum class FontWeight {
    Regular,
    SemiBold,
    Bold,
};

enum class TextAlign {
    Left,   // x is the left edge of the text block
    Center, // x is the horizontal center
    Right,  // x is the right edge
};

enum class TextVAlign {
    Top,    // y is the top of the text block
    Middle, // y is the vertical center of the text block
    Bottom, // y is the bottom of the text block
};

// Segoe MDL2 Assets codepoints. The numeric values are the real glyph
// codepoints, so Icon can be cast to std::uint32_t if ever needed.
enum class Icon : std::uint32_t {
    None = 0,
    Home = 0xE80F,
    Library = 0xE8F1,
    Settings = 0xE713,
    Info = 0xE946,
    Play = 0xE768,
    Pause = 0xE769,
    Add = 0xE710,
    FolderOpen = 0xE838,
    Folder = 0xE8B7,
    OpenFile = 0xE8E5,
    File = 0xE7C3,
    Back = 0xE72B,
    ChevronRight = 0xE76C,
    ChevronLeft = 0xE76B,
    ChevronDown = 0xE70D,
    ChevronUp = 0xE70E,
    CheckMark = 0xE73E,
    Error = 0xE783,
    Warning = 0xE7BA,
    Delete = 0xE74D,
    MusicNote = 0xE8D6,
    Keyboard = 0xE765,
    Volume = 0xE767,
    Mute = 0xE74F,
    Refresh = 0xE72C,
    Restart = 0xE72C, // alias of Refresh
    Close = 0xE8BB,
    More = 0xE712,
    Search = 0xE721,
    Edit = 0xE70F,
    Save = 0xE74E,
    Star = 0xE734,
    StarFilled = 0xE735,
    Person = 0xE77B,
    Globe = 0xE774,
    Lock = 0xE72E,
    Clock = 0xE823,
    Sort = 0xE8CB,
    Filter = 0xE71C,
    List = 0xE8FD,
    Fullscreen = 0xE740,
    BackToWindow = 0xE73F,
    Sync = 0xE895,
    Next = 0xE893,
    Previous = 0xE892,
    Stop = 0xE71A,
    Cancel = 0xE711,
    Accept = 0xE8FB,
    Download = 0xE896,
    Upload = 0xE898,
    Share = 0xE72D,
    Copy = 0xE8C8,
    Help = 0xE897,
    Link = 0xE71B,
    Mail = 0xE715,
    Calendar = 0xE787,
    Camera = 0xE722,
    Picture = 0xE8B9,
    Video = 0xE714,
    MapPin = 0xE707,
    ZoomIn = 0xE8A3,
    ZoomOut = 0xE71F,
    Heart = 0xEB51,
    HeartFill = 0xEB52,
    Game = 0xE7FC,
    Power = 0xE7E8,
    Send = 0xE724,
    Repeat = 0xE8EE,
    Shuffle = 0xE8B1,
    Headphones = 0xE7F6,
    Speaker = 0xE7F5,
};

struct TextStyle {
    float size = 15.0f;                 // logical pixels (em size)
    FontWeight weight = FontWeight::Regular;
    Color color = Color::white();
    TextAlign align = TextAlign::Left;
    TextVAlign valign = TextVAlign::Top;

    // Layout constraints. maxWidth <= 0 means "unlimited".
    //   wrap = false: each explicit line is truncated with an ellipsis if it is wider than maxWidth.
    //   wrap = true : text wraps at maxWidth (Latin at word boundaries, CJK per character);
    //                 maxLines (if > 0) limits the number of lines, last line gets an ellipsis.
    float maxWidth = 0.0f;
    bool wrap = false;
    int maxLines = 0;                   // 0 = unlimited
    bool ellipsis = true;               // append U+2026 when truncating
    float lineHeight = 0.0f;            // <= 0: automatic from the primary font's metrics
    float letterSpacing = 0.0f;         // extra advance per glyph in logical px

    // Optional soft drop shadow (drawn as a second pass; handy over gameplay art).
    bool shadow = false;
    Color shadowColor = Color::black(0.55f);
    float shadowOffsetY = 1.5f;
};

struct TextMetrics {
    float width = 0.0f;    // width of the widest line, logical px
    float height = 0.0f;   // number of lines * line height
    int lineCount = 0;
    bool truncated = false; // true if ellipsis was applied
};

} // namespace rb
