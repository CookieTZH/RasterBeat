// Drawing half of SongSelectScreen (see SongSelectScreen.cpp for state / input /
// preview audio). Every icon, the light cone, the play triangle and the
// transition curtain are self-drawn with Renderer primitives; no image assets
// are bundled or referenced other than the song covers from the library, the
// avatar passed to init(), and system fonts.

#include "phigros/SongSelectScreen.hpp"

#include "phigros/Detail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace rb::phigros {
namespace {

using namespace detail;

constexpr float kSkew = kSkewDeg;

Color rgba(std::uint32_t rgb, float a) {
    return Color::hex(rgb, a);
}

std::string intText(int value) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%d", value);
    return std::string(buffer);
}

float measureText(Renderer& r, const std::string& text, float size, FontWeight weight = FontWeight::Regular,
    float letterSpacing = 0.0f) {
    TextStyle style;
    style.size = size;
    style.weight = weight;
    style.letterSpacing = letterSpacing;
    return r.measureText(text, style).width;
}

void text(Renderer& r, const std::string& value, float x, float y, float size, Color color,
    TextAlign align = TextAlign::Left, TextVAlign valign = TextVAlign::Middle, float maxWidth = 0.0f,
    FontWeight weight = FontWeight::Regular, float letterSpacing = 0.0f, bool shadow = false,
    float shadowAlpha = 0.62f) {
    if (value.empty()) return;
    TextStyle style;
    style.size = size;
    style.weight = weight;
    style.color = color;
    style.align = align;
    style.valign = valign;
    style.maxWidth = maxWidth;
    style.letterSpacing = letterSpacing;
    if (shadow) {
        style.shadow = true;
        style.shadowColor = Color::black(shadowAlpha);
        style.shadowOffsetY = std::max(1.5f, size * 0.07f);
    }
    r.drawText(value, x, y, style);
}

bool hasCjk(const std::string& value) {
    for (const unsigned char ch : value) {
        if (ch >= 0x80) return true;
    }
    return false;
}

// First UTF-8 codepoint (for the fallback avatar initial).
std::string firstCodepoint(const std::string& value) {
    if (value.empty()) return "?";
    const unsigned char first = static_cast<unsigned char>(value[0]);
    std::size_t length = 1;
    if ((first & 0xE0) == 0xC0) {
        length = 2;
    } else if ((first & 0xF0) == 0xE0) {
        length = 3;
    } else if ((first & 0xF8) == 0xF0) {
        length = 4;
    }
    length = std::min(length, value.size());
    return value.substr(0, length);
}

// ---------------------------------------------------------------------------
// Difficulty icons: four self-drawn line icons (EZ / HD / IN / AT).
//   EZ: hollow upright rectangle
//   HD: solid circle
//   IN: three parallel slashes (bottom-left -> top-right)
//   AT: open arc / hook whose opening faces the upper-left
// Selected: bright cyan-white + soft halo + a cyan-white cone beam towards the
// lower right. Unselected: 60% white-grey strokes, no glow.
// ---------------------------------------------------------------------------
// Dark soft backing under every icon so the row stays readable on bright covers
// (yellow / white / cyan artwork); invisible on dark covers.
void drawIconBacking(Renderer& r, Vec2 c, float unit, bool selected) {
    // Soft radial shadow: many low-alpha discs with a gradual falloff (no hard
    // edge). Cumulative alpha ~0.36 at the centre, 0 at ~44px, so the icon /
    // beam sit on a locally darkened patch of the cover.
    const float sc = selected ? 1.04f : 0.96f;
    r.fillCircle(c, 44.0f * unit * sc, Color::black(0.045f));
    r.fillCircle(c, 38.0f * unit * sc, Color::black(0.055f));
    r.fillCircle(c, 32.0f * unit * sc, Color::black(0.065f));
    r.fillCircle(c, 27.0f * unit * sc, Color::black(0.070f));
    r.fillCircle(c, 22.0f * unit * sc, Color::black(0.070f));
    r.fillCircle(c, 17.0f * unit * sc, Color::black(0.060f));
}

void drawIconGlow(Renderer& r, Vec2 c, float unit) {
    const Color accent = rgba(0xBFF7FF, 1.0f);
    r.fillCircle(c, 28.0f * unit, accent.withAlpha(0.09f));
    r.fillCircle(c, 22.0f * unit, accent.withAlpha(0.14f));
    r.fillCircle(c, 16.0f * unit, accent.withAlpha(0.19f));
    r.fillCircle(c, 11.0f * unit, accent.withAlpha(0.22f));
}

void drawIconBeam(Renderer& r, Vec2 c, float unit) {
    // Apex just under the icon, pointing to the lower right (~56 deg below
    // horizontal). Two stacked gradient triangles: a wide faint one and a
    // narrower brighter core; alpha fades to 0 at the far end. Cyan-leaning so
    // it reads on both bright yellow and dark artwork; the dark backing circle
    // under the icon gives the apex something to glow against.
    const Vec2 apex{c.x + 2.5f * unit, c.y + 5.0f * unit};
    const float dirX = 0.560f;
    const float dirY = 0.829f;
    const float perpX = -dirY;
    const float perpY = dirX;
    const float length = 96.0f * unit;
    const Vec2 end{apex.x + dirX * length, apex.y + dirY * length};
    const Color beam = rgba(0x7FE4FF, 1.0f);
    auto layer = [&](float half, float alpha) {
        const float hw = half * unit;
        const Vec2 l{end.x + perpX * hw, end.y + perpY * hw};
        const Vec2 rr{end.x - perpX * hw, end.y - perpY * hw};
        r.fillTriangleGradient(apex, l, rr, apex, end, beam.withAlpha(alpha), beam.withAlpha(0.0f));
    };
    layer(27.0f, 0.60f);
    layer(16.0f, 0.68f);
    layer(8.5f, 0.76f);
    r.fillCircle(apex, 12.0f * unit, beam.withAlpha(0.28f));
}

void drawDifficultyIcon(Renderer& r, Difficulty difficulty, Vec2 c, float size, bool selected, bool hovered,
    float alpha) {
    const float unit = size / 34.0f;
    const Color bright = rgba(0xEAFDFF, 1.0f);
    // Unselected: 70% grey-white lines (+ dark outline + soft dark backing) so
    // they stay visible on bright artwork while clearly reading as inactive;
    // selected: pure white + cyan glow + cone beam (the beam is the main
    // "this one is selected" cue).
    const Color color = (selected ? Color::white() : Color::white(hovered ? 0.94f : 0.70f)).withAlpha(alpha);

    drawIconBacking(r, c, unit, selected);
    if (selected) {
        drawIconBeam(r, c, unit);
        drawIconGlow(r, c, unit);
    }

    auto stroke = [&](Vec2 a, Vec2 b, float thickness, bool roundCaps) {
        if (selected) {
            r.drawLine(a, b, thickness + 7.5f * unit, Color::black(0.48f * alpha), roundCaps);
            r.drawLine(a, b, thickness + 5.0f * unit, bright.withAlpha(0.18f * alpha), roundCaps);
            r.drawLine(a, b, thickness + 2.4f * unit, bright.withAlpha(0.32f * alpha), roundCaps);
            r.drawLine(a, b, thickness, color, roundCaps);
        } else {
            r.drawLine(a, b, thickness + 3.0f * unit, Color::black(0.46f * alpha), roundCaps);
            r.drawLine(a, b, thickness + 1.2f * unit, Color::black(0.32f * alpha), roundCaps);
            r.drawLine(a, b, thickness, color, roundCaps);
        }
    };

    switch (difficulty) {
        case Difficulty::EZ: {
            // Hollow upright rectangle, 15 x 29, ~2.8px stroke.
            const float hw = 7.5f * unit;
            const float hh = 14.5f * unit;
            const float th = 2.8f * unit;
            stroke({c.x - hw, c.y - hh}, {c.x + hw, c.y - hh}, th, false);
            stroke({c.x + hw, c.y - hh}, {c.x + hw, c.y + hh}, th, false);
            stroke({c.x + hw, c.y + hh}, {c.x - hw, c.y + hh}, th, false);
            stroke({c.x - hw, c.y + hh}, {c.x - hw, c.y - hh}, th, false);
            break;
        }
        case Difficulty::HD: {
            // Solid circle, radius 9.8.
            if (selected) {
                r.fillCircle(c, 16.5f * unit, Color::black(0.35f * alpha));
                r.fillCircle(c, 15.0f * unit, bright.withAlpha(0.20f * alpha));
                r.fillCircle(c, 11.8f * unit, bright.withAlpha(0.38f * alpha));
                r.fillCircle(c, 9.8f * unit, color);
                r.fillCircle(c, 4.2f * unit, Color::white(0.92f * alpha));
            } else {
                r.fillCircle(c, 12.4f * unit, Color::black(0.46f * alpha));
                r.fillCircle(c, 11.0f * unit, Color::black(0.32f * alpha));
                r.fillCircle(c, 9.8f * unit, color);
            }
            break;
        }
        case Difficulty::IN: {
            // Three parallel slashes from bottom-left to top-right.
            const float th = 3.0f * unit;
            for (int k = -1; k <= 1; ++k) {
                const float dx = static_cast<float>(k) * 7.0f * unit;
                stroke({c.x - 5.0f * unit + dx, c.y + 12.0f * unit}, {c.x + 5.0f * unit + dx, c.y - 12.0f * unit}, th,
                    true);
            }
            break;
        }
        case Difficulty::AT: {
            // Open arc / hook; the gap faces the upper-left (centred at 225 deg).
            if (selected) {
                r.drawRing(c, 15.0f * unit, 8.0f * unit, Color::black(0.45f * alpha), degToRad(-85.0f),
                    degToRad(260.0f));
                r.drawRing(c, 15.6f * unit, 7.2f * unit, bright.withAlpha(0.22f * alpha), degToRad(-85.0f),
                    degToRad(260.0f));
                r.drawRing(c, 13.6f * unit, 5.0f * unit, bright.withAlpha(0.34f * alpha), degToRad(-85.0f),
                    degToRad(260.0f));
                r.drawRing(c, 11.8f * unit, 3.2f * unit, color, degToRad(-85.0f), degToRad(260.0f));
            } else {
                r.drawRing(c, 13.0f * unit, 6.4f * unit, Color::black(0.46f * alpha), degToRad(-85.0f),
                    degToRad(260.0f));
                r.drawRing(c, 12.4f * unit, 4.6f * unit, Color::black(0.32f * alpha), degToRad(-85.0f),
                    degToRad(260.0f));
                r.drawRing(c, 11.8f * unit, 3.0f * unit, color, degToRad(-85.0f), degToRad(260.0f));
            }
            break;
        }
    }
}

} // namespace

// ===========================================================================
// draw()
// ===========================================================================

void SongSelectScreen::draw(Renderer& renderer, double now, float w, float h) {
    lastNow_ = static_cast<float>(now);
    if (w <= 1.0f || h <= 1.0f) return;
    renderer_ = &renderer;
    setViewport(w, h);

    const float s = kSkewTan;
    ensureAvatar(renderer);
    {
        TextStyle nameStyle;
        nameStyle.size = 21.0f;
        playerNameW_ = renderer.measureText(playerName_, nameStyle).width;
    }
    if (visualDirty_) {
        syncSelectionVisuals(false);
        visualDirty_ = false;
    }

    const detail::Layout L = buildLayoutFor(w, h);
    const SongItem* song = selectedSong();

    // ---- intro entrance state ----------------------------------------------
    float introElapsed = -1.0f;
    float entrance = 1.0f;
    float overlayA = 0.0f;
    if (introActive_) {
        introElapsed = time_ - introStart_;
        entrance = easeOutCubic(clamp01((introElapsed - 0.6f) / 0.9f));
        if (introElapsed < 0.6f) {
            overlayA = 1.0f;
        } else if (introElapsed < 1.1f) {
            overlayA = 1.0f - (introElapsed - 0.6f) / 0.5f;
        } else {
            overlayA = 0.0f;
        }
    }
    const float leftDX = -46.0f * (1.0f - entrance);
    const float rightDX = 56.0f * (1.0f - entrance);
    const float bottomDY = 22.0f * (1.0f - entrance);
    const float topA = clamp01(entrance);
    const float groupA = clamp01(entrance);

    // ---- background: default gradient + blurred current cover (0.3s fade) ---
    {
        RoundRectStyle bg;
        bg.fill = Color::hex(0x101522);
        bg.fillBottom = Color::hex(0x06080D);
        bg.radius = 0.0f;
        renderer.drawRoundRect(Rect{0.0f, 0.0f, w, h}, bg);
    }
    auto drawBlurred = [&](const std::string& key, float alpha) {
        if (key.empty() || alpha <= 0.001f) return;
        auto it = covers_.find(key);
        if (it == covers_.end()) return;
        if (!it->second.blur.valid()) return;
        ImageOptions options;
        options.fit = ImageFit::Cover;
        options.tint = Color::white(alpha);
        renderer.drawImage(it->second.blur, Rect{0.0f, 0.0f, w, h}, options);
    };
    if (bgFadeActive_) {
        const float t = clamp01((time_ - bgFadeStart_) / kBgFadeSeconds);
        drawBlurred(bgFromKey_, 1.0f);
        drawBlurred(bgKey_, t);
        if (t >= 1.0f) {
            bgFadeActive_ = false;
            bgFromKey_.clear();
        }
    } else {
        drawBlurred(bgKey_, 1.0f);
    }
    // Readability veil over the blurred cover (keeps the white text legible;
    // bright yellow artwork is still recognisable under it).
    renderer.fillRect(Rect{0.0f, 0.0f, w, h}, Color::black(0.42f));

    // =======================================================================
    // Right cluster: cover, difficulty icons, credits, circle avatar
    // =======================================================================
    {
        renderer.pushTransform(rightDX, 0.0f, 1.0f);
        renderer.pushOpacity(groupA);

        // Big cover: upright content, slanted frame. Missing cover keeps the
        // previous one; when there never was one, the renderer's placeholder is
        // clipped to the same slanted shape (never a blank hole).
        bool drewCover = false;
        if (!coverKey_.empty()) {
            auto it = covers_.find(coverKey_);
            if (it != covers_.end() && it->second.cover.valid()) {
                SkewImageOptions options;
                options.fit = ImageFit::Cover;
                renderer.drawSkewedImage(it->second.cover, L.coverBox, kSkew, options);
                drewCover = true;
            }
        }
        if (!drewCover) {
            static const Texture kNoTexture;
            SkewImageOptions options;
            options.fit = ImageFit::Cover;
            renderer.drawSkewedImage(kNoTexture, L.coverBox, kSkew, options);
        }

        // Soft dark scrim over the lower ~64% of the cover (transparent at 36%
        // height -> 56% black at the bottom edge). This is a readability
        // deviation from the spec's "white text straight on the artwork": on
        // bright yellow/white covers the credits and the icon row would
        // otherwise be unreadable. Invisible-ish on dark covers; the upper part
        // of the artwork is untouched.
        {
            auto edgeX = [&](float y, bool right) {
                const float topX = L.coverBox.x + (right ? L.coverBox.w : 0.0f) + s * L.coverBox.h * 0.5f;
                return topX - s * (y - L.coverBox.y);
            };
            const float y0 = L.coverBox.y + L.coverBox.h * 0.36f;
            const float y1 = L.coverBox.y + L.coverBox.h;
            const Vec2 scrim[4] = {
                Vec2{edgeX(y0, false), y0},
                Vec2{edgeX(y0, true), y0},
                Vec2{edgeX(y1, true), y1},
                Vec2{edgeX(y1, false), y1},
            };
            const float gx = L.coverBox.x + L.coverBox.w * 0.5f;
            renderer.fillConvexPolygonGradient(std::span<const Vec2>(scrim, 4), Vec2{gx, y0}, Vec2{gx, y1},
                Color::black(0.0f), Color::black(0.56f));
        }

        // Difficulty icon row (selected = bright + halo + cone beam).
        for (int d = 0; d < kDifficultyCount; ++d) {
            if (!L.available[static_cast<std::size_t>(d)]) continue; // only the song's real difficulty
            const bool selected = difficultyFromIndex(d) == difficulty_;
            const bool hovered = hoverControl_ == static_cast<int>(detail::Control::DiffIcon) && hoverIndex_ == d;
            drawDifficultyIcon(renderer, difficultyFromIndex(d), L.iconCenters[static_cast<std::size_t>(d)],
                L.iconSize, selected, hovered, 1.0f);
        }

        // Credits over the lower-right of the cover. Missing fields are simply
        // not drawn (no placeholder text). The illustrator line gets wide
        // tracking: one full em per glyph for CJK names, ~0.40em for Latin.
        if (song != nullptr) {
            // Credits: white text + a soft dark shadow (readability deviation on
            // bright covers, together with the scrim above) + the cover scrim.
            if (!song->illustrator.empty()) {
                const float spacing = hasCjk(song->illustrator) ? L.sigSize1 * 1.0f : L.sigSize1 * 0.40f;
                // Reserve the trailing tracking so the visual right edge lines up.
                text(renderer, song->illustrator, L.sigRight + spacing, L.sigLine1Y, L.sigSize1,
                    Color::white(0.98f), TextAlign::Right, TextVAlign::Middle, 0.0f, FontWeight::Regular, spacing,
                    true, 0.72f);
            }
            if (!song->artist.empty()) {
                text(renderer, song->artist, L.sigRight, L.sigLine2Y, L.sigSize2, Color::white(0.98f),
                    TextAlign::Right, TextVAlign::Middle, 0.0f, FontWeight::Regular, 0.0f, true, 0.72f);
            }
        }

        // Circular float avatar: avatar image circular-cropped + grey ring. It is
        // the same action as the player bar (expand / collapse).
        {
            const Vec2 cc = L.circleCenter;
            const float cr = L.circleR;
            const bool hovered = hoverControl_ == static_cast<int>(detail::Control::Avatar);
            if (avatarTex_.valid()) {
                ImageOptions options;
                options.radius = cr;
                options.fit = ImageFit::Cover;
                renderer.drawImage(avatarTex_, Rect{cc.x - cr, cc.y - cr, cr * 2.0f, cr * 2.0f}, options);
            } else {
                renderer.fillCircle(cc, cr, Color::hex(0x232833));
                text(renderer, firstCodepoint(playerName_), cc.x, cc.y, 18.0f * L.k, Color::white(), TextAlign::Center,
                    TextVAlign::Middle, 0.0f, FontWeight::SemiBold);
            }
            renderer.drawRing(cc, cr + 3.0f, 3.0f, hovered ? Color::hex(0xD8D8D8) : Color::hex(0xA2A2A2));
        }

        renderer.popOpacity();
        renderer.popTransform();
    }

    // =======================================================================
    // Left band + song list
    // =======================================================================
    if (catalog_.empty()) {
        // Empty catalog: keep the top chrome usable and show a neutral hint.
        text(renderer, "曲库中还没有曲目", w * 0.5f, h * 0.46f, 30.0f, Color::white(0.95f), TextAlign::Center,
            TextVAlign::Middle);
        text(renderer, "请先在谱面库导入谱面，再回到选歌页", w * 0.5f, h * 0.46f + 46.0f, 16.0f,
            Color::hex(0xBBBBBB), TextAlign::Center, TextVAlign::Middle);
    } else {
        // Band (not clipped by the list viewport).
        renderer.pushTransform(leftDX, 0.0f, 1.0f);
        renderer.pushOpacity(groupA);
        renderer.fillSkewedRect(Rect{kBandLeft, 0.0f, kBandWidth, h}, kSkew, Color::hex(0x000000, 0.3137f));
        renderer.popOpacity();
        renderer.popTransform();

        // List rows are clipped to the list viewport (screen-space clip pushed
        // before the entrance transform, so the clip itself is not shifted).
        const float clipH = std::max(0.0f, L.listBottom - L.listTop);
        renderer.pushClip(Rect{0.0f, L.listTop, w, clipH});
        renderer.pushTransform(leftDX, 0.0f, 1.0f);
        renderer.pushOpacity(groupA);

        const int hoverRow = (hoverControl_ == static_cast<int>(detail::Control::Row)) ? hoverIndex_ : -1;
        for (int i = 0; i < static_cast<int>(viewOrder_.size()); ++i) {
            const int canonical = viewOrder_[static_cast<std::size_t>(i)];
            const SongItem& item = catalog_.songs()[static_cast<std::size_t>(canonical)];
            const bool isSelected = canonical == selected_;
            // Either fully visible or not drawn at all: a row whose title / bar /
            // white block would be sliced by the list viewport edge is skipped
            // (never a half-cut title at the top or bottom of the list).
            if (!rowFullyVisible(L, i, isSelected)) continue;
            const float yc = L.rowY(i);
            const bool hovered = (hoverRow == i) || (pressControl_ == static_cast<int>(detail::Control::Row) &&
                                                      pressIndex_ == i && mouseDown_);
            const float cx = L.bandCenterX(yc);

            if (isSelected) {
                // Near-black row + double-line title/artist + white difficulty
                // block (75x75, taller than the row, black number + label).
                const float rowX = cx - kSelectedRowW * 0.5f;
                const float rowY = yc - kSelectedRowH * 0.5f;
                renderer.fillSkewedRect(Rect{rowX, rowY, kSelectedRowW, kSelectedRowH}, kSkew,
                    Color::hex(0x000000, 0.85f));

                const float blockW = 75.0f;
                const float blockH = 75.0f;
                const float blockX = cx + 108.0f;
                const float blockY = yc - blockH * 0.5f;
                renderer.fillSkewedRect(Rect{blockX, blockY, blockW, blockH}, kSkew, Color::white());

                const float textLeft = rowX + 14.0f;
                const float maxW = blockX - textLeft - 10.0f;
                text(renderer, item.title, textLeft, yc - 9.0f, 36.0f, Color::white(), TextAlign::Left,
                    TextVAlign::Middle, maxW);
                if (!item.artist.empty()) {
                    text(renderer, item.artist, textLeft, yc + 20.0f, 12.0f, Color::white(0.95f), TextAlign::Left,
                        TextVAlign::Middle, maxW);
                }

                const float blockCx = blockX + blockW * 0.5f;
                const Color ink = Color::hex(0x101010);
                // The block always shows the song's REAL difficulty: when the
                // current selection is not that song's difficulty (e.g. an AT-only
                // song while the selected difficulty is IN), fall back to the
                // song's own difficulty.
                const Difficulty rowDiff = item.hasDifficulty(difficulty_) ? difficulty_ : item.defaultDifficulty();
                text(renderer, intText(item.displayRanking(rowDiff)), blockCx, yc - 10.0f, 32.0f, ink,
                    TextAlign::Center, TextVAlign::Middle, blockW - 10.0f);
                text(renderer, difficultyLabel(rowDiff), blockCx, yc + 18.0f, 13.0f, ink, TextAlign::Center,
                    TextVAlign::Middle);
            } else {
                // Transparent row: 20px title + 28px difficulty number (of the
                // current difficulty); subtle hover / press wash.
                const float rowX = cx - kUnselectedRowW * 0.5f;
                const float rowY = yc - kUnselectedRowH * 0.5f;
                if (hovered) {
                    renderer.fillSkewedRect(Rect{rowX, rowY, kUnselectedRowW, kUnselectedRowH}, kSkew,
                        Color::white(0.085f));
                }
                const float textLeft = rowX + 16.0f;
                const float rightEdge = rowX + kUnselectedRowW - 16.0f;
                // Number of the song's REAL difficulty (see selected-row note).
                const Difficulty rowDiff = item.hasDifficulty(difficulty_) ? difficulty_ : item.defaultDifficulty();
                const std::string number = intText(item.displayRanking(rowDiff));
                const float numberW = measureText(renderer, number, 28.0f);
                text(renderer, number, rightEdge, yc, 28.0f, Color::white(), TextAlign::Right, TextVAlign::Middle);
                text(renderer, item.title, textLeft, yc, 20.0f, Color::white(), TextAlign::Left, TextVAlign::Middle,
                    std::max(20.0f, rightEdge - numberW - 10.0f - textLeft));
            }
        }

        renderer.popOpacity();
        renderer.popTransform();
        renderer.popClip();
    }

    // =======================================================================
    // Top chrome: return button, sort/settings bar, player bar
    // =======================================================================
    {
        renderer.pushOpacity(topA);

        // ---- return button: black block + 5px white hard edge on the right ----
        {
            const bool hovered = hoverControl_ == static_cast<int>(detail::Control::Back) ||
                                 pressControl_ == static_cast<int>(detail::Control::Back);
            renderer.fillSkewedRect(Rect{L.backBox.x + 5.0f, L.backBox.y, L.backBox.w, L.backBox.h}, kSkew,
                Color::white());
            renderer.fillSkewedRect(L.backBox, kSkew, hovered ? Color::hex(0x101010) : Color::hex(0x000000));
            const Vec2 c{L.backBox.x + L.backBox.w * 0.5f, L.backBox.y + L.backBox.h * 0.5f}; // (35, 30)
            const float tipX = c.x - 14.0f;
            const float thick = 2.3f;
            renderer.drawLine(Vec2{tipX, c.y}, Vec2{c.x + 14.0f, c.y}, thick, Color::white(), true);
            renderer.drawLine(Vec2{tipX, c.y}, Vec2{c.x - 5.0f, c.y - 8.0f}, thick, Color::white(), true);
            renderer.drawLine(Vec2{tipX, c.y}, Vec2{c.x - 5.0f, c.y + 8.0f}, thick, Color::white(), true);
        }

        // ---- sort / settings bar ----
        {
            const Rect& sb = L.sortBarBox;
            const float cy = sb.y + sb.h * 0.5f;
            renderer.fillSkewedRect(sb, kSkew, Color::hex(0x000000, 0.85f));

            const bool sortHot = hoverControl_ == static_cast<int>(detail::Control::Sort) ||
                                 pressControl_ == static_cast<int>(detail::Control::Sort);
            const bool settingsHot = hoverControl_ == static_cast<int>(detail::Control::Settings) ||
                                     pressControl_ == static_cast<int>(detail::Control::Settings);

            const std::string label = "排序方式";
            const float labelSize = 10.0f;
            const float labelSpacing = 1.6f;
            const float labelW = measureText(renderer, label, labelSize, FontWeight::Regular, labelSpacing);
            text(renderer, label, sb.x + 16.0f, cy, labelSize, Color::white(0.90f), TextAlign::Left,
                TextVAlign::Middle, 0.0f, FontWeight::Regular, labelSpacing);

            const std::string mode = sortModeLabel(sortMode_);
            const float modeSize = 16.0f;
            const float modeW = measureText(renderer, mode, modeSize);
            const float modeX = sb.x + 16.0f + labelW + 10.0f;
            text(renderer, mode, modeX, cy, modeSize, Color::white(), TextAlign::Left, TextVAlign::Middle);

            // Sort icon: three horizontal lines of different lengths.
            const Vec2 sortIcon{modeX + modeW + 16.0f, cy};
            const Color iconColor = Color::white(sortHot ? 1.0f : 0.90f);
            renderer.drawLine(Vec2{sortIcon.x - 7.0f, sortIcon.y - 4.6f}, Vec2{sortIcon.x + 7.0f, sortIcon.y - 4.6f},
                1.8f, iconColor, true);
            renderer.drawLine(Vec2{sortIcon.x - 7.0f, sortIcon.y}, Vec2{sortIcon.x + 2.0f, sortIcon.y}, 1.8f,
                iconColor, true);
            renderer.drawLine(Vec2{sortIcon.x - 7.0f, sortIcon.y + 4.6f}, Vec2{sortIcon.x + 5.0f, sortIcon.y + 4.6f},
                1.8f, iconColor, true);

            // Settings: "设置" + sliders icon (three lines with round knobs).
            const Color settingsColor = Color::white(settingsHot ? 1.0f : 0.92f);
            text(renderer, "设置", sb.x + sb.w - 42.0f, cy, 16.0f, settingsColor, TextAlign::Right,
                TextVAlign::Middle);
            const Vec2 slider{sb.x + sb.w - 24.0f, cy};
            for (int k = -1; k <= 1; ++k) {
                const float ly = slider.y + static_cast<float>(k) * 5.0f;
                renderer.drawLine(Vec2{slider.x - 8.0f, ly}, Vec2{slider.x + 8.0f, ly}, 1.7f, settingsColor, true);
            }
            renderer.fillCircle(Vec2{slider.x - 3.0f, slider.y - 5.0f}, 2.3f, settingsColor);
            renderer.fillCircle(Vec2{slider.x + 3.5f, slider.y}, 2.3f, settingsColor);
            renderer.fillCircle(Vec2{slider.x - 4.0f, slider.y + 5.0f}, 2.3f, settingsColor);
        }

        // ---- player bar: black block + avatar + name + white rks tag ----
        {
            const Rect& pb = L.playerBar;
            if (pb.w > 2.0f) {
                renderer.fillSkewedRect(pb, kSkew, Color::hex(0x000000));

                // Avatar: upright image clipped to the slanted box; two implied
                // black side wedges come from the slanted clip (the image is
                // upright in the middle and cut diagonally at both sides).
                if (avatarTex_.valid()) {
                    SkewImageOptions options;
                    options.fit = ImageFit::Cover;
                    renderer.drawSkewedImage(avatarTex_, L.avatarBox, kSkew, options);
                } else {
                    renderer.fillSkewedRect(L.avatarBox, kSkew, Color::hex(0x20242C));
                    text(renderer, firstCodepoint(playerName_),
                        L.avatarBox.x + L.avatarBox.w * 0.5f, 35.0f, 18.0f, Color::white(), TextAlign::Center,
                        TextVAlign::Middle, 0.0f, FontWeight::SemiBold);
                }

                if (L.nameAlpha > 0.01f && L.nameMaxW > 2.0f) {
                    renderer.pushClip(Rect{L.nameLeft, 10.0f, L.nameMaxW + 1.0f, 50.0f});
                    renderer.pushOpacity(L.nameAlpha);
                    text(renderer, playerName_, L.nameLeft, 35.0f, 21.0f, Color::white(), TextAlign::Left,
                        TextVAlign::Middle);
                    renderer.popOpacity();
                    renderer.popClip();
                }

                // rks tag: white block, black text, bottom-aligned in the bar.
                renderer.fillSkewedRect(L.rksBox, kSkew, Color::white());
                text(renderer, rks_, L.rksCx, L.rksCy, 14.0f, Color::hex(0x101010), TextAlign::Center,
                    TextVAlign::Middle, L.rksBox.w - 8.0f);
            }
        }

        renderer.popOpacity();
    }

    // =======================================================================
    // Bottom detail bar + start button
    // =======================================================================
    if (song != nullptr) {
        renderer.pushTransform(0.0f, bottomDY, 1.0f);
        renderer.pushOpacity(groupA);

        const Rect& bar = L.detailBar;
        renderer.fillSkewedRect(bar, kSkew, Color::hex(0x000000, 0.3333f));

        // White difficulty block container.
        renderer.fillSkewedRect(L.whiteContainer, kSkew, Color::white());

        // Effective difficulty of the selected song: the current selection when
        // that song really ships it, else the song's own real difficulty.
        const Difficulty songDiff = song->hasDifficulty(difficulty_) ? difficulty_ : song->defaultDifficulty();

        // Difficulty cells: highlight amounts handle the 0.3s fade-out of the
        // old cell + 0.3s fade-in of the new one. List numbers, the selected
        // row's block, the icons and the score always reflect the song's real
        // difficulty immediately; only this highlight animates.
        float highlight[kDifficultyCount] = {0.0f, 0.0f, 0.0f, 0.0f};
        if (diffAnimActive_) {
            const float elapsed = time_ - diffAnimStart_;
            if (elapsed < kDiffAnimSeconds) {
                const float u = clamp01(elapsed / kDiffAnimSeconds);
                if (song->hasDifficulty(diffAnimFrom_)) highlight[difficultyIndex(diffAnimFrom_)] = 1.0f - u;
            } else {
                const float u = clamp01((elapsed - kDiffAnimSeconds) / kDiffAnimSeconds);
                if (song->hasDifficulty(diffAnimTo_)) highlight[difficultyIndex(diffAnimTo_)] = u;
            }
        } else {
            highlight[difficultyIndex(songDiff)] = 1.0f;
        }

        for (int d = 0; d < kDifficultyCount; ++d) {
            if (!L.available[static_cast<std::size_t>(d)]) continue; // only the song's real difficulty
            const Difficulty diff = difficultyFromIndex(d);
            const Rect& cell = L.diffCells[static_cast<std::size_t>(d)];
            if (cell.w <= 0.0f) continue;
            float hAmount = highlight[d];
            const bool hovered = hoverControl_ == static_cast<int>(detail::Control::DiffCell) && hoverIndex_ == d;
            if (hovered && hAmount <= 0.001f) hAmount = 0.0f;

            const float cellH = kDetailBarH + 13.2f * hAmount; // 100% -> 120%
            const float cellY = bar.y - 6.6f * hAmount;
            Color fill = Color::mix(Color::white(), difficultyColor(diff), hAmount);
            if (hovered && hAmount <= 0.001f) fill = Color::hex(0xE9E9E9);
            renderer.fillSkewedRect(Rect{cell.x, cellY, cell.w, cellH}, kSkew, fill);

            const Color ink = Color::mix(Color::hex(0x101010), Color::white(), hAmount);
            const float ccx = cell.x + cell.w * 0.5f;
            text(renderer, intText(song->displayRanking(diff)), ccx, bar.y + 24.0f, 26.0f, ink, TextAlign::Center,
                TextVAlign::Middle, cell.w - 8.0f);
            text(renderer, difficultyLabel(diff), ccx, bar.y + 46.0f, 11.0f, ink, TextAlign::Center,
                TextVAlign::Middle);
        }

        // Score + accuracy + NEW.
        {
            const DifficultyRecord rec = records_.get(song->id, songDiff);
            const std::string scoreText = rec.played ? Records::formatScore(rec.score) : std::string("0000000");
            const std::string accText = rec.played ? Records::formatAccuracy(rec.accuracy) : std::string("00.00%");
            const float scoreSize = 38.0f;
            const float accSize = 13.0f;
            const float scoreW = measureText(renderer, scoreText, scoreSize);
            const float accW = measureText(renderer, accText, accSize);
            const float gap = 10.0f;
            const float total = scoreW + gap + accW;
            const float sx = L.scoreCenterX - total * 0.5f;
            text(renderer, scoreText, sx, L.scoreY, scoreSize, Color::white(), TextAlign::Left, TextVAlign::Middle);
            text(renderer, accText, sx + scoreW + gap, L.accY, accSize, Color::hex(0x999999), TextAlign::Left,
                TextVAlign::Middle);

            if (!rec.played) {
                const float nx = sx + total + 16.0f;
                const std::string label = "NEW";
                const float size = 15.0f;
                // Soft grey glow: a few low-alpha copies around the text.
                const Color glow = Color::hex(0x999999, 0.22f);
                static constexpr float kGlowOffsets[8][2] = {
                    {-2.5f, 0.0f}, {2.5f, 0.0f}, {0.0f, -2.5f}, {0.0f, 2.5f},
                    {-1.8f, -1.8f}, {1.8f, -1.8f}, {-1.8f, 1.8f}, {1.8f, 1.8f},
                };
                for (const auto& off : kGlowOffsets) {
                    text(renderer, label, nx + off[0], L.newY + off[1], size, glow, TextAlign::Left,
                        TextVAlign::Middle);
                }
                text(renderer, label, nx, L.newY, size, Color::hex(0x999999), TextAlign::Left, TextVAlign::Middle);
            }
        }

        // Start button: near-white slanted block, hollow black play triangle +
        // "开始" label. Disabled when the selected package has no readable chart.
        {
            const Rect& sb = L.startBox;
            const bool playable = song->playable;
            const bool hovered = hoverControl_ == static_cast<int>(detail::Control::Start);
            const bool pressed = pressControl_ == static_cast<int>(detail::Control::Start) && mouseDown_;
            Color fill = playable ? Color::hex(0xE7E7E7) : Color::hex(0xA6A6A6);
            if (playable) {
                if (pressed) {
                    fill = Color::hex(0xD2D2D2);
                } else if (hovered) {
                    fill = Color::hex(0xF4F4F4);
                }
            }
            renderer.fillSkewedRect(sb, kSkew, fill);
            const Color ink = playable ? Color::hex(0x141416) : Color::hex(0x606060);
            const float cx = sb.x + sb.w * 0.5f;
            const float cy = sb.y + sb.h * 0.5f;
            const std::string label = "开始";
            const float labelSize = 17.0f;
            const float labelW = measureText(renderer, label, labelSize);
            const float triW = 17.0f;
            const float triH = 22.0f;
            const float gap = 7.0f;
            const float total = triW + gap + labelW;
            const float x0 = cx - total * 0.5f;
            const float thick = 2.6f;
            renderer.drawLine(Vec2{x0, cy - triH * 0.5f}, Vec2{x0, cy + triH * 0.5f}, thick, ink, true);
            renderer.drawLine(Vec2{x0, cy + triH * 0.5f}, Vec2{x0 + triW, cy}, thick, ink, true);
            renderer.drawLine(Vec2{x0 + triW, cy}, Vec2{x0, cy - triH * 0.5f}, thick, ink, true);
            text(renderer, label, x0 + triW + gap, cy, labelSize, ink, TextAlign::Left, TextVAlign::Middle);
        }

        renderer.popOpacity();
        renderer.popTransform();
    }

    // =======================================================================
    // Start transition: a huge black slanted sheet sweeping in from the right,
    // accelerating then settling to cover the whole screen. Play is emitted by
    // update() when the 2s timeline finishes; the sheet stays fully covering.
    // =======================================================================
    if (transitionActive_) {
        const float p = static_cast<float>(startTransitionProgress());
        const float eased = cubicBezierEase(0.52f, 0.28f, 0.04f, 0.98f, p);
        const float sheetH = h + 40.0f;
        const float sheetW = w + 2.0f * s * h + 120.0f;
        const float travel = w + s * sheetH + 100.0f;
        const float sheetX = w + s * sheetH * 0.5f - eased * travel;
        renderer.fillSkewedRect(Rect{sheetX, -20.0f, sheetW, sheetH}, kSkew, Color::black());
    }

    // =======================================================================
    // Intro: full-screen black curtain fading out (0.6s hold + 0.5s linear fade).
    // =======================================================================
    if (overlayA > 0.001f) {
        renderer.fillRect(Rect{0.0f, 0.0f, w, h}, Color::black(clamp01(overlayA)));
    }
}

} // namespace rb::phigros
