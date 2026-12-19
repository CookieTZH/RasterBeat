#include "phigros/Detail.hpp"

#include <cmath>

namespace rb::phigros::detail {

float cubicBezierEase(float x1, float y1, float x2, float y2, float t) noexcept {
    t = clamp01(t);
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    auto sampleX = [&](float u) {
        const float inv = 1.0f - u;
        return 3.0f * inv * inv * u * x1 + 3.0f * inv * u * u * x2 + u * u * u;
    };
    auto sampleY = [&](float u) {
        const float inv = 1.0f - u;
        return 3.0f * inv * inv * u * y1 + 3.0f * inv * u * u * y2 + u * u * u;
    };
    float lo = 0.0f;
    float hi = 1.0f;
    for (int i = 0; i < 24; ++i) {
        const float mid = (lo + hi) * 0.5f;
        if (sampleX(mid) < t) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return sampleY((lo + hi) * 0.5f);
}

PreviewWindow computePreviewWindow(double duration, double sliceAudioStart) noexcept {
    PreviewWindow out;
    if (!std::isfinite(duration) || !(duration > 0.15)) return out;
    const double requested = std::isfinite(sliceAudioStart) ? sliceAudioStart : 0.0;
    double start = std::clamp(requested, 0.0, std::max(0.0, duration - 0.1));
    double loopLength = std::min(static_cast<double>(kPreviewLoopSeconds), duration - start);
    constexpr double kMinLoop = 1.5;
    if (loopLength < kMinLoop) {
        start = 0.0;
        loopLength = std::min(static_cast<double>(kPreviewLoopSeconds), duration);
    }
    if (loopLength < 0.25) return out;
    out.start = start;
    out.loopLength = loopLength;
    out.valid = true;
    return out;
}

Layout buildLayout(const LayoutInput& input) {
    Layout L;
    const float w = std::max(320.0f, input.w);
    const float h = std::max(240.0f, input.h);
    L.w = w;
    L.h = h;
    L.k = std::clamp(h / 780.0f, 0.86f, 1.30f);
    const float k = L.k;
    const float s = kSkewTan;

    // ---- top chrome ---------------------------------------------------------
    L.backBox = Rect{-15.0f, 5.0f, 100.0f, 50.0f};

    const float sortCenterY = 32.5f;
    const float sortCx = kBandCenterBase + s * (h * 0.5f - sortCenterY);
    L.sortBarBox = Rect{sortCx - 184.0f, 15.0f, 368.0f, 35.0f};
    L.sortHit = Rect{L.sortBarBox.x + 6.0f, 15.0f, 200.0f, 35.0f};
    L.settingsHit = Rect{L.sortBarBox.x + L.sortBarBox.w - 86.0f, 15.0f, 80.0f, 35.0f};

    const float t = clamp01(input.playerT);
    const float nameW = std::max(0.0f, input.nameWidth);
    const float barW = 170.0f + t * (nameW + 14.0f);
    L.playerBarRight = w + 6.0f;
    L.playerBar = Rect{L.playerBarRight - barW, 10.0f, barW, 50.0f};
    L.nameLeft = L.playerBar.x + 20.0f;
    L.nameMaxW = t * nameW;
    L.nameAlpha = t;
    L.avatarBox = Rect{w - 152.0f, 10.0f, 100.0f, 50.0f};
    L.rksBox = Rect{w - 52.0f, 34.0f, 50.0f, 26.0f};
    L.rksCx = w - 27.0f;
    L.rksCy = 47.0f;

    // ---- circle avatar ------------------------------------------------------
    L.circleR = kCircleRadius * k;
    L.circleCenter = Vec2{w - kCircleRightOffset * k, kCircleCenterY * k};

    // ---- list ---------------------------------------------------------------
    L.listTop = kListTop;
    L.listBottom = h - kListBottomMargin;
    L.scroll = std::max(0.0f, input.scroll);
    L.rowCount = std::max(0, input.songCount);
    L.selectedView = input.selectedView;

    // ---- cover cluster ------------------------------------------------------
    const float coverBoxW = kCoverW * k;
    const float coverBoxH = kCoverH * k;
    const float coverBoxX = w - kCoverRightMargin * k - (kCoverW + s * kCoverH) * k + s * coverBoxH * 0.5f;
    // = W - 20k - 714.3k; see Detail.hpp derivation.
    L.coverBox = Rect{coverBoxX, kCoverTop * k, coverBoxW, coverBoxH};
    L.coverBBox = Rect{L.coverBox.x - s * coverBoxH * 0.5f, L.coverBox.y, coverBoxW + s * coverBoxH,
        coverBoxH};

    const float iconSize = kIconSize * k;
    const float iconGap = kIconGap * k;
    const float iconRight = w - kIconRightMargin * k;
    const float iconY = kIconCenterY * k;
    L.iconSize = iconSize;
    L.available = input.available;
    // Only real difficulty slots get an icon: n available icons right-aligned to
    // the same right edge (n == 4 reproduces the legacy four-icon row).
    {
        int count = 0;
        for (int i = 0; i < kDifficultyCount; ++i) {
            if (input.available[static_cast<std::size_t>(i)]) ++count;
        }
        int rank = 0;
        for (int i = 0; i < kDifficultyCount; ++i) {
            if (!input.available[static_cast<std::size_t>(i)]) continue;
            const float cx = iconRight - static_cast<float>(count - 1 - rank) * (iconSize + iconGap) -
                             iconSize * 0.5f;
            L.iconCenters[static_cast<std::size_t>(i)] = Vec2{cx, iconY};
            ++rank;
        }
    }

    L.sigSize1 = 19.0f * k;
    L.sigSize2 = 30.0f * k;
    const float sigY = 490.0f * k;
    L.sigRight = L.coverRightAt(sigY) - 14.0f * k;
    L.sigLine1Y = 460.0f * k;
    L.sigLine2Y = 493.0f * k;

    // ---- bottom detail bar --------------------------------------------------
    const float barX = w - kDetailBarRightMargin - kDetailBarW;
    const float barY = h - kDetailBarBottomOffset;
    L.detailBar = Rect{barX, barY, kDetailBarW, kDetailBarH};
    // The white difficulty block starts flush with the bar's left edge (the
    // selected EZ cell's visible AABB left == bar's AABB left), so the green /
    // red / blue / dark selected cell covers the very left of the bar.
    // The white container and the cells are sized by the song's REAL difficulty
    // count: one real chart -> one 68px cell / 68px white block; all four -> the
    // legacy 308px block with four cells. Cells stay packed from the bar's left
    // edge; unavailable slots keep an empty rect.
    int availableCount = 0;
    for (int i = 0; i < kDifficultyCount; ++i) {
        if (input.available[static_cast<std::size_t>(i)]) ++availableCount;
    }
    const float whiteW = availableCount > 0
                             ? static_cast<float>(availableCount) * kCellW +
                                   static_cast<float>(availableCount - 1) * kCellGap
                             : 0.0f;
    L.whiteContainer = Rect{barX, barY, whiteW, kDetailBarH};
    int rank = 0;
    for (int i = 0; i < kDifficultyCount; ++i) {
        if (!input.available[static_cast<std::size_t>(i)]) continue;
        L.diffCells[static_cast<std::size_t>(i)] =
            Rect{barX + static_cast<float>(rank) * (kCellW + kCellGap), barY, kCellW, kDetailBarH};
        ++rank;
    }
    L.scoreCenterX = barX + kScoreCenterOffset;
    L.scoreY = barY + 30.0f;
    L.accY = barY + 43.0f;
    L.newY = barY + 42.0f;

    // ---- start button -------------------------------------------------------
    L.startBox = Rect{w - kStartW, h - kStartH - 15.0f, kStartW, kStartH};

    return L;
}

bool pointInSkewBox(const Rect& cssBox, float px, float py, float expandX, float expandY) {
    if (cssBox.w <= 0.0f || cssBox.h <= 0.0f) return false;
    if (py < cssBox.y - expandY || py > cssBox.y + cssBox.h + expandY) return false;
    const float localX = localXInSkewBox(cssBox, px, py);
    return localX >= cssBox.x - expandX && localX <= cssBox.x + cssBox.w + expandX;
}

Rect rowHotspot(const Layout& layout, int viewIndex) {
    if (viewIndex < 0 || viewIndex >= layout.rowCount) return {};
    const float yc = layout.rowY(viewIndex);
    const float w = (viewIndex == layout.selectedView) ? kSelectedRowW : kUnselectedRowW;
    const float x = layout.bandCenterX(yc) - w * 0.5f;
    // AABB of the 75px-tall click slot: {x - s*37.5, yc-37.5, w + s*75, 75}.
    return Rect{x - kSkewTan * kRowSlotHalf, yc - kRowSlotHalf, w + kSkewTan * kRowSpacing, kRowSpacing};
}

Hit hitTest(const Layout& layout, float px, float py) {
    Hit hit;
    const float s = kSkewTan;

    // Back button: whole skewed block, generously expanded.
    if (pointInSkewBox(layout.backBox, px, py, 8.0f, 4.0f)) {
        hit.control = Control::Back;
        return hit;
    }

    // Sort / settings groups inside the skewed bar (bar-local coordinates).
    if (pointInSkewBox(layout.sortBarBox, px, py, 2.0f, 2.0f)) {
        const float localX = localXInSkewBox(layout.sortBarBox, px, py);
        if (py >= layout.sortHit.y && py <= layout.sortHit.y + layout.sortHit.h) {
            if (localX >= layout.sortHit.x && localX <= layout.sortHit.x + layout.sortHit.w) {
                hit.control = Control::Sort;
                return hit;
            }
            if (localX >= layout.settingsHit.x && localX <= layout.settingsHit.x + layout.settingsHit.w) {
                hit.control = Control::Settings;
                return hit;
            }
        }
    }

    // Circle avatar (float button, same effect as the player bar).
    {
        const float dx = px - layout.circleCenter.x;
        const float dy = py - layout.circleCenter.y;
        const float rr = layout.circleR + 10.0f;
        if (dx * dx + dy * dy <= rr * rr) {
            hit.control = Control::Avatar;
            return hit;
        }
    }

    // Player bar.
    if (pointInSkewBox(layout.playerBar, px, py, 4.0f, 5.0f)) {
        hit.control = Control::Player;
        return hit;
    }

    // Start button.
    if (pointInSkewBox(layout.startBox, px, py, 8.0f, 4.0f)) {
        hit.control = Control::Start;
        return hit;
    }

    // Difficulty cells (bottom bar): bar-local x, expanded vertically to cover
    // the selected cell's 120% overflow.
    {
        const Rect& bar = layout.detailBar;
        if (py >= bar.y - 10.0f && py <= bar.y + bar.h + 10.0f) {
            const float localX = localXInSkewBox(bar, px, py);
            for (int i = 0; i < kDifficultyCount; ++i) {
                if (!layout.available[static_cast<std::size_t>(i)]) continue;
                const Rect& cell = layout.diffCells[static_cast<std::size_t>(i)];
                if (cell.w <= 0.0f) continue;
                if (localX >= cell.x - 4.0f && localX <= cell.x + cell.w + 4.0f) {
                    hit.control = Control::DiffCell;
                    hit.index = i;
                    return hit;
                }
            }
        }
    }

    // Difficulty icon row.
    for (int i = 0; i < kDifficultyCount; ++i) {
        if (!layout.available[static_cast<std::size_t>(i)]) continue;
        const Vec2& c = layout.iconCenters[static_cast<std::size_t>(i)];
        const float half = layout.iconSize * 0.5f + 10.0f;
        if (px >= c.x - half && px <= c.x + half && py >= c.y - half && py <= c.y + half) {
            hit.control = Control::DiffIcon;
            hit.index = i;
            return hit;
        }
    }

    // Song rows: only rows that are fully visible inside the list viewport are
    // clickable (rows cut by the viewport edge are not drawn either), so an
    // invisible / half-cut row can never be selected. Any point in a visible
    // row's 75px slot that falls inside the (slightly expanded) slanted band
    // selects that row.
    if (py >= layout.listTop && py <= layout.listBottom) {
        for (int i = 0; i < layout.rowCount; ++i) {
            const bool selected = (i == layout.selectedView);
            if (!rowFullyVisible(layout, i, selected)) continue;
            const float yc = layout.rowY(i);
            if (py < yc - kRowSlotHalf || py > yc + kRowSlotHalf) continue;
            const float rowW = (i == layout.selectedView) ? kSelectedRowW : kUnselectedRowW;
            const float localX = px + s * (py - yc);
            const float cx = layout.bandCenterX(yc);
            if (localX >= cx - rowW * 0.5f - 10.0f && localX <= cx + rowW * 0.5f + 10.0f) {
                hit.control = Control::Row;
                hit.index = i;
                return hit;
            }
        }
    }

    return hit;
}

} // namespace rb::phigros::detail
