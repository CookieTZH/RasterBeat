// RasterBeat deterministic judgement tests (T2).
//
// Framework-free: plain assertions, non-zero exit code on any failure.
// Build (from the workspace root):
//   g++ -std=c++20 -O2 -Isrc -Ithird_party/nlohmann tests/game_tests.cpp
//       src/game/GameSession.cpp src/chart/Chart.cpp -o build_t2/game_tests.exe
//
// No wall clock, no randomness, no SDL/OpenGL: the judgement engine is driven
// purely by chart note times and input timestamps expressed in song time.
// "Advance" below means GameSession::advanceTo(songTime), i.e. the caller
// feeding the audio-clock song time; tests simulate it deterministically.

#include "chart/Chart.hpp"
#include "game/GameSession.hpp"
#include "game/NoteGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

using namespace rb;

namespace {

// ---------------------------------------------------------------------------
// Tiny assertion harness
// ---------------------------------------------------------------------------

int g_checks = 0;
int g_failures = 0;
bool g_testFailed = false;
std::string g_currentTest;

void fail(const char* file, int line, const std::string& message) {
    ++g_failures;
    g_testFailed = true;
    std::printf("    FAIL %s:%d [%s] %s\n", file, line, g_currentTest.c_str(), message.c_str());
}

void checkTrue(bool ok, const char* expr, const char* file, int line) {
    ++g_checks;
    if (!ok) fail(file, line, std::string("expected true: ") + expr);
}

void checkInt(long long actual, long long expected, const char* expr, const char* file, int line) {
    ++g_checks;
    if (actual != expected) {
        fail(file, line, std::string(expr) + " == " + std::to_string(actual) + ", expected " +
                             std::to_string(expected));
    }
}

void checkNear(double actual, double expected, double eps, const char* expr, const char* file, int line) {
    ++g_checks;
    if (!(std::abs(actual - expected) <= eps)) {
        char buffer[320];
        std::snprintf(buffer, sizeof(buffer), "%s = %.12f, expected %.12f (tolerance %.3g)", expr, actual,
            expected, eps);
        fail(file, line, buffer);
    }
}

#define CHECK_TRUE(expr) checkTrue((expr), #expr, __FILE__, __LINE__)
#define CHECK_INT(actual, expected) checkInt(static_cast<long long>(actual), static_cast<long long>(expected), #actual, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, eps) checkNear((actual), (expected), (eps), #actual, __FILE__, __LINE__)

// ---------------------------------------------------------------------------
// Chart builders (Chart is only read; GameSession never needs parsed JSON)
// ---------------------------------------------------------------------------

Note makeNote(NoteType type, double time, double holdTime = 0.0, int line = 0, double positionX = 0.0,
    bool fake = false) {
    Note note;
    note.type = type;
    note.time = time;
    note.holdTime = holdTime;
    note.lineIndex = line;
    note.positionX = positionX;
    note.fake = fake;
    note.sourceIndex = 0;
    return note;
}

Note tap(double t, int line = 0, double posX = 0.0, bool fake = false) {
    return makeNote(NoteType::Tap, t, 0.0, line, posX, fake);
}
Note flick(double t, int line = 0, double posX = 0.0, bool fake = false) {
    return makeNote(NoteType::Flick, t, 0.0, line, posX, fake);
}
Note drag(double t, int line = 0, double posX = 0.0, bool fake = false) {
    return makeNote(NoteType::Drag, t, 0.0, line, posX, fake);
}
Note hold(double t, double length, int line = 0, double posX = 0.0, bool fake = false) {
    return makeNote(NoteType::Hold, t, length, line, posX, fake);
}

// Mirrors Chart::finalize's note ordering: time, then line index, then source
// order (creation order here). Lines are static (x = 0) unless a test adds
// moveX events itself.
Chart buildChart(std::vector<Note> notes, int lineCount = 1) {
    Chart chart;
    chart.lines.resize(static_cast<std::size_t>(std::max(1, lineCount)));
    for (std::size_t i = 0; i < notes.size(); ++i) notes[i].sourceIndex = static_cast<int>(i);
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) {
        if (a.time != b.time) return a.time < b.time;
        if (a.lineIndex != b.lineIndex) return a.lineIndex < b.lineIndex;
        return a.sourceIndex < b.sourceIndex;
    });
    chart.notes = std::move(notes);
    chart.totalNotes = 0;
    chart.fakeNotes = 0;
    for (const Note& note : chart.notes) {
        if (note.fake)
            ++chart.fakeNotes;
        else
            ++chart.totalNotes;
    }
    return chart;
}

// Screen x of a note at a static line: 0.5 + positionX * kPgrWidth (kPgrWidth is
// a float constant, so compute the expectation in double the same way
// GameSession::noteXNormalized does).
double stageX(double positionX) {
    return 0.5 + static_cast<double>(kPgrWidth) * positionX;
}

// Give a buildChart() chart the scroll state Chart::finalize() would produce:
// every line gets its default speed span (floorAt(t) = t) and every note gets
// floorPosition = floorAt(note.time). buildChart() leaves both at 0, which puts
// every note on its judge line at all times; tests that exercise the note's
// on-screen position (above/below the line, hold tails, rotation) need this.
void enableMotion(Chart& chart) {
    for (JudgeLine& line : chart.lines) line.finalize();
    for (Note& note : chart.notes) {
        if (note.lineIndex < 0 || note.lineIndex >= static_cast<int>(chart.lines.size())) continue;
        note.floorPosition = chart.lines[static_cast<std::size_t>(note.lineIndex)].floorAt(note.time);
    }
}

// Expected vertical screen position (yNorm, 0 = top) of a note's head on a
// static, unrotated line with the default scroll speed, evaluated at `time`:
//   above: y = 0.5 - (note.time - time) * note.speed * kPgrHeight
//   below: y = 0.5 + (note.time - time) * note.speed * kPgrHeight
// (positive dHead is "above" the line; a note that has not reached the line
// yet sits above it, and a below note mirrors that).
double noteHeadY(double noteTime, double time, bool below = false, double speed = 1.0) {
    const double dHead = (noteTime - time) * speed * static_cast<double>(kPgrHeight);
    return 0.5 - (below ? -dHead : dHead);
}

constexpr double kStageAspect = 16.0 / 9.0; // test-side mirror of NoteGeometry.hpp

// ---------------------------------------------------------------------------
// Input helpers
// ---------------------------------------------------------------------------

void press(GameSession& session, double time, int slot = 0, bool pointer = false, double xNorm = 0.5,
    double yNorm = 0.5) {
    InputEvent event;
    event.time = time;
    event.slot = slot;
    event.down = true;
    event.pointer = pointer;
    event.xNorm = xNorm;
    event.yNorm = yNorm;
    session.onInput(event);
}

void release(GameSession& session, double time, int slot = 0, bool pointer = false, double xNorm = 0.5,
    double yNorm = 0.5) {
    InputEvent event;
    event.time = time;
    event.slot = slot;
    event.down = false;
    event.pointer = pointer;
    event.xNorm = xNorm;
    event.yNorm = yNorm;
    session.onInput(event);
}

// ---------------------------------------------------------------------------
// Record / state checks
// ---------------------------------------------------------------------------

void checkRecordImpl(const GameSession& session, std::size_t index, Judgement judgement, bool tail, int noteIndex,
    double time, double offset, const char* file, int line) {
    ++g_checks;
    if (index >= session.records().size()) {
        fail(file, line, "record index " + std::to_string(index) + " out of range (records size " +
                             std::to_string(session.records().size()) + ")");
        return;
    }
    const JudgeRecord& r = session.records()[index];
    if (r.judgement != judgement || r.tail != tail || r.noteIndex != noteIndex ||
        std::abs(r.time - time) > 1e-6 || std::abs(r.offsetSec - offset) > 1e-6) {
        char buffer[640];
        std::snprintf(buffer, sizeof(buffer),
            "record[%zu] = {judge=%s tail=%d noteIndex=%d time=%.9f offset=%.9f}, expected {judge=%s tail=%d "
            "noteIndex=%d time=%.9f offset=%.9f}",
            index, judgementName(r.judgement), static_cast<int>(r.tail), r.noteIndex, r.time, r.offsetSec,
            judgementName(judgement), static_cast<int>(tail), noteIndex, time, offset);
        fail(file, line, buffer);
    }
}

#define CHECK_RECORD(session, index, judgement, tail, noteIndex, time, offset) \
    checkRecordImpl((session), (index), (judgement), (tail), (noteIndex), (time), (offset), __FILE__, __LINE__)

void checkHeadStateImpl(const GameSession& session, int noteIndex, Judgement judgement, double at, const char* file,
    int line) {
    ++g_checks;
    if (noteIndex < 0 || noteIndex >= static_cast<int>(session.states().size())) {
        fail(file, line, "state index out of range");
        return;
    }
    const NoteRuntimeState& s = session.states()[static_cast<std::size_t>(noteIndex)];
    if (!s.headJudged || s.head != judgement || std::abs(s.headJudgedAt - at) > 1e-6) {
        char buffer[320];
        std::snprintf(buffer, sizeof(buffer),
            "state[%d].head = {judged=%d %s at=%.9f}, expected {judged=1 %s at=%.9f}", noteIndex,
            static_cast<int>(s.headJudged), judgementName(s.head), s.headJudgedAt, judgementName(judgement), at);
        fail(file, line, buffer);
    }
}

void checkTailStateImpl(const GameSession& session, int noteIndex, Judgement judgement, double at, const char* file,
    int line) {
    ++g_checks;
    if (noteIndex < 0 || noteIndex >= static_cast<int>(session.states().size())) {
        fail(file, line, "state index out of range");
        return;
    }
    const NoteRuntimeState& s = session.states()[static_cast<std::size_t>(noteIndex)];
    if (!s.tailJudged || s.tail != judgement || std::abs(s.tailJudgedAt - at) > 1e-6) {
        char buffer[320];
        std::snprintf(buffer, sizeof(buffer),
            "state[%d].tail = {judged=%d %s at=%.9f}, expected {judged=1 %s at=%.9f}", noteIndex,
            static_cast<int>(s.tailJudged), judgementName(s.tail), s.tailJudgedAt, judgementName(judgement), at);
        fail(file, line, buffer);
    }
}

#define CHECK_HEAD(session, noteIndex, judgement, at) \
    checkHeadStateImpl((session), (noteIndex), (judgement), (at), __FILE__, __LINE__)
#define CHECK_TAIL(session, noteIndex, judgement, at) \
    checkTailStateImpl((session), (noteIndex), (judgement), (at), __FILE__, __LINE__)

void checkResultImpl(const GameSession& session, const PlayResult& expected, const char* file, int line) {
    ++g_checks;
    const PlayResult r = session.result();
    bool ok = r.perfect == expected.perfect && r.good == expected.good && r.bad == expected.bad &&
              r.miss == expected.miss && r.totalJudgements == expected.totalJudgements &&
              r.combo == expected.combo && r.maxCombo == expected.maxCombo && r.score == expected.score &&
              r.allPerfect == expected.allPerfect && r.fullCombo == expected.fullCombo &&
              r.cleared == expected.cleared && std::abs(r.accuracy - expected.accuracy) <= 1e-12;
    if (!ok) {
        char buffer[640];
        std::snprintf(buffer, sizeof(buffer),
            "result = {P=%d G=%d B=%d M=%d total=%d combo=%d maxCombo=%d score=%d acc=%.12f AP=%d FC=%d cleared=%d}, "
            "expected {P=%d G=%d B=%d M=%d total=%d combo=%d maxCombo=%d score=%d acc=%.12f AP=%d FC=%d cleared=%d}",
            r.perfect, r.good, r.bad, r.miss, r.totalJudgements, r.combo, r.maxCombo, r.score, r.accuracy,
            static_cast<int>(r.allPerfect), static_cast<int>(r.fullCombo), static_cast<int>(r.cleared),
            expected.perfect, expected.good, expected.bad, expected.miss, expected.totalJudgements, expected.combo,
            expected.maxCombo, expected.score, expected.accuracy, static_cast<int>(expected.allPerfect),
            static_cast<int>(expected.fullCombo), static_cast<int>(expected.cleared));
        fail(file, line, buffer);
    }
}

PlayResult makeResult(int perfect, int good, int bad, int miss, int maxCombo, int combo, int score, double accuracy,
    bool allPerfect, bool fullCombo, bool cleared) {
    PlayResult r;
    r.perfect = perfect;
    r.good = good;
    r.bad = bad;
    r.miss = miss;
    r.totalJudgements = perfect + good + bad + miss;
    r.combo = combo;
    r.maxCombo = maxCombo;
    r.score = score;
    r.accuracy = accuracy;
    r.allPerfect = allPerfect;
    r.fullCombo = fullCombo;
    r.cleared = cleared;
    return r;
}

#define CHECK_RESULT(session, expected) checkResultImpl((session), (expected), __FILE__, __LINE__)

// ---------------------------------------------------------------------------
// Deterministic chunked-run harness
// ---------------------------------------------------------------------------

struct InputSpec {
    double time = 0.0;
    int slot = 0;
    bool down = true;
    bool pointer = false;
    double xNorm = 0.5;
    double yNorm = 0.5;
};

struct Snapshot {
    PlayResult result;
    std::vector<JudgeRecord> records;
    std::vector<NoteRuntimeState> states;
    double currentTime = 0.0;
    bool finished = false;
    int totalJudgements = 0;
};

InputEvent toEvent(const InputSpec& spec) {
    InputEvent event;
    event.time = spec.time;
    event.slot = spec.slot;
    event.down = spec.down;
    event.pointer = spec.pointer;
    event.xNorm = spec.xNorm;
    event.yNorm = spec.yNorm;
    return event;
}

// Feed inputs in time order while advancing in fixed `step` chunks. An input at
// time T is always delivered before any advanceTo() goes past T: the loop only
// advances while `t + step < T`, then calls advanceTo(T) and delivers the input
// at T (onInput would do the same advance internally).
Snapshot runChunked(const Chart& chart, std::vector<InputSpec> inputs, double step, double endTime) {
    std::stable_sort(inputs.begin(), inputs.end(), [](const InputSpec& a, const InputSpec& b) { return a.time < b.time; });
    GameSession session(chart, false);
    double t = 0.0;
    std::size_t i = 0;
    while (i < inputs.size()) {
        const double inputTime = inputs[i].time;
        while (t + step < inputTime) {
            t += step;
            session.advanceTo(t);
        }
        session.advanceTo(inputTime);
        t = inputTime;
        const double batchTime = inputs[i].time;
        while (i < inputs.size() && inputs[i].time == batchTime) {
            session.onInput(toEvent(inputs[i]));
            ++i;
        }
        t = std::max(t, session.currentTime());
    }
    while (t + step < endTime) {
        t += step;
        session.advanceTo(t);
    }
    session.advanceTo(endTime);
    session.finish();

    Snapshot snapshot;
    snapshot.result = session.result();
    snapshot.records = session.records();
    snapshot.states = session.states();
    snapshot.currentTime = session.currentTime();
    snapshot.finished = session.finished();
    snapshot.totalJudgements = session.totalJudgements();
    return snapshot;
}

Snapshot runAutoplayChunked(const Chart& chart, double step, double endTime) {
    GameSession session(chart, true);
    double t = 0.0;
    while (t + step < endTime) {
        t += step;
        session.advanceTo(t);
    }
    session.advanceTo(endTime);
    session.finish();
    Snapshot snapshot;
    snapshot.result = session.result();
    snapshot.records = session.records();
    snapshot.states = session.states();
    snapshot.currentTime = session.currentTime();
    snapshot.finished = session.finished();
    snapshot.totalJudgements = session.totalJudgements();
    return snapshot;
}

void compareSnapshotsImpl(const Snapshot& expected, const Snapshot& actual, const std::string& label, const char* file,
    int line) {
    ++g_checks;
    std::string diff;
    auto note = [&diff](const std::string& text) {
        if (!diff.empty()) diff += "; ";
        diff += text;
    };
    const PlayResult& e = expected.result;
    const PlayResult& a = actual.result;
    if (e.perfect != a.perfect) note("perfect " + std::to_string(a.perfect) + " vs " + std::to_string(e.perfect));
    if (e.good != a.good) note("good " + std::to_string(a.good) + " vs " + std::to_string(e.good));
    if (e.bad != a.bad) note("bad " + std::to_string(a.bad) + " vs " + std::to_string(e.bad));
    if (e.miss != a.miss) note("miss " + std::to_string(a.miss) + " vs " + std::to_string(e.miss));
    if (e.totalJudgements != a.totalJudgements) note("total " + std::to_string(a.totalJudgements) + " vs " + std::to_string(e.totalJudgements));
    if (e.combo != a.combo) note("combo " + std::to_string(a.combo) + " vs " + std::to_string(e.combo));
    if (e.maxCombo != a.maxCombo) note("maxCombo " + std::to_string(a.maxCombo) + " vs " + std::to_string(e.maxCombo));
    if (e.score != a.score) note("score " + std::to_string(a.score) + " vs " + std::to_string(e.score));
    if (std::abs(e.accuracy - a.accuracy) > 1e-12) note("accuracy " + std::to_string(a.accuracy) + " vs " + std::to_string(e.accuracy));
    if (e.allPerfect != a.allPerfect) note("allPerfect");
    if (e.fullCombo != a.fullCombo) note("fullCombo");
    if (e.cleared != a.cleared) note("cleared");
    if (expected.finished != actual.finished) note("finished");
    if (expected.totalJudgements != actual.totalJudgements) note("totalJudgements");
    if (std::abs(expected.currentTime - actual.currentTime) > 1e-9)
        note("currentTime " + std::to_string(actual.currentTime) + " vs " + std::to_string(expected.currentTime));
    if (expected.records.size() != actual.records.size()) {
        note("records.size " + std::to_string(actual.records.size()) + " vs " + std::to_string(expected.records.size()));
    } else {
        for (std::size_t i = 0; i < expected.records.size(); ++i) {
            const JudgeRecord& er = expected.records[i];
            const JudgeRecord& ar = actual.records[i];
            if (er.judgement != ar.judgement || er.tail != ar.tail || er.noteType != ar.noteType ||
                er.noteIndex != ar.noteIndex || er.lineIndex != ar.lineIndex ||
                std::abs(er.positionX - ar.positionX) > 1e-12 || std::abs(er.time - ar.time) > 1e-12 ||
                std::abs(er.noteTime - ar.noteTime) > 1e-12 || std::abs(er.offsetSec - ar.offsetSec) > 1e-12) {
                char buffer[320];
                std::snprintf(buffer, sizeof(buffer),
                    "records[%zu] differs: judge %s/%s tail %d/%d noteIndex %d/%d time %.9f/%.9f offset %.9f/%.9f", i,
                    judgementName(ar.judgement), judgementName(er.judgement), static_cast<int>(ar.tail),
                    static_cast<int>(er.tail), ar.noteIndex, er.noteIndex, ar.time, er.time, ar.offsetSec, er.offsetSec);
                note(buffer);
                break;
            }
        }
    }
    if (expected.states.size() != actual.states.size()) {
        note("states.size");
    } else {
        for (std::size_t i = 0; i < expected.states.size(); ++i) {
            const NoteRuntimeState& es = expected.states[i];
            const NoteRuntimeState& as = actual.states[i];
            if (es.headJudged != as.headJudged || es.holding != as.holding || es.tailJudged != as.tailJudged ||
                es.head != as.head || es.tail != as.tail || es.slot != as.slot ||
                std::abs(es.headJudgedAt - as.headJudgedAt) > 1e-12 ||
                std::abs(es.tailJudgedAt - as.tailJudgedAt) > 1e-12) {
                note("states[" + std::to_string(i) + "] differs");
                break;
            }
        }
    }
    if (!diff.empty()) fail(file, line, label + ": " + diff);
}

#define COMPARE_SNAPSHOTS(expected, actual, label) compareSnapshotsImpl((expected), (actual), (label), __FILE__, __LINE__)

void checkSnapshotRecordImpl(const Snapshot& snapshot, std::size_t index, Judgement judgement, bool tail, int noteIndex,
    double time, double offset, const char* file, int line) {
    ++g_checks;
    if (index >= snapshot.records.size()) {
        fail(file, line, "snapshot record index " + std::to_string(index) + " out of range (size " +
                             std::to_string(snapshot.records.size()) + ")");
        return;
    }
    const JudgeRecord& r = snapshot.records[index];
    if (r.judgement != judgement || r.tail != tail || r.noteIndex != noteIndex ||
        std::abs(r.time - time) > 1e-6 || std::abs(r.offsetSec - offset) > 1e-6) {
        char buffer[640];
        std::snprintf(buffer, sizeof(buffer),
            "snapshot record[%zu] = {judge=%s tail=%d noteIndex=%d time=%.9f offset=%.9f}, expected {judge=%s tail=%d "
            "noteIndex=%d time=%.9f offset=%.9f}",
            index, judgementName(r.judgement), static_cast<int>(r.tail), r.noteIndex, r.time, r.offsetSec,
            judgementName(judgement), static_cast<int>(tail), noteIndex, time, offset);
        fail(file, line, buffer);
    }
}

#define CHECK_RECORD_AT(snapshot, index, judgement, tail, noteIndex, time, offset) \
    checkSnapshotRecordImpl((snapshot), (index), (judgement), (tail), (noteIndex), (time), (offset), __FILE__, __LINE__)

// ===========================================================================
// Tests
// ===========================================================================

// --- 1. Judgement window boundaries ----------------------------------------
void test_window_boundaries() {
    // +80 ms => Perfect
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.080, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.080, 0.080);
        CHECK_HEAD(s, 0, Judgement::Perfect, 2.080);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
        CHECK_TRUE(s.finished());
    }
    // -80 ms => Perfect
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.920, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.920, -0.080);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
    }
    // +160 ms => Good
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.160, 0);
        CHECK_RECORD(s, 0, Judgement::Good, false, 0, 2.160, 0.160);
        CHECK_HEAD(s, 0, Judgement::Good, 2.160);
        CHECK_RESULT(s, makeResult(0, 1, 0, 0, 1, 1, 650000, 0.65, false, true, false));
    }
    // -160 ms => Good
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.840, 0);
        CHECK_RECORD(s, 0, Judgement::Good, false, 0, 1.840, -0.160);
        CHECK_RESULT(s, makeResult(0, 1, 0, 0, 1, 1, 650000, 0.65, false, true, false));
    }
    // +180 ms => Bad (the Bad boundary is still hittable at exactly +180 ms)
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.180, 0);
        CHECK_RECORD(s, 0, Judgement::Bad, false, 0, 2.180, 0.180);
        CHECK_HEAD(s, 0, Judgement::Bad, 2.180);
        CHECK_RESULT(s, makeResult(0, 0, 1, 0, 0, 0, 0, 0.0, false, false, false));
    }
    // -180 ms => Bad
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.820, 0);
        CHECK_RECORD(s, 0, Judgement::Bad, false, 0, 1.820, -0.180);
        CHECK_RESULT(s, makeResult(0, 0, 1, 0, 0, 0, 0, 0.0, false, false, false));
    }
    // +181 ms: the note is already Miss at its deadline and the press consumes
    // nothing (Bad must not be awarded beyond 180 ms).
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.181, 0);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_HEAD(s, 0, Judgement::Miss, 2.1800001);
        CHECK_RESULT(s, makeResult(0, 0, 0, 1, 0, 0, 0, 0.0, false, false, false));
        CHECK_TRUE(s.finished());
    }
    // No input: still hittable at exactly +180 ms, missed only after the deadline.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        s.advanceTo(2.180);
        CHECK_TRUE(!s.states()[0].headJudged);
        CHECK_INT(s.records().size(), 0);
        CHECK_TRUE(!s.finished());
        s.advanceTo(2.18000005); // still before 2.1800001
        CHECK_TRUE(!s.states()[0].headJudged);
        s.advanceTo(2.1801);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_TRUE(s.finished());
        CHECK_RESULT(s, makeResult(0, 0, 0, 1, 0, 0, 0, 0.0, false, false, false));
    }
    // -181 ms input is ignored and does not consume the note: a valid press
    // afterwards (same slot, after release) still gets Perfect.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.819, 0);
        CHECK_TRUE(!s.states()[0].headJudged);
        CHECK_INT(s.records().size(), 0);
        release(s, 1.900, 0);
        press(s, 2.000, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
    }
    // An ignored early press still holds the physical slot down: a repeated
    // down without a release is not a new press, so the note misses.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.819, 0);
        press(s, 2.000, 0); // same slot still down => ignored
        s.advanceTo(2.190);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_RESULT(s, makeResult(0, 0, 0, 1, 0, 0, 0, 0.0, false, false, false));
    }
}

// --- 2. Tap/Flick matching, any keyboard slot ------------------------------
void test_tap_flick_matching() {
    {
        const Chart chart = buildChart({tap(2.0), flick(2.5)});
        GameSession s(chart, false);
        press(s, 2.000, 3); // keyboard slot 3 hits the Tap
        release(s, 2.050, 3);
        press(s, 2.470, 4); // keyboard slot 4 hits the Flick (early by 30 ms)
        release(s, 2.520, 4);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.470, -0.030);
        CHECK_TRUE(s.records()[1].noteType == NoteType::Flick);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Every keyboard slot 0..4 is position-agnostic: any of them matches the
    // temporally nearest unjudged Tap/Flick/Hold head.
    {
        const Chart chart = buildChart({tap(1.0), flick(2.0), tap(3.0)});
        GameSession s(chart, false);
        press(s, 0.990, 0);
        release(s, 1.010, 0);
        press(s, 2.000, 2);
        release(s, 2.010, 2);
        press(s, 3.000, 4);
        release(s, 3.010, 4);
        CHECK_RESULT(s, makeResult(3, 0, 0, 0, 3, 3, 1000000, 1.0, true, true, true));
    }
    // A press with no note in the window is ignored (does not judge anything).
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.0, 0);
        release(s, 1.05, 0);
        CHECK_INT(s.records().size(), 0);
        CHECK_TRUE(!s.states()[0].headJudged);
        s.advanceTo(2.3);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
    }
}

// --- 3. Chords, one press = one note, repeated down on a down slot ----------
void test_chord_and_single_press() {
    // A 3-note chord needs three presses/pointers; one press judges one note.
    {
        const Chart chart = buildChart({tap(2.0), tap(2.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.000, 0); // judges note 0
        press(s, 2.005, 0); // slot 0 still down => ignored, note 1 untouched
        CHECK_INT(s.records().size(), 1);
        CHECK_TRUE(!s.states()[1].headJudged);
        press(s, 2.010, 1); // judges note 1
        release(s, 2.020, 0);
        press(s, 2.030, 0); // judges note 2
        CHECK_INT(s.records().size(), 3);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.010, 0.010);
        CHECK_RECORD(s, 2, Judgement::Perfect, false, 2, 2.030, 0.030);
        CHECK_RESULT(s, makeResult(3, 0, 0, 0, 3, 3, 1000000, 1.0, true, true, true));
    }
    // Two presses on the same slot (without an intervening release) cannot
    // judge a 2-note chord: the second note is left to miss.
    {
        const Chart chart = buildChart({tap(2.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        press(s, 2.000, 0);
        CHECK_INT(s.records().size(), 1);
        CHECK_TRUE(!s.states()[1].headJudged);
        s.advanceTo(2.3);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 2.1800001, 0.1800001);
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 0, 500000, 0.5, false, false, false));
    }
    // Two slots pressed at the same instant hit the chord's two notes.
    {
        const Chart chart = buildChart({tap(2.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        press(s, 2.000, 1);
        release(s, 2.050, 0);
        release(s, 2.050, 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.000, 0.0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Releasing a slot that is not down is ignored.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        release(s, 1.0, 0);
        release(s, 2.0, 0);
        press(s, 2.0, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_INT(s.records().size(), 1);
    }
}

// --- 4. Drags are automatic Perfect; Fake notes are ignored -----------------
void test_drag_and_fake() {
    // A Drag is auto-Perfect at its hit time; a press near it does not consume
    // it and does not judge anything else when it is the only note.
    {
        const Chart chart = buildChart({drag(2.0)});
        GameSession s(chart, false);
        s.advanceTo(1.999);
        CHECK_TRUE(!s.states()[0].headJudged);
        press(s, 1.999, 0); // too early for anything; drags are not candidates
        CHECK_TRUE(!s.states()[0].headJudged);
        s.advanceTo(2.0);
        CHECK_TRUE(s.states()[0].headJudged);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.0, 0.0);
        CHECK_HEAD(s, 0, Judgement::Perfect, 2.0);
        CHECK_TRUE(s.records()[0].noteType == NoteType::Drag);
        release(s, 2.05, 0);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
    }
    // Same time, Drag + Tap: the Drag auto-hits at its hit time and the press
    // judges the Tap (Drags never consume the press).
    {
        const Chart chart = buildChart({drag(2.0), tap(2.0)});
        // Sorted: line 0, creation order => drag is note 0, tap is note 1.
        GameSession s(chart, false);
        press(s, 2.0, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.0, 0.0); // auto drag
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.0, 0.0); // pressed tap
        CHECK_TRUE(s.records()[0].noteType == NoteType::Drag);
        CHECK_TRUE(s.records()[1].noteType == NoteType::Tap);
        release(s, 2.05, 0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Fake notes never participate: not counted, never judged, not candidates.
    {
        const Chart chart = buildChart({tap(2.0, 0, 0.0, true), flick(2.5, 0, 0.0, true), hold(2.7, 0.3, 0, 0.0, true),
            drag(2.8, 0, 0.0, true), tap(3.0)});
        GameSession s(chart, false);
        CHECK_INT(s.totalJudgements(), 1);
        s.advanceTo(2.0);
        CHECK_INT(s.records().size(), 0);
        press(s, 2.000, 0); // no real note in the window: ignored (Fakes are not candidates)
        release(s, 2.050, 0);
        CHECK_INT(s.records().size(), 0);
        s.advanceTo(2.9);
        for (std::size_t i = 0; i < 4; ++i) CHECK_TRUE(!s.states()[i].headJudged);
        press(s, 3.000, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 4, 3.000, 0.0);
        release(s, 3.05, 0);
        s.advanceTo(4.0);
        CHECK_INT(s.records().size(), 1);
        CHECK_INT(s.totalJudgements(), 1);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
    }
}

// --- 5. Hold: normal press-and-hold ----------------------------------------
void test_hold_normal() {
    // Head Perfect at 2.0, held through end 2.5 => tail Perfect, 2 points, combo +2.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        CHECK_INT(chart.totalJudgements(), 2);
        GameSession s(chart, false);
        s.advanceTo(1.9);
        press(s, 2.000, 2);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        const NoteRuntimeState& mid = s.states()[0];
        CHECK_TRUE(mid.headJudged && mid.holding && !mid.tailJudged);
        CHECK_TRUE(mid.head == Judgement::Perfect);
        CHECK_INT(mid.slot, 2);
        CHECK_NEAR(mid.headJudgedAt, 2.0, 1e-9);
        CHECK_TRUE(!s.finished());

        s.advanceTo(2.200);
        CHECK_TRUE(s.states()[0].holding && !s.states()[0].tailJudged);
        CHECK_INT(s.records().size(), 1);
        s.advanceTo(2.499);
        CHECK_TRUE(s.states()[0].holding && !s.states()[0].tailJudged);
        s.advanceTo(2.500);
        CHECK_TRUE(s.states()[0].tailJudged && !s.states()[0].holding);
        CHECK_INT(s.states()[0].slot, -1);
        CHECK_TAIL(s, 0, Judgement::Perfect, 2.5);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.500, 0.0);
        CHECK_TRUE(s.records()[1].noteType == NoteType::Hold);
        CHECK_TRUE(s.finished());
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));

        // Releasing after the tail was already judged adds nothing.
        release(s, 2.600, 2);
        CHECK_INT(s.records().size(), 2);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Pausing mid-hold: dropInputBindings() clears the physical slot binding but
    // keeps the hold alive; the tail still completes to Perfect and a release of
    // the old slot (if a release event is delivered anyway) changes nothing.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        CHECK_TRUE(s.states()[0].holding);
        s.dropInputBindings();
        CHECK_TRUE(s.states()[0].holding);
        CHECK_INT(s.states()[0].slot, -1);
        release(s, 2.100, 0); // slot no longer bound -> ignored, no Miss
        CHECK_INT(s.records().size(), 1);
        s.advanceTo(2.5);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.5, 0.0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Good head (offset +100 ms): holding through gives a Perfect tail; the
    // result is FC (no Bad/Miss) but not AP; accuracy = (1 + 0.65) / 2 = 0.825.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.100, 0);
        CHECK_RECORD(s, 0, Judgement::Good, false, 0, 2.100, 0.100);
        CHECK_TRUE(s.states()[0].holding);
        s.advanceTo(2.5);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.5, 0.0);
        release(s, 2.6, 0);
        CHECK_RESULT(s, makeResult(1, 1, 0, 0, 2, 2, 825000, 0.825, false, true, true));
    }
    // Releasing exactly at endTime counts as held through: the tail event fires
    // in advanceTo(endTime) before the release is examined => Perfect tail.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        release(s, 2.500, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.5, 0.0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
}

// --- 6. Hold: early release, missed head, Bad head --------------------------
void test_hold_failures() {
    // Early release: head Perfect, tail Miss at the release time.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.000, 1);
        release(s, 2.300, 1);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.300, -0.200);
        CHECK_TAIL(s, 0, Judgement::Miss, 2.3);
        CHECK_TRUE(!s.states()[0].holding);
        CHECK_INT(s.states()[0].slot, -1);
        CHECK_TRUE(s.finished());
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 0, 500000, 0.5, false, false, false));
        // The tail auto event at endTime is a no-op afterwards.
        s.advanceTo(2.7);
        CHECK_INT(s.records().size(), 2);
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 0, 500000, 0.5, false, false, false));
    }
    // Release just before endTime (1 ms early): tail Miss at release time.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        release(s, 2.499, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.499, -0.001);
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 0, 500000, 0.5, false, false, false));
    }
    // Never pressed: head Miss at its deadline, tail Miss at endTime (head
    // first, then tail).
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        s.advanceTo(2.6);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.5, 0.0);
        CHECK_HEAD(s, 0, Judgement::Miss, 2.1800001);
        CHECK_TAIL(s, 0, Judgement::Miss, 2.5);
        CHECK_TRUE(!s.states()[0].holding);
        CHECK_INT(s.states()[0].slot, -1);
        CHECK_TRUE(s.finished());
        CHECK_RESULT(s, makeResult(0, 0, 0, 2, 0, 0, 0, 0.0, false, false, false));
    }
    // Head Bad: cannot continue scoring; tail Miss at endTime. A release after
    // the Bad head changes nothing.
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        press(s, 2.170, 0); // +170 ms => Bad
        CHECK_RECORD(s, 0, Judgement::Bad, false, 0, 2.170, 0.170);
        CHECK_HEAD(s, 0, Judgement::Bad, 2.170);
        CHECK_TRUE(!s.states()[0].holding);
        CHECK_INT(s.states()[0].slot, -1);
        release(s, 2.200, 0);
        CHECK_INT(s.records().size(), 1);
        s.advanceTo(2.6);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.5, 0.0);
        CHECK_TAIL(s, 0, Judgement::Miss, 2.5);
        CHECK_RESULT(s, makeResult(0, 0, 1, 1, 0, 0, 0, 0.0, false, false, false));
    }
    // Head Miss, then a late press after the deadline: no recovery (the head is
    // already judged; the press hits nothing).
    {
        const Chart chart = buildChart({hold(2.0, 0.5)});
        GameSession s(chart, false);
        s.advanceTo(2.3);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        press(s, 2.300, 0);
        release(s, 2.350, 0);
        CHECK_INT(s.records().size(), 1);
        s.advanceTo(2.6);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.5, 0.0);
        CHECK_RESULT(s, makeResult(0, 0, 0, 2, 0, 0, 0, 0.0, false, false, false));
    }
}

// --- 7. Short and zero-length holds -----------------------------------------
void test_hold_short() {
    // Very short hold (20 ms), pressed on time and held past the end: both Perfect.
    {
        const Chart chart = buildChart({hold(2.0, 0.02)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_TRUE(s.states()[0].holding);
        s.advanceTo(2.010); // inside the hold
        CHECK_TRUE(s.states()[0].holding && !s.states()[0].tailJudged);
        s.advanceTo(2.020); // tail time
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.020, 0.0);
        release(s, 2.050, 0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Very short hold, released halfway: tail Miss at the release time.
    {
        const Chart chart = buildChart({hold(2.0, 0.02)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        release(s, 2.010, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.010, -0.010);
        s.advanceTo(2.100);
        CHECK_INT(s.records().size(), 2);
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 0, 500000, 0.5, false, false, false));
    }
    // 1 ms hold, pressed and never released: both Perfect.
    {
        const Chart chart = buildChart({hold(2.0, 0.001)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        s.advanceTo(2.010);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.001, 0.0);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Zero-length hold (holdTime == 0): head and tail are two judgement points at
    // the same hit time; pressing at note.time resolves both immediately
    // (head first, then tail) as Perfect.
    {
        const Chart chart = buildChart({hold(2.0, 0.0)});
        CHECK_INT(chart.totalJudgements(), 2);
        GameSession s(chart, false);
        press(s, 2.000, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.000, 0.0);
        CHECK_TRUE(s.states()[0].headJudged);
        CHECK_TRUE(s.states()[0].tailJudged);
        CHECK_TRUE(!s.states()[0].holding);
        s.advanceTo(2.001); // the scheduled tail event is a no-op
        CHECK_INT(s.records().size(), 2);
        release(s, 2.010, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Zero-length hold pressed slightly late (1 microsecond after note.time):
    // the tail event fires before the head but is deferred, so the press still
    // produces head + tail Perfect (the old engine judged the tail Miss first).
    {
        const Chart chart = buildChart({hold(2.0, 0.0)});
        GameSession s(chart, false);
        press(s, 2.000001, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000001, 0.000001);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.000001, 0.000001);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Zero-length hold, pressed and released at the same instant: the release
    // is at/after endTime, so it counts as held through => Perfect tail.
    {
        const Chart chart = buildChart({hold(2.0, 0.0)});
        GameSession s(chart, false);
        press(s, 2.000, 0);
        release(s, 2.000, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.000, 0.0);
        s.advanceTo(2.100); // the scheduled tail event is a no-op
        CHECK_INT(s.records().size(), 2);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Zero-length hold never pressed: the deferred tail resolves together with
    // the head Miss at the head deadline (head first, then tail).
    {
        const Chart chart = buildChart({hold(2.0, 0.0)});
        GameSession s(chart, false);
        s.advanceTo(2.1); // tail event fired but was deferred; head deadline not reached
        CHECK_INT(s.records().size(), 0);
        CHECK_TRUE(!s.states()[0].headJudged && !s.states()[0].tailJudged);
        s.advanceTo(2.2); // head deadline 2.1800001
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.1800001, 0.1800001);
        CHECK_RESULT(s, makeResult(0, 0, 0, 2, 0, 0, 0, 0.0, false, false, false));
    }
    // Zero-length hold pressed late (after its nominal tail time, inside the
    // head window): the deferred tail resolves with the head, ordered head ->
    // tail, both Perfect at the input time.
    {
        const Chart chart = buildChart({hold(2.0, 0.0)});
        GameSession s(chart, false);
        press(s, 2.050, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.050, 0.050);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.050, 0.050);
        CHECK_TRUE(!s.states()[0].holding);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // A 100 ms hold pressed after its end (at +150 ms): the head is Good, the
    // tail is Miss because the hold interval was never held; records stay in
    // head -> tail order at the input time.
    {
        const Chart chart = buildChart({hold(2.0, 0.1)});
        GameSession s(chart, false);
        press(s, 2.150, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Good, false, 0, 2.150, 0.150);
        CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 2.150, 0.050);
        CHECK_TRUE(!s.states()[0].holding);
        // Head Good (combo 1, maxCombo 1) then tail Miss (combo 0):
        // accuracy = (0 + 0.65) / 2 = 0.325 -> score 325000.
        CHECK_RESULT(s, makeResult(0, 1, 0, 1, 1, 0, 325000, 0.325, false, false, false));
    }
}

// --- 8. Long hold spanning several automatic Miss deadlines -----------------
void test_hold_across_miss_deadlines() {
    const Chart chart = buildChart({hold(1.0, 1.0), tap(1.1), tap(1.3), flick(1.5)});
    CHECK_INT(chart.totalJudgements(), 5);
    GameSession s(chart, false);
    press(s, 1.000, 0); // head Perfect
    CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.000, 0.0);
    CHECK_TRUE(s.states()[0].holding);
    s.advanceTo(1.200);
    CHECK_TRUE(s.states()[0].holding);
    CHECK_INT(s.records().size(), 1); // tap(1.1) not due yet
    s.advanceTo(1.900);
    // tap 1.1 -> Miss at 1.2800001, tap 1.3 -> Miss at 1.4800001, flick 1.5 -> Miss at 1.6800001
    CHECK_INT(s.records().size(), 4);
    CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 1.2800001, 0.1800001);
    CHECK_RECORD(s, 2, Judgement::Miss, false, 2, 1.4800001, 0.1800001);
    CHECK_RECORD(s, 3, Judgement::Miss, false, 3, 1.6800001, 0.1800001);
    CHECK_TRUE(s.states()[0].holding);
    CHECK_TRUE(!s.states()[0].tailJudged);
    s.advanceTo(2.000);
    // The hold tail still completes as Perfect at its end time.
    CHECK_INT(s.records().size(), 5);
    CHECK_RECORD(s, 4, Judgement::Perfect, true, 0, 2.000, 0.0);
    CHECK_TRUE(!s.states()[0].holding);
    CHECK_TAIL(s, 0, Judgement::Perfect, 2.0);
    CHECK_TRUE(s.finished());
    release(s, 2.100, 0);
    CHECK_INT(s.records().size(), 5);
    // P=2 (head+tail), M=3, total=5; combo: 1 -> 0,0,0 -> 1; maxCombo 1.
    CHECK_RESULT(s, makeResult(2, 0, 0, 3, 1, 1, 400000, 0.4, false, false, false));
}

// --- 9. Autoplay -------------------------------------------------------------
void test_autoplay() {
    const Chart chart = buildChart({tap(1.0), flick(1.5), drag(2.0), hold(2.5, 0.4), tap(2.7, 0, 0.0, true),
        hold(3.0, 0.05), hold(3.5, 0.0), hold(3.7, 0.3, 0, 0.0, true)});
    // Non-fake points: tap 1 + flick 1 + drag 1 + hold 2 + short hold 2 + zero hold 2 = 9.
    CHECK_INT(chart.totalJudgements(), 9);

    // Manual input is ignored in autoplay and does not advance the clock.
    {
        GameSession s(chart, true);
        CHECK_TRUE(s.autoplay());
        press(s, 1.0, 0);
        press(s, 1.0, 1, true, 0.5);
        release(s, 1.0, 0);
        CHECK_INT(s.records().size(), 0);
        CHECK_NEAR(s.currentTime(), 0.0, 1e-12);
        CHECK_TRUE(!s.finished());
    }

    // Advance + finish: every judgement is Perfect.
    {
        GameSession s(chart, true);
        s.advanceTo(4.2);
        CHECK_TRUE(s.finished());
        CHECK_INT(s.records().size(), 9);
        for (const JudgeRecord& r : s.records()) {
            CHECK_TRUE(r.judgement == Judgement::Perfect);
            CHECK_NEAR(r.offsetSec, 0.0, 1e-12);
        }
        // 3 hold tails: 2.9 (2.5+0.4), 3.05, 3.5.
        int tails = 0;
        for (const JudgeRecord& r : s.records()) {
            if (r.tail) {
                ++tails;
                CHECK_TRUE(r.noteType == NoteType::Hold);
                CHECK_NEAR(r.offsetSec, 0.0, 1e-12);
            }
        }
        CHECK_INT(tails, 3);
        // Fake hold and fake tap were never touched.
        CHECK_TRUE(!s.states()[4].headJudged);
        CHECK_TRUE(!s.states()[7].headJudged);
        CHECK_TRUE(s.states()[3].headJudged && s.states()[3].tailJudged);
        CHECK_TRUE(s.states()[3].head == Judgement::Perfect && s.states()[3].tail == Judgement::Perfect);
        CHECK_TRUE(!s.states()[3].holding);
        CHECK_TRUE(s.states()[6].tailJudged && s.states()[6].tail == Judgement::Perfect); // zero-length hold
        CHECK_RESULT(s, makeResult(9, 0, 0, 0, 9, 9, 1000000, 1.0, true, true, true));
    }

    // finish() alone drains the whole timeline and yields the same result.
    {
        GameSession s(chart, true);
        s.finish();
        CHECK_TRUE(s.finished());
        CHECK_INT(s.records().size(), 9);
        CHECK_RESULT(s, makeResult(9, 0, 0, 0, 9, 9, 1000000, 1.0, true, true, true));
        // Last auto event: the zero-length hold's tail at 3.5 (the fake hold at
        // 3.7 is never scheduled).
        CHECK_NEAR(s.currentTime(), 3.5, 1e-9);
    }
}

// --- 10. Pointer selection: time distance, then x, then index ---------------
void test_pointer_selection() {
    // Three notes at the same time on different lines/positions:
    //   A: line 0, positionX -2  -> x = 0.5 - 2*0.05625 = 0.3875
    //   B: line 1, positionX +2  -> x = 0.5 + 2*0.05625 = 0.6125
    //   C: line 2, positionX  0  -> x = 0.5
    {
        const Chart chart = buildChart({tap(2.0, 0, -2.0), tap(2.0, 1, 2.0), tap(2.0, 2, 0.0)}, 3);
        GameSession s(chart, false);
        CHECK_NEAR(s.noteXNormalized(0, 2.0), stageX(-2.0), 1e-12); // ~0.3875
        CHECK_NEAR(s.noteXNormalized(1, 2.0), stageX(2.0), 1e-12);  // ~0.6125
        CHECK_NEAR(s.noteXNormalized(2, 2.0), 0.5000, 1e-12);
        // Same time distance (all 0): nearest x wins.
        press(s, 2.000, 100, true, 0.62); // nearest B
        press(s, 2.000, 101, true, 0.39); // nearest A
        press(s, 2.000, 102, true, 0.50); // nearest C
        CHECK_INT(s.records().size(), 3);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 1, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 2, Judgement::Perfect, false, 2, 2.000, 0.0);
        release(s, 2.050, 100, true);
        release(s, 2.050, 101, true);
        release(s, 2.050, 102, true);
        CHECK_RESULT(s, makeResult(3, 0, 0, 0, 3, 3, 1000000, 1.0, true, true, true));
    }
    // Same x distance (identical x, same time): lowest index wins.
    {
        const Chart chart = buildChart({tap(2.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.000, 100, true, 0.50);
        press(s, 2.000, 101, true, 0.50);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.000, 0.0);
    }
    // Different times, symmetric around the input: equal time distance, so the
    // pointer's x chooses between A (2.0, x 0.3875) and B (2.1, x 0.6125).
    {
        const Chart chart = buildChart({tap(2.0, 0, -2.0), tap(2.1, 1, 2.0)}, 2);
        {
            GameSession s(chart, false);
            press(s, 2.050, 100, true, 0.60); // x near B => B even though B is later
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 1, 2.050, -0.050);
            release(s, 2.080, 100, true);
        }
        {
            GameSession s(chart, false);
            press(s, 2.050, 100, true, 0.40); // x near A => A even though A is earlier
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.050, 0.050);
            release(s, 2.080, 100, true);
        }
    }
    // Time distance is the primary key among notes the click actually lands on:
    // A (2.0, x 0.5) and B (2.08, x 0.528125) both overlap the click at
    // (0.535, 0.5); the click is closer to B's x, but A is 30 ms away and B is
    // 50 ms away => A is selected.
    {
        const Chart chart = buildChart({tap(2.0, 0, 0.0), tap(2.08, 1, 0.5)}, 2); // A x=0.5, B x=0.528125
        GameSession s(chart, false);
        press(s, 2.030, 100, true, 0.535);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.030, 0.030);
        release(s, 2.060, 100, true, 0.535);
        // B is still unjudged; advance to its deadline and let it miss.
        s.advanceTo(2.4);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 2.2600001, 0.1800001);
    }
    // Keyboard ignores x: equal time distance (2.05 to both A at 2.0 and B at
    // 2.1) resolves to the lower note index; the next press takes the other.
    {
        const Chart chart = buildChart({tap(2.0, 0, -2.0), tap(2.1, 1, 2.0)}, 2);
        GameSession s(chart, false);
        press(s, 2.050, 0); // tie => lower index (note 0)
        press(s, 2.050, 1); // note 0 is judged; gets note 1
        release(s, 2.060, 0);
        release(s, 2.070, 1);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.050, 0.050);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.050, -0.050);
        CHECK_RESULT(s, makeResult(2, 0, 0, 0, 2, 2, 1000000, 1.0, true, true, true));
    }
    // Pointer x is compared with the note's position at the *input* time (notes
    // move with their judge line). Line 0 slides left at -0.225 stage widths per
    // second: note A (at 1.0, line 0, positionX 0) is at x=0.275 at hit time and
    // at x=0.257 when the input arrives at 1.08. Note B (at 1.16, static line 1)
    // sits at x=0.266. Input at 1.08, x=0.25: time distance is 0.08 for both;
    // using current positions A is 0.007 away and B 0.016 => A. (Using the hit
    // position 0.275 for A would give 0.025 vs 0.016 and pick B.)
    {
        Chart chart = buildChart({tap(1.0, 0, 0.0), tap(1.16, 1, -4.16)}, 2);
        chart.lines[0].moveX.push_back({0.0, 2.0, 0.0, -0.45, Ease{}});
        GameSession s(chart, false);
        CHECK_NEAR(s.noteXNormalized(0, 1.0), 0.275, 1e-9);
        CHECK_NEAR(s.noteXNormalized(0, 1.08), 0.257, 1e-9);
        CHECK_NEAR(s.noteXNormalized(1, 1.08), stageX(-4.16), 1e-9); // ~0.266
        press(s, 1.080, 100, true, 0.25);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.080, 0.080);
        release(s, 1.100, 100, true);
        // B is still unjudged; advance to its deadline and let it miss.
        s.advanceTo(1.4);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 1.3400001, 0.1800001);
    }
    // Clicks outside the 16:9 stage are letterbox / off-stage positions: they
    // are never clamped onto edge notes and hit nothing. The four slots still
    // occupy their down state until released, and the untouched notes later
    // miss at their deadlines.
    {
        const Chart chart = buildChart({tap(2.0, 0, -2.0), tap(2.0, 1, 2.0)}, 2); // x 0.3875 / 0.6125
        GameSession s(chart, false);
        press(s, 2.000, 100, true, -5.0, 0.5); // far left of the stage
        press(s, 2.000, 101, true, 5.0, 0.5);  // far right of the stage
        press(s, 2.000, 102, true, 0.50, -0.10); // above the stage
        press(s, 2.000, 103, true, 0.50, 1.10);  // below the stage
        CHECK_INT(s.records().size(), 0);
        release(s, 2.020, 100, true, -5.0, 0.5);
        release(s, 2.020, 101, true, 5.0, 0.5);
        release(s, 2.020, 102, true, 0.50, -0.10);
        release(s, 2.020, 103, true, 0.50, 1.10);
        s.advanceTo(2.4);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 2.1800001, 0.1800001);
    }
    // A note sitting exactly on the stage's left edge (x = 0) is hittable at
    // x = 0, but a click just outside the stage is rejected before the hit test
    // (it is within the head's forgiveness band, yet outside the stage).
    {
        const double edgePos = -0.5 / static_cast<double>(kPgrWidth);
        const Chart chart = buildChart({tap(2.0, 0, edgePos)}, 1);
        CHECK_NEAR(stageX(edgePos), 0.0, 1e-12);
        {
            GameSession s(chart, false);
            press(s, 2.000, 100, true, 0.0, 0.5);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        }
        {
            GameSession s(chart, false);
            press(s, 2.000, 100, true, -0.01, 0.5); // off stage, not clamped
            CHECK_INT(s.records().size(), 0);
            release(s, 2.020, 100, true, -0.01, 0.5);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
    }
    // Non-finite x or y falls back to the stage centre axis (0.5) independently;
    // notes at the centre are still hittable that way.
    {
        const Chart chart = buildChart({tap(2.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.000, 100, true, std::nan(""), 0.5); // x -> 0.5, y = 0.5
        press(s, 2.000, 101, true, 0.5, std::nan("")); // x = 0.5, y -> 0.5
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.000, 0.0);
    }
}

// --- 10b. Pointer hit geometry: the click must land on the drawn note ------
void test_pointer_hit_geometry() {
    // A click on empty stage space scores nothing: it neither judges nor
    // consumes a note, and the note later misses at its deadline. (No motion
    // needed: the note sits at its judge line, x=0.5, y=0.5, at t=2.0.)
    {
        const Chart chart = buildChart({tap(2.0, 0, 0.0)});
        {
            GameSession s(chart, false);
            press(s, 2.000, 100, true, 0.50, 0.25); // empty space above the note
            CHECK_INT(s.records().size(), 0);
            CHECK_INT(s.records().size(), 0);
            release(s, 2.020, 100, true, 0.50, 0.25);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
        {
            // On the judge line but beside the note (head half width is
            // 0.105/2 stage widths plus tolerance, about 0.057 in xNorm).
            GameSession s(chart, false);
            press(s, 2.000, 100, true, 0.62, 0.50);
            CHECK_INT(s.records().size(), 0);
            CHECK_INT(s.records().size(), 0);
            release(s, 2.020, 100, true, 0.62, 0.50);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
    }

    // The click has to match the note's actual screen position. With scroll
    // motion enabled, a note at 2.0 (positionX +2, x = 0.6125) is still 0.03
    // stage units above the line 50 ms early: y = 0.5 - 0.05 * 1.0 * 0.6 = 0.47.
    // Clicking that spot hits; clicking the old "anywhere on the stage" points
    // (the judge line at y = 0.5, or the mirrored spot at 0.53) does not.
    {
        Chart chart = buildChart({tap(2.0, 0, 2.0)});
        enableMotion(chart);
        const double x = stageX(2.0);
        const double y = noteHeadY(2.0, 1.95);
        CHECK_NEAR(x, 0.6125, 1e-6);
        CHECK_NEAR(y, 0.47, 1e-7);
        {
            GameSession s(chart, false);
            press(s, 1.950, 100, true, x, y);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.950, -0.050);
            release(s, 1.970, 100, true, x, y);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
        }
        {
            GameSession s(chart, false);
            press(s, 1.950, 100, true, x, 0.50); // judge line: the note is 0.03 above
            press(s, 1.950, 101, true, x, 0.53); // mirrored position below the line
            CHECK_INT(s.records().size(), 0);
            CHECK_INT(s.records().size(), 0);
            release(s, 1.970, 100, true, x, 0.50);
            release(s, 1.970, 101, true, x, 0.53);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
    }

    // Above vs below: at 2.05 a note at 2.1 is 0.03 stage units from the line.
    // The normal (above) note is at y = 0.47 and the below note at y = 0.53;
    // each is only hittable on its own side, and the judge line (0.50) is
    // outside both heads' vertical tolerance.
    {
        Note lower = tap(2.1, 0, 0.0);
        lower.below = true;
        Chart chart = buildChart({tap(2.1, 0, 0.0), lower}, 1);
        enableMotion(chart);
        CHECK_NEAR(noteHeadY(2.1, 2.05), 0.47, 1e-7);
        CHECK_NEAR(noteHeadY(2.1, 2.05, true), 0.53, 1e-7);
        {
            GameSession s(chart, false);
            press(s, 2.050, 100, true, 0.50, 0.53); // below note (index 1)
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 1, 2.050, -0.050);
            release(s, 2.070, 100, true, 0.50, 0.53);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 2);
            CHECK_RECORD(s, 1, Judgement::Miss, false, 0, 2.2800001, 0.1800001);
        }
        {
            GameSession s(chart, false);
            press(s, 2.050, 100, true, 0.50, 0.47); // above note (index 0)
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.050, -0.050);
        }
        {
            GameSession s(chart, false);
            press(s, 2.050, 100, true, 0.50, 0.50); // judge line: on neither note
            CHECK_INT(s.records().size(), 0);
            release(s, 2.070, 100, true, 0.50, 0.50);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 2);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.2800001, 0.1800001);
            CHECK_RECORD(s, 1, Judgement::Miss, false, 1, 2.2800001, 0.1800001);
        }
    }

    // Rotated judge line: rotation 90 deg clockwise, line x offset 0.25. The
    // note (positionX +2, at 2.0) sits at local u = 2 * 0.05625 * 16/9 = 0.2
    // stage units along the line, which now points down: at hit time its head is
    //   xNorm = 0.5 + 0.25 = 0.75, y = 0.5 + 0.2 = 0.70,
    // not at the old x-only estimate (0.8625, 0.50). A 50 ms early click lands
    // at x = 0.75 + 0.03 / (16/9) = 0.766875, y = 0.70 because the head offset
    // rotates with the line too. The head rectangle rotates as well: its long
    // axis (local u) runs along screen y and its short axis (local v) along
    // screen x.
    {
        Chart chart = buildChart({tap(2.0, 0, 2.0)}, 1);
        chart.lines[0].moveX.push_back({0.0, 100.0, 0.25, 0.25, Ease{}});
        chart.lines[0].rotate.push_back({0.0, 100.0, 90.0, 90.0, Ease{}});
        enableMotion(chart);
        const double u = 2.0 * static_cast<double>(kPgrWidth) * kStageAspect; // 0.2
        const double cx = (0.5 + 0.25) * kStageAspect;
        const double expectedX = cx / kStageAspect; // 0.75
        const double expectedY = 0.50 + u;          // 0.70
        CHECK_NEAR(expectedX, 0.75, 1e-6);
        CHECK_NEAR(expectedY, 0.70, 1e-6);
        {
            const NoteGeometry geo = noteGeometryAt(chart, 0, 2.0);
            CHECK_TRUE(geo.valid);
            CHECK_TRUE(geo.above);
            CHECK_NEAR(geo.u, u, 1e-12);
            CHECK_NEAR(geo.headX / kStageAspect, expectedX, 1e-9);
            CHECK_NEAR(geo.headY, expectedY, 1e-9);
            CHECK_TRUE(hitTestNote(geo, expectedX, expectedY, true));
            CHECK_TRUE(!hitTestNote(geo, expectedX, 0.50, true));
        }
        {
            GameSession s(chart, false);
            press(s, 2.000, 100, true, expectedX, expectedY);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
            release(s, 2.020, 100, true, expectedX, expectedY);
        }
        {
            GameSession s(chart, false);
            press(s, 2.000, 100, true, 0.75, 0.50);               // line centre, not the note
            press(s, 2.000, 101, true, stageX(2.0) + 0.25, 0.50); // old x-only estimate
            CHECK_INT(s.records().size(), 0);
            release(s, 2.020, 100, true, 0.75, 0.50);
            release(s, 2.020, 101, true, stageX(2.0) + 0.25, 0.50);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
        {
            // 50 ms early: vHead = +0.03 along the rotated normal (+x on
            // screen), so the head is at xNorm = 0.766875, y = 0.70.
            GameSession s(chart, false);
            press(s, 1.950, 100, true, 0.75 + 0.03 / kStageAspect, 0.70);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.950, -0.050);
        }
        {
            // 0.07 off along the rotated long axis (screen y) still lands on
            // the head; 0.03 off across the short axis (screen x, 0.0533 stage
            // units) is outside the 0.009 + 0.008 half height.
            GameSession s(chart, false);
            press(s, 2.000, 100, true, 0.75, 0.70 + 0.070); // on the head
            press(s, 2.000, 101, true, 0.75 + 0.030, 0.70); // across the head
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        }
    }

    // Hold: a click on the visible body (not the head) starts the hold, and a
    // click on the head does too; a click beside the narrower body misses.
    // hold(3.0, 0.5): at t=3.0 the head is at (0.5, 0.5) and the body runs up
    // to y = 0.5 - 0.5 * 1.0 * 0.6 = 0.20. Body half width is
    // 0.72 * 0.105 * 16/9 / 2 = 0.0672 stage units (+0.008 tolerance), i.e.
    // 0.0423 in xNorm, narrower than the head's 0.057.
    {
        Chart chart = buildChart({hold(3.0, 0.5, 0, 0.0)}, 1);
        enableMotion(chart);
        {
            GameSession s(chart, false);
            press(s, 3.000, 100, true, 0.50, 0.25); // on the body, far from the head
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 3.000, 0.0);
            release(s, 3.050, 100, true, 0.50, 0.25); // released early => tail Miss
            CHECK_INT(s.records().size(), 2);
            CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 3.050, -0.450);
        }
        {
            GameSession s(chart, false);
            press(s, 3.000, 100, true, 0.50, 0.50); // on the head
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 3.000, 0.0);
            s.advanceTo(3.6); // held through: tail completes at 3.5
            CHECK_INT(s.records().size(), 2);
            CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 3.500, 0.0);
            release(s, 3.600, 100, true, 0.50, 0.50);
        }
        {
            GameSession s(chart, false);
            press(s, 3.000, 100, true, 0.56, 0.25); // beside the narrow body
            CHECK_INT(s.records().size(), 0);
            release(s, 3.020, 100, true, 0.56, 0.25);
            s.advanceTo(3.6);
            CHECK_INT(s.records().size(), 2); // head Miss at 3.18..., tail Miss at 3.5
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 3.1800001, 0.1800001);
            CHECK_RECORD(s, 1, Judgement::Miss, true, 0, 3.500, 0.0);
        }
    }

    // A Hold stays anchored after its head time; a speed change affects the
    // remaining tail distance, not the position of the consumed head.
    {
        Chart chart = buildChart({hold(3.0, 1.0)}, 1);
        chart.lines[0].speed.push_back({3.5, 4.0, 2.0, 2.0, Ease{}});
        enableMotion(chart);
        const auto before = noteGeometryAt(chart, 0, 2.75);
        const auto during = noteGeometryAt(chart, 0, 3.75);
        const auto atEnd = noteGeometryAt(chart, 0, 4.0);
        CHECK_NEAR(before.vHead, 0.25 * kPgrHeight, 1e-8);
        CHECK_NEAR(during.vHead, 0.0, 1e-8);
        CHECK_NEAR(during.vTail, 0.5 * kPgrHeight, 1e-8);
        CHECK_NEAR(atEnd.vTail, 0.0, 1e-8);
    }

    // The time window is unchanged: clicking the note's drawn position 190 ms
    // early still does not score, while a click on its drawn position exactly at
    // the Bad boundary (180 ms late) scores Bad.
    {
        Chart chart = buildChart({tap(2.0, 0, 0.0)});
        enableMotion(chart);
        {
            GameSession s(chart, false);
            const double earlyY = noteHeadY(2.0, 1.81); // 0.5 - 0.19 * 0.6 = 0.386
            CHECK_NEAR(earlyY, 0.386, 1e-7);
            press(s, 1.810, 100, true, 0.50, earlyY);
            CHECK_INT(s.records().size(), 0);
            release(s, 1.820, 100, true, 0.50, earlyY);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
        {
            GameSession s(chart, false);
            const double lateY = noteHeadY(2.0, 2.18); // 0.5 - (-0.18) * 0.6 = 0.608
            CHECK_NEAR(lateY, 0.608, 1e-7);
            press(s, 2.180, 100, true, 0.50, lateY);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Bad, false, 0, 2.180, 0.180);
        }
    }

    // Keyboard (non-pointer) slots remain position-agnostic: a press at 2.10
    // scores Good (+0.10) even though the note is drawn at y = 0.56 then, while
    // a pointer at the judge line (0.50) misses; a non-pointer event with
    // xNorm/yNorm at a stage corner still hits.
    {
        Chart chart = buildChart({tap(2.0, 0, 0.0)});
        enableMotion(chart);
        CHECK_NEAR(noteHeadY(2.0, 2.10), 0.56, 1e-7);
        {
            GameSession s(chart, false);
            press(s, 2.100, 0); // keyboard slot, position ignored
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Good, false, 0, 2.100, 0.100);
            release(s, 2.120, 0);
        }
        {
            GameSession s(chart, false);
            press(s, 2.100, 100, true, 0.50, 0.50); // pointer on the judge line misses
            CHECK_INT(s.records().size(), 0);
            release(s, 2.120, 100, true, 0.50, 0.50);
            s.advanceTo(2.4);
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        }
        {
            GameSession s(chart, false);
            press(s, 2.000, 0, false, 0.0, 0.0); // corner coords, non-pointer => hit
            CHECK_INT(s.records().size(), 1);
            CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        }
    }
}

// --- 11. Equal-time ordering of automatic events and inputs -----------------
void test_equal_time_ordering() {
    // Hold tail at 2.5 and a Tap at 2.5: the tail auto-completes first (kind 2
    // at that time), then the press at 2.5 judges the Tap. Both Perfect, combo 3.
    {
        const Chart chart = buildChart({hold(2.0, 0.5), tap(2.5)});
        GameSession s(chart, false);
        press(s, 2.000, 0); // hold head
        press(s, 2.500, 1); // tap at the same instant as the hold tail
        CHECK_INT(s.records().size(), 3);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, true, 0, 2.500, 0.0);
        CHECK_RECORD(s, 2, Judgement::Perfect, false, 1, 2.500, 0.0);
        release(s, 2.550, 0);
        release(s, 2.550, 1);
        CHECK_RESULT(s, makeResult(3, 0, 0, 0, 3, 3, 1000000, 1.0, true, true, true));
    }
    // A Tap exactly at another Tap's Miss deadline: the Miss deadline (kind 1)
    // is processed before the input at the same timestamp; the input then
    // judges the second Tap at offset 0.
    {
        const double deadline = 2.0 + kBadWindow + 1e-7;
        const Chart chart = buildChart({tap(2.0), tap(deadline)});
        GameSession s(chart, false);
        press(s, deadline, 0);
        CHECK_INT(s.records().size(), 2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, deadline, deadline - 2.0);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, deadline, 0.0);
        release(s, deadline + 0.05, 0);
        CHECK_RESULT(s, makeResult(1, 0, 0, 1, 1, 1, 500000, 0.5, false, false, false));
    }
}

// --- 12. Score, accuracy, Good weight, AP/FC/cleared flags ------------------
void test_score_and_flags() {
    // 5 taps: 2 Perfect, 2 Good, 1 Miss.
    // accuracy = (2 + 2*0.65) / 5 = 0.66; score = floor(0.66*1e6) = 660000.
    // Combo: P,P,G,G then Miss => maxCombo 4, combo 0. No FC (Miss), no AP.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0), tap(4.0), tap(5.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0); // P on 1.0
        press(s, 2.100, 0);
        release(s, 2.150, 0); // Good (+0.1) on 2.0
        press(s, 3.000, 0);
        release(s, 3.050, 0); // P on 3.0
        press(s, 3.900, 0);
        release(s, 3.950, 0); // Good (-0.1) on 4.0
        s.advanceTo(5.3);     // 5.0 is never hit => Miss at 5.1800001
        CHECK_INT(s.records().size(), 5);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.000, 0.0);
        CHECK_RECORD(s, 1, Judgement::Good, false, 1, 2.100, 0.100);
        CHECK_RECORD(s, 2, Judgement::Perfect, false, 2, 3.000, 0.0);
        CHECK_RECORD(s, 3, Judgement::Good, false, 3, 3.900, -0.100);
        CHECK_RECORD(s, 4, Judgement::Miss, false, 4, 5.1800001, 0.1800001);
        CHECK_RESULT(s, makeResult(2, 2, 0, 1, 4, 0, 660000, 0.66, false, false, false));
        CHECK_TRUE(s.finished());
    }
    // All Good: accuracy = 0.65 exactly, score 650000, FC (no Bad/Miss) but not
    // AP, and not cleared (0.65 < 0.70).
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.100, 0);
        release(s, 1.150, 0);
        press(s, 2.100, 0);
        release(s, 2.150, 0);
        s.advanceTo(2.5);
        CHECK_RESULT(s, makeResult(0, 2, 0, 0, 2, 2, 650000, 0.65, false, true, false));
    }
    // Exact cleared boundary: 7 judgements = 1 Perfect + 6 Good + 0 Miss.
    // weighted = 20 + 78 = 98, denominator 140 => accuracy exactly 0.70,
    // score 700000, cleared = true (0.70 >= 0.70), FC true, AP false.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0), tap(4.0), tap(5.0), tap(6.0), tap(7.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        for (int i = 0; i < 6; ++i) {
            const double t = 2.0 + 1.0 * i;
            press(s, t + 0.1, 0);
            release(s, t + 0.15, 0);
        }
        s.advanceTo(7.3);
        CHECK_RESULT(s, makeResult(1, 6, 0, 0, 7, 7, 700000, 0.70, false, true, true));
    }
    // All Perfect: AP + FC + cleared, score 1,000,000.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0)});
        GameSession s(chart, false);
        for (int i = 0; i < 3; ++i) {
            press(s, 1.0 + i, 0);
            release(s, 1.05 + i, 0);
        }
        s.advanceTo(3.3);
        CHECK_RESULT(s, makeResult(3, 0, 0, 0, 3, 3, 1000000, 1.0, true, true, true));
    }
    // One Bad breaks FC/AP and resets combo: P + Bad => accuracy 0.5, score 500000.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        press(s, 2.170, 0);
        release(s, 2.200, 0);
        s.advanceTo(2.3);
        CHECK_RESULT(s, makeResult(1, 0, 1, 0, 1, 0, 500000, 0.5, false, false, false));
    }
    // Combo reset: P, P, Miss, P => maxCombo 2, combo 1; accuracy 3/4 = 0.75,
    // score 750000, cleared true (0.75 >= 0.70), FC false.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0), tap(4.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        press(s, 2.000, 0);
        release(s, 2.050, 0);
        s.advanceTo(3.3);
        CHECK_TRUE(!s.finished());
        press(s, 4.000, 0);
        release(s, 4.050, 0);
        s.advanceTo(4.2);
        CHECK_RESULT(s, makeResult(3, 0, 0, 1, 2, 1, 750000, 0.75, false, false, true));
    }
    // Floor: 1 Perfect + 2 Miss => accuracy 1/3, score = floor(333333.33) = 333333.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        s.advanceTo(3.3);
        // P (combo 1), then two Misses (combo 0): maxCombo 1, current combo 0.
        CHECK_RESULT(s, makeResult(1, 0, 0, 2, 1, 0, 333333, 1.0 / 3.0, false, false, false));
    }
    // Good weight with 3 judgements: 1 Perfect + 1 Good + 1 Miss:
    // accuracy = (1 + 0.65) / 3 = 0.55; score = 550000.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0), tap(3.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        press(s, 2.100, 0);
        release(s, 2.150, 0);
        s.advanceTo(3.3);
        CHECK_RESULT(s, makeResult(1, 1, 0, 1, 2, 0, 550000, 0.55, false, false, false));
    }
    // Partial (not finished) result uses the chart's total judgement count as
    // the accuracy denominator: 1 Perfect out of a 2-Tap chart => 0.5 / 500000.
    {
        const Chart chart = buildChart({tap(1.0), tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.000, 0);
        release(s, 1.050, 0);
        CHECK_TRUE(!s.finished());
        const PlayResult r = s.result();
        CHECK_INT(r.perfect, 1);
        CHECK_INT(r.totalJudgements, 2);
        CHECK_INT(r.score, 500000);
        CHECK_NEAR(r.accuracy, 0.5, 1e-12);
        CHECK_TRUE(!r.allPerfect && !r.fullCombo && !r.cleared);
    }
}

// --- 13. Input time clamping, stale/invalid inputs, clock monotonicity ------
void test_input_clamping_and_invalid() {
    // Stale input (input.time < already-advanced time) is clamped to the current
    // time and judged there: note at 2.4, advanced to 2.5, stale 1.0 input =>
    // Good at 2.5 with offset +0.1.
    {
        const Chart chart = buildChart({tap(2.4)});
        GameSession s(chart, false);
        s.advanceTo(2.5);
        press(s, 1.0, 0);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Good, false, 0, 2.500, 0.100);
        CHECK_HEAD(s, 0, Judgement::Good, 2.5);
        release(s, 2.6, 0);
        CHECK_RESULT(s, makeResult(0, 1, 0, 0, 1, 1, 650000, 0.65, false, true, false));
    }
    // Stale input after the note's deadline: the note is already Miss; the
    // press hits nothing and changes nothing.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        s.advanceTo(2.3);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
        press(s, 1.0, 0);
        release(s, 1.1, 0);
        CHECK_INT(s.records().size(), 1);
        CHECK_RESULT(s, makeResult(0, 0, 0, 1, 0, 0, 0, 0.0, false, false, false));
    }
    // Input at exactly the current time works; onInput advances currentTime to
    // the clamped input time.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        s.advanceTo(2.0);
        press(s, 2.0, 0);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.0, 0.0);
        CHECK_NEAR(s.currentTime(), 2.0, 1e-12);
        release(s, 2.05, 0);
        CHECK_NEAR(s.currentTime(), 2.05, 1e-12);
    }
    // advanceTo never moves backwards; non-finite advance times are ignored.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        s.advanceTo(2.0);
        s.advanceTo(1.0);
        CHECK_NEAR(s.currentTime(), 2.0, 1e-12);
        s.advanceTo(std::nan(""));
        CHECK_NEAR(s.currentTime(), 2.0, 1e-12);
        s.advanceTo(std::numeric_limits<double>::infinity());
        CHECK_NEAR(s.currentTime(), 2.0, 1e-12);
    }
    // A non-finite input timestamp is ignored entirely.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, std::nan(""), 0);
        release(s, std::nan(""), 0);
        CHECK_INT(s.records().size(), 0);
        CHECK_NEAR(s.currentTime(), 0.0, 1e-12);
        s.advanceTo(2.2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
    }
    // Invalid (negative) slot is ignored.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 2.0, -1);
        CHECK_INT(s.records().size(), 0);
        CHECK_TRUE(!s.states()[0].headJudged);
        s.advanceTo(2.2);
        CHECK_RECORD(s, 0, Judgement::Miss, false, 0, 2.1800001, 0.1800001);
    }
    // Input at a time before the note's window (-181 ms) is not a candidate even
    // when another valid slot is pressed later at the hit time.
    {
        const Chart chart = buildChart({tap(2.0)});
        GameSession s(chart, false);
        press(s, 1.819, 0); // too early
        release(s, 1.900, 0);
        press(s, 2.000, 1); // different slot, on time
        release(s, 2.050, 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 2.000, 0.0);
        CHECK_INT(s.records().size(), 1);
    }
}

// --- 14. Empty charts and all-Fake charts -----------------------------------
void test_empty_and_fake() {
    // No notes at all: total 0, finished immediately, zeroed result (agreed
    // empty-chart semantics: accuracy 0.0, score 0, cleared/AP/FC false).
    {
        const Chart chart = buildChart({}, 2);
        CHECK_INT(chart.totalJudgements(), 0);
        GameSession s(chart, false);
        CHECK_INT(s.totalJudgements(), 0);
        CHECK_TRUE(s.finished());
        CHECK_TRUE(!s.autoplay());
        CHECK_NEAR(s.currentTime(), 0.0, 1e-12);
        press(s, 1.0, 0);
        release(s, 1.05, 0);
        CHECK_INT(s.records().size(), 0);
        s.advanceTo(5.0);
        s.finish();
        CHECK_TRUE(s.finished());
        CHECK_INT(s.records().size(), 0);
        CHECK_RESULT(s, makeResult(0, 0, 0, 0, 0, 0, 0, 0.0, false, false, false));
        // finish() on an empty timeline keeps the already-advanced time.
        CHECK_NEAR(s.currentTime(), 5.0, 1e-12);
    }
    // Only Fake notes (including a Fake hold and a Fake drag): nothing is ever
    // scheduled or judged; total 0 and the same zeroed result.
    {
        const Chart chart = buildChart(
            {tap(1.0, 0, 0.0, true), flick(1.5, 0, 0.0, true), drag(2.0, 0, 0.0, true), hold(3.0, 0.5, 0, 0.0, true)}, 2);
        CHECK_INT(chart.totalJudgements(), 0);
        GameSession s(chart, false);
        CHECK_TRUE(s.finished());
        s.advanceTo(10.0);
        s.finish();
        CHECK_INT(s.records().size(), 0);
        for (const NoteRuntimeState& state : s.states()) {
            CHECK_TRUE(!state.headJudged && !state.tailJudged && !state.holding);
            CHECK_INT(state.slot, -1);
        }
        CHECK_RESULT(s, makeResult(0, 0, 0, 0, 0, 0, 0, 0.0, false, false, false));
        // Same in autoplay.
        GameSession a(chart, true);
        a.advanceTo(10.0);
        a.finish();
        CHECK_INT(a.records().size(), 0);
        CHECK_RESULT(a, makeResult(0, 0, 0, 0, 0, 0, 0, 0.0, false, false, false));
    }
    // A chart with only one real note among Fakes: total is 1, Fakes stay
    // unjudged and are never candidates.
    {
        const Chart chart = buildChart({hold(1.0, 0.5, 0, 0.0, true), tap(1.2, 0, 0.0, true), tap(2.0, 0, 0.0, true),
            tap(3.0)}, 1);
        CHECK_INT(chart.totalJudgements(), 1);
        GameSession s(chart, false);
        press(s, 2.0, 0); // Fake Tap at 2.0 must not be hit
        release(s, 2.05, 0);
        CHECK_INT(s.records().size(), 0);
        press(s, 3.0, 0);
        release(s, 3.05, 0);
        s.advanceTo(6.0);
        CHECK_INT(s.records().size(), 1);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 3, 3.000, 0.0);
        CHECK_TRUE(!s.states()[0].headJudged && !s.states()[1].headJudged && !s.states()[2].headJudged);
        CHECK_RESULT(s, makeResult(1, 0, 0, 0, 1, 1, 1000000, 1.0, true, true, true));
    }
}

// --- 15. Record fields and noteXNormalized ----------------------------------
void test_records_and_positions() {
    const Chart chart = buildChart({tap(1.0, 1, 1.5), flick(2.0, 0, -1.0), hold(3.0, 0.25, 1, 2.0), drag(4.0, 0, -0.5)}, 2);
    CHECK_INT(chart.totalJudgements(), 5);
    GameSession s(chart, false);
    press(s, 1.000, 0);
    release(s, 1.050, 0);
    press(s, 2.000, 1);
    release(s, 2.050, 1);
    press(s, 3.000, 2);
    s.advanceTo(3.25); // hold tail Perfect at 3.25
    release(s, 3.30, 2);
    s.advanceTo(4.10); // drag auto Perfect at 4.0
    CHECK_TRUE(s.finished());
    CHECK_INT(s.records().size(), 5);

    const NoteRuntimeState& tapState = s.states()[0];
    CHECK_TRUE(tapState.headJudged && !tapState.tailJudged && !tapState.holding);
    CHECK_INT(tapState.slot, -1);
    CHECK_TRUE(tapState.head == Judgement::Perfect);

    // tap(1.0, line 1, positionX 1.5)
    {
        const JudgeRecord& r = s.records()[0];
        CHECK_TRUE(r.noteType == NoteType::Tap);
        CHECK_INT(r.lineIndex, 1);
        CHECK_NEAR(r.positionX, 1.5, 1e-12);
        CHECK_NEAR(r.noteTime, 1.0, 1e-12);
        CHECK_INT(r.noteIndex, 0);
        CHECK_TRUE(!r.tail);
        CHECK_RECORD(s, 0, Judgement::Perfect, false, 0, 1.000, 0.0);
    }
    // flick(2.0, line 0, positionX -1.0)
    {
        const JudgeRecord& r = s.records()[1];
        CHECK_TRUE(r.noteType == NoteType::Flick);
        CHECK_INT(r.lineIndex, 0);
        CHECK_NEAR(r.positionX, -1.0, 1e-12);
        CHECK_NEAR(r.noteTime, 2.0, 1e-12);
        CHECK_RECORD(s, 1, Judgement::Perfect, false, 1, 2.000, 0.0);
    }
    // hold head + tail: both carry the note's line/position/type; the tail
    // record's noteTime is the head hit time (3.0) and its offset is measured
    // against endTime (3.25): 3.25 - 3.25 = 0.
    {
        const JudgeRecord& head = s.records()[2];
        CHECK_TRUE(head.noteType == NoteType::Hold);
        CHECK_INT(head.lineIndex, 1);
        CHECK_NEAR(head.positionX, 2.0, 1e-12);
        CHECK_NEAR(head.noteTime, 3.0, 1e-12);
        CHECK_NEAR(head.time, 3.0, 1e-12);
        CHECK_NEAR(head.offsetSec, 0.0, 1e-12);
        CHECK_TRUE(!head.tail);
        CHECK_INT(head.noteIndex, 2);
        CHECK_RECORD(s, 2, Judgement::Perfect, false, 2, 3.000, 0.0);

        const JudgeRecord& tail = s.records()[3];
        CHECK_TRUE(tail.noteType == NoteType::Hold);
        CHECK_INT(tail.lineIndex, 1);
        CHECK_NEAR(tail.positionX, 2.0, 1e-12);
        CHECK_NEAR(tail.noteTime, 3.0, 1e-12);
        CHECK_NEAR(tail.time, 3.25, 1e-12);
        CHECK_NEAR(tail.offsetSec, 0.0, 1e-12);
        CHECK_TRUE(tail.tail);
        CHECK_INT(tail.noteIndex, 2);
        CHECK_RECORD(s, 3, Judgement::Perfect, true, 2, 3.250, 0.0);
    }
    // drag(4.0, line 0, positionX -0.5): auto Perfect at hit time, offset 0.
    {
        const JudgeRecord& r = s.records()[4];
        CHECK_TRUE(r.noteType == NoteType::Drag);
        CHECK_INT(r.lineIndex, 0);
        CHECK_NEAR(r.positionX, -0.5, 1e-12);
        CHECK_NEAR(r.noteTime, 4.0, 1e-12);
        CHECK_NEAR(r.time, 4.0, 1e-12);
        CHECK_NEAR(r.offsetSec, 0.0, 1e-12);
        CHECK_TRUE(!r.tail);
        CHECK_INT(r.noteIndex, 3);
        CHECK_RECORD(s, 4, Judgement::Perfect, false, 3, 4.000, 0.0);
    }
    CHECK_RESULT(s, makeResult(5, 0, 0, 0, 5, 5, 1000000, 1.0, true, true, true));

    // noteXNormalized = 0.5 + line.x(time) + positionX * kPgrWidth (static lines).
    CHECK_NEAR(s.noteXNormalized(0, 1.0), 0.5 + 1.5 * kPgrWidth, 1e-12);
    CHECK_NEAR(s.noteXNormalized(1, 2.0), 0.5 - 1.0 * kPgrWidth, 1e-12);
    CHECK_NEAR(s.noteXNormalized(2, 3.0), 0.5 + 2.0 * kPgrWidth, 1e-12);
    CHECK_NEAR(s.noteXNormalized(3, 4.0), 0.5 - 0.5 * kPgrWidth, 1e-12);
    // Out-of-range note index falls back to the stage centre.
    CHECK_NEAR(s.noteXNormalized(-1, 0.0), 0.5, 1e-12);
    CHECK_NEAR(s.noteXNormalized(99, 0.0), 0.5, 1e-12);
}

// --- 16. Determinism across advanceTo() chunk sizes -------------------------
void test_determinism_chunking() {
    // A scenario with every note type and outcome:
    //   taps, flick, drag, 3-note pointer chord, long hold (held through),
    //   early release, Bad, missed head, fake, Good hits, short hold, Miss.
    const Chart chart = buildChart(
        {
            tap(1.0, 0, 0.0),               // 1.0  Perfect
            flick(1.5, 0, 0.0),             // 1.5  Good (+0.10)
            tap(2.0, 0, -2.0),              // 2.0  A  pointer x=0.39
            drag(2.0, 0, 0.0),              // 2.0  auto Perfect
            tap(2.0, 1, 2.0),               // 2.0  B  pointer x=0.62
            tap(2.0, 2, 0.0),               // 2.0  C  pointer x=0.50
            hold(2.5, 0.9),                 // 2.5..3.4 held through (tail at 3.4)
            tap(3.4, 1, 0.0),               // 3.4  Perfect (same time as hold tail)
            tap(3.7, 0, 0.0),               // 3.7  Perfect
            hold(4.0, 0.2),                 // 4.0..4.2 early release at 4.1 => tail Miss
            tap(4.5, 0, 0.0),               // 4.5  Bad (+0.17)
            hold(5.0, 0.3),                 // 5.0..5.3 never pressed => head Miss + tail Miss
            tap(5.5, 0, 0.0, true),         // 5.5  fake, ignored
            tap(6.0, 0, 0.0),               // 6.0  Good (+0.13)
            hold(6.5, 0.05, 1),             // 6.5..6.55 short hold, held through
            tap(7.0, 0, 0.0),               // 7.0  Good (+0.10)
            tap(8.0, 0, 0.0),               // 8.0  Miss
            hold(8.5, 0.1),                 // 8.5..8.6 early release at 8.56 => tail Miss
            tap(9.0, 0, 0.0),               // 9.0  Perfect
        },
        3);
    CHECK_INT(chart.totalJudgements(), 23);
    CHECK_INT(chart.notes.size(), 19);
    // Note indices (time, then line, then creation order):
    //  0 tap 1.0 | 1 flick 1.5 | 2 A 2.0 | 3 drag 2.0 | 4 B 2.0 | 5 C 2.0 |
    //  6 hold 2.5 | 7 tap 3.4 | 8 tap 3.7 | 9 hold 4.0 | 10 tap 4.5 |
    // 11 hold 5.0 | 12 fake 5.5 | 13 tap 6.0 | 14 hold 6.5 | 15 tap 7.0 |
    // 16 tap 8.0 | 17 hold 8.5 | 18 tap 9.0

    const std::vector<InputSpec> inputs = {
        {1.00, 0, true}, {1.05, 0, false},
        {1.60, 1, true}, {1.65, 1, false},
        {2.00, 100, true, true, 0.62}, {2.00, 101, true, true, 0.39}, {2.00, 102, true, true, 0.50},
        {2.04, 100, false, true, 0.62}, {2.05, 101, false, true, 0.39}, {2.06, 102, false, true, 0.50},
        {2.50, 2, true},
        {3.40, 3, true}, {3.45, 3, false},
        {3.46, 2, false},
        {3.70, 3, true}, {3.75, 3, false},
        {4.00, 0, true}, {4.10, 0, false},
        {4.67, 1, true}, {4.68, 1, false},
        {6.13, 0, true}, {6.14, 0, false},
        {6.50, 2, true}, {6.60, 2, false},
        {7.10, 4, true}, {7.11, 4, false},
        {8.50, 0, true}, {8.56, 0, false},
        {9.00, 0, true}, {9.05, 0, false},
    };
    const double endTime = 9.5;

    // Reference run: 1 ms advance steps.
    const Snapshot reference = runChunked(chart, inputs, 0.001, endTime);
    CHECK_TRUE(reference.finished);
    CHECK_INT(reference.totalJudgements, 23);
    CHECK_INT(reference.records.size(), 23);
    // P=14, G=3 (flick 1.5, taps 6.0 & 7.0), B=1 (tap 4.5), M=5 (hold 4.0 tail,
    // hold 5.0 head+tail, tap 8.0, hold 8.5 tail).
    // accuracy = (20*14 + 13*3) / (20*23) = 319/460 = 0.69347826...
    // score = floor(319 * 1e6 / 460) = 693478; cleared = (319 >= 14*23=322)? no.
    {
        const PlayResult r = reference.result;
        CHECK_INT(r.perfect, 14);
        CHECK_INT(r.good, 3);
        CHECK_INT(r.bad, 1);
        CHECK_INT(r.miss, 5);
        CHECK_INT(r.totalJudgements, 23);
        CHECK_INT(r.maxCombo, 11);
        CHECK_INT(r.combo, 1);
        CHECK_INT(r.score, 693478);
        CHECK_NEAR(r.accuracy, 319.0 / 460.0, 1e-12);
        CHECK_TRUE(!r.allPerfect && !r.fullCombo && !r.cleared);
    }
    CHECK_NEAR(reference.currentTime, 9.5, 1e-12);

    // Spot-check the reference record sequence (auto event order, same-time
    // ties, input order, offsets).
    CHECK_RECORD_AT(reference, 0, Judgement::Perfect, false, 0, 1.000, 0.0);
    CHECK_RECORD_AT(reference, 1, Judgement::Good, false, 1, 1.600, 0.100);
    CHECK_RECORD_AT(reference, 2, Judgement::Perfect, false, 3, 2.000, 0.0);   // drag auto first
    CHECK_RECORD_AT(reference, 3, Judgement::Perfect, false, 4, 2.000, 0.0);   // pointer x=0.62 -> B
    CHECK_RECORD_AT(reference, 4, Judgement::Perfect, false, 2, 2.000, 0.0);   // pointer x=0.39 -> A
    CHECK_RECORD_AT(reference, 5, Judgement::Perfect, false, 5, 2.000, 0.0);   // pointer x=0.50 -> C
    CHECK_RECORD_AT(reference, 6, Judgement::Perfect, false, 6, 2.500, 0.0);   // hold head
    CHECK_RECORD_AT(reference, 7, Judgement::Perfect, true, 6, 3.400, 0.0);    // hold tail at 3.4
    CHECK_RECORD_AT(reference, 8, Judgement::Perfect, false, 7, 3.400, 0.0);   // tap at 3.4 (after tail)
    CHECK_RECORD_AT(reference, 9, Judgement::Perfect, false, 8, 3.700, 0.0);
    CHECK_RECORD_AT(reference, 10, Judgement::Perfect, false, 9, 4.000, 0.0);  // hold head
    CHECK_RECORD_AT(reference, 11, Judgement::Miss, true, 9, 4.100, -0.100);   // early release tail
    CHECK_RECORD_AT(reference, 12, Judgement::Bad, false, 10, 4.670, 0.170);
    CHECK_RECORD_AT(reference, 13, Judgement::Miss, false, 11, 5.1800001, 0.1800001);
    CHECK_RECORD_AT(reference, 14, Judgement::Miss, true, 11, 5.300, 0.0);
    CHECK_RECORD_AT(reference, 15, Judgement::Good, false, 13, 6.130, 0.130);
    CHECK_RECORD_AT(reference, 16, Judgement::Perfect, false, 14, 6.500, 0.0);
    CHECK_RECORD_AT(reference, 17, Judgement::Perfect, true, 14, 6.550, 0.0);
    CHECK_RECORD_AT(reference, 18, Judgement::Good, false, 15, 7.100, 0.100);
    CHECK_RECORD_AT(reference, 19, Judgement::Miss, false, 16, 8.1800001, 0.1800001);
    CHECK_RECORD_AT(reference, 20, Judgement::Perfect, false, 17, 8.500, 0.0);
    CHECK_RECORD_AT(reference, 21, Judgement::Miss, true, 17, 8.560, -0.040);
    CHECK_RECORD_AT(reference, 22, Judgement::Perfect, false, 18, 9.000, 0.0);

    // Same inputs, different advanceTo() chunking (1 ms / 20 ms / 40 ms / 7.5 ms
    // / 250 ms): the result, record sequence and per-note states must be
    // identical. An input at T is never delivered after an advanceTo > T.
    const double steps[] = {0.020, 0.040, 0.0075, 0.250};
    for (double step : steps) {
        const Snapshot snapshot = runChunked(chart, inputs, step, endTime);
        char label[64];
        std::snprintf(label, sizeof(label), "advance step %.4f s", step);
        compareSnapshotsImpl(reference, snapshot, label, __FILE__, __LINE__);
    }
    // A second 1 ms run from freshly sorted inputs must match bit for bit
    // (guards against any hidden dependence on the input vector's original
    // order when timestamps differ; same-timestamp events keep delivery order).
    {
        std::vector<InputSpec> reversed = inputs;
        std::reverse(reversed.begin(), reversed.end());
        // stable_sort by time only: distinct timestamps end up in time order,
        // while the relative order of equal-timestamp inputs is preserved as
        // listed in `reversed` (which flips the pointer chord). That changes
        // only which same-timestamp pointer takes which note, never the counts.
        const Snapshot reordered = runChunked(chart, reversed, 0.040, endTime);
        CHECK_INT(reordered.result.perfect, 14);
        CHECK_INT(reordered.result.good, 3);
        CHECK_INT(reordered.result.bad, 1);
        CHECK_INT(reordered.result.miss, 5);
        CHECK_INT(reordered.result.score, 693478);
        CHECK_INT(reordered.result.maxCombo, 11);
        CHECK_INT(reordered.records.size(), 23);
        // The three same-time pointer hits still hit the same three notes.
        bool seenA = false, seenB = false, seenC = false;
        for (const JudgeRecord& r : reordered.records) {
            if (r.time == 2.0 && r.noteIndex == 2) seenA = true;
            if (r.time == 2.0 && r.noteIndex == 4) seenB = true;
            if (r.time == 2.0 && r.noteIndex == 5) seenC = true;
        }
        CHECK_TRUE(seenA && seenB && seenC);
    }
}

// --- 17. Autoplay determinism across chunk sizes ----------------------------
void test_autoplay_determinism() {
    const Chart chart = buildChart(
        {tap(1.0), flick(1.3), drag(1.6), hold(2.0, 0.8), tap(2.4), hold(2.6, 0.05), hold(3.0, 0.0), tap(3.3),
            tap(3.5, 0, 0.0, true)},
        2);
    // tap 1 + flick 1 + drag 1 + hold 2 + tap 1 + short hold 2 + zero hold 2 +
    // tap 1 = 11; the fake tap at 3.5 is excluded.
    CHECK_INT(chart.totalJudgements(), 11);
    const Snapshot reference = runAutoplayChunked(chart, 0.001, 3.8);
    CHECK_TRUE(reference.finished);
    CHECK_INT(reference.records.size(), 11);
    for (const JudgeRecord& r : reference.records) CHECK_TRUE(r.judgement == Judgement::Perfect);
    {
        const PlayResult r = reference.result;
        CHECK_INT(r.perfect, 11);
        CHECK_INT(r.good, 0);
        CHECK_INT(r.bad, 0);
        CHECK_INT(r.miss, 0);
        CHECK_INT(r.totalJudgements, 11);
        CHECK_INT(r.combo, 11);
        CHECK_INT(r.maxCombo, 11);
        CHECK_INT(r.score, 1000000);
        CHECK_NEAR(r.accuracy, 1.0, 1e-12);
        CHECK_TRUE(r.allPerfect && r.fullCombo && r.cleared);
    }
    const double steps[] = {0.020, 0.040, 0.0075, 0.250};
    for (double step : steps) {
        const Snapshot snapshot = runAutoplayChunked(chart, step, 3.8);
        char label[64];
        std::snprintf(label, sizeof(label), "autoplay advance step %.4f s", step);
        compareSnapshotsImpl(reference, snapshot, label, __FILE__, __LINE__);
    }
}

} // namespace

// ===========================================================================
// Runner
// ===========================================================================

int main() {
    struct TestCase {
        const char* name;
        void (*fn)();
    };
    const TestCase tests[] = {
        {"window_boundaries", test_window_boundaries},
        {"tap_flick_matching", test_tap_flick_matching},
        {"chord_and_single_press", test_chord_and_single_press},
        {"drag_and_fake", test_drag_and_fake},
        {"hold_normal", test_hold_normal},
        {"hold_failures", test_hold_failures},
        {"hold_short", test_hold_short},
        {"hold_across_miss_deadlines", test_hold_across_miss_deadlines},
        {"autoplay", test_autoplay},
        {"pointer_selection", test_pointer_selection},
        {"pointer_hit_geometry", test_pointer_hit_geometry},
        {"equal_time_ordering", test_equal_time_ordering},
        {"score_and_flags", test_score_and_flags},
        {"input_clamping_and_invalid", test_input_clamping_and_invalid},
        {"empty_and_fake", test_empty_and_fake},
        {"records_and_positions", test_records_and_positions},
        {"determinism_chunking", test_determinism_chunking},
        {"autoplay_determinism", test_autoplay_determinism},
    };

    int failedTests = 0;
    const int testCount = static_cast<int>(sizeof(tests) / sizeof(tests[0]));
    for (const TestCase& test : tests) {
        g_currentTest = test.name;
        g_testFailed = false;
        const int failuresBefore = g_failures;
        test.fn();
        const bool ok = g_failures == failuresBefore;
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", test.name);
        if (!ok) ++failedTests;
    }
    std::printf("\n%d assertions, %d failures, %d/%d tests passed\n", g_checks, g_failures,
        testCount - failedTests, testCount);
    if (g_failures == 0) std::printf("ALL GAME TESTS PASSED\n");
    return g_failures == 0 ? 0 : 1;
}
