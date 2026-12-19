#pragma once

#include "chart/Chart.hpp"

#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

namespace rb {

enum class Judgement : std::uint8_t { Perfect, Good, Bad, Miss };

inline const char* judgementName(Judgement j) noexcept {
    switch (j) {
        case Judgement::Perfect: return "Perfect";
        case Judgement::Good: return "Good";
        case Judgement::Bad: return "Bad";
        case Judgement::Miss: return "Miss";
    }
    return "Miss";
}

struct InputEvent {
    double time = 0.0; // song time derived from the audio clock
    int slot = 0;      // 0..4 keyboard, 100+pointerId for mouse/touch
    bool down = true;
    bool pointer = false;
    // Pointer position in 16:9-stage units: 0..1 inside the stage, x right and
    // y down (0 = top, 1 = bottom). Values outside [0,1] are letterbox / off
    // stage positions and never hit a note. Only used when pointer is true.
    double xNorm = 0.5;
    double yNorm = 0.5;
};

struct NoteRuntimeState {
    bool headJudged = false;
    bool holding = false; // hold only: head was Perfect/Good and the tail is still pending
    bool tailJudged = false;
    Judgement head = Judgement::Miss;
    Judgement tail = Judgement::Miss;
    double headJudgedAt = 0.0;
    double tailJudgedAt = 0.0;
    int slot = -1; // input slot currently holding this hold, -1 otherwise
};

struct JudgeRecord {
    double time = 0.0;      // song time at which this judgement was decided
    double noteTime = 0.0;  // chart hit time of the note (head time, also for tail records)
    double offsetSec = 0.0; // time - target time; target is note.time for heads and
                            // note.endTime() for hold tails. 0 for auto hits/tails.
    Judgement judgement = Judgement::Miss;
    NoteType noteType = NoteType::Tap;
    int lineIndex = -1;
    double positionX = 0.0;
    bool tail = false;
    int noteIndex = -1; // index into chart.notes (additive helper for effects)
};

struct PlayResult {
    int perfect = 0;
    int good = 0;
    int bad = 0;
    int miss = 0;
    int totalJudgements = 0;
    int combo = 0;
    int maxCombo = 0;
    int score = 0;         // 0 .. 1,000,000; floor(accuracy*1e6) computed exactly
    double accuracy = 0.0; // weighted sum / total judgements; 0 when total == 0
    bool allPerfect = false; // every judgement Perfect, total > 0
    bool fullCombo = false;  // no Bad/Miss, total > 0
    bool cleared = false;    // accuracy >= 0.70 (false when total == 0)
};

// Deterministic judgement engine.
//
// The engine never reads a wall clock and contains no randomness. Everything is
// driven by (a) the chart's note times, (b) input timestamps already expressed in
// song time and (c) a chronological priority queue for automatic events (drag
// auto-hits, miss deadlines, hold tails). Feeding the same inputs with the same
// timestamps produces the same result and the same record sequence regardless
// of how advanceTo() is chunked, as long as no advanceTo() steps past a pending
// input's timestamp before that input is delivered.
//
// Judgement windows (Chart.hpp): Perfect |offset| <= 80 ms, Good <= 160 ms,
// Bad <= 180 ms. An input whose |offset| exceeds 180 ms does not consume the
// note; an unhit head becomes Miss at note.time + 180 ms + 1e-7 s (the tiny
// epsilon keeps an input exactly at +180 ms eligible for Bad). Input times
// earlier than advanceTo()'s current time are clamped to the current time.
//
// Slots: keyboard slots 0..4 are position-agnostic; pointer slots are
// 100+pointerId with pointer=true and (xNorm, yNorm) in 16:9-stage units (0..1
// inside the stage, y down; see NoteGeometry.hpp). A pointer down event only
// hits a note when the click position lands on that note as drawn at the input
// time: the rotated head rectangle, or for a Hold the visible body band between
// head and tail (with a small tolerance, kNoteHitTolerance). Clicks outside the
// stage, and clicks on empty space, hit nothing. A down event picks one such
// unjudged Tap/Flick/Hold head within the Bad window: nearest time first, then
// nearest note x for pointers (the lateral distance from the note's line
// position), then lowest note index. Keyboard and other non-pointer slots keep
// the old position-agnostic behaviour. One down event judges at most one note;
// a chord needs several slots/pointers. A slot that is already down ignores repeated down events until
// it is released. Drags and Fake notes are never candidates: Drags are auto
// Perfect, Fakes are ignored entirely.
//
// Holds: the head is matched like a Tap/Flick. Perfect/Good starts the hold
// (state.holding = true) and binds the pressing slot; releasing that slot before
// note.endTime() makes the tail Miss at the release time. Reaching endTime while
// still holding makes the tail Perfect; the tail then adds a second judgement
// point and combo increment. A Missed head or a Bad head makes the tail Miss at
// endTime. A hold always contributes 2 judgement points (head + tail), a
// Tap/Drag/Flick 1. For a short/zero-length hold the tail event never judges
// before the head: if endTime passes while the head is still unjudged, the tail
// waits and resolves right after the head (or at the head's miss deadline).
//
// Autoplay: every non-fake note is auto Perfect at its hit time; holds are
// auto-held through the tail; manual input is ignored. Drags are auto Perfect in
// normal play too.
class GameSession {
public:
    GameSession(const Chart& chart, bool autoplay);

    void reset(bool autoplay);
    void advanceTo(double songTime);
    void onInput(const InputEvent& input);
    // Pause/resume helper: clear every physical slot binding without judging
    // any hold tail. Holds that were being held keep their holding state and
    // complete when their tail time is reached; callers must also stop calling
    // advanceTo()/onInput() while paused and clear their own input state.
    void dropInputBindings();
    // Drain every pending automatic event (unhit heads become Miss, held holds
    // complete to Perfect, Drags auto-hit) so finished() becomes true.
    void finish();

    [[nodiscard]] double currentTime() const noexcept { return now_; }
    [[nodiscard]] bool finished() const noexcept { return judgedPoints_ >= totalJudgements_; }
    [[nodiscard]] bool autoplay() const noexcept { return autoplay_; }
    [[nodiscard]] PlayResult result() const;
    [[nodiscard]] const std::vector<NoteRuntimeState>& states() const noexcept { return states_; }
    [[nodiscard]] const std::vector<JudgeRecord>& records() const noexcept { return records_; }
    [[nodiscard]] int totalJudgements() const noexcept { return totalJudgements_; }
    // Screen x of a note at a given song time inside the 16:9 stage, 0..1 for
    // notes on the stage: 0.5 + line.x(time) + note.positionX * kPgrWidth.
    [[nodiscard]] double noteXNormalized(int noteIndex, double time) const;

private:
    // Automatic events are ordered by time; ties are broken stably by kind
    // (auto head hit < miss deadline < hold tail) and then by note index.
    struct AutoEvent {
        double time = 0.0;
        int kind = 0; // 0 = auto head hit, 1 = miss deadline, 2 = hold tail
        int noteIndex = -1;
    };
    struct AutoCompare {
        bool operator()(const AutoEvent& a, const AutoEvent& b) const noexcept {
            if (a.time != b.time) return a.time > b.time;
            if (a.kind != b.kind) return a.kind > b.kind;
            return a.noteIndex > b.noteIndex;
        }
    };

    void scheduleEvents();
    void processAutoEvent(const AutoEvent& event);
    void judgeHead(int noteIndex, Judgement judgement, double judgeTime, double offsetSec);
    void judgeTail(int noteIndex, Judgement judgement, double judgeTime, double offsetSec);
    void applyJudgement(Judgement judgement);
    void record(int noteIndex, Judgement judgement, double judgeTime, double offsetSec, bool tail);
    [[nodiscard]] int findCandidate(double time, const InputEvent& input) const;

    const Chart* chart_ = nullptr;
    bool autoplay_ = false;
    double now_ = 0.0;
    int totalJudgements_ = 0;
    int judgedPoints_ = 0;
    int perfect_ = 0;
    int good_ = 0;
    int bad_ = 0;
    int miss_ = 0;
    int combo_ = 0;
    int maxCombo_ = 0;
    std::vector<NoteRuntimeState> states_;
    std::vector<JudgeRecord> records_;
    std::priority_queue<AutoEvent, std::vector<AutoEvent>, AutoCompare> autoQueue_;
    // Physical slot state: slot -> hold note index it is bound to, or -1 when
    // the slot is down but not holding a hold. Presence means "slot is down".
    std::unordered_map<int, int> downSlots_;
};

} // namespace rb
