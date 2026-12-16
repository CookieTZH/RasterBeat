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
    double xNorm = 0.5; // pointer horizontal position inside the 16:9 stage, 0..1
};

struct NoteRuntimeState {
    bool headJudged = false;
    bool holding = false;
    bool tailJudged = false;
    Judgement head = Judgement::Miss;
    Judgement tail = Judgement::Miss;
    double headJudgedAt = 0.0;
    double tailJudgedAt = 0.0;
    int slot = -1;
};

struct JudgeRecord {
    double time = 0.0;      // time of the judgement (input time for manual hits)
    double noteTime = 0.0;  // chart hit time of the note
    double offsetSec = 0.0; // input time - note time
    Judgement judgement = Judgement::Miss;
    NoteType noteType = NoteType::Tap;
    int lineIndex = -1;
    double positionX = 0.0;
    bool tail = false;
};

struct PlayResult {
    int perfect = 0;
    int good = 0;
    int bad = 0;
    int miss = 0;
    int totalJudgements = 0;
    int combo = 0;
    int maxCombo = 0;
    int score = 0; // 0 .. 1,000,000
    double accuracy = 1.0; // 0 .. 1
    bool allPerfect = false;
    bool fullCombo = false;
    bool cleared = false;
};

// Deterministic judgement engine.
//
// The engine never reads a wall clock and contains no randomness. Everything is
// driven by (a) the chart's note times, (b) input timestamps already expressed in
// song time and (c) a chronological priority queue for automatic events (drag
// auto-hits, miss deadlines, hold tails). Feeding the same inputs with the same
// timestamps produces the same result regardless of how advanceTo() is chunked.
class GameSession {
public:
    GameSession(const Chart& chart, bool autoplay);

    void reset(bool autoplay);
    void advanceTo(double songTime);
    void onInput(const InputEvent& input);
    void finish();

    [[nodiscard]] double currentTime() const noexcept { return now_; }
    [[nodiscard]] bool finished() const noexcept { return judgedPoints_ >= totalJudgements_; }
    [[nodiscard]] bool autoplay() const noexcept { return autoplay_; }
    [[nodiscard]] PlayResult result() const;
    [[nodiscard]] const std::vector<NoteRuntimeState>& states() const noexcept { return states_; }
    [[nodiscard]] const std::vector<JudgeRecord>& records() const noexcept { return records_; }
    [[nodiscard]] int totalJudgements() const noexcept { return totalJudgements_; }
    [[nodiscard]] double noteXNormalized(int noteIndex, double time) const;

private:
    struct AutoEvent {
        double time = 0.0;
        int kind = 0; // 0 = auto hit, 1 = miss deadline, 2 = hold tail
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
    void judgeTail(int noteIndex, Judgement judgement, double judgeTime);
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
    std::unordered_map<int, int> heldBySlot_; // input slot -> note index
};

} // namespace rb
