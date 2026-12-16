#include "game/GameSession.hpp"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {
constexpr double kMissEpsilon = 1e-7;
constexpr double kCompareEpsilon = 1e-9;
} // namespace

GameSession::GameSession(const Chart& chart, bool autoplay) : chart_(&chart), autoplay_(autoplay) {
    totalJudgements_ = chart.totalJudgements();
    reset(autoplay);
}

void GameSession::reset(bool autoplay) {
    autoplay_ = autoplay;
    now_ = 0.0;
    judgedPoints_ = 0;
    perfect_ = good_ = bad_ = miss_ = 0;
    combo_ = maxCombo_ = 0;
    records_.clear();
    while (!autoQueue_.empty()) autoQueue_.pop();
    heldBySlot_.clear();
    if (chart_) {
        totalJudgements_ = chart_->totalJudgements();
        states_.assign(chart_->notes.size(), NoteRuntimeState{});
    } else {
        states_.clear();
    }
    scheduleEvents();
}

void GameSession::scheduleEvents() {
    if (!chart_) return;
    for (std::size_t i = 0; i < chart_->notes.size(); ++i) {
        const Note& note = chart_->notes[i];
        if (note.fake) continue;
        const int index = static_cast<int>(i);
        if (autoplay_) {
            autoQueue_.push({note.time, 0, index});
            if (note.type == NoteType::Hold) autoQueue_.push({note.endTime(), 2, index});
        } else {
            if (note.type == NoteType::Drag) {
                autoQueue_.push({note.time, 0, index});
            } else {
                autoQueue_.push({note.time + kBadWindow + kMissEpsilon, 1, index});
            }
            if (note.type == NoteType::Hold) autoQueue_.push({note.endTime(), 2, index});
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
    if (!chart_ || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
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
    records_.push_back(entry);
}

void GameSession::judgeHead(int noteIndex, Judgement judgement, double judgeTime, double offsetSec) {
    if (!chart_ || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    if (state.headJudged) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    state.headJudged = true;
    state.head = judgement;
    state.headJudgedAt = judgeTime;
    if (note.type == NoteType::Hold) {
        const bool goodHead = judgement == Judgement::Perfect || judgement == Judgement::Good;
        state.holding = goodHead && !state.tailJudged;
    }
    record(noteIndex, judgement, judgeTime, offsetSec, false);
    applyJudgement(judgement);
}

void GameSession::judgeTail(int noteIndex, Judgement judgement, double judgeTime) {
    if (!chart_ || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    if (state.tailJudged) return;
    state.tailJudged = true;
    state.tail = judgement;
    state.tailJudgedAt = judgeTime;
    state.holding = false;
    state.slot = -1;
    record(noteIndex, judgement, judgeTime, 0.0, true);
    applyJudgement(judgement);
}

void GameSession::processAutoEvent(const AutoEvent& event) {
    if (!chart_ || event.noteIndex < 0 || event.noteIndex >= static_cast<int>(chart_->notes.size())) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(event.noteIndex)];
    if (note.fake) return;
    NoteRuntimeState& state = states_[static_cast<std::size_t>(event.noteIndex)];

    if (event.kind == 0) {
        // Automatic head hit: drags in normal play, every note in autoplay.
        if (state.headJudged) return;
        if (!autoplay_ && note.type != NoteType::Drag) return;
        judgeHead(event.noteIndex, Judgement::Perfect, event.time, 0.0);
        return;
    }
    if (event.kind == 1) {
        // Miss deadline for a manual note head.
        if (state.headJudged) return;
        judgeHead(event.noteIndex, Judgement::Miss, event.time, event.time - note.time);
        return;
    }
    // Hold tail.
    if (note.type != NoteType::Hold || state.tailJudged) return;
    const bool heldThrough =
        state.headJudged && state.holding &&
        (state.head == Judgement::Perfect || state.head == Judgement::Good);
    if (heldThrough)
        judgeTail(event.noteIndex, Judgement::Perfect, event.time);
    else
        judgeTail(event.noteIndex, Judgement::Miss, event.time);
}

void GameSession::advanceTo(double songTime) {
    if (!chart_) return;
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
    if (!chart_) return -1;
    int best = -1;
    double bestTimeDistance = 1.0e9;
    double bestXDistance = 1.0e9;
    for (std::size_t i = 0; i < chart_->notes.size(); ++i) {
        const Note& note = chart_->notes[i];
        if (note.fake || note.type == NoteType::Drag) continue;
        if (states_[i].headJudged) continue;
        const double timeDistance = std::abs(note.time - time);
        if (timeDistance > kBadWindow + 1e-9) continue;
        double xDistance = 0.0;
        if (input.pointer) xDistance = std::abs(noteXNormalized(static_cast<int>(i), note.time) - input.xNorm);
        const bool better =
            timeDistance < bestTimeDistance - kCompareEpsilon ||
            (std::abs(timeDistance - bestTimeDistance) <= kCompareEpsilon &&
             (xDistance < bestXDistance - kCompareEpsilon ||
              (std::abs(xDistance - bestXDistance) <= kCompareEpsilon && (best < 0 || static_cast<int>(i) < best))));
        if (better) {
            best = static_cast<int>(i);
            bestTimeDistance = timeDistance;
            bestXDistance = xDistance;
        }
    }
    return best;
}

double GameSession::noteXNormalized(int noteIndex, double time) const {
    if (!chart_ || noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return 0.5;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    if (note.lineIndex < 0 || note.lineIndex >= static_cast<int>(chart_->lines.size())) return 0.5;
    const LineState state = chart_->lines[static_cast<std::size_t>(note.lineIndex)].stateAt(time);
    return 0.5 + state.x + note.positionX * kPgrWidth;
}

void GameSession::onInput(const InputEvent& input) {
    if (!chart_ || autoplay_) return;
    if (!std::isfinite(input.time)) return;
    const double time = std::max(input.time, now_);
    advanceTo(time);

    if (!input.down) {
        auto found = heldBySlot_.find(input.slot);
        if (found == heldBySlot_.end()) return;
        const int noteIndex = found->second;
        heldBySlot_.erase(found);
        if (noteIndex < 0 || noteIndex >= static_cast<int>(chart_->notes.size())) return;
        NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
        state.slot = -1;
        const bool earlyRelease = state.holding && !state.tailJudged;
        state.holding = false;
        if (earlyRelease) {
            const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
            judgeTail(noteIndex, Judgement::Miss, time);
            if (!records_.empty()) records_.back().offsetSec = time - note.endTime();
        }
        return;
    }

    // One physical press can only start one hold.
    if (heldBySlot_.find(input.slot) != heldBySlot_.end()) return;

    const int noteIndex = findCandidate(time, input);
    if (noteIndex < 0) return;
    const Note& note = chart_->notes[static_cast<std::size_t>(noteIndex)];
    const double offset = time - note.time;
    const double distance = std::abs(offset);
    Judgement judgement = Judgement::Bad;
    if (distance <= kPerfectWindow + 1e-9)
        judgement = Judgement::Perfect;
    else if (distance <= kGoodWindow + 1e-9)
        judgement = Judgement::Good;

    judgeHead(noteIndex, judgement, time, offset);
    NoteRuntimeState& state = states_[static_cast<std::size_t>(noteIndex)];
    if (note.type == NoteType::Hold && state.holding) {
        state.slot = input.slot;
        heldBySlot_[input.slot] = noteIndex;
    }
}

void GameSession::finish() {
    advanceTo(1.0e9);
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
        const double weighted = static_cast<double>(perfect_) + 0.65 * static_cast<double>(good_);
        result.accuracy = weighted / static_cast<double>(totalJudgements_);
        result.score = static_cast<int>(std::floor(result.accuracy * 1000000.0 + 1e-9));
    } else {
        result.accuracy = 1.0;
        result.score = 1000000;
    }
    result.score = std::clamp(result.score, 0, 1000000);
    result.allPerfect = totalJudgements_ > 0 && perfect_ == totalJudgements_;
    result.fullCombo = totalJudgements_ > 0 && (perfect_ + good_) == totalJudgements_;
    result.cleared = totalJudgements_ > 0 && result.accuracy >= 0.70;
    return result;
}

} // namespace rb
