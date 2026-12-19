#pragma once

// Shared on-screen geometry for notes. GameSession uses it to decide whether a
// pointer click actually lands on a note, and PlayPage draws notes from the
// same numbers, so the clickable area cannot drift away from what is rendered.
//
// Coordinate convention (identical to PlayPage):
//   * "stage units" are fractions of the 16:9 stage height: the stage spans
//     x in [0, 16/9], y in [0, 1], origin at the top-left, +y down.
//     Normalised pointer coordinates map as px = xNorm * kNoteStageAspect,
//     py = yNorm.
//   * A judge line is anchored at (cx, cy) and rotated by theta clockwise on
//     screen (because +y is down). Local +u runs along the line, local +v runs
//     along the line normal that points "up" for an unrotated line. A point
//     (uu, vv) in line space maps to
//         x = cx + uu * cos(theta) + vv * sin(theta)
//         y = cy + uu * sin(theta) - vv * cos(theta)
//     which is exactly PlayPage's map(u, v) divided by stageH.
//   * Note vertical offsets use only chart data (note.floorPosition, the line's
//     floorAt() and note.speed); the player's own scroll speed setting is not
//     part of the note position.
//
// All functions are pure and header-only so both the game and the renderer can
// include them without adding a link dependency.

#include "chart/Chart.hpp"

#include <algorithm>
#include <cmath>

namespace rb {

inline constexpr double kNoteStageAspect = 16.0 / 9.0;
inline constexpr double kNoteHeadWidthFactor = 0.105;
inline constexpr double kNoteHeadHeight = 0.018;
inline constexpr double kNoteDragHeadHeight = 0.014;
inline constexpr double kNoteBodyWidthFactor = 0.72;
// Extra forgiveness around the drawn head and hold body, in stage units (a
// fraction of the stage height, e.g. ~7 px on a 900 px tall stage). Small
// enough that a click must land on the note, wide enough for touch input and
// for the tiny difference between the rendered frame and the audio clock.
inline constexpr double kNoteHitTolerance = 0.008;

struct NoteGeometry {
    bool valid = false; // false when the note's judge line does not exist
    bool hold = false;
    bool above = true;
    // True when the note's judge line has a negative authored alpha. RPE/Phira
    // treat negative alpha as "hide the line and every note on it"; 0..1 alpha
    // only fades the line and leaves the notes visible. Renderers and pointer
    // judgement skip these notes; keyboard and automatic judgement are unchanged.
    bool lineHidesNote = false;

    double cx = 0.0;   // judge line anchor, stage units
    double cy = 0.0;
    double u = 0.0;    // note lateral offset along the line, stage units
    double vHead = 0.0; // signed head offset along the line normal
    double vTail = 0.0; // signed tail offset (== vHead for non-holds)
    double cosTheta = 1.0;
    double sinTheta = 0.0;

    double headWidth = 0.0;  // stage units
    double headHeight = 0.0; // stage units
    double bodyWidth = 0.0;  // stage units (hold body, narrower than the head)

    double headX = 0.0; // mapped head centre, stage units
    double headY = 0.0;
    double tailX = 0.0; // mapped hold body end centre (== head for non-holds)
    double tailY = 0.0;

    // Line space -> stage space.
    [[nodiscard]] double mapX(double uu, double vv) const noexcept {
        return cx + uu * cosTheta + vv * sinTheta;
    }
    [[nodiscard]] double mapY(double uu, double vv) const noexcept {
        return cy + uu * sinTheta - vv * cosTheta;
    }
    // Stage space -> line space (the mapping is its own inverse: the local
    // basis vectors (cos, sin) and (sin, -cos) are orthonormal).
    [[nodiscard]] double localU(double x, double y) const noexcept {
        return (x - cx) * cosTheta + (y - cy) * sinTheta;
    }
    [[nodiscard]] double localV(double x, double y) const noexcept {
        return (x - cx) * sinTheta - (y - cy) * cosTheta;
    }
};

// Geometry of one note at a given song time, in stage units. Mirrors the
// PlayPage draw path: the anchor moves with the line's stateAt(time), the head
// offset is (floorPosition - floorAt(time)) * speed * kPgrHeight and a hold's
// tail uses (floorAt(endTime) - floorAt(time)) * speed * kPgrHeight. During
// the hold interval the head stays on the line while the tail still scrolls.
inline NoteGeometry noteGeometryAt(const Chart& chart, int noteIndex, double time) {
    NoteGeometry geo;
    if (noteIndex < 0 || noteIndex >= static_cast<int>(chart.notes.size())) return geo;
    const Note& note = chart.notes[static_cast<std::size_t>(noteIndex)];
    if (note.lineIndex < 0 || note.lineIndex >= static_cast<int>(chart.lines.size())) return geo;
    const JudgeLine& line = chart.lines[static_cast<std::size_t>(note.lineIndex)];
    const LineState state = line.stateAt(time);

    const double pgrHeight = static_cast<double>(kPgrHeight);
    const double pgrWidth = static_cast<double>(kPgrWidth);
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    const double theta = state.rotation * kDegToRad;

    geo.valid = true;
    geo.hold = note.type == NoteType::Hold;
    geo.above = !note.below;
    geo.lineHidesNote = state.rawAlpha < 0.0;
    geo.cx = (0.5 + state.x) * kNoteStageAspect;
    geo.cy = 0.5 - state.y;
    geo.u = note.positionX * pgrWidth * kNoteStageAspect;
    geo.cosTheta = std::cos(theta);
    geo.sinTheta = std::sin(theta);

    const double currentFloor = line.floorAt(time);
    const double scale = note.speed * pgrHeight;
    double dHead = (note.floorPosition - currentFloor) * scale;
    double dTail = dHead;
    if (geo.hold) {
        dTail += (line.floorAt(note.endTime()) - line.floorAt(note.time)) * scale;
        if (time >= note.time && time <= note.endTime()) dHead = 0.0;
    }
    geo.vHead = geo.above ? dHead : -dHead;
    geo.vTail = geo.above ? dTail : -dTail;

    const double size = std::clamp(note.size, 0.5, 2.0);
    geo.headWidth = size * kNoteHeadWidthFactor * kNoteStageAspect;
    geo.headHeight = note.type == NoteType::Drag ? kNoteDragHeadHeight : kNoteHeadHeight;
    geo.bodyWidth = geo.headWidth * kNoteBodyWidthFactor;

    geo.headX = geo.mapX(geo.u, geo.vHead);
    geo.headY = geo.mapY(geo.u, geo.vHead);
    geo.tailX = geo.mapX(geo.u, geo.vTail);
    geo.tailY = geo.mapY(geo.u, geo.vTail);
    return geo;
}

// True when the normalised pointer position (xNorm, yNorm; 0..1 inside the 16:9
// stage, +y down, may be outside for letterbox clicks) lands on the note at the
// geometry's sample time.
//
// The head is the rotated rectangle around (u, vHead) with the drawn head size;
// a Hold additionally accepts its visible body: the rotated band around (u, v)
// for v between the head and the tail, using the narrower body width. Clicks
// outside the stage, and non-finite coordinates, never hit.
inline bool hitTestNote(const NoteGeometry& geo, double xNorm, double yNorm, bool includeHoldBody = true) {
    if (!geo.valid) return false;
    if (!std::isfinite(xNorm) || !std::isfinite(yNorm)) return false;
    // The stage only covers xNorm, yNorm in [0, 1]; letterbox clicks fall out.
    if (xNorm < 0.0 || xNorm > 1.0 || yNorm < 0.0 || yNorm > 1.0) return false;
    const double px = xNorm * kNoteStageAspect;
    const double py = yNorm;
    const double lu = geo.localU(px, py);
    const double lv = geo.localV(px, py);
    const double tol = kNoteHitTolerance;

    if (std::abs(lu - geo.u) <= geo.headWidth * 0.5 + tol &&
        std::abs(lv - geo.vHead) <= geo.headHeight * 0.5 + tol) {
        return true;
    }
    if (includeHoldBody && geo.hold) {
        const double lo = std::min(geo.vHead, geo.vTail) - tol;
        const double hi = std::max(geo.vHead, geo.vTail) + tol;
        if (std::abs(lu - geo.u) <= geo.bodyWidth * 0.5 + tol && lv >= lo && lv <= hi) return true;
    }
    return false;
}

} // namespace rb
