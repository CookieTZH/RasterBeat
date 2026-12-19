#include "game/GameSession.hpp"

#include "game/NoteGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace rb {
namespace {

// An unhit head becomes Miss at note.time + kBadWindow + kMissEpsilon. The tiny
// epsilon keeps an input delivered at exactly note.time + 180 ms eligible for
// Bad (the miss deadline is strictly after the Bad boundary), while anything
// beyond 180 ms is no longer a candidate. All automatic event times are fixed
// at schedule time, so chunking advanceTo() never moves a deadline.
constexpr double kMissEpsilon = 1e-7;
// Tolerance for boundary comparisons and "same time" candidate tie-breaks.
constexpr double kCompareEpsilon = 1e-9;
// A zero-length hold's tail is scheduled this much after its head so an input
// at exactly note.time can judge the head before the tail auto-completes.
constexpr double kZeroHoldEpsilon = 1e-9;
// Releasing a hold at/after endTime (within this tolerance) counts as held
// through; only relevant for zero-length holds whose tail event is a hair
// later. Normal holds complete via their tail event before a release is seen.
constexpr double kReleaseEpsilon = 1e-9;

constexpr int kKindAutoHead = 0;
constexpr int kKindMissDeadline = 1;
constexpr int kKindHoldTail = 2;

} // namespace

GameSession::GameSession(const Chart& chart, bool autoplay) : chart_(&chart), autoplay_(autoplay) {
    reset(autoplay);
}

void GameSession::reset(bool autoplay) {
    autoplay_ = autoplay;
    now_ = 0.0;
    totalJudgements_ = chart_ != nullptr ? chart_->totalJudgements() : 0;
    judgedPoints_ = 0;
    perfect_ = 0;
    good_ = 0;
    bad_ = 0;
    miss_ = 0;
    combo_ = 0;
    maxCombo_ = 0;
    records_.clear();
    while (!autoQueue_.empty()) autoQueue_.pop();
    downSlots_.clear();
    if (chart_ != nullptr)
        states_.assign(chart_->notes.size(), NoteRuntimeState{});
    else
        states_.clear();
    scheduleEvents();
}

// Build the automatic event timeline once. Every non-fake note contributes:
//   * autoplay: auto head Perfect at note.time (kind 0); holds also get an auto
//     tail Perfect at note.endTime() (kind 2).
//   * normal play: Drags get an auto head Perfect at note.time (kind 0);
//     Tap/Flick/Hold heads get a Miss deadline at note.time + Bad + epsilon
//     (kind 1); holds also get a tail event at note.endTime() (kind 2).
// The priority queue orders by time, then kind (head < miss deadline < tail),
// then note index, which makes equal-time ordering stable and deterministic.
void GameSession::scheduleEvents() {
    if (chart_ == nullptr) return;
    for (std::size_t i = 0; i < chart_->notes.size(); ++i) {
        const Note& note = chart_->notes[i];
        if (note.fake) continue;
        const int index = static_cast<int>(i);
        if (autoplay_) {
            autoQueue_.push({note.time, kKindAutoHead, index});
            if (note.type == NoteType::Hold) autoQueue_.push({note.endTime(), kKindHoldTail, index});
            continue;
        }
        if (note.type == NoteType::Drag) {
            autoQueue_.push({note.time, kKindAutoHead, index});
        } else {
            autoQueue_.push({note.time + kBadWindow + kMissEpsilon, kKindMissDeadline, index});
        }
        if (note.type == NoteType::Hold) {
            // A zero-length hold's tail is scheduled a hair after its head so
            // an input at exactly note.time can judge the head first and then
            // complete the tail.
            const double tailTime = note.endTime() > note.time ? note.endTime() : note.time + kZeroHoldEpsilon;
            autoQueue_.push({tailTime, kKindHoldTail, index});
        }
    }
}

void GameSession::applyJudgement(Judgement judgement) {
    switch (judgement) {
        case Judgement::Perfect:
            ++perfect_;
            ++combo_;
            maxCombo_ = std::max(maxCombo_, combo_);
            ++judgedPoints_;
            break;
        case Judgement::Good:
            ++good_;
            ++combo_;
            maxCombo_ = std::max(maxCombo_, combo_);
            ++judgedPoints_;
            break;
        case Judgement::Bad:
            ++bad_;
            combo_ = 0;
            ++judgedPoints_;
            break;
        case Judgement::Miss:
            ++miss_;
            combo_ = 0;
            ++judgedPoints_;
            break;
    }
}

void GameSession::record(int noteIndex, Judgement judgement, double judgeTime, double offsetSec, bool tail) {
    if (chart_ == nullptr || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    JudgeRecord entry;
    entry.time = judgeTime;
    entry.noteTime = note.time;
    entry.offsetSec = offsetSec;
    entry.judgement = judgement;
    entry.noteType = note.type;
    entry.lineIndex = note.lineIndex;
    entry.positionX = note.positionX;
    entry.tail = tail;
    entry.noteIndex = noteIndex;
    records_.push_back(entry);
}

void GameSession::judgeHead(int noteIndex, Judgement judgement, double judgeTime, double offsetSec) {
    if (chart_ == nullptr || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    if (state.headJudged) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    state.headJudged = true;
    state.head = judgement;
    state.headJudgedAt = judgeTime;
    if (note.type == NoteType::Hold) {
        const bool goodHead = judgement == Judgement::Perfect || judgement == Judgement::Good;
        state.holding = goodHead && !state.tailJudged;
        if (!state.holding) state.slot = -1;
    }
    record(noteIndex, judgement, judgeTime, offsetSec, false);
    applyJudgement(judgement);
}

void GameSession::judgeTail(int noteIndex, Judgement judgement, double judgeTime, double offsetSec) {
    if (chart_ == nullptr || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    if (note.type != NoteType::Hold) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    if (state.tailJudged) return;
    state.tailJudged = true;
    state.tail = judgement;
    state.tailJudgedAt = judgeTime;
    state.holding = false;
    state.slot = -1;
    record(noteIndex, judgement, judgeTime, offsetSec, true);
    applyJudgement(judgement);
}

void GameSession::processAutoEvent(const AutoEvent& event) {
    if (chart_ == nullptr) return;
    if (event.noteIndex < 0 || event.noteIndex >= static_cast<int>(chart_->notes.size())) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(event.noteIndex)];
    if (note.fake) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(event.noteIndex)];

    if (event.kind == kKindAutoHead) {
        // Automatic head hit: Drags in normal play, every non-fake note in
        // autoplay. A manual press might already have judged a Drag head in
        // normal play? No: Drags are never candidates, so this is the only
        // path. Guard anyway.
        if (state.headJudged) return;
        if (!autoplay_ && note.type != NoteType::Drag) return;
        judgeHead(event.noteIndex, Judgement::Perfect, event.time, 0.0);
        return;
    }

    if (event.kind == kKindMissDeadline) {
        // The head was not hit within the Bad window; it becomes Miss exactly
        // at the fixed deadline time.
        if (state.headJudged) return;
        judgeHead(event.noteIndex, Judgement::Miss, event.time, event.time - note.time);
        // A short/zero-length Hold whose tail event fired before the head was
        // judged has not been completed yet: its tail is Miss too (resolved
        // after the head so records stay in head -> tail order). Long holds
        // keep their tail Miss at endTime, handled by the tail event below.
        if (note.type == NoteType::Hold && !state.tailJudged &&
            note.endTime() <= event.time + kCompareEpsilon)
            judgeTail(event.noteIndex, Judgement::Miss, event.time, event.time - note.endTime());
        return;
    }

    // Hold tail. If the head is still unjudged (only possible for a short or
    // zero-length hold whose endTime falls before the head's miss deadline),
    // defer the tail: the head must be judged first so an input at/after
    // note.time can still complete the hold. onInput()/the miss deadline
    // resolves the deferred tail.
    if (note.type != NoteType::Hold || state.tailJudged) return;
    if (!state.headJudged) return;
    const bool heldThrough = state.holding &&
                             (state.head == Judgement::Perfect || state.head == Judgement::Good);
    if (heldThrough)
        judgeTail(event.noteIndex, Judgement::Perfect, event.time, event.time - note.endTime());
    else
        judgeTail(event.noteIndex, Judgement::Miss, event.time, event.time - note.endTime());
}

void GameSession::advanceTo(double songTime) {
    if (chart_ == nullptr) return;
    if (!std::isfinite(songTime)) return;
    if (songTime < now_) songTime = now_;
    while (!autoQueue_.empty() && autoQueue_.top().time <= songTime) {
        const AutoEvent event = autoQueue_.top();
        autoQueue_.pop();
        processAutoEvent(event);
    }
    now_ = songTime;
}

int GameSession::findCandidate(double time, const InputEvent& input) const {
    if (chart_ == nullptr) return -1;
    const bool pointer = input.pointer;
    // A non-finite axis falls back to the stage centre; a point outside the
    // stage is not on any note, so findCandidate will return -1 for it.
    double pointerX = 0.5;
    double pointerY = 0.5;
    if (pointer) {
        pointerX = std::isfinite(input.xNorm) ? input.xNorm : 0.5;
        pointerY = std::isfinite(input.yNorm) ? input.yNorm : 0.5;
    }

    int best = -1;
    double bestTimeDistance = 0.0;
    double bestXDistance = 0.0;
    for (std::size_t i = 0; i < chart_->notes.size(); ++i) {
        const Note& note = chart_->notes[i];
        if (note.fake) continue;
        // Candidate heads are Tap / Flick / Hold only. Drags are automatic and
        // Fake notes never participate.
        if (note.type != NoteType::Tap && note.type != NoteType::Flick && note.type != NoteType::Hold) continue;
        if (states_[i].headJudged) continue;
        const double timeDistance = std::abs(note.time - time);
        if (timeDistance > kBadWindow + kCompareEpsilon) continue;
        // Pointer input must actually land on the note as drawn at the input
        // time: the rotated head, or for a Hold the visible body band. Keyboard
        // and other non-pointer slots ignore position entirely.
        double xDistance = 0.0;
        if (pointer) {
            const NoteGeometry geometry = noteGeometryAt(*chart_, static_cast<int>(i), time);
            if (geometry.lineHidesNote || note.alpha <= 0.01 ||
                !hitTestNote(geometry, pointerX, pointerY, true)) continue;
            // Lateral distance from the note's line position, in normalised
            // stage-x units (unrotated lines: |noteXNormalized - pointerX|).
            const double px = pointerX * kNoteStageAspect;
            const double py = pointerY;
            xDistance = std::abs(geometry.localU(px, py) - geometry.u) / kNoteStageAspect;
        }

        bool better = false;
        if (best < 0) {
            better = true;
        } else if (timeDistance < bestTimeDistance - kCompareEpsilon) {
            better = true;
        } else if (std::abs(timeDistance - bestTimeDistance) <= kCompareEpsilon) {
            if (xDistance < bestXDistance - kCompareEpsilon) {
                better = true;
            } else if (std::abs(xDistance - bestXDistance) <= kCompareEpsilon && static_cast<int>(i) < best) {
                better = true;
            }
        }
        if (better) {
            best = static_cast<int>(i);
            bestTimeDistance = timeDistance;
            bestXDistance = xDistance;
        }
    }
    return best;
}

double GameSession::noteXNormalized(int noteIndex, double time) const {
    if (chart_ == nullptr || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return 0.5;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    if (note.lineIndex < 0 || note.lineIndex >= static_cast<int>(chart_->lines.size())) return 0.5;
    const LineState state = chart_->lines[static_cast<std::size_t>(note.lineIndex)].stateAt(time);
    return 0.5 + state.x + static_cast<double>(note.positionX) * static_cast<double>(kPgrWidth);
}

void GameSession::onInput(const InputEvent& input) {
    if (chart_ == nullptr || autoplay_) return; // autoplay ignores manual input
    if (!std::isfinite(input.time)) return;
    if (input.slot < 0) return;

    // Input timestamps are song time. A stale timestamp (delivered after the
    // engine already advanced past it) is clamped to the current time; the
    // judgement then happens at the clamped time.
    double time = input.time;
    if (time < now_) time = now_;
    // Resolve every automatic event up to the input time first. This makes the
    // outcome independent of how advanceTo() was chunked before the input was
    // delivered: an input at time T always sees the same auto history (< T)
    // and the same auto events at exactly T processed before the press.
    advanceTo(time);

    if (!input.down) {
        auto found = downSlots_.find(input.slot);
        if (found == downSlots_.end()) return; // release of a slot that is not down: ignore
        const int noteIndex = found->second;
        downSlots_.erase(found);
        if (noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
        NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
        if (!state.holding || state.tailJudged) return; // hold already completed/missed
        const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
        state.holding = false;
        state.slot = -1;
        if (time + kReleaseEpsilon >= note.endTime()) {
            // Released at/after the hold end: held through. In practice this
            // only triggers for zero-length holds, whose tail event is a hair
            // after endTime; normal holds are completed by their tail event in
            // advanceTo() above before the release is examined.
            judgeTail(noteIndex, Judgement::Perfect, note.endTime(), 0.0);
        } else {
            // Released early: the tail is Miss, judged at the release time.
            judgeTail(noteIndex, Judgement::Miss, time, time - note.endTime());
        }
        return;
    }

    // ---- down event -------------------------------------------------------
    // A physical press judges at most one note. A slot that is already down
    // ignores repeated down events (key repeat / duplicate pointer events).
    if (downSlots_.find(input.slot) != downSlots_.end()) return;

    const int noteIndex = findCandidate(time, input);
    if (noteIndex < 0) {
        // Nothing in the window. The press is still a real press: the slot is
        // down and must be released before it can judge another note. This
        // prevents an early press (or key repeat) from hitting a note later.
        downSlots_.emplace(input.slot, -1);
        return;
    }

    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    const double offset = time - note.time;
    const double distance = std::abs(offset);
    Judgement judgement = Judgement::Bad;
    if (distance <= kPerfectWindow + kCompareEpsilon)
        judgement = Judgement::Perfect;
    else if (distance <= kGoodWindow + kCompareEpsilon)
        judgement = Judgement::Good;

    judgeHead(noteIndex, judgement, time, offset);
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    // If the hold's end already passed while its head was still open (short /
    // zero-length hold pressed at or after endTime), its tail event was
    // deferred. Resolve it now at the later of endTime and the input time, so
    // the record sequence stays chronological and head -> tail:
    //   * zero-length hold: the head hit is the hold -> Perfect tail;
    //   * positive-length hold pressed at/after its end: the hold interval was
    //     never held -> Miss tail;
    //   * Bad head: Miss tail.
    if (note.type == NoteType::Hold && !state.tailJudged && time + kReleaseEpsilon >= note.endTime()) {
        const bool zeroLength = note.endTime() <= note.time + kCompareEpsilon;
        const bool heldThrough = state.holding && (zeroLength || time <= note.endTime() + kReleaseEpsilon);
        const double tailTime = std::max(note.endTime(), time);
        judgeTail(noteIndex, heldThrough ? Judgement::Perfect : Judgement::Miss, tailTime, tailTime - note.endTime());
    }
    if (note.type == NoteType::Hold && state.holding) {
        // Perfect/Good head: bind the pressing slot so releasing it early can
        // miss the tail, and a second press on the same slot cannot start
        // another hold while this one is active.
        state.slot = input.slot;
        downSlots_.emplace(input.slot, noteIndex);
    } else {
        downSlots_.emplace(input.slot, -1);
    }
}

void GameSession::dropInputBindings() {
    // Used when the game is paused: forget which physical slots are down and
    // unlink them from holds, but do NOT judge any hold tail. A hold that was
    // being held when the game paused stays in the holding state and completes
    // normally when its tail time is reached, so pausing never forces a Miss.
    downSlots_.clear();
    for (NoteRuntimeState& state : states_) {
        if (state.holding) state.slot = -1;
    }
}

void GameSession::finish() {
    if (chart_ == nullptr) return;
    // Drain the whole timeline in the same priority order advanceTo() uses:
    // unhit heads miss at their deadline, pending holds complete (still held) or
    // miss (already released / bad / missed head), Drags auto-hit.
    double lastTime = now_;
    while (!autoQueue_.empty()) {
        const AutoEvent event = autoQueue_.top();
        autoQueue_.pop();
        if (event.time > lastTime) lastTime = event.time;
        processAutoEvent(event);
    }
    now_ = lastTime;
}

PlayResult GameSession::result() const {
    PlayResult result;
    result.perfect = perfect_;
    result.good = good_;
    result.bad = bad_;
    result.miss = miss_;
    result.totalJudgements = totalJudgements_;
    result.combo = combo_;
    result.maxCombo = maxCombo_;

    if (totalJudgements_ > 0) {
        // Exact rational arithmetic: Perfect = 20/20, Good = 13/20 (0.65).
        // accuracy = (20*perfect + 13*good) / (20*total)
        // score    = floor(accuracy * 1,000,000)
        //          = floor((20*perfect + 13*good) * 1,000,000 / (20*total))
        const std::int64_t weighted = 20LL * static_cast<std::int64_t>(perfect_) +
                                      13LL * static_cast<std::int64_t>(good_);
        const std::int64_t total = static_cast<std::int64_t>(totalJudgements_);
        const std::int64_t denominator = 20LL * total;
        result.accuracy = static_cast<double>(weighted) / static_cast<double>(denominator);
        std::int64_t score = (weighted * 1000000LL) / denominator;
        score = std::clamp<std::int64_t>(score, 0LL, 1000000LL);
        result.score = static_cast<int>(score);
        result.allPerfect = perfect_ == totalJudgements_;
        result.fullCombo = (perfect_ + good_) == totalJudgements_;
        // accuracy >= 0.70  <=>  20*perfect + 13*good >= 14*total (exact).
        result.cleared = weighted >= 14LL * total;
    } else {
        // No judged points (empty chart or only Fake notes): agreed semantics.
        result.accuracy = 0.0;
        result.score = 0;
        result.allPerfect = false;
        result.fullCombo = false;
        result.cleared = false;
    }
    return result;
}

} // namespace rb
