#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace rb {

// Phigros timing / layout constants used by the original simulators. One
// "chart tick" is 1/32 of a beat and one beat lasts 60 / bpm seconds, which is
// why a tick is 1.875 / bpm seconds.
inline constexpr double kPgrBeatTickSeconds = 1.875;
inline constexpr float kPgrWidth = 0.05625f;
inline constexpr float kPgrHeight = 0.6f;

// Deterministic judgement windows (seconds).
inline constexpr double kPerfectWindow = 0.080;
inline constexpr double kGoodWindow = 0.160;
inline constexpr double kBadWindow = 0.180;

enum class NoteType : int {
    Tap = 1,
    Drag = 2,
    Hold = 3,
    Flick = 4,
};

inline const char* noteTypeName(NoteType type) noexcept {
    switch (type) {
        case NoteType::Tap: return "Tap";
        case NoteType::Drag: return "Drag";
        case NoteType::Hold: return "Hold";
        case NoteType::Flick: return "Flick";
    }
    return "Tap";
}

// RPE's 31 easing presets plus the extra 101 preset. The numbering follows the
// RPE/Re:PhiEdit easing table, not the order in the original JS library.
double rpeEase(int type, double t) noexcept;

struct Ease {
    enum class Kind { Linear, Rpe, Bezier };

    Kind kind = Kind::Linear;
    int rpeType = 1;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 1.0f;
    float y2 = 1.0f;
    float left = 0.0f;
    float right = 1.0f;
    // Optional sub-range of the easing curve, used when a speed event is cut
    // short by a later / overlapping event. 0..1 means "use the whole curve".
    // Additive fields (defaults keep the original behaviour); only
    // JudgeLine::finalize() sets them.
    float clipStart = 0.0f;
    float clipEnd = 1.0f;

    [[nodiscard]] double eval(double u) const;
};

Ease makeRpeEase(int type, bool bezier, std::array<float, 4> points, float left, float right,
    std::string_view easingName = {});

struct CurveEvent {
    double startTime = 0.0;
    double endTime = 0.0;
    double startValue = 0.0;
    double endValue = 0.0;
    Ease ease{};
};

enum class NoteSide { Above, Below };

struct Note {
    NoteType type = NoteType::Tap;
    double time = 0.0;          // hit time in seconds, chart offset included
    double holdTime = 0.0;      // seconds
    double positionX = 0.0;     // Phigros normalised lane units (0.05625 screen widths)
    double speed = 1.0;
    double floorPosition = 0.0; // scroll distance at hit time, computed by JudgeLine::finalize
    bool below = false;
    bool fake = false;
    double alpha = 1.0;
    double size = 1.0;
    double yOffset = 0.0;
    int lineIndex = -1;
    int sourceIndex = -1;

    [[nodiscard]] double endTime() const noexcept { return time + holdTime; }
    [[nodiscard]] bool isHold() const noexcept { return type == NoteType::Hold; }
};

struct LineState {
    double x = 0.0;       // horizontal offset from centre, in screen widths (-0.5 .. 0.5)
    double y = 0.0;       // vertical offset from centre, in screen heights, positive up
    double rotation = 0.0; // degrees, clockwise positive on screen
    double alpha = 1.0;   // 0..1 opacity for drawing the judge line itself
    // Sign-preserving alpha as authored: -1..1. RPE/Phira treat a negative
    // alpha as "hide the judge line and every note on it"; 0..1 only fades
    // the judge line while its notes keep rendering. `alpha` is clamp01 of
    // this value, so renderers that only draw the line can keep using it.
    double rawAlpha = 1.0;
};

struct JudgeLine {
    double bpm = 120.0;
    double bpmFactor = 1.0;
    bool rpe = false;

    std::vector<CurveEvent> moveX;
    std::vector<CurveEvent> moveY;
    std::vector<CurveEvent> rotate;
    std::vector<CurveEvent> alpha;
    std::vector<CurveEvent> speed;
    std::vector<Note> notes;

    struct SpeedSpan {
        double startTime = 0.0;
        double endTime = 0.0;
        double startValue = 1.0;
        double endValue = 1.0;
        Ease ease{};
        double floorAtStart = 0.0;
    };
    std::vector<SpeedSpan> speedSpans;

    [[nodiscard]] double valueAt(const std::vector<CurveEvent>& events, double time, double fallback) const;
    [[nodiscard]] double floorAt(double time) const;
    [[nodiscard]] LineState stateAt(double time) const;

    void sortEvents();
    void finalize();
};

struct ChartMetadata {
    std::string title;
    std::string artist;
    std::string illustrator;
    std::string charter;
    std::string level;
    double difficulty = 0.0;
    bool hasDifficulty = false;
    std::string audioHint;
    std::string imageHint;
    std::string chartHint;

    [[nodiscard]] bool empty() const {
        return title.empty() && artist.empty() && illustrator.empty() && charter.empty() && level.empty();
    }
};

struct Chart {
    ChartMetadata meta;
    double offset = 0.0;
    bool rpe = false;
    int formatVersion = 0;
    std::string formatLabel; // "Phigros v3" / "RPE v1.6 (PEZ)" etc.
    std::string chartFileName;
    std::string audioFileName;
    std::string imageFileName;
    std::filesystem::path sourceDir;

    std::vector<JudgeLine> lines;
    std::vector<Note> notes; // every note (including fakes), sorted by time

    double contentEnd = 0.0;
    double firstNoteTime = 0.0;
    double lastNoteTime = 0.0;
    int totalNotes = 0;  // real notes, fakes excluded
    int fakeNotes = 0;

    [[nodiscard]] int totalJudgements() const noexcept;
    [[nodiscard]] int holdCount() const noexcept;
};

struct ChartLoadResult {
    bool ok = false;
    std::string error;
    Chart chart;
};

ChartLoadResult parseChartText(const std::string& text, const std::string& sourceName = {});
ChartLoadResult loadChartFile(const std::filesystem::path& path);

// Tolerant reader for community packages' info.txt / info.yml files.
ChartMetadata parseInfoText(const std::string& text);

// "IN Lv.15", "15.4", "Hard 10" etc. Returns false if no number was found.
bool parseLevelText(std::string_view text, double& difficultyOut);

void mergeMissingMetadata(ChartMetadata& destination, const ChartMetadata& source);

} // namespace rb
