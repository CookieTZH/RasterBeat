// Play page: blurred-cover stage, Phigros-style HUD, judge lines, notes,
// hold bodies, hit effects, pause overlay and result overlay.
//
// Rendering uses `playVisualTime_` (raw audio clock anchored + a short
// display-only interpolation). Every judgement, the result trigger and all
// GameSession calls use the raw AudioEngine::songTime() value in App.cpp.
// The HUD number/score/progress animation here is purely cosmetic.

#include "app/App.hpp"
#include "app/PathUtil.hpp"
#include "core/Motion.hpp"
#include "game/NoteGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rb::app {
namespace {

using ui::ButtonOptions;
using ui::ButtonVariant;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

float easeOutCubic(float t) {
    t = clamp01(t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

Color noteColor(NoteType type) {
    switch (type) {
        case NoteType::Tap: return Color::hex(0x5AD2FF);
        case NoteType::Drag: return Color::hex(0xFFE066);
        case NoteType::Hold: return Color::hex(0x44E8B8);
        case NoteType::Flick: return Color::hex(0xFF6A9C);
    }
    return Color::white();
}

Color judgementColor(Judgement judgement) {
    switch (judgement) {
        case Judgement::Perfect: return Color::hex(0xFFE082);
        case Judgement::Good: return Color::hex(0x74C8FF);
        case Judgement::Bad: return Color::hex(0xA8AFBF);
        case Judgement::Miss: return Color::hex(0xFF6B78);
    }
    return Color::white();
}

Color brighten(Color color, float amount) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    return {color.r + (1.0f - color.r) * amount, color.g + (1.0f - color.g) * amount,
        color.b + (1.0f - color.b) * amount, color.a};
}

Color shade(Color color, float amount) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    const float k = 1.0f - amount;
    return {color.r * k, color.g * k, color.b * k, color.a};
}

std::string formatScore(int score) {
    score = std::clamp(score, 0, 1000000);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%07d", score);
    return buffer;
}

} // namespace

// ===========================================================================
// Play page: stage + HUD + overlays
// ===========================================================================

void App::drawPlay(double now) {
    if (local_.partner) { drawLocalPlayer(false); return; }
    if (!playSession_) return;
    drawStage(now, *playSession_);
    drawHud(now);
    if (overlay_ == Overlay::Pause) {
        drawPauseDialog(now);
    } else if (overlay_ == Overlay::Result) {
        drawResultDialog(now);
    }
    if (duel_) drawDuelStatus();
}

void App::drawStage(double /*now*/, const GameSession& session) {
    if (!playChart_) return;
    const Chart& chart = *playChart_;
    const double t = playVisualTime_;
    const Rect stage = stageRect();
    const float stageW = stage.w;
    const float stageH = stage.h;
    const float W = winW_;
    const float H = winH_;

    // ---- backdrop: blurred cover + darkening + top/bottom shade -------------
    renderer_.fillRect({0.0f, 0.0f, W, H}, Color::hex(0x06070C));
    Texture* backdrop = texture(playCoverPath_, true);
    if (backdrop != nullptr && backdrop->valid()) {
        ImageOptions options;
        options.fit = ImageFit::Cover;
        options.tint = Color::white(0.66f);
        renderer_.drawImage(*backdrop, {0.0f, 0.0f, W, H}, options);
    } else {
        renderer_.fillCircle({W * 0.5f, H * 0.46f}, 430.0f, withAlpha(playAccent_, 0.07f));
        renderer_.fillCircle({W * 0.5f, H * 0.46f}, 260.0f, withAlpha(playAccent_, 0.08f));
    }
    renderer_.fillRect({0.0f, 0.0f, W, H}, Color::hex(0x04050A, 0.42f));
    renderer_.fillRoundRect({0.0f, 0.0f, W, 150.0f}, 0.0f, Color::hex(0x000000, 0.46f), Color::hex(0x000000, 0.0f));
    renderer_.fillRoundRect({0.0f, H - 170.0f, W, 170.0f}, 0.0f, Color::hex(0x000000, 0.0f),
        Color::hex(0x000000, 0.5f));

    // Subtle stage frame so the 16:9 playfield reads as a separate layer.
    renderer_.strokeRoundRect(stage, 0.0f, Color::white(0.05f), 1.0f);

    const std::vector<NoteRuntimeState>& states = session.states();
    const auto& records = session.records();

    // ---- optional community resource-pack skin ------------------------------
    // A selected pack replaces the Tap/Drag/Flick note art and the Perfect/Good
    // hit effect (hit_fx atlas frames). Hold keeps the built-in bar (atlas
    // scanning is out of scope) and any missing/failed texture falls back to the
    // built-in Fluent drawing. Judgement, input and timing are untouched.
    const respack::ResourcePack* pack = activePack();
    Texture* packNoteTex[3] = {nullptr, nullptr, nullptr};
    float packNoteAspect[3] = {0.0f, 0.0f, 0.0f};
    Texture* packHitFx = nullptr;
    const respack::RenderConfig* packCfg = nullptr;
    if (pack != nullptr) {
        const char* noteKeys[3] = {"click", "drag", "flick"};
        for (int k = 0; k < 3; ++k) {
            const respack::PackTexture* entry = pack->texture(noteKeys[k]);
            if (entry == nullptr) continue;
            Texture* tex = packTexture(*pack, noteKeys[k]);
            // Prefer the real loaded texture dimensions. Packs dropped into the
            // user respacks/ folder have no presets.json, so their declared
            // width/height is 0 until measured; relying on the manifest would
            // silently disable note art for every user-installed pack.
            float aspect = respack::noteAspectRatio(*entry);
            if (tex != nullptr && tex->width() > 0 && tex->height() > 0) {
                aspect = static_cast<float>(tex->width()) / static_cast<float>(tex->height());
            }
            if (tex != nullptr && aspect > 0.05f) {
                packNoteTex[k] = tex;
                packNoteAspect[k] = aspect;
            }
        }
        if (pack->texture("hit_fx") != nullptr) {
            packHitFx = packTexture(*pack, "hit_fx");
            if (packHitFx != nullptr) packCfg = &pack->config;
        }
    }

    // ---- judge lines + notes (clipped to the 16:9 stage) ---------------------
    renderer_.pushClip(stage);
    for (std::size_t li = 0; li < chart.lines.size(); ++li) {
        const JudgeLine& line = chart.lines[li];
        const LineState ls = line.stateAt(t);
        const float lineAlpha = clamp01(static_cast<float>(ls.alpha));
        if (lineAlpha <= 0.01f) continue;
        const float cx = stage.x + (0.5f + static_cast<float>(ls.x)) * stageW;
        const float cy = stage.y + (0.5f - static_cast<float>(ls.y)) * stageH;
        const float theta = degToRad(static_cast<float>(ls.rotation));
        const float dx = std::cos(theta);
        const float dy = std::sin(theta);
        const float half = stageW * 0.55f;
        const Vec2 a{cx - dx * half, cy - dy * half};
        const Vec2 b{cx + dx * half, cy + dy * half};
        const Color glowColor = Color::hex(0x9FDFFF);
        renderer_.drawLine(a, b, 22.0f, withAlpha(glowColor, 0.10f * lineAlpha), true);
        renderer_.drawLine(a, b, 13.0f, withAlpha(glowColor, 0.22f * lineAlpha), true);
        renderer_.drawLine(a, b, 6.0f, withAlpha(Color::hex(0xEAF7FF), 0.94f * lineAlpha), true);
        renderer_.drawLine(a, b, 2.4f, withAlpha(Color::white(), 0.95f * lineAlpha), true);
    }

    for (std::size_t ni = 0; ni < chart.notes.size(); ++ni) {
        const Note& note = chart.notes[ni];
        // Shared pure geometry with GameSession's pointer hit test: the note
        // position depends only on chart data (floorPosition, floorAt(),
        // note.speed) and the line's state at `t`; the player's scroll speed
        // setting is intentionally not part of it (Phigros lines control speed).
        const rb::NoteGeometry geo = rb::noteGeometryAt(chart, static_cast<int>(ni), t);
        if (!geo.valid) continue;
        // RPE/Phira alpha semantics: 0..1 alpha only fades the judge line and
        // its notes keep rendering (charts commonly hide a line while its notes
        // stay visible); a negative alpha means "hide the line and every note
        // on it", so those notes are skipped here. The line drawing above is
        // gated separately by lineAlpha.
        if (geo.lineHidesNote) continue;

        float alpha = clamp01(static_cast<float>(note.alpha));
        bool headVisible = true;
        bool bodyVisible = true;
        if (note.fake) {
            alpha *= 0.52f;
            if (t > note.time + 0.10) {
                const float f = 1.0f - clamp01(static_cast<float>((t - note.time - 0.10) / 0.25));
                alpha *= f;
                if (alpha <= 0.01f) continue;
            }
        } else {
            const NoteRuntimeState& st = (ni < states.size()) ? states[ni] : NoteRuntimeState{};
            if (note.isHold()) {
                if (st.tailJudged) {
                    const float f = 1.0f - clamp01(static_cast<float>((t - st.tailJudgedAt) / 0.16));
                    alpha *= f;
                } else if (st.headJudged && !st.holding) {
                    const float f = 1.0f - clamp01(static_cast<float>((t - st.headJudgedAt) / 0.18));
                    alpha *= f;
                } else if (st.headJudged && st.holding) {
                    // Body stays visible (and is consumed at the line); only the head fades.
                    const float hf = 1.0f - clamp01(static_cast<float>((t - st.headJudgedAt) / 0.12));
                    headVisible = hf > 0.01f;
                    bodyVisible = true;
                    if (headVisible) {
                        // draw body at full alpha, head at its own alpha
                    }
                }
            } else if (st.headJudged) {
                alpha *= 1.0f - clamp01(static_cast<float>((t - st.headJudgedAt) / 0.16));
            }
        }
        if (alpha <= 0.01f && !(note.isHold() && bodyVisible)) continue;

        const bool above = geo.above;
        const float vHead = static_cast<float>(geo.vHead) * stageH;
        const float vTail = static_cast<float>(geo.vTail) * stageH;
        const float localCull = stageH * 1.55f;
        if (std::min(vHead, vTail) > localCull || std::max(vHead, vTail) < -localCull) continue;

        const float cx = stage.x + static_cast<float>(geo.cx) * stageH;
        const float cy = stage.y + static_cast<float>(geo.cy) * stageH;
        const float theta = std::atan2(static_cast<float>(geo.sinTheta), static_cast<float>(geo.cosTheta));
        const float ct = static_cast<float>(geo.cosTheta);
        const float stn = static_cast<float>(geo.sinTheta);
        const float u = static_cast<float>(geo.u) * stageH;
        auto map = [&](float uu, float vv, float& ox, float& oy) {
            ox = cx + uu * ct + vv * stn;
            oy = cy + uu * stn - vv * ct;
        };

        const Color color = noteColor(note.type);
        const float noteW = static_cast<float>(geo.headWidth) * stageH;
        const float headH = static_cast<float>(geo.headHeight) * stageH;
        // Resource-pack note art applies to Tap/Drag/Flick only; Hold always uses
        // the built-in bar (its atlas frames are not scanned by the app layer).
        const int packIdx = note.type == NoteType::Tap ? 0 : note.type == NoteType::Drag ? 1 : note.type == NoteType::Flick ? 2 : -1;
        const bool usePackNote = packIdx >= 0 && packNoteTex[packIdx] != nullptr;

        auto drawBar = [&](float uu, float vv, float width, float height, float a, float glow) {
            if (a <= 0.01f) return;
            float px = 0.0f;
            float py = 0.0f;
            map(uu, vv, px, py);
            RoundRectStyle style;
            style.fill = withAlpha(brighten(color, 0.30f), a);
            style.fillBottom = withAlpha(shade(color, 0.10f), a);
            style.radius = height * 0.5f;
            style.stroke = withAlpha(Color::white(), 0.55f * a);
            style.strokeWidth = 1.2f;
            style.rotation = theta;
            if (glow > 0.0f) {
                style.shadow.enabled = true;
                style.shadow.color = withAlpha(color, 0.55f * a * glow);
                style.shadow.blur = 13.0f;
                style.shadow.spread = 1.2f;
                style.shadow.offsetY = 0.0f;
            }
            renderer_.drawRoundRect({px - width * 0.5f, py - height * 0.5f, width, height}, style);
        };

        // ---- hold body -------------------------------------------------------
        if (note.isHold() && bodyVisible) {
            float hx = 0.0f;
            float hy = 0.0f;
            float tx = 0.0f;
            float ty = 0.0f;
            map(u, vHead, hx, hy);
            map(u, vTail, tx, ty);
            const float bodyW = noteW * 0.72f;
            const float bodyAlpha = alpha * (note.fake ? 0.7f : 1.0f);
            renderer_.drawLine({hx, hy}, {tx, ty}, bodyW * 1.5f, withAlpha(color, 0.13f * bodyAlpha), true);
            renderer_.drawLine({hx, hy}, {tx, ty}, bodyW, withAlpha(color, 0.80f * bodyAlpha), true);
            renderer_.drawLine({hx, hy}, {tx, ty}, bodyW * 0.36f, withAlpha(brighten(color, 0.55f), 0.72f * bodyAlpha),
                true);
        }

        // ---- flick chevron (drawn under the bar, pointing away from the line) --
        if (note.type == NoteType::Flick && headVisible && !usePackNote) {
            const float dir = above ? 1.0f : -1.0f;
            float p1x = 0.0f, p1y = 0.0f, p2x = 0.0f, p2y = 0.0f, p3x = 0.0f, p3y = 0.0f;
            map(u - noteW * 0.26f, vHead + dir * 9.0f, p1x, p1y);
            map(u, vHead + dir * 25.0f, p2x, p2y);
            map(u + noteW * 0.26f, vHead + dir * 9.0f, p3x, p3y);
            renderer_.drawLine({p1x, p1y}, {p2x, p2y}, 7.0f, withAlpha(color, 0.28f * alpha), true);
            renderer_.drawLine({p2x, p2y}, {p3x, p3y}, 7.0f, withAlpha(color, 0.28f * alpha), true);
            renderer_.drawLine({p1x, p1y}, {p2x, p2y}, 3.2f, withAlpha(Color::white(), 0.92f * alpha), true);
            renderer_.drawLine({p2x, p2y}, {p3x, p3y}, 3.2f, withAlpha(Color::white(), 0.92f * alpha), true);
        }

        // ---- head bar / pack note art ----------------------------------------
        if (headVisible) {
            if (usePackNote) {
                // Community skin: draw the pack's own note texture at the note
                // position, rotated with the judge line. The target width matches
                // the built-in note width; the height follows the texture's own
                // aspect ratio (long-strip packs stay bars, square-canvas packs
                // stay square instead of collapsing to a line).
                float px = 0.0f;
                float py = 0.0f;
                map(u, vHead, px, py);
                const float imgW = noteW * 1.04f;
                const float imgH = std::clamp(imgW / packNoteAspect[packIdx], 6.0f, 0.24f * stageW);
                ImageOptions io;
                io.radius = 0.0f;
                io.rotation = theta;
                io.tint = Color::white(alpha);
                io.fit = ImageFit::Stretch;
                renderer_.drawImage(*packNoteTex[packIdx], {px - imgW * 0.5f, py - imgH * 0.5f, imgW, imgH}, io);
            } else {
                drawBar(u, vHead, noteW, headH, alpha, 1.0f);
                if (note.type == NoteType::Drag) {
                    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
                    map(u - noteW * 0.33f, vHead, ax, ay);
                    map(u + noteW * 0.33f, vHead, bx, by);
                    renderer_.drawLine({ax, ay}, {bx, by}, 2.6f, withAlpha(Color::white(), 0.7f * alpha), true);
                } else if (note.type == NoteType::Tap || note.type == NoteType::Flick) {
                    // Small specular highlight on top of the bar.
                    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
                    map(u - noteW * 0.30f, vHead + (above ? 1.0f : -1.0f) * headH * 0.16f, ax, ay);
                    map(u + noteW * 0.22f, vHead + (above ? 1.0f : -1.0f) * headH * 0.16f, bx, by);
                    renderer_.drawLine({ax, ay}, {bx, by}, 2.0f, withAlpha(Color::white(), 0.42f * alpha), true);
                }
            }
        }

        // ---- hold tail cap ---------------------------------------------------
        if (note.isHold() && bodyVisible && !note.fake) {
            drawBar(u, vTail, noteW * 0.74f, headH * 0.72f, alpha * 0.92f, 0.6f);
        }
    }
    // Keep the stage clip active while drawing hit effects below so effects
    // near the stage edge do not bleed into the HUD or letterbox area.

    // ---- hit effects from the GameSession record stream ---------------------
    // Each record carries judgement time and the note index; the effect is
    // anchored at the note's position on its judge line at the note's hit time.
    // With a resource pack: Perfect/Good play the pack's hit_fx atlas frames
    // (duration / scale / rotation / hideParticles from info.yml) and the pack's
    // judgement colours drive the optional particle burst; Bad/Miss keep the
    // built-in ring. Without a pack (or on any missing texture) the built-in
    // ring + particle effect is used unchanged.
    const bool hasPackFx = packHitFx != nullptr && packCfg != nullptr;
    const double maxFxLifetime =
        hasPackFx ? std::max(0.42, static_cast<double>(packCfg->hitFxDuration)) + 0.02 : 0.42;
    for (auto it = records.rbegin(); it != records.rend(); ++it) {
        const double age = t - it->time;
        if (age < 0.0) continue;
        if (age >= maxFxLifetime) break;
        if (it->noteIndex < 0 || it->noteIndex >= static_cast<int>(chart.notes.size())) continue;
        const Note& note = chart.notes[static_cast<std::size_t>(it->noteIndex)];
        if (note.lineIndex < 0 || note.lineIndex >= static_cast<int>(chart.lines.size())) continue;
        const JudgeLine& line = chart.lines[static_cast<std::size_t>(note.lineIndex)];
        const double posTime = it->tail ? note.endTime() : note.time;
        const LineState ls = line.stateAt(posTime);
        // Hit effects belong to the judgement, not to the line's visibility:
        // they stay visible even while the judge line itself is faded out.
        const float cx = stage.x + (0.5f + static_cast<float>(ls.x)) * stageW;
        const float cy = stage.y + (0.5f - static_cast<float>(ls.y)) * stageH;
        const float theta = degToRad(static_cast<float>(ls.rotation));
        const float u = static_cast<float>(note.positionX * kPgrWidth * stageW);
        const float sx = cx + u * std::cos(theta);
        const float sy = cy + u * std::sin(theta);

        const float elapsed = static_cast<float>(age);
        const bool hitLike = it->judgement == Judgement::Perfect || it->judgement == Judgement::Good;
        if (hasPackFx && hitLike && !respack::hitFxFinished(*packCfg, elapsed)) {
            // ---- resource-pack hit_fx atlas frame -----------------------------
            const int frame = respack::hitFxFrameAt(*packCfg, elapsed);
            const respack::UvRect uv = respack::hitFxFrameUv(*packCfg, packHitFx->width(), packHitFx->height(), frame);
            const float remaining = std::max(0.0f, packCfg->hitFxDuration - elapsed);
            const float alpha = std::clamp(remaining / 0.12f, 0.0f, 1.0f);
            const float baseSize = 0.20f * stageW * std::max(0.3f, packCfg->hitFxScale) * (it->tail ? 1.22f : 1.0f);
            ImageOptions io;
            io.radius = 0.0f;
            io.rotation = packCfg->hitFxRotate ? (elapsed * 2.6f) : 0.0f;
            io.tint = Color::white(alpha);
            io.fit = ImageFit::Stretch;
            io.source = {uv.u0, uv.v0, uv.u1 - uv.u0, uv.v1 - uv.v0};
            renderer_.drawImage(*packHitFx, {sx - baseSize * 0.5f, sy - baseSize * 0.5f, baseSize, baseSize}, io);

            if (!packCfg->hideParticles) {
                float rgb[3] = {1.0f, 1.0f, 1.0f};
                respack::colorToRgb(
                    it->judgement == Judgement::Perfect ? packCfg->colorPerfect : packCfg->colorGood, rgb);
                const Color pc{rgb[0], rgb[1], rgb[2], 1.0f};
                const float p = clamp01(elapsed / 0.42f);
                const float e = easeOutCubic(p);
                const float fade = 1.0f - p;
                const float scale = (it->tail ? 1.28f : 1.0f) * (it->noteType == NoteType::Flick ? 1.12f : 1.0f);
                int count = it->judgement == Judgement::Perfect ? 8 : 5;
                if (it->noteType == NoteType::Flick) count += 2;
                if (it->tail) count += 2;
                const float phase = static_cast<float>((it->noteIndex * 37 + (it->tail ? 11 : 0)) % 17) * 0.21f;
                for (int k = 0; k < count; ++k) {
                    const float ang = phase + static_cast<float>(k) * (kTwoPi / static_cast<float>(count));
                    const float dist = (17.0f + 50.0f * e) * scale;
                    const float sz = std::max(0.7f, 2.8f - 1.9f * p);
                    renderer_.fillCircle({sx + std::cos(ang) * dist, sy + std::sin(ang) * dist}, sz,
                        withAlpha(pc, 0.9f * fade));
                }
            }
            continue;
        }
        // A pack is active for Perfect/Good: once its own hit effect has
        // finished, stop — otherwise the short built-in ring would play as an
        // unwanted second effect during the pack animation tail.
        if (hasPackFx && hitLike) continue;

        // ---- built-in effect (also the fallback for Bad/Miss and missing pack art)
        if (age >= 0.42) continue;
        const float p = static_cast<float>(age / 0.42);
        const float e = easeOutCubic(p);
        const float fade = 1.0f - p;
        const float scale = (it->tail ? 1.28f : 1.0f) * (it->noteType == NoteType::Flick ? 1.12f : 1.0f);
        const Color color = judgementColor(it->judgement);
        if (it->judgement != Judgement::Miss) {
            renderer_.fillCircle({sx, sy}, (24.0f + 34.0f * e) * scale, withAlpha(color, 0.12f * fade));
            renderer_.drawRing({sx, sy}, (15.0f + 46.0f * e) * scale, 3.8f - 1.8f * p,
                withAlpha(color, 0.92f * fade));
            renderer_.drawRing({sx, sy}, (8.0f + 25.0f * e) * scale, 2.6f - 1.3f * p,
                withAlpha(brighten(color, 0.45f), 0.62f * fade * fade));
            int count = 8;
            if (it->judgement == Judgement::Good) count = 5;
            else if (it->judgement == Judgement::Bad) count = 3;
            if (it->noteType == NoteType::Flick) count += 2;
            if (it->tail) count += 2;
            const float phase = static_cast<float>((it->noteIndex * 37 + (it->tail ? 11 : 0)) % 17) * 0.19f;
            for (int k = 0; k < count; ++k) {
                const float ang = phase + static_cast<float>(k) * (kTwoPi / static_cast<float>(count));
                const float dist = (17.0f + 50.0f * e) * scale;
                const float sz = std::max(0.7f, (2.8f - 1.9f * p) * (it->judgement == Judgement::Perfect ? 1.0f : 0.82f));
                renderer_.fillCircle({sx + std::cos(ang) * dist, sy + std::sin(ang) * dist}, sz,
                    withAlpha(brighten(color, 0.35f), 0.9f * fade));
            }
        } else {
            renderer_.drawRing({sx, sy}, 9.0f + 15.0f * e, 2.0f * fade, withAlpha(color, 0.42f * fade));
        }
    }
    renderer_.popClip();
}

void App::drawHud(double /*now*/) {
    if (!playChart_ || !playSession_) return;
    const float W = winW_;
    const float H = winH_;
    const Rect stage = stageRect();
    const PlayResult current = playSession_->result();
    const PlayResult& shown = playResult_ ? finalResult_ : current;

    // ---- progress bar: chart position / max(audio duration, content end) ----
    const double total = std::max(playContentEnd_, playAudioDuration_ - playOffsetSec_);
    double progress = total > 0.01 ? playVisualTime_ / total : 0.0;
    if (playResult_) progress = 1.0;
    const float prog = clamp01(static_cast<float>(progress));
    const float barX = 84.0f;
    const float barW = std::max(40.0f, W - 168.0f);
    const float barY = 14.0f;
    const float barH = 4.0f;
    renderer_.fillRoundRect({barX, barY, barW, barH}, 2.0f, Color::white(0.16f));
    if (prog > 0.001f) {
        const float fillW = std::max(barH, barW * prog);
        renderer_.fillRoundRect({barX, barY, fillW, barH}, 2.0f, brighten(playAccent_, 0.35f), playAccent_,
            GradientDirection::Horizontal);
        const float kx = barX + barW * prog;
        renderer_.fillCircle({kx, barY + barH * 0.5f}, 8.0f, withAlpha(playAccent_, 0.22f));
        renderer_.fillCircle({kx, barY + barH * 0.5f}, 4.2f, withAlpha(brighten(playAccent_, 0.55f), 0.96f));
    }

    // ---- pause button (top-left, Fluent icon button on a translucent disc) ---
    const Rect pauseRect = pauseButtonRect();
    renderer_.fillCircle({pauseRect.centerX(), pauseRect.centerY()}, 22.0f, Color::hex(0x0A0C12, 0.46f));
    renderer_.drawRing({pauseRect.centerX(), pauseRect.centerY()}, 22.0f, 1.2f, Color::white(0.16f));
    if (ui_.button("play.pause", pauseRect, "",
            ButtonOptions{.variant = ButtonVariant::IconOnly, .icon = Icon::Pause, .radius = 22.0f,
                .iconSize = 18.0f})) {
        pausePlay();
    }

    // ---- autoplay badge ------------------------------------------------------
    if (playAutoplay_) {
        const std::string label = "自动演示 · AUTO";
        const float tw = renderer_.measureText(label, TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold}).width;
        const Rect pill{pauseRect.right() + 10.0f, pauseRect.centerY() - 12.0f, tw + 26.0f, 24.0f};
        renderer_.fillRoundRect(pill, 12.0f, Color::hex(0x0A0C12, 0.52f));
        renderer_.strokeRoundRect(pill, 12.0f, withAlpha(playAccent_, 0.55f), 1.0f);
        renderer_.fillCircle({pill.x + 11.0f, pill.centerY()}, 3.0f, brighten(playAccent_, 0.3f));
        renderer_.drawText(label, pill.x + 19.0f, pill.centerY(),
            TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = brighten(playAccent_, 0.35f),
                .valign = TextVAlign::Middle});
    }

    // ---- combo (top centre, bounces on increment) ----------------------------
    const int combo = shown.combo;
    renderer_.drawText("COMBO", W * 0.5f, 24.0f,
        TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.68f),
            .align = TextAlign::Center, .letterSpacing = 2.6f, .shadow = true, .shadowColor = Color::black(0.5f),
            .shadowOffsetY = 1.5f});
    {
        float pop = 0.0f;
        const double since = clock_ - comboPopAt_;
        if (since >= 0.0 && since < 0.26) {
            pop = static_cast<float>(1.0 - since / 0.26);
            pop *= pop;
        }
        const float size = 46.0f * (1.0f + 0.24f * pop);
        const Color comboColor = combo > 0 ? Color::white(0.97f) : Color::white(0.42f);
        renderer_.drawText(std::to_string(combo), W * 0.5f, 73.0f,
            TextStyle{.size = size, .weight = FontWeight::Bold, .color = comboColor, .align = TextAlign::Center,
                .valign = TextVAlign::Middle, .shadow = true, .shadowColor = Color::black(0.55f),
                .shadowOffsetY = 3.0f});
    }

    // ---- score (top right, 7 digits with leading zeros) ----------------------
    int score = playResult_ ? finalResult_.score : static_cast<int>(std::lround(displayedScore_));
    score = std::clamp(score, 0, 1000000);
    renderer_.drawText("SCORE", W - 28.0f, 24.0f,
        TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.68f),
            .align = TextAlign::Right, .letterSpacing = 2.6f, .shadow = true, .shadowColor = Color::black(0.5f),
            .shadowOffsetY = 1.5f});
    renderer_.drawText(formatScore(score), W - 28.0f, 73.0f,
        TextStyle{.size = 34.0f, .weight = FontWeight::Bold, .color = Color::white(0.97f),
            .align = TextAlign::Right, .valign = TextVAlign::Middle, .letterSpacing = 1.2f, .shadow = true,
            .shadowColor = Color::black(0.55f), .shadowOffsetY = 3.0f});

    // ---- small song caption (bottom-left) ------------------------------------
    {
        std::string caption = playTitle_;
        if (!playArtist_.empty()) caption += "  ·  " + playArtist_;
        renderer_.drawText(caption, 24.0f, H - 26.0f,
            TextStyle{.size = 11.0f, .color = Color::white(0.46f), .valign = TextVAlign::Middle,
                .maxWidth = W * 0.5f, .shadow = true, .shadowColor = Color::black(0.5f), .shadowOffsetY = 1.0f});
    }
}

// ===========================================================================
// Pause overlay
// ===========================================================================

void App::drawPauseDialog(double /*now*/) {
    const float W = winW_;
    const float H = winH_;
    const float dlgW = 440.0f;
    const float dlgH = 334.0f;
    const Rect dlg{std::round((W - dlgW) * 0.5f), std::round((H - dlgH) * 0.5f), dlgW, dlgH};

    // Snapshot what the dialog body needs: button handlers below may change the
    // play state (resume / restart / exit) while the dialog is still being drawn.
    const std::string title = playTitle_;
    std::string sub = playArtist_;
    if (!playLevel_.empty()) sub += (sub.empty() ? "" : " · ") + playLevel_;
    if (playAutoplay_) sub += (sub.empty() ? "" : " · ") + std::string("自动演示");
    const Color accent = playAccent_;
    // Pause / result return label follows where the round was launched from.
    const bool returnToSelect = (playReturn_ == PlayReturn::SongSelect);
    const std::string exitLabel = returnToSelect ? "返回选歌" : "返回谱面库";

    ui::DialogOptions options;
    options.radius = 18.0f;
    options.dismissOnScrimClick = false;
    options.dismissOnEscape = true;
    options.appearScaleFrom = 0.94f;
    options.appearOffsetY = 8.0f;
    options.drawShadow = true;

    const bool closeReq = ui_.dialog("play.pause.dialog", dlg, [&] {
        const float cx = dlg.centerX();
        renderer_.fillCircle({cx, dlg.y + 58.0f}, 27.0f, withAlpha(accent, 0.16f));
        renderer_.drawRing({cx, dlg.y + 58.0f}, 27.0f, 1.2f, withAlpha(accent, 0.42f));
        renderer_.drawIcon(Icon::Pause, cx, dlg.y + 58.0f, 24.0f, brighten(accent, 0.25f));

        renderer_.drawText("已暂停", cx, dlg.y + 94.0f,
            TextStyle{.size = 22.0f, .weight = FontWeight::Bold, .color = Color::white(0.97f),
                .align = TextAlign::Center});
        renderer_.drawText(title, cx, dlg.y + 130.0f,
            TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.90f),
                .align = TextAlign::Center, .maxWidth = dlg.w - 72.0f});
        renderer_.drawText(sub, cx, dlg.y + 152.0f,
            TextStyle{.size = 12.0f, .color = Color::white(0.60f), .align = TextAlign::Center,
                .maxWidth = dlg.w - 72.0f});

        const float bx = dlg.x + 34.0f;
        const float bw = dlg.w - 68.0f;
        if (ui_.button("pause.resume", {bx, dlg.y + 188.0f, bw, 44.0f}, "继续游玩",
                ButtonOptions{.variant = ButtonVariant::Primary, .icon = Icon::Play, .radius = 10.0f,
                    .iconSize = 18.0f, .fontSize = 15.0f})) {
            resumePlay();
        }
        const float halfW = (bw - 10.0f) * 0.5f;
        if (ui_.button("pause.restart", {bx, dlg.y + 242.0f, halfW, 42.0f}, "重新开始",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::Restart, .radius = 10.0f})) {
            restartPlay();
        }
        if (ui_.button("pause.exit", {bx + halfW + 10.0f, dlg.y + 242.0f, halfW, 42.0f}, exitLabel,
                ButtonOptions{.variant = ButtonVariant::Secondary,
                    .icon = returnToSelect ? Icon::MusicNote : Icon::Back, .radius = 10.0f})) {
            exitPlay();
        }
        renderer_.drawText("按 Esc 继续", cx, dlg.y + 302.0f,
            TextStyle{.size = 11.0f, .color = Color::white(0.40f), .align = TextAlign::Center});
    }, options);

    if (closeReq) resumePlay();
}

// ===========================================================================
// Result overlay
// ===========================================================================

void App::drawResultDialog(double /*now*/) {
    const float W = winW_;
    const float H = winH_;
    const float dlgW = 500.0f;
    const float dlgH = 418.0f;
    const Rect dlg{std::round((W - dlgW) * 0.5f), std::round((H - dlgH) * 0.5f), dlgW, dlgH};

    // Snapshot the result: the buttons below restart / leave the play page.
    const PlayResult result = finalResult_;
    const bool returnToSelect = (playReturn_ == PlayReturn::SongSelect);
    const std::string exitLabel = returnToSelect ? "返回选歌" : "返回谱面库";
    const std::string title = playTitle_;
    std::string sub = playArtist_;
    if (!playLevel_.empty()) sub += (sub.empty() ? "" : " · ") + playLevel_;
    if (playAutoplay_) sub += (sub.empty() ? "" : " · ") + std::string("自动演示");

    std::string rating;
    Color ratingColor = Color::white();
    if (result.allPerfect) {
        rating = "ALL PERFECT";
        ratingColor = Color::hex(0xFFE082);
    } else if (result.fullCombo) {
        rating = "FULL COMBO";
        ratingColor = Color::hex(0x74C8FF);
    } else if (result.cleared) {
        rating = "CLEAR";
        ratingColor = Color::hex(0x6EE7A8);
    } else {
        rating = "未通关";
        ratingColor = Color::hex(0xFF7A86);
    }

    ui::DialogOptions options;
    options.radius = 18.0f;
    options.dismissOnScrimClick = false;
    options.dismissOnEscape = true;
    options.appearScaleFrom = 0.94f;
    options.appearOffsetY = 8.0f;
    options.drawShadow = true;

    const bool closeReq = ui_.dialog("play.result.dialog", dlg, [&] {
        const float cx = dlg.centerX();
        renderer_.drawText(title, cx, dlg.y + 22.0f,
            TextStyle{.size = 13.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.90f),
                .align = TextAlign::Center, .maxWidth = dlg.w - 72.0f});
        renderer_.drawText(sub, cx, dlg.y + 42.0f,
            TextStyle{.size = 11.0f, .color = Color::white(0.52f), .align = TextAlign::Center,
                .maxWidth = dlg.w - 72.0f});

        // Rating pill: AP / FULL COMBO / CLEAR.
        {
            const TextStyle ratingStyle{.size = 22.0f, .weight = FontWeight::Bold, .color = brighten(ratingColor, 0.18f)};
            const float tw = renderer_.measureText(rating, ratingStyle).width;
            const float pillW = tw + 44.0f;
            const Rect pill{cx - pillW * 0.5f, dlg.y + 66.0f, pillW, 40.0f};
            renderer_.fillRoundRect(pill, 20.0f, withAlpha(ratingColor, 0.14f));
            renderer_.strokeRoundRect(pill, 20.0f, withAlpha(ratingColor, 0.44f), 1.2f);
            renderer_.drawText(rating, cx, pill.centerY(), TextStyle{.size = 22.0f, .weight = FontWeight::Bold,
                .color = brighten(ratingColor, 0.18f), .align = TextAlign::Center, .valign = TextVAlign::Middle,
                .letterSpacing = 1.4f});
        }

        // 7-digit score.
        renderer_.drawText("SCORE", cx, dlg.y + 118.0f,
            TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.55f),
                .align = TextAlign::Center, .letterSpacing = 2.8f});
        renderer_.drawText(formatScore(result.score), cx, dlg.y + 136.0f,
            TextStyle{.size = 52.0f, .weight = FontWeight::Bold, .color = Color::white(0.98f),
                .align = TextAlign::Center, .letterSpacing = 2.0f, .shadow = true,
                .shadowColor = Color::black(0.5f), .shadowOffsetY = 4.0f});

        // Accuracy (2 decimals) + max combo.
        char accuracyText[32];
        std::snprintf(accuracyText, sizeof(accuracyText), "%.2f%%", result.accuracy * 100.0);
        const float leftCx = dlg.x + 130.0f;
        const float rightCx = dlg.x + 370.0f;
        renderer_.drawText("准确率", leftCx, dlg.y + 206.0f,
            TextStyle{.size = 11.0f, .color = Color::white(0.52f), .align = TextAlign::Center});
        renderer_.drawText(accuracyText, leftCx, dlg.y + 224.0f,
            TextStyle{.size = 24.0f, .weight = FontWeight::Bold, .color = Color::white(0.95f),
                .align = TextAlign::Center});
        renderer_.drawText("最大连击", rightCx, dlg.y + 206.0f,
            TextStyle{.size = 11.0f, .color = Color::white(0.52f), .align = TextAlign::Center});
        renderer_.drawText(std::to_string(result.maxCombo), rightCx, dlg.y + 224.0f,
            TextStyle{.size = 24.0f, .weight = FontWeight::Bold, .color = Color::white(0.95f),
                .align = TextAlign::Center});

        // Judgement counters: Perfect / Good / Bad / Miss.
        {
            const char* labels[4] = {"PERFECT", "GOOD", "BAD", "MISS"};
            const int counts[4] = {result.perfect, result.good, result.bad, result.miss};
            const Color colors[4] = {Color::hex(0xFFE082), Color::hex(0x74C8FF), Color::hex(0xA8AFBF),
                Color::hex(0xFF6B78)};
            const float gap = 10.0f;
            const float boxW = 100.0f;
            const float startX = dlg.x + (dlg.w - (boxW * 4.0f + gap * 3.0f)) * 0.5f;
            for (int i = 0; i < 4; ++i) {
                const Rect box{startX + static_cast<float>(i) * (boxW + gap), dlg.y + 266.0f, boxW, 64.0f};
                renderer_.fillRoundRect(box, 10.0f, withAlpha(colors[i], 0.09f));
                renderer_.strokeRoundRect(box, 10.0f, withAlpha(colors[i], 0.24f), 1.0f);
                renderer_.drawText(std::to_string(counts[i]), box.centerX(), box.y + 20.0f,
                    TextStyle{.size = 22.0f, .weight = FontWeight::Bold, .color = brighten(colors[i], 0.12f),
                        .align = TextAlign::Center, .valign = TextVAlign::Middle});
                renderer_.drawText(labels[i], box.centerX(), box.y + 46.0f,
                    TextStyle{.size = 10.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.56f),
                        .align = TextAlign::Center, .valign = TextVAlign::Middle, .letterSpacing = 1.2f});
            }
        }

        // Actions.
        const float btnW = 200.0f;
        const float btnY = dlg.y + 354.0f;
        const float btnX = dlg.x + (dlg.w - (btnW * 2.0f + 10.0f)) * 0.5f;
        if (ui_.button("result.retry", {btnX, btnY, btnW, 44.0f}, "再来一次",
                ButtonOptions{.variant = ButtonVariant::Primary, .icon = Icon::Restart, .radius = 10.0f,
                    .iconSize = 18.0f, .fontSize = 15.0f})) {
            restartPlay();
        }
        if (ui_.button("result.exit", {btnX + btnW + 10.0f, btnY, btnW, 44.0f}, exitLabel,
                ButtonOptions{.variant = ButtonVariant::Secondary,
                    .icon = returnToSelect ? Icon::MusicNote : Icon::Back, .radius = 10.0f, .iconSize = 18.0f,
                    .fontSize = 15.0f})) {
            exitPlay();
        }
    }, options);

    if (closeReq) exitPlay();
}

} // namespace rb::app
