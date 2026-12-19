#pragma once

// Internal helpers for the Phigros-style song-select screen: geometry layout,
// hit testing and easing. Not part of the public module API (include
// "phigros/SongSelectScreen.hpp" instead).
//
// All coordinates are logical pixels, top-left origin. Containers are CSS
// `skewX(-15deg)` parallelograms: a layout box is an UNTRANSFORMED CSS box and
// the drawn shape is skewed about the box centre (top edge shifted right,
// bottom edge shifted left; see render/Renderer.hpp "Parallelogram").
//
// The 1440x780 reference layout follows doc/reference/phigros-web-ui-spec.md
// (measured from the reference screenshot):
//   * left band  : CSS box (90, 0, 350, full height), rgba(0,0,0,0.31); its
//                  centre line at screen y is x = 265 + tan15 * (h/2 - y).
//   * return btn : CSS box (-15, 5, 100, 50).
//   * sort/set bar: centred on the band at y=32.5, 368x35, top y=15.
//   * player bar : right edge W+6, top 10, h=50, width follows the name.
//   * list       : viewport y in [100, h-100]; row slots 75 tall; first row
//                  centre at y=140 when scroll=0 (row i at 140 + 75*i - scroll;
//                  the spec's 152.5 was shifted 12px down so 8 rows fit fully);
//                  selected row 344x64, unselected rows 330x35; the selected
//                  row's white difficulty block is 75x75 and overflows the row
//                  vertically; rows that would be cut by the viewport edge are
//                  omitted (rowFullyVisible) so no title is ever sliced in half.
//   * cover      : CSS box x = W - 734.3*k, y = 77*k, 650*k x 480*k (k =
//                  clamp(h/780, 0.86, 1.30)); AABB right = W - 20*k.
//   * icon row   : 4 icons, 34*k, gap 21*k, right = W - 100*k, centre y = 386*k.
//   * signature  : right-aligned to the cover's right edge at y=490*k.
//   * circle     : centre (W - 42*k, 573*k), radius 23*k.
//   * detail bar : CSS box (W - 54 - 750, h - 158, 750, 66); white difficulty
//                  container 308x66, cells 68x66 (gap 8), selected 120% high;
//                  score region centred at x = barX + 470; NEW after it.
//   * start btn  : CSS box (W - 100, h - 100, 100, 85).
//
// Left band / top bars / bottom bar / start button use fixed pixel sizes; the
// right-hand cover cluster scales with viewport height (k) and its left edge is
// clamped against the left band so the two never overlap at 1280x800, 1440x780
// or 1920x1080.

#include "phigros/Catalog.hpp"
#include "render/Types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace rb::phigros::detail {

inline constexpr float kSkewDeg = -15.0f;
inline constexpr float kSkewTan = 0.2679491924311227f; // tan(15 deg)

inline constexpr float kListTop = 100.0f;
inline constexpr float kListBottomMargin = 100.0f;
inline constexpr float kRowSpacing = 75.0f;
inline constexpr float kRowSlotHalf = 37.5f;
// First row centre at scroll 0 = listTop + kRowFirstCenter = 140 (at 1440x780).
// (The spec's screenshot measures the selected row top at y~120, i.e. centre
// 152.5 for a 64px row; starting 12px higher lets 8 full rows sit inside the
// 100..680 viewport at 1440x780 and 1280x800, so no row is ever cut in half at
// rest: 140 + 7*75 = 665 and 665 + 15 = 680 exactly.)
inline constexpr float kRowFirstCenter = 40.0f;
// Rows whose visual extent would cross the list viewport edge are not drawn /
// not clickable ("either fully visible or not shown"): a 20px row title spans
// about +-14px around its centre; the selected row's 64px bar / 75px white
// block span +-40px.
inline constexpr float kRowVisibleHalf = 15.0f;
inline constexpr float kRowVisibleHalfSelected = 40.0f;
// Scroll clamps so the last row can sit fully inside the viewport: its centre
// never goes below listBottom - 40 (selected row white block bottom = +37.5).
inline constexpr float kRowBottomInset = 40.0f;
inline constexpr float kSelectedRowW = 344.0f;
inline constexpr float kUnselectedRowW = 330.0f;
inline constexpr float kSelectedRowH = 64.0f;
inline constexpr float kUnselectedRowH = 35.0f;

inline constexpr float kBandLeft = 90.0f;
inline constexpr float kBandWidth = 350.0f;
inline constexpr float kBandCenterBase = kBandLeft + kBandWidth * 0.5f; // 265

inline constexpr float kDetailBarW = 750.0f;
inline constexpr float kDetailBarH = 66.0f;
inline constexpr float kDetailBarRightMargin = 54.0f;
inline constexpr float kDetailBarBottomOffset = 158.0f;
inline constexpr float kCellW = 68.0f;
inline constexpr float kCellGap = 8.0f;
inline constexpr float kWhiteContainerW = 308.0f;
inline constexpr float kScoreRegionW = 300.0f;
inline constexpr float kScoreRegionOffset = 320.0f;
inline constexpr float kScoreCenterOffset = 470.0f;

inline constexpr float kStartW = 100.0f;
inline constexpr float kStartH = 85.0f;

inline constexpr float kCoverW = 650.0f;
inline constexpr float kCoverH = 480.0f;
inline constexpr float kCoverTop = 77.0f;
inline constexpr float kCoverRightMargin = 20.0f;
inline constexpr float kIconSize = 34.0f;
inline constexpr float kIconGap = 21.0f;
inline constexpr float kIconRightMargin = 100.0f;
inline constexpr float kIconCenterY = 386.0f;
inline constexpr float kCircleRightOffset = 42.0f;
inline constexpr float kCircleCenterY = 573.0f;
inline constexpr float kCircleRadius = 23.0f;

inline constexpr float kPreviewLoopSeconds = 15.0f;
inline constexpr float kPreviewFadeSeconds = 1.0f;
inline constexpr float kPreviewGain = 0.9f;
inline constexpr float kStartTransitionSeconds = 2.0f;
inline constexpr float kIntroSeconds = 1.5f;
inline constexpr float kIntroBlockSeconds = 0.9f;
inline constexpr float kBgFadeSeconds = 0.3f;
inline constexpr float kDiffAnimSeconds = 0.3f;
inline constexpr float kPlayerAnimSeconds = 0.3f;

inline constexpr float kWheelScrollPerUnit = 35.0f; // wheelY * this = pixels

// Palette (spec section 2.2).
inline constexpr std::uint32_t kColorEZ = 0x51AF44;
inline constexpr std::uint32_t kColorHD = 0x3173B3;
inline constexpr std::uint32_t kColorIN = 0xBE2D23;
inline constexpr std::uint32_t kColorAT = 0x3A3637;
inline constexpr std::uint32_t kColorFallback = 0x66CCFF;
inline constexpr std::uint32_t kColorStart = 0xE7E7E7;
inline constexpr std::uint32_t kColorPlayStroke = 0x141416;
inline constexpr std::uint32_t kColorSecondary = 0x999999;

[[nodiscard]] inline Color difficultyColor(Difficulty difficulty, float alpha = 1.0f) noexcept {
    switch (difficulty) {
        case Difficulty::EZ: return Color::hex(kColorEZ, alpha);
        case Difficulty::HD: return Color::hex(kColorHD, alpha);
        case Difficulty::IN: return Color::hex(kColorIN, alpha);
        case Difficulty::AT: return Color::hex(kColorAT, alpha);
    }
    return Color::hex(kColorFallback, alpha);
}

// Effective preview loop window for an audio of `duration` seconds starting at
// `sliceAudioStart`: the start is clamped into the audio, the loop length is
// capped at 15s; when the remaining audio is shorter than 1.5s the preview
// restarts from 0; loops shorter than 0.25s are rejected (invalid).
struct PreviewWindow {
    double start = 0.0;
    double loopLength = 0.0;
    bool valid = false;
};
[[nodiscard]] PreviewWindow computePreviewWindow(double duration, double sliceAudioStart) noexcept;

[[nodiscard]] inline float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }
[[nodiscard]] inline float easeOutCubic(float t) noexcept {
    t = clamp01(t);
    const float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}
[[nodiscard]] inline float easeInOut(float t) noexcept {
    t = clamp01(t);
    return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);
}
[[nodiscard]] inline float smoothstep01(float t) noexcept {
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// CSS cubic-bezier(x1, y1, x2, y2) timing function evaluated at time t in
// [0,1]. Solves x(u) = t with bisection (monotonic x for the curves used here)
// and returns y(u).
[[nodiscard]] float cubicBezierEase(float x1, float y1, float x2, float y2, float t) noexcept;

// Total scrollable range for `songCount` rows in a viewport of height `h`.
// At maxScroll the last row's centre sits at (h - kListBottomMargin - 40), so
// the selected row's white block / the last title stay fully inside the list.
[[nodiscard]] inline float maxScrollFor(int songCount, float h) noexcept {
    if (songCount <= 0) return 0.0f;
    const float lastCenterAtZero = kListTop + kRowFirstCenter + kRowSpacing * static_cast<float>(songCount - 1);
    const float lastCenterAtMax = h - kListBottomMargin - kRowBottomInset;
    return std::max(0.0f, lastCenterAtZero - lastCenterAtMax);
}

// Layout snapshot for a given viewport + current screen state.
struct Layout {
    float w = 1440.0f;
    float h = 780.0f;
    float k = 1.0f;

    // top chrome
    Rect backBox;      // CSS box (-15, 5, 100, 50)
    Rect sortBarBox;   // CSS box
    Rect sortHit;      // local (bar-coordinate) hit rect for the sort group
    Rect settingsHit;  // local (bar-coordinate) hit rect for the settings group
    Rect playerBar;    // CSS box (dynamic width)
    float playerBarRight = 0.0f;
    float nameLeft = 0.0f;
    float nameMaxW = 0.0f;
    float nameAlpha = 1.0f;
    Rect avatarBox; // CSS box inside the player bar
    Rect rksBox;    // CSS box
    float rksCx = 0.0f;
    float rksCy = 0.0f;

    // circle avatar
    Vec2 circleCenter;
    float circleR = 23.0f;

    // list
    float listTop = kListTop;
    float listBottom = 680.0f;
    float scroll = 0.0f;
    int rowCount = 0;
    int selectedView = 0;
    float rowY(int viewIndex) const noexcept {
        return listTop + kRowFirstCenter + static_cast<float>(viewIndex) * kRowSpacing - scroll;
    }

    // cover cluster (scaled by k)
    Rect coverBox;   // CSS box
    Rect coverBBox;  // tight AABB
    float coverRightAt(float screenY) const noexcept {
        return coverBBox.x + coverBBox.w - kSkewTan * (screenY - coverBox.y);
    }
    std::array<Vec2, kDifficultyCount> iconCenters{};
    // Which difficulty slots are real for the selected song. Unavailable slots
    // are not laid out (iconCenters stay at 0), not drawn, not clickable and
    // have empty diffCells.
    std::array<bool, kDifficultyCount> available{true, true, true, true};
    float iconSize = kIconSize;

    // cover credits
    float sigRight = 0.0f;
    float sigLine1Y = 0.0f;
    float sigLine2Y = 0.0f;
    float sigSize1 = 19.0f;
    float sigSize2 = 30.0f;

    // bottom detail bar
    Rect detailBar;
    Rect whiteContainer;
    std::array<Rect, kDifficultyCount> diffCells{};
    float scoreCenterX = 0.0f;
    float scoreY = 0.0f;
    float accY = 0.0f;
    float newY = 0.0f;

    // start button
    Rect startBox;

    // Band centre line at screen y (CSS box 90..440, full height, skew -15).
    [[nodiscard]] float bandCenterX(float y) const noexcept {
        return kBandCenterBase + kSkewTan * (h * 0.5f - y);
    }
    [[nodiscard]] float bandLeftAt(float y) const noexcept { return bandCenterX(y) - kBandWidth * 0.5f; }
    [[nodiscard]] float bandRightAt(float y) const noexcept { return bandCenterX(y) + kBandWidth * 0.5f; }
};

// True when row `viewIndex` is fully inside the list viewport (so it may be
// drawn / clicked without being cut in half by the viewport edge).
[[nodiscard]] inline bool rowFullyVisible(const Layout& layout, int viewIndex, bool selected) noexcept {
    if (viewIndex < 0 || viewIndex >= layout.rowCount) return false;
    const float yc = layout.rowY(viewIndex);
    const float half = selected ? kRowVisibleHalfSelected : kRowVisibleHalf;
    return yc - half >= layout.listTop && yc + half <= layout.listBottom;
}

struct LayoutInput {
    float w = 1440.0f;
    float h = 780.0f;
    int songCount = 0;
    float scroll = 0.0f;
    int selectedView = 0;
    float playerT = 1.0f;
    float nameWidth = 106.0f;
    // Real difficulty slots of the selected song; defaults to all four so
    // existing callers / tests that do not care keep the legacy layout.
    std::array<bool, kDifficultyCount> available{true, true, true, true};
};

[[nodiscard]] Layout buildLayout(const LayoutInput& input);

enum class Control {
    None = 0,
    Back,
    Sort,
    Settings,
    Player,
    Avatar,
    Start,
    DiffCell,
    DiffIcon,
    Row,
};

struct Hit {
    Control control = Control::None;
    int index = -1;
};

// Point-in-skewed-CSS-box test (the shape drawn by fillSkewedRect(box, -15)).
[[nodiscard]] bool pointInSkewBox(const Rect& cssBox, float px, float py, float expandX = 0.0f,
    float expandY = 0.0f);

// Hit test in priority order on the layout snapshot.
[[nodiscard]] Hit hitTest(const Layout& layout, float px, float py);

// Row click-slot AABB (center = row centre, used by Hotspots / tests).
[[nodiscard]] Rect rowHotspot(const Layout& layout, int viewIndex);

// Converts a point inside the skewed box to the box-local x (inverse skew in x).
[[nodiscard]] inline float localXInSkewBox(const Rect& cssBox, float px, float py) noexcept {
    const float centerY = cssBox.y + cssBox.h * 0.5f;
    return px + kSkewTan * (py - centerY);
}

} // namespace rb::phigros::detail
