#include "chart/Chart.hpp"

#include "core/Json.hpp"
#include "core/Motion.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rb {
namespace {

using json = nlohmann::json;
using namespace jsonutil;

constexpr double kPi = 3.14159265358979323846;

// "Infinite" handling. Real songs are far shorter than any of these limits;
// they keep sentinel end times (999999 ticks, 1e9 beats, ...) from polluting
// floorPosition and contentEnd.
constexpr double kInfTime = 1.0e9;             // internal "runs forever" instant
constexpr double kInfiniteEventSeconds = 36000.0; // 10 hours
constexpr double kOfficialInfiniteTicks = 900000.0;
// Some converters encode hidden/fake notes as time + 1e9; anything at or past
// this instant is treated as a hidden (fake) note.
constexpr double kSentinelNoteTime = 1.0e6;
// Safety cap for a single hold duration (seconds). Also keeps a chart's
// timeline within reach of "finish the song" style code.
constexpr double kMaxHoldSeconds = 1.0e6;
// Coordinate / speed clamps: absurd finite values must not overflow renderers.
constexpr double kMaxPosition = 1000.0;
constexpr double kMaxNoteSpeed = 1000.0;

double clamp01(double value) { return std::clamp(value, 0.0, 1.0); }

double finiteOr(double value, double fallback) { return std::isfinite(value) ? value : fallback; }

double clampRange(double value, double lo, double hi) { return std::clamp(value, lo, hi); }

int safeInt(double value, int fallback = 0) {
    if (!std::isfinite(value)) return fallback;
    if (value > 2000000000.0) return 2000000000;
    if (value < -2000000000.0) return -2000000000;
    return static_cast<int>(std::llround(value));
}

long long safeRoundLL(double value, long long fallback = 0) {
    if (!std::isfinite(value)) return fallback;
    if (value > 9.0e15 || value < -9.0e15) return fallback;
    return std::llround(value);
}

// Compact text form of a metadata number ("15" instead of "15.000000").
std::string numberToText(double value) {
    if (!std::isfinite(value)) return {};
    if (std::abs(value - std::round(value)) < 1e-9 && std::abs(value) < 1e15)
        return std::to_string(static_cast<long long>(std::llround(value)));
    std::ostringstream out;
    out << value;
    return out.str();
}

std::string pathToUtf8(const std::filesystem::path& path) {
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::string trim(std::string_view input) {
    std::size_t begin = 0;
    std::size_t end = input.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(input[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(input[end - 1])) != 0) --end;
    return std::string(input.substr(begin, end - begin));
}

std::string stripBom(std::string text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

bool endsWithInsensitive(std::string_view text, std::string_view suffix) {
    if (text.size() < suffix.size()) return false;
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        const auto a = std::tolower(static_cast<unsigned char>(text[text.size() - suffix.size() + i]));
        const auto b = std::tolower(static_cast<unsigned char>(suffix[i]));
        if (a != b) return false;
    }
    return true;
}

bool looksLikeImageFile(std::string_view value) {
    return endsWithInsensitive(value, ".png") || endsWithInsensitive(value, ".jpg") ||
           endsWithInsensitive(value, ".jpeg") || endsWithInsensitive(value, ".webp") ||
           endsWithInsensitive(value, ".bmp") || endsWithInsensitive(value, ".gif");
}

bool endsWithAudio(std::string_view value) {
    return endsWithInsensitive(value, ".mp3") || endsWithInsensitive(value, ".ogg") ||
           endsWithInsensitive(value, ".wav") || endsWithInsensitive(value, ".flac") ||
           endsWithInsensitive(value, ".m4a") || endsWithInsensitive(value, ".aac");
}

// Official charts store alpha as 0..1 (1 = fully visible). Some community
// exporters put 0..255 there, so values clearly outside 0..1 are rescaled.
// The sign is preserved in -1..1: RPE/Phira reserve a negative alpha for "hide
// the judge line and every note on it" (0..1 only fades the line; the notes
// keep rendering), so collapsing negatives to 0 would make the two cases
// indistinguishable. Note-level alpha keeps working through clamp01 at the
// call sites that only need an opacity.
double normalizeAlpha(double value) {
    if (!std::isfinite(value)) return 1.0;
    if (value > 1.5 || value < -0.5) value /= 255.0;
    return std::clamp(value, -1.0, 1.0);
}

// RPE alpha is authored in -255..255 (255 = fully visible, 0 = judge line
// hidden but notes visible, negative = judge line and its notes hidden). The
// magnitude is normalised to 0..1 while the sign marks the "hide notes" case.
double normalizeRpeAlpha(double value) {
    if (!std::isfinite(value)) return 1.0;
    return std::clamp(value / 255.0, -1.0, 1.0);
}

double sanitizeSeconds(double value) {
    if (!std::isfinite(value)) return 0.0;
    return std::max(0.0, value);
}

double bounceOut(double t) {
    constexpr double n1 = 7.5625;
    constexpr double d1 = 2.75;
    if (t < 1.0 / d1) return n1 * t * t;
    if (t < 2.0 / d1) {
        t -= 1.5 / d1;
        return n1 * t * t + 0.75;
    }
    if (t < 2.5 / d1) {
        t -= 2.25 / d1;
        return n1 * t * t + 0.9375;
    }
    t -= 2.625 / d1;
    return n1 * t * t + 0.984375;
}

// Resolve an easing name ("inOutSine", "easeOutCubic", ...) to the RPE number.
int rpeTypeFromName(std::string_view name) {
    std::string key;
    for (char ch : name) {
        if (std::isalnum(static_cast<unsigned char>(ch)) == 0) continue;
        key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    if (key.rfind("ease", 0) == 0) key.erase(0, 4);
    if (key == "linear" || key.empty()) return 1;
    if (key == "outsine" || key == "sineout") return 2;
    if (key == "insine" || key == "sinein") return 3;
    if (key == "outquad" || key == "quadout") return 4;
    if (key == "inquad" || key == "quadin") return 5;
    if (key == "inoutsine" || key == "sineinout") return 6;
    if (key == "inoutquad" || key == "quadinout") return 7;
    if (key == "outcubic" || key == "cubicout") return 8;
    if (key == "incubic" || key == "cubicin") return 9;
    if (key == "outquart" || key == "quartout") return 10;
    if (key == "inquart" || key == "quartin") return 11;
    if (key == "inoutcubic" || key == "cubicinout") return 12;
    if (key == "inoutquart" || key == "quartinout") return 13;
    if (key == "outquint" || key == "quintout") return 14;
    if (key == "inquint" || key == "quintin") return 15;
    if (key == "outexpo" || key == "expoout") return 16;
    if (key == "inexpo" || key == "expoin") return 17;
    if (key == "outcirc" || key == "circout") return 18;
    if (key == "incirc" || key == "circin") return 19;
    if (key == "outback" || key == "backout") return 20;
    if (key == "inback" || key == "backin") return 21;
    if (key == "inoutcirc" || key == "circinout") return 22;
    if (key == "inoutback" || key == "backinout") return 23;
    if (key == "outelastic" || key == "elasticout") return 24;
    if (key == "inelastic" || key == "elasticin") return 25;
    if (key == "outbounce" || key == "bounceout") return 26;
    if (key == "inbounce" || key == "bouncein") return 27;
    if (key == "inoutbounce" || key == "bounceinout") return 28;
    if (key == "inoutelastic" || key == "elasticinout") return 29;
    if (key == "inoutexpo" || key == "expoinout") return 101;
    return 1;
}

Ease linearEase() { return Ease{}; }

double officialSeconds(double ticks, double bpm) {
    bpm = (std::isfinite(bpm) && bpm > 0.0) ? bpm : 120.0;
    return ticks * kPgrBeatTickSeconds / bpm;
}

// ---- BPM timeline for RPE charts -----------------------------------------

struct BpmTimeline {
    struct Point {
        double beat = 0.0;
        double bpm = 120.0;
        double seconds = 0.0;
    };
    std::vector<Point> points;

    [[nodiscard]] double beatToSec(double beat) const {
        if (!std::isfinite(beat)) return 0.0;
        if (points.empty()) return beat * 60.0 / 120.0;
        if (beat <= points.front().beat) {
            return points.front().seconds + (beat - points.front().beat) * 60.0 / points.front().bpm;
        }
        for (std::size_t i = 1; i < points.size(); ++i) {
            if (beat <= points[i].beat) {
                return points[i - 1].seconds + (beat - points[i - 1].beat) * 60.0 / points[i - 1].bpm;
            }
        }
        const Point& last = points.back();
        return last.seconds + (beat - last.beat) * 60.0 / last.bpm;
    }
};

double rpeBeatValue(const json& value) {
    if (value.is_number()) return finiteOr(value.get<double>(), 0.0);
    if (value.is_string()) {
        try {
            return finiteOr(std::stod(value.get<std::string>()), 0.0);
        } catch (...) {
            return 0.0;
        }
    }
    if (!value.is_array() || value.empty()) return 0.0;
    const double whole = (value[0].is_number() ? finiteOr(value[0].get<double>(), 0.0) : 0.0);
    double numerator = 0.0;
    double denominator = 1.0;
    if (value.size() > 1 && value[1].is_number()) numerator = finiteOr(value[1].get<double>(), 0.0);
    if (value.size() > 2 && value[2].is_number()) denominator = finiteOr(value[2].get<double>(), 1.0);
    if (std::abs(denominator) < 1e-12) denominator = 1.0;
    return whole + numerator / denominator;
}

double rpeBeatField(const json& object, std::initializer_list<const char*> keys, double fallback = 0.0) {
    const json* value = find(object, keys);
    return value ? rpeBeatValue(*value) : fallback;
}

double parseRpeVersion(const json* value, double fallback) {
    if (!value || value->is_null()) return fallback;
    if (value->is_number()) {
        double v = value->get<double>();
        if (!std::isfinite(v) || v <= 0.0) return fallback;
        if (v < 10.0) v *= 100.0; // 1.6 -> 160
        return v;
    }
    if (value->is_string()) {
        const std::string s = trim(value->get<std::string>());
        if (s.empty()) return fallback;
        std::vector<std::string> parts;
        std::string current;
        for (char ch : s) {
            if (ch == '.') {
                parts.push_back(current);
                current.clear();
            } else if (std::isdigit(static_cast<unsigned char>(ch)) != 0 || ch == '-' || ch == '+') {
                current.push_back(ch);
            }
        }
        parts.push_back(current);
        try {
            if (parts.size() >= 2) {
                const int major = parts[0].empty() ? 0 : std::stoi(parts[0]);
                int minor = 0;
                if (!parts[1].empty()) {
                    minor = std::stoi(parts[1]);
                    // "1.6" -> 160, "1.60" -> 160, "1.6.1" -> 161.
                    if (parts[1].size() == 1 || minor <= 9) minor *= 10;
                }
                double v = static_cast<double>(major) * 100.0 + static_cast<double>(minor);
                if (parts.size() >= 3 && !parts[2].empty()) {
                    const int patch = std::stoi(parts[2]);
                    if (patch > 0 && patch < 10) v += static_cast<double>(patch);
                }
                return v > 0.0 ? v : fallback;
            }
            double v = std::stod(parts[0]);
            if (!std::isfinite(v) || v <= 0.0) return fallback;
            if (v < 10.0) v *= 100.0;
            return v;
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

BpmTimeline parseBpmTimeline(const json& root) {
    BpmTimeline timeline;
    const json* list = array(root, {"BPMList", "bpmList"});
    if (list) {
        for (const auto& item : *list) {
            if (!item.is_object()) continue;
            const double bpm = number(item, {"bpm", "BPM"}, 0.0);
            if (!std::isfinite(bpm) || bpm <= 0.0) continue;
            double beat = rpeBeatField(item, {"startTime", "StartTime", "time", "beat"}, 0.0);
            if (beat < 0.0) beat = 0.0;
            timeline.points.push_back({beat, bpm, 0.0});
        }
    }
    if (timeline.points.empty()) timeline.points.push_back({0.0, 120.0, 0.0});
    std::stable_sort(timeline.points.begin(), timeline.points.end(),
        [](const BpmTimeline::Point& a, const BpmTimeline::Point& b) { return a.beat < b.beat; });

    std::vector<BpmTimeline::Point> unique;
    for (const auto& point : timeline.points) {
        if (!unique.empty() && std::abs(unique.back().beat - point.beat) < 1e-9)
            unique.back() = point; // the last BPM at the same beat wins
        else
            unique.push_back(point);
    }
    timeline.points = std::move(unique);
    if (timeline.points.front().beat > 0.0) {
        timeline.points.insert(timeline.points.begin(), {0.0, timeline.points.front().bpm, 0.0});
    } else {
        timeline.points.front().beat = 0.0;
    }
    timeline.points.front().seconds = 0.0;
    for (std::size_t i = 1; i < timeline.points.size(); ++i) {
        const auto& prev = timeline.points[i - 1];
        timeline.points[i].seconds =
            prev.seconds + (timeline.points[i].beat - prev.beat) * 60.0 / prev.bpm;
    }
    return timeline;
}

// ---- curve sorting / integration ------------------------------------------

void sortCurveEvents(std::vector<CurveEvent>& events) {
    for (auto& event : events) {
        if (!std::isfinite(event.startTime)) event.startTime = 0.0;
        if (!std::isfinite(event.endTime) || event.endTime < event.startTime) event.endTime = event.startTime;
        if (!std::isfinite(event.startValue)) event.startValue = 0.0;
        if (!std::isfinite(event.endValue)) event.endValue = event.startValue;
    }
    std::stable_sort(events.begin(), events.end(),
        [](const CurveEvent& a, const CurveEvent& b) { return a.startTime < b.startTime; });
}

double spanValueAt(const JudgeLine::SpeedSpan& span, double time) {
    if (span.endTime <= span.startTime + 1e-12) return span.endValue;
    const double u = clamp01((time - span.startTime) / (span.endTime - span.startTime));
    const double eased = span.ease.eval(u);
    const double value = span.startValue + (span.endValue - span.startValue) * eased;
    return std::isfinite(value) ? value : span.endValue;
}

double integrateSpan(const JudgeLine::SpeedSpan& span, double from, double to) {
    from = std::clamp(from, span.startTime, span.endTime);
    to = std::clamp(to, span.startTime, span.endTime);
    if (to <= from) return 0.0;
    if (std::abs(span.startValue - span.endValue) < 1e-12) return span.startValue * (to - from);
    const double v0 = spanValueAt(span, from);
    const double v1 = spanValueAt(span, to);
    const bool linearish = span.ease.kind == Ease::Kind::Linear ||
                           (span.ease.kind == Ease::Kind::Rpe && span.ease.rpeType == 1);
    if (linearish) return (v0 + v1) * 0.5 * (to - from);
    constexpr int steps = 32; // even, composite Simpson
    const double h = (to - from) / steps;
    double sum = v0 + v1;
    for (int i = 1; i < steps; ++i) {
        const double t = from + h * i;
        sum += spanValueAt(span, t) * ((i % 2 == 0) ? 2.0 : 4.0);
    }
    const double result = sum * h / 3.0;
    return std::isfinite(result) ? result : 0.0;
}

// ---- shared parsing helpers ------------------------------------------------

// "above" flag used by merged note arrays: 1/true => above, 2/0/false => below.
bool readAboveFlag(const json& item, bool fallback) {
    const json* side = find(item, {"above", "Above", "isAbove"});
    if (!side) return fallback;
    if (side->is_boolean()) return side->get<bool>();
    if (side->is_number()) {
        const double v = side->get<double>();
        return v == 1.0;
    }
    if (side->is_string()) {
        const std::string s = side->get<std::string>();
        return s == "1" || s == "true" || s == "True" || s == "above";
    }
    return fallback;
}

bool isNoteAboveFromField(const json& item) { return readAboveFlag(item, true); }

// Infinity-aware end time for official tick based events. Returns kInfTime for
// sentinel ends; `infinite` reports which branch was taken.
double officialEventEnd(double endTicks, double bpm, double offset, bool& infinite) {
    if (!std::isfinite(endTicks) || endTicks >= kOfficialInfiniteTicks) {
        infinite = true;
        return kInfTime;
    }
    const double raw = officialSeconds(endTicks, bpm) + offset;
    if (!std::isfinite(raw) || raw >= kInfiniteEventSeconds) {
        infinite = true;
        return kInfTime;
    }
    infinite = false;
    return sanitizeSeconds(raw);
}

// RPE event end time from a beat value; handles infinite sentinels.
double rpeEventEnd(double endBeat, double factor, const BpmTimeline& timeline, double offset, bool& infinite) {
    const double beat = endBeat * factor;
    if (!std::isfinite(beat)) {
        infinite = true;
        return kInfTime;
    }
    const double raw = timeline.beatToSec(beat) + offset;
    if (!std::isfinite(raw) || raw >= kInfiniteEventSeconds) {
        infinite = true;
        return kInfTime;
    }
    infinite = false;
    return sanitizeSeconds(raw);
}

// ---- official Phigros format parser ---------------------------------------

struct ParseOutcome {
    Chart chart;
};

ParseOutcome parseOfficial(const json& root, bool& recognized) {
    recognized = true;
    ParseOutcome outcome;
    Chart& chart = outcome.chart;
    chart.rpe = false;

    const int rawVersion = safeInt(number(root, {"formatVersion", "FormatVersion"}, 3.0), 3);
    chart.formatVersion = (rawVersion == 1) ? 1 : 3;
    chart.formatLabel = "Phigros v" + std::to_string(chart.formatVersion);
    chart.offset = clampRange(finiteOr(number(root, {"offset", "Offset"}, 0.0), 0.0), -kInfiniteEventSeconds,
        kInfiniteEventSeconds);

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    if (!lines) {
        recognized = false;
        return outcome;
    }
    const int parseVersion = chart.formatVersion == 1 ? 1 : 3;

    for (const auto& lineJson : *lines) {
        if (!lineJson.is_object()) continue;
        JudgeLine line;
        line.rpe = false;
        line.bpm = finiteOr(number(lineJson, {"bpm", "BPM"}, 120.0), 120.0);
        if (line.bpm <= 0.0) line.bpm = 120.0;
        line.bpmFactor = 1.0;

        auto parseNoteItem = [&](const json& item, bool above, int sourceIndex) {
            if (!item.is_object()) return false;
            const int typeInt = safeInt(number(item, {"type", "Type"}, 0.0), 0);
            NoteType type;
            switch (typeInt) {
                case 1: type = NoteType::Tap; break;
                case 2: type = NoteType::Drag; break;
                case 3: type = NoteType::Hold; break;
                case 4: type = NoteType::Flick; break;
                default: return false; // unknown note type: skip, never crash
            }
            const double tickTime = finiteOr(number(item, {"time", "Time"}, 0.0), 0.0);
            const double tickHold = finiteOr(number(item, {"holdTime", "HoldTime"}, 0.0), 0.0);
            Note note;
            note.type = type;
            note.time = sanitizeSeconds(officialSeconds(tickTime, line.bpm) + chart.offset);
            const bool sentinelFake = note.time >= kSentinelNoteTime;
            double holdSec = officialSeconds(std::max(0.0, tickHold), line.bpm);
            holdSec = clampRange(finiteOr(holdSec, 0.0), 0.0, kMaxHoldSeconds);
            note.holdTime = type == NoteType::Hold ? holdSec : 0.0;
            note.positionX = clampRange(finiteOr(number(item, {"positionX", "PositionX"}, 0.0), 0.0),
                -kMaxPosition, kMaxPosition);
            note.speed = clampRange(finiteOr(number(item, {"speed", "Speed"}, 1.0), 1.0), 0.0, kMaxNoteSpeed);
            note.below = !above;
            note.fake = boolean(item, {"isFake", "IsFake", "fake", "Fake"}, false) || sentinelFake;
            note.alpha = normalizeAlpha(number(item, {"alpha", "Alpha"}, 1.0));
            note.size = clampRange(finiteOr(number(item, {"size", "Size", "xScale", "XScale"}, 1.0), 1.0), 0.0,
                kMaxPosition);
            note.yOffset = clampRange(finiteOr(number(item, {"yOffset", "YOffset", "offsetY"}, 0.0), 0.0),
                -kMaxPosition, kMaxPosition);
            note.sourceIndex = sourceIndex;
            line.notes.push_back(note);
            return true;
        };

        int sourceIndex = 0;
        const json* above = array(lineJson, {"notesAbove", "NotesAbove"});
        const json* below = array(lineJson, {"notesBelow", "NotesBelow"});
        const json* combined = array(lineJson, {"notes", "Notes"});
        const bool anySide = (above && !above->empty()) || (below && !below->empty());
        if (anySide) {
            if (above) {
                for (const auto& item : *above) {
                    parseNoteItem(item, true, sourceIndex);
                    ++sourceIndex;
                }
            }
            if (below) {
                for (const auto& item : *below) {
                    parseNoteItem(item, false, sourceIndex);
                    ++sourceIndex;
                }
            }
        } else if (combined) {
            // Merged "notes" array: side comes from the note's own above flag.
            for (const auto& item : *combined) {
                parseNoteItem(item, isNoteAboveFromField(item), sourceIndex);
                ++sourceIndex;
            }
        }

        // judgeLineMoveEvents: v1 packs x/y into one integer, v3 has start/end
        // (x in 0..1) and start2/end2 (y in 0..1); 0.5 is the screen centre.
        if (const json* moves = array(lineJson, {"judgeLineMoveEvents", "JudgeLineMoveEvents"})) {
            for (const auto& item : *moves) {
                if (!item.is_object()) continue;
                const double startTicks = finiteOr(number(item, {"startTime", "StartTime"}, 0.0), 0.0);
                const double endTicks = finiteOr(number(item, {"endTime", "EndTime"}, startTicks), startTicks);
                const double startSec = sanitizeSeconds(officialSeconds(startTicks, line.bpm) + chart.offset);
                bool infinite = false;
                double endSec = officialEventEnd(endTicks, line.bpm, chart.offset, infinite);
                if (endSec < startSec) endSec = startSec;
                double startX = 0.0, endX = 0.0, startY = 0.0, endY = 0.0;
                if (parseVersion == 1) {
                    // v1: packed integer; x = floor(v / 1000) / 880, y = (v % 1000) / 520;
                    // both then offset by -0.5 to get screen-centred units.
                    const long long packedStart = safeRoundLL(number(item, {"start", "Start"}, 440260.0), 440260);
                    const long long packedEnd =
                        safeRoundLL(number(item, {"end", "End"}, static_cast<double>(packedStart)), packedStart);
                    auto unpack = [](long long packed, double& xOut, double& yOut) {
                        const double hi = std::floor(static_cast<double>(packed) / 1000.0);
                        const double lo = static_cast<double>(packed) - hi * 1000.0;
                        xOut = clampRange(hi / 880.0 - 0.5, -kMaxPosition, kMaxPosition);
                        yOut = clampRange(lo / 520.0 - 0.5, -kMaxPosition, kMaxPosition);
                    };
                    unpack(packedStart, startX, startY);
                    unpack(packedEnd, endX, endY);
                } else {
                    const double rawStartX = finiteOr(number(item, {"start", "Start"}, 0.5), 0.5);
                    const double rawEndX = finiteOr(number(item, {"end", "End"}, rawStartX), rawStartX);
                    const double rawStartY = finiteOr(number(item, {"start2", "Start2"}, 0.5), 0.5);
                    const double rawEndY = finiteOr(number(item, {"end2", "End2"}, rawStartY), rawStartY);
                    startX = clampRange(rawStartX - 0.5, -kMaxPosition, kMaxPosition);
                    endX = clampRange(rawEndX - 0.5, -kMaxPosition, kMaxPosition);
                    startY = clampRange(rawStartY - 0.5, -kMaxPosition, kMaxPosition);
                    endY = clampRange(rawEndY - 0.5, -kMaxPosition, kMaxPosition);
                }
                line.moveX.push_back({startSec, endSec, startX, endX, linearEase()});
                line.moveY.push_back({startSec, endSec, startY, endY, linearEase()});
            }
        }

        // Rotation: official charts count positive angles counter-clockwise;
        // RasterBeat's convention is clockwise-positive on screen, so negate.
        if (const json* rotates = array(lineJson, {"judgeLineRotateEvents", "JudgeLineRotateEvents", "rotateEvents"})) {
            for (const auto& item : *rotates) {
                if (!item.is_object()) continue;
                const double startTicks = finiteOr(number(item, {"startTime", "StartTime"}, 0.0), 0.0);
                const double endTicks = finiteOr(number(item, {"endTime", "EndTime"}, startTicks), startTicks);
                const double startSec = sanitizeSeconds(officialSeconds(startTicks, line.bpm) + chart.offset);
                bool infinite = false;
                double endSec = officialEventEnd(endTicks, line.bpm, chart.offset, infinite);
                if (endSec < startSec) endSec = startSec;
                const double rawStart = clampRange(finiteOr(number(item, {"start", "Start"}, 0.0), 0.0),
                    -3600.0 * 360.0, 3600.0 * 360.0);
                const double rawEnd = clampRange(finiteOr(number(item, {"end", "End"}, rawStart), rawStart),
                    -3600.0 * 360.0, 3600.0 * 360.0);
                line.rotate.push_back({startSec, endSec, -rawStart, -rawEnd, linearEase()});
            }
        }

        // Alpha: v3 uses judgeLineAlphaEvents, older charts use
        // judgeLineDisappearEvents. Same semantics (1 = visible, 0 = hidden).
        const json* alphaEvents = array(lineJson, {"judgeLineAlphaEvents", "JudgeLineAlphaEvents"});
        if (!alphaEvents || alphaEvents->empty()) {
            alphaEvents = array(lineJson,
                {"judgeLineDisappearEvents", "JudgeLineDisappearEvents", "disappearEvents"});
        }
        if (alphaEvents) {
            for (const auto& item : *alphaEvents) {
                if (!item.is_object()) continue;
                const double startTicks = finiteOr(number(item, {"startTime", "StartTime"}, 0.0), 0.0);
                const double endTicks = finiteOr(number(item, {"endTime", "EndTime"}, startTicks), startTicks);
                const double startSec = sanitizeSeconds(officialSeconds(startTicks, line.bpm) + chart.offset);
                bool infinite = false;
                double endSec = officialEventEnd(endTicks, line.bpm, chart.offset, infinite);
                if (endSec < startSec) endSec = startSec;
                const double rawStart = finiteOr(number(item, {"start", "Start"}, 1.0), 1.0);
                const double rawEnd = finiteOr(number(item, {"end", "End"}, rawStart), rawStart);
                line.alpha.push_back({startSec, endSec, normalizeAlpha(rawStart), normalizeAlpha(rawEnd), linearEase()});
            }
        }

        // Speed: value is a multiplier (1.0 = normal scroll). Missing endTime
        // means "until the end of the chart".
        if (const json* speeds = array(lineJson, {"speedEvents", "SpeedEvents"})) {
            for (const auto& item : *speeds) {
                if (!item.is_object()) continue;
                const double startTicks = finiteOr(number(item, {"startTime", "StartTime"}, 0.0), 0.0);
                const double startSec = sanitizeSeconds(officialSeconds(startTicks, line.bpm) + chart.offset);
                double endSec = kInfTime;
                if (find(item, {"endTime", "EndTime"})) {
                    const double endTicks = finiteOr(number(item, {"endTime", "EndTime"}, startTicks), startTicks);
                    bool infinite = false;
                    endSec = officialEventEnd(endTicks, line.bpm, chart.offset, infinite);
                }
                if (endSec < startSec) endSec = startSec;
                double value = finiteOr(number(item, {"value", "Value", "start", "Start", "speed", "Speed"}, 1.0), 1.0);
                double endValue = finiteOr(number(item, {"endValue", "EndValue", "end", "End"}, value), value);
                value = clampRange(value, -kMaxNoteSpeed, kMaxNoteSpeed);
                endValue = clampRange(endValue, -kMaxNoteSpeed, kMaxNoteSpeed);
                line.speed.push_back({startSec, endSec, value, endValue, linearEase()});
            }
        }

        line.finalize();
        chart.lines.push_back(std::move(line));
    }

    // Some exporters mirror metadata at the root of the chart object.
    if (chart.meta.title.empty()) chart.meta.title = string(root, {"name", "title", "songName"}, {});
    if (chart.meta.artist.empty()) chart.meta.artist = string(root, {"artist", "composer"}, {});
    if (chart.meta.charter.empty()) chart.meta.charter = string(root, {"charter"}, {});
    if (chart.meta.illustrator.empty()) chart.meta.illustrator = string(root, {"illustrator"}, {});
    if (chart.meta.level.empty()) {
        const json* level = find(root, {"level"});
        if (level) {
            if (level->is_string())
                chart.meta.level = level->get<std::string>();
            else if (level->is_number())
                chart.meta.level = numberToText(level->get<double>());
            double difficulty = 0.0;
            if (parseLevelText(chart.meta.level, difficulty)) {
                chart.meta.difficulty = difficulty;
                chart.meta.hasDifficulty = true;
            }
        }
    }
    return outcome;
}

// ---- RPE / PEZ format parser ----------------------------------------------

Ease parseRpeEase(const json& event) {
    float left = 0.0f;
    float right = 1.0f;
    const json* leftValue = find(event, {"easingLeft", "easing_left"});
    if (leftValue && leftValue->is_number()) left = leftValue->get<float>();
    const json* rightValue = find(event, {"easingRight", "easing_right"});
    if (rightValue && rightValue->is_number()) right = rightValue->get<float>();
    if (!std::isfinite(left)) left = 0.0f;
    if (!std::isfinite(right)) right = 1.0f;

    bool bezier = false;
    if (const json* b = find(event, {"bezier"})) {
        if (b->is_boolean())
            bezier = b->get<bool>();
        else if (b->is_number())
            bezier = b->get<double>() != 0.0;
        else if (b->is_string())
            bezier = b->get<std::string>() == "1" || b->get<std::string>() == "true";
    }
    std::array<float, 4> points{0.0f, 0.0f, 1.0f, 1.0f};
    if (const json* bp = find(event, {"bezierPoints", "bezier_control"})) {
        if (bp->is_array() && bp->size() >= 4) {
            for (int i = 0; i < 4; ++i) {
                if ((*bp)[static_cast<std::size_t>(i)].is_number()) {
                    const float v = (*bp)[static_cast<std::size_t>(i)].get<float>();
                    points[static_cast<std::size_t>(i)] = std::isfinite(v) ? v : 0.0f;
                }
            }
        }
    }

    int type = 0;
    std::string name;
    if (const json* easing = find(event, {"easingType", "easeType"})) {
        if (easing->is_number()) {
            type = safeInt(easing->get<double>(), 0);
        } else if (easing->is_string()) {
            name = easing->get<std::string>();
            try {
                type = std::stoi(name);
            } catch (...) {
                type = 0;
            }
        }
    }
    if (bezier) return makeRpeEase(type, true, points, left, right, {});
    return makeRpeEase(type, false, points, left, right, name);
}

ParseOutcome parseRpe(const json& root, bool& recognized) {
    recognized = true;
    ParseOutcome outcome;
    Chart& chart = outcome.chart;
    chart.rpe = true;

    const json* meta = find(root, {"META", "meta"});
    const json& metaObj = (meta && meta->is_object()) ? *meta : root;
    double rpeVersion = parseRpeVersion(find(metaObj, {"RPEVersion", "rpeVersion"}), 160.0);
    if (rpeVersion == 160.0 && meta && meta->is_object()) {
        const double rootVersion = parseRpeVersion(find(root, {"RPEVersion", "rpeVersion"}), 0.0);
        if (rootVersion > 0.0) rpeVersion = rootVersion;
    }
    chart.offset = clampRange(finiteOr(number(metaObj, {"offset", "Offset"}, 0.0), 0.0) / 1000.0,
        -kInfiniteEventSeconds, kInfiniteEventSeconds);

    chart.meta.title = string(metaObj, {"name", "Name", "title", "songName"}, {});
    chart.meta.artist = string(metaObj, {"composer", "Composer", "artist", "Artist"}, {});
    chart.meta.illustrator = string(metaObj, {"illustrator", "Illustrator"}, {});
    const std::string illustration = string(metaObj, {"illustration", "Illustration"}, {});
    if (!illustration.empty()) {
        if (looksLikeImageFile(illustration)) {
            if (chart.meta.imageHint.empty()) chart.meta.imageHint = illustration;
        } else if (chart.meta.illustrator.empty()) {
            chart.meta.illustrator = illustration;
        }
    }
    chart.meta.charter = string(metaObj, {"charter", "Charter", "designer", "Designer"}, {});
    {
        const json* level = find(metaObj, {"level", "Level"});
        if (level) {
            if (level->is_string()) {
                chart.meta.level = level->get<std::string>();
            } else if (level->is_number()) {
                chart.meta.level = numberToText(level->get<double>());
            }
            double difficulty = 0.0;
            if (parseLevelText(chart.meta.level, difficulty)) {
                chart.meta.difficulty = difficulty;
                chart.meta.hasDifficulty = true;
            }
            if (level->is_number() && !chart.meta.hasDifficulty && std::isfinite(level->get<double>())) {
                chart.meta.difficulty = level->get<double>();
                chart.meta.hasDifficulty = true;
            }
        }
    }
    {
        const std::string song = string(metaObj, {"song", "Song", "music", "audio"}, {});
        if (!song.empty() &&
            (endsWithAudio(song) || song.find('/') != std::string::npos || song.find('\\') != std::string::npos)) {
            chart.meta.audioHint = song;
        }
    }
    {
        const std::string background = string(metaObj, {"background", "Background", "image", "Image"}, {});
        if (!background.empty() && (looksLikeImageFile(background) || chart.meta.imageHint.empty())) {
            // RPE's background field is a picture path; a value without a
            // known image extension is still kept as a hint for the library.
            if (looksLikeImageFile(background)) chart.meta.imageHint = background;
        }
    }

    chart.formatVersion = safeInt(rpeVersion, 160);
    if (chart.formatVersion >= 100) {
        const int major = chart.formatVersion / 100;
        const int rem = chart.formatVersion % 100;
        const int minor = rem / 10;
        const int patch = rem % 10;
        std::ostringstream label;
        label << "RPE v" << major << '.' << minor;
        if (patch != 0) label << '.' << patch;
        chart.formatLabel = label.str();
    } else {
        chart.formatLabel = "RPE";
    }

    const BpmTimeline timeline = parseBpmTimeline(root);
    // RPE note positions are normalised against a version dependent unit:
    // before RPE 2.0 the lane span is +/-670 "9/80" units (unit 75.375), from
    // 2.0 on notes use the same +/-675 coordinate as moveX (unit 75.9375 =
    // 1350 * 9/160). Both literals are exactly representable in binary.
    const double horizontalUnit = (rpeVersion >= 200.0) ? 75.9375 : 75.375;

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    if (!lines) {
        recognized = false;
        return outcome;
    }

    for (const auto& lineJson : *lines) {
        if (!lineJson.is_object()) continue;
        JudgeLine line;
        line.rpe = true;
        double factor = finiteOr(number(lineJson, {"bpmfactor", "bpmFactor", "BPMFactor"}, 1.0), 1.0);
        factor = clampRange(factor, 1e-4, 1e4);
        line.bpmFactor = factor;
        line.bpm = timeline.points.empty() ? 120.0 : timeline.points.front().bpm / factor;

        // Each track takes the first non-empty layer; when no layer has it,
        // judge-line-level event arrays are used as a fallback.
        std::vector<const json*> layers;
        if (const json* layerArray = array(lineJson, {"eventLayers", "EventLayers", "layers"})) {
            for (const auto& layer : *layerArray)
                if (layer.is_object()) layers.push_back(&layer);
        }
        auto findTrack = [&](std::initializer_list<const char*> keys) -> const json* {
            for (const json* layer : layers) {
                const json* events = array(*layer, keys);
                if (events && !events->empty()) return events;
            }
            const json* events = array(lineJson, keys);
            if (events && !events->empty()) return events;
            return nullptr;
        };

        auto parseTrack = [&](const json* events, std::vector<CurveEvent>& out, int kind) {
            if (!events) return;
            for (const auto& item : *events) {
                if (!item.is_object()) continue;
                const double startBeat = rpeBeatField(item, {"startTime", "StartTime"}, 0.0);
                const double endBeat = rpeBeatField(item, {"endTime", "EndTime"}, startBeat);
                const double rawStart = timeline.beatToSec(startBeat * factor) + chart.offset;
                double startSec = std::isfinite(rawStart) ? sanitizeSeconds(rawStart) : 0.0;
                if (startSec >= kInfTime) startSec = kInfTime;
                bool infinite = false;
                double endSec = rpeEventEnd(endBeat, factor, timeline, chart.offset, infinite);
                if (endSec < startSec) endSec = startSec;

                double startValue = 0.0;
                double endValue = 0.0;
                switch (kind) {
                    case 0: // moveX: [-675, 675] -> [-0.5, 0.5] screen widths
                        startValue = finiteOr(number(item, {"start", "Start"}, 0.0), 0.0);
                        endValue = finiteOr(number(item, {"end", "End"}, startValue), startValue);
                        startValue = clampRange(startValue / 1350.0, -kMaxPosition, kMaxPosition);
                        endValue = clampRange(endValue / 1350.0, -kMaxPosition, kMaxPosition);
                        break;
                    case 1: // moveY: [-450, 450] -> [-0.5, 0.5] screen heights, positive up
                        startValue = finiteOr(number(item, {"start", "Start"}, 0.0), 0.0);
                        endValue = finiteOr(number(item, {"end", "End"}, startValue), startValue);
                        startValue = clampRange(startValue / 900.0, -kMaxPosition, kMaxPosition);
                        endValue = clampRange(endValue / 900.0, -kMaxPosition, kMaxPosition);
                        break;
                    case 2: // rotation: degrees, already clockwise-positive on screen
                        startValue = clampRange(finiteOr(number(item, {"start", "Start"}, 0.0), 0.0), -3600.0 * 360.0,
                            3600.0 * 360.0);
                        endValue = clampRange(finiteOr(number(item, {"end", "End"}, startValue), startValue),
                            -3600.0 * 360.0, 3600.0 * 360.0);
                        break;
                    case 3: { // alpha: 0..255
                        const double rawStart = finiteOr(number(item, {"start", "Start", "alpha", "Alpha"}, 255.0), 255.0);
                        const double rawEnd = finiteOr(number(item, {"end", "End", "alpha", "Alpha"}, rawStart), rawStart);
                        startValue = normalizeRpeAlpha(rawStart);
                        endValue = normalizeRpeAlpha(rawEnd);
                        break;
                    }
                    case 4: { // speed: 4.5 is the neutral multiplier
                        const double rawStart = finiteOr(number(item, {"start", "Start", "value", "Value", "speed", "Speed"}, 4.5), 4.5);
                        const double rawEnd = finiteOr(number(item, {"end", "End", "value", "Value"}, rawStart), rawStart);
                        startValue = clampRange(rawStart / 4.5, -kMaxNoteSpeed, kMaxNoteSpeed);
                        endValue = clampRange(rawEnd / 4.5, -kMaxNoteSpeed, kMaxNoteSpeed);
                        break;
                    }
                    default: break;
                }
                out.push_back({startSec, endSec, startValue, endValue, parseRpeEase(item)});
            }
        };

        parseTrack(findTrack({"moveXEvents", "moveX", "judgeLineMoveXEvents"}), line.moveX, 0);
        parseTrack(findTrack({"moveYEvents", "moveY", "judgeLineMoveYEvents"}), line.moveY, 1);
        parseTrack(findTrack({"rotateEvents", "rotationEvents", "rotEvents", "judgeLineRotateEvents"}), line.rotate, 2);
        parseTrack(findTrack({"alphaEvents", "opacityEvents", "judgeLineAlphaEvents"}), line.alpha, 3);
        parseTrack(findTrack({"speedEvents", "judgeLineSpeedEvents"}), line.speed, 4);

        auto parseRpeNote = [&](const json& item, bool fromAboveArray, bool forceBelow, int sourceIndex) {
            if (!item.is_object()) return false;
            const int typeInt = safeInt(number(item, {"type", "noteType", "note"}, 0.0), 0);
            NoteType type;
            switch (typeInt) {
                case 1: type = NoteType::Tap; break;
                case 2: type = NoteType::Hold; break;
                case 3: type = NoteType::Flick; break;
                case 4: type = NoteType::Drag; break;
                default: return false; // unknown note type: skip
            }
            Note note;
            note.type = type;
            const double startBeat = rpeBeatField(item, {"startTime", "StartTime", "time", "t"}, 0.0);
            const double rawStart = timeline.beatToSec(startBeat * factor) + chart.offset;
            note.time = std::isfinite(rawStart) ? sanitizeSeconds(rawStart) : 0.0;
            const bool sentinelFake = note.time >= kSentinelNoteTime;
            note.holdTime = 0.0;
            if (type == NoteType::Hold) {
                double endBeat = startBeat;
                bool haveEnd = false;
                if (const json* end = find(item, {"endTime", "EndTime", "end"})) {
                    endBeat = rpeBeatValue(*end);
                    haveEnd = true;
                } else if (const json* hold = find(item, {"holdTime", "hold", "duration"})) {
                    endBeat = startBeat + rpeBeatValue(*hold);
                    haveEnd = true;
                }
                if (haveEnd) {
                    const double rawEnd = timeline.beatToSec(endBeat * factor) + chart.offset;
                    const double holdRaw = rawEnd - note.time;
                    note.holdTime = clampRange(finiteOr(holdRaw, 0.0), 0.0, kMaxHoldSeconds);
                }
                if (note.holdTime <= 1e-6) {
                    // A Hold without a positive tail is not playable as a hold;
                    // keep it as a Drag so the note is not judged twice.
                    note.type = NoteType::Drag;
                    note.holdTime = 0.0;
                }
            }
            note.positionX = clampRange(
                finiteOr(number(item, {"positionX", "x", "posX"}, 0.0), 0.0) / horizontalUnit, -kMaxPosition, kMaxPosition);
            note.speed = clampRange(finiteOr(number(item, {"speed", "noteSpeed"}, 1.0), 1.0), 0.0, kMaxNoteSpeed);
            note.fake = boolean(item, {"isFake", "fake", "Fake"}, false) || sentinelFake;
            note.alpha = normalizeRpeAlpha(number(item, {"alpha", "Alpha", "opacity"}, 255.0));
            note.size = clampRange(finiteOr(number(item, {"size", "xScale", "width"}, 1.0), 1.0), 0.0, kMaxPosition);
            note.yOffset = clampRange(finiteOr(number(item, {"yOffset", "offsetY"}, 0.0), 0.0), -kMaxPosition, kMaxPosition);
            note.sourceIndex = sourceIndex;

            // RPE: above == 1 is above the judge line; 2 and 0 are below.
            bool above = true;
            if (forceBelow) {
                above = false;
            } else if (fromAboveArray) {
                above = true;
            } else {
                above = readAboveFlag(item, true);
            }
            note.below = !above;
            line.notes.push_back(note);
            return true;
        };

        const json* combinedNotes = array(lineJson, {"notes", "Notes"});
        const json* notesAbove = array(lineJson, {"notesAbove", "NotesAbove"});
        const json* notesBelow = array(lineJson, {"notesBelow", "NotesBelow"});
        const bool anySide = (notesAbove && !notesAbove->empty()) || (notesBelow && !notesBelow->empty());
        int sourceIndex = 0;
        if (combinedNotes && !combinedNotes->empty()) {
            for (const auto& item : *combinedNotes) {
                parseRpeNote(item, false, false, sourceIndex);
                ++sourceIndex;
            }
        } else if (anySide) {
            if (notesAbove) {
                for (const auto& item : *notesAbove) {
                    parseRpeNote(item, true, false, sourceIndex);
                    ++sourceIndex;
                }
            }
            if (notesBelow) {
                for (const auto& item : *notesBelow) {
                    parseRpeNote(item, false, true, sourceIndex);
                    ++sourceIndex;
                }
            }
        }

        line.finalize();
        chart.lines.push_back(std::move(line));
    }

    if (chart.meta.title.empty()) chart.meta.title = string(root, {"name", "title", "songName"}, {});
    if (chart.meta.artist.empty()) chart.meta.artist = string(root, {"artist", "composer"}, {});
    return outcome;
}

void finalizeChart(Chart& chart) {
    chart.notes.clear();
    for (std::size_t li = 0; li < chart.lines.size(); ++li) {
        auto& line = chart.lines[li];
        for (auto& note : line.notes) {
            note.lineIndex = static_cast<int>(li);
            chart.notes.push_back(note);
        }
    }
    std::stable_sort(chart.notes.begin(), chart.notes.end(), [](const Note& a, const Note& b) {
        if (a.time != b.time) return a.time < b.time;
        if (a.lineIndex != b.lineIndex) return a.lineIndex < b.lineIndex;
        return a.sourceIndex < b.sourceIndex;
    });

    chart.totalNotes = 0;
    chart.fakeNotes = 0;
    chart.firstNoteTime = std::numeric_limits<double>::infinity();
    chart.lastNoteTime = 0.0;
    chart.contentEnd = 0.0;
    bool hasNoteContent = false;
    for (const auto& note : chart.notes) {
        const bool sentinel = note.time >= kSentinelNoteTime;
        if (!sentinel) {
            // "Content" is where the notes end. Line events that fade/move
            // until the end of the audio do not extend the playable content.
            chart.contentEnd = std::max(chart.contentEnd, note.endTime());
            hasNoteContent = true;
        }
        if (note.fake) {
            ++chart.fakeNotes;
            continue;
        }
        ++chart.totalNotes;
        chart.firstNoteTime = std::min(chart.firstNoteTime, note.time);
        chart.lastNoteTime = std::max(chart.lastNoteTime, note.endTime());
    }
    if (!std::isfinite(chart.firstNoteTime)) chart.firstNoteTime = 0.0;
    if (!hasNoteContent) {
        // Note-free chart (or only sentinel fakes): use the finite event ends so
        // the chart still has a usable length.
        for (const auto& line : chart.lines) {
            auto consider = [&](const std::vector<CurveEvent>& events) {
                for (const auto& event : events) {
                    if (event.endTime < kInfTime * 0.5) chart.contentEnd = std::max(chart.contentEnd, event.endTime);
                }
            };
            consider(line.moveX);
            consider(line.moveY);
            consider(line.rotate);
            consider(line.alpha);
            consider(line.speed);
        }
    }
}

ChartLoadResult failure(std::string message) {
    ChartLoadResult result;
    result.ok = false;
    result.error = std::move(message);
    return result;
}

} // namespace

// ---- easing implementation ------------------------------------------------

double rpeEase(int type, double t) noexcept {
    t = std::clamp(t, 0.0, 1.0);
    const auto outExpo = [](double x) { return x >= 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * x); };
    const auto inExpo = [](double x) { return x <= 0.0 ? 0.0 : std::pow(2.0, 10.0 * x - 10.0); };
    const auto outElastic = [](double x) {
        if (x <= 0.0) return 0.0;
        if (x >= 1.0) return 1.0;
        const double c4 = (2.0 * kPi) / 3.0;
        return std::pow(2.0, -10.0 * x) * std::sin((x * 10.0 - 0.75) * c4) + 1.0;
    };
    const auto inElastic = [](double x) {
        if (x <= 0.0) return 0.0;
        if (x >= 1.0) return 1.0;
        const double c4 = (2.0 * kPi) / 3.0;
        return -std::pow(2.0, 10.0 * x - 10.0) * std::sin((x * 10.0 - 10.75) * c4);
    };
    const auto outBack = [](double x) {
        constexpr double c1 = 1.70158;
        constexpr double c3 = c1 + 1.0;
        const double u = x - 1.0;
        return 1.0 + c3 * u * u * u + c1 * u * u;
    };
    const auto inBack = [](double x) {
        constexpr double c1 = 1.70158;
        constexpr double c3 = c1 + 1.0;
        return c3 * x * x * x - c1 * x * x;
    };
    switch (type) {
        case 1: return t;
        case 2: return std::sin((t * kPi) / 2.0);
        case 3: return 1.0 - std::cos((t * kPi) / 2.0);
        case 4: return 1.0 - (1.0 - t) * (1.0 - t);
        case 5: return t * t;
        case 6: return -0.5 * (std::cos(kPi * t) - 1.0);
        case 7: return t < 0.5 ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
        case 8: return 1.0 - std::pow(1.0 - t, 3.0);
        case 9: return t * t * t;
        case 10: return 1.0 - std::pow(1.0 - t, 4.0);
        case 11: return t * t * t * t;
        case 12: return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
        case 13: return t < 0.5 ? 8.0 * t * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 4.0) / 2.0;
        case 14: return 1.0 - std::pow(1.0 - t, 5.0);
        case 15: return std::pow(t, 5.0);
        case 16: return outExpo(t);
        case 17: return inExpo(t);
        case 18: return std::sqrt(std::max(0.0, 1.0 - std::pow(t - 1.0, 2.0)));
        case 19: return 1.0 - std::sqrt(std::max(0.0, 1.0 - t * t));
        case 20: return outBack(t);
        case 21: return inBack(t);
        case 22:
            return t < 0.5
                ? (1.0 - std::sqrt(std::max(0.0, 1.0 - std::pow(2.0 * t, 2.0)))) / 2.0
                : (std::sqrt(std::max(0.0, 1.0 - std::pow(-2.0 * t + 2.0, 2.0))) + 1.0) / 2.0;
        case 23: {
            constexpr double c1 = 1.70158;
            constexpr double c2 = c1 * 1.525;
            if (t < 0.5) {
                const double u = 2.0 * t;
                return (u * u * ((c2 + 1.0) * u - c2)) / 2.0;
            }
            const double u = 2.0 * t - 2.0;
            return (u * u * ((c2 + 1.0) * u + c2) + 2.0) / 2.0;
        }
        case 24: return outElastic(t);
        case 25: return inElastic(t);
        case 26: return bounceOut(t);
        case 27: return 1.0 - bounceOut(1.0 - t);
        case 28:
            return t < 0.5 ? (1.0 - bounceOut(1.0 - 2.0 * t)) / 2.0
                           : (1.0 + bounceOut(2.0 * t - 1.0)) / 2.0;
        case 29: {
            if (t <= 0.0) return 0.0;
            if (t >= 1.0) return 1.0;
            const double c5 = (2.0 * kPi) / 4.5;
            return t < 0.5
                ? -(std::pow(2.0, 20.0 * t - 10.0) * std::sin((20.0 * t - 11.125) * c5)) / 2.0
                : (std::pow(2.0, -20.0 * t + 10.0) * std::sin((20.0 * t - 11.125) * c5)) / 2.0 + 1.0;
        }
        case 101: {
            if (t <= 0.0) return 0.0;
            if (t >= 1.0) return 1.0;
            return t < 0.5 ? std::pow(2.0, 20.0 * t - 10.0) / 2.0
                           : (2.0 - std::pow(2.0, -20.0 * t + 10.0)) / 2.0;
        }
        default: return t;
    }
}

// Easing semantics used by RPE events:
//  * easingLeft / easingRight select a sub-range of the easing curve which is
//    then stretched over the whole event and normalised so the event still
//    goes from startValue to endValue (same as RPE / reference players);
//  * a linear easing ignores the sub-range;
//  * bezier events ignore easingLeft / easingRight;
//  * clipStart / clipEnd additionally cut the curve for speed events that are
//    interrupted by a later event (set by JudgeLine::finalize()).
double Ease::eval(double u) const {
    u = clamp01(u);
    auto raw = [this](double x) -> double {
        x = clamp01(x);
        switch (kind) {
            case Kind::Bezier: {
                const motion::CubicBezier curve{x1, y1, x2, y2};
                return static_cast<double>(curve.eval(static_cast<float>(x)));
            }
            case Kind::Rpe: {
                const double l = static_cast<double>(left);
                const double r = static_cast<double>(right);
                if (!std::isfinite(l) || !std::isfinite(r) || std::abs(r - l) < 1e-6) return x;
                const double base = rpeEase(rpeType, l);
                const double span = rpeEase(rpeType, r) - base;
                if (!std::isfinite(span) || std::abs(span) < 1e-9) return x;
                const double value = rpeEase(rpeType, l + (r - l) * x);
                return std::isfinite(value) ? (value - base) / span : x;
            }
            case Kind::Linear: break;
        }
        return x;
    };
    const double c0 = clamp01(static_cast<double>(clipStart));
    const double c1 = clamp01(static_cast<double>(clipEnd));
    if (c0 <= 0.0 && c1 >= 1.0) return raw(u);
    if (c1 <= c0 + 1e-9) return raw(c1);
    const double a = raw(c0);
    const double b = raw(c1);
    if (!std::isfinite(a) || !std::isfinite(b) || std::abs(b - a) < 1e-9) return raw(c0 + (c1 - c0) * u);
    const double result = (raw(c0 + (c1 - c0) * u) - a) / (b - a);
    return std::isfinite(result) ? result : u;
}

Ease makeRpeEase(int type, bool bezier, std::array<float, 4> points, float left, float right,
    std::string_view easingName) {
    Ease ease;
    if (!std::isfinite(left)) left = 0.0f;
    if (!std::isfinite(right)) right = 1.0f;
    if (bezier) {
        ease.kind = Ease::Kind::Bezier;
        // Keep x control points inside [0, 1] so x(t) stays monotonic and the
        // bezier timing solver always converges; y may overshoot.
        ease.x1 = std::clamp(points[0], 0.0f, 1.0f);
        ease.y1 = std::clamp(points[1], -1000.0f, 1000.0f);
        ease.x2 = std::clamp(points[2], 0.0f, 1.0f);
        ease.y2 = std::clamp(points[3], -1000.0f, 1000.0f);
        return ease;
    }
    int resolved = type;
    if (resolved != 101 && (resolved < 1 || resolved > 29)) resolved = 0;
    if (resolved == 0 && !easingName.empty()) resolved = rpeTypeFromName(easingName);
    if (resolved != 101 && (resolved < 1 || resolved > 29)) resolved = 1;
    // Unknown easing types fall back to linear. A degenerate easing range
    // (easingLeft == easingRight) is linear as well.
    if (resolved == 1 || std::abs(right - left) < 1e-6f) {
        ease.kind = Ease::Kind::Linear;
        return ease;
    }
    ease.kind = Ease::Kind::Rpe;
    ease.rpeType = resolved;
    ease.left = left;
    ease.right = right;
    return ease;
}

// ---- JudgeLine ------------------------------------------------------------

double JudgeLine::valueAt(const std::vector<CurveEvent>& events, double time, double fallback) const {
    if (events.empty()) return fallback;
    if (!std::isfinite(time)) time = 0.0;
    // Events are sorted by start time; the last event that has started wins,
    // and a value holds after an event's end until the next event starts.
    if (time < events.front().startTime) return events.front().startValue;
    auto it = std::upper_bound(events.begin(), events.end(), time,
        [](double t, const CurveEvent& event) { return t < event.startTime; });
    if (it == events.begin()) return events.front().startValue;
    --it;
    const double duration = it->endTime - it->startTime;
    double progress = duration > 1e-12 ? (time - it->startTime) / duration : 1.0;
    progress = clamp01(progress);
    const double eased = it->ease.eval(progress);
    const double value = it->startValue + (it->endValue - it->startValue) * eased;
    return std::isfinite(value) ? value : fallback;
}

double JudgeLine::floorAt(double time) const {
    if (!(time > 0.0) || speedSpans.empty()) return 0.0;
    auto it = std::upper_bound(speedSpans.begin(), speedSpans.end(), time,
        [](double t, const SpeedSpan& span) { return t < span.startTime; });
    if (it == speedSpans.begin()) return 0.0;
    --it;
    const double end = std::min(time, it->endTime);
    if (end <= it->startTime) return it->floorAtStart;
    const double result = it->floorAtStart + integrateSpan(*it, it->startTime, end);
    return std::isfinite(result) ? result : it->floorAtStart;
}

LineState JudgeLine::stateAt(double time) const {
    LineState state;
    state.x = valueAt(moveX, time, 0.0);
    state.y = valueAt(moveY, time, 0.0);
    state.rotation = valueAt(rotate, time, 0.0);
    // Sign-preserving alpha: `rawAlpha` keeps the authored sign so renderers
    // can tell "fade the line only" (0..1) from "hide the line and its notes"
    // (< 0); `alpha` is the plain 0..1 line opacity kept for existing callers.
    double rawAlpha = valueAt(alpha, time, 1.0);
    if (!std::isfinite(rawAlpha)) rawAlpha = 1.0;
    state.rawAlpha = std::clamp(rawAlpha, -1.0, 1.0);
    state.alpha = clamp01(state.rawAlpha);
    if (!std::isfinite(state.x)) state.x = 0.0;
    if (!std::isfinite(state.y)) state.y = 0.0;
    if (!std::isfinite(state.rotation)) state.rotation = 0.0;
    if (!std::isfinite(state.alpha)) state.alpha = 1.0;
    return state;
}

void JudgeLine::sortEvents() {
    sortCurveEvents(moveX);
    sortCurveEvents(moveY);
    sortCurveEvents(rotate);
    sortCurveEvents(alpha);
    sortCurveEvents(speed);
}

// Builds a contiguous speed/floor timeline [0, kInfTime) from the speed events:
//  * gaps hold the previous event's end value (1.0 before the first event);
//  * when events overlap, the event with the later start time takes over at
//    its own start time (the earlier one is cut there; its curve is clipped
//    and rescaled so floorPosition matches the value that stateAt/value
//    semantics would report);
//  * an event ending at kInfTime (missing end / sentinel) runs to the end;
//  * after the last finite event the final value holds forever.
// floorPosition integrates the speed multiplier over time, so a note at time
// t gets floorPosition == floorAt(t).
void JudgeLine::finalize() {
    sortEvents();

    speedSpans.clear();
    double cumulative = 0.0;
    double cursor = 0.0;
    double currentValue = 1.0;

    auto pushSpan = [&](double start, double end, double v0, double v1, const Ease& ease, bool integrate) {
        if (!(end > start + 1e-12)) return;
        if (!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(v0) || !std::isfinite(v1)) return;
        SpeedSpan span;
        span.startTime = start;
        span.endTime = end;
        span.startValue = v0;
        span.endValue = v1;
        span.ease = ease;
        span.floorAtStart = cumulative;
        if (integrate) {
            const double delta = integrateSpan(span, start, end);
            if (std::isfinite(delta)) cumulative += delta;
        }
        speedSpans.push_back(span);
        cursor = end;
        currentValue = v1;
    };

    const std::size_t n = speed.size();
    for (std::size_t i = 0; i < n; ++i) {
        const CurveEvent& event = speed[i];
        if (!std::isfinite(event.startTime) || !std::isfinite(event.endTime)) continue;
        const double start = std::max(0.0, event.startTime);
        if (start >= kInfTime) break;
        const double nextStart = (i + 1 < n) ? std::min(kInfTime, std::max(0.0, speed[i + 1].startTime)) : kInfTime;
        // A later event starting at the same instant shadows this one.
        if (nextStart <= start + 1e-12) continue;

        // Gap before this event: hold the previous value.
        if (start > cursor + 1e-12) pushSpan(cursor, start, currentValue, currentValue, Ease{}, true);

        const double end = event.endTime;

        if (end <= start) {
            // Zero/negative length: value jumps to endValue from `start` on.
            const bool infinite = nextStart >= kInfTime - 1.0;
            pushSpan(start, infinite ? kInfTime : nextStart, event.endValue, event.endValue, Ease{}, !infinite);
            if (infinite) {
                cursor = kInfTime;
                break;
            }
            continue;
        }

        // The event is active until its own end or until the next event starts,
        // whichever comes first.
        double activeEnd = std::min(end, nextStart);
        if (activeEnd > kInfTime) activeEnd = kInfTime;
        const bool truncated = activeEnd < end - 1e-12;
        const bool infinite = activeEnd >= kInfTime - 1.0;
        const double spanDuration = end - event.startTime;
        const double u0 = clamp01((start - event.startTime) / spanDuration);
        const double u1 = truncated ? clamp01((activeEnd - event.startTime) / spanDuration) : 1.0;
        const double vStart = event.startValue + (event.endValue - event.startValue) * event.ease.eval(u0);
        const double vEnd = event.startValue + (event.endValue - event.startValue) * event.ease.eval(u1);
        Ease ease = event.ease;
        ease.clipStart = static_cast<float>(u0);
        ease.clipEnd = static_cast<float>(u1);
        pushSpan(start, infinite ? kInfTime : activeEnd, std::isfinite(vStart) ? vStart : event.startValue,
            std::isfinite(vEnd) ? vEnd : event.endValue, ease, !infinite);
        if (infinite) {
            cursor = kInfTime;
            break;
        }
    }
    if (cursor < kInfTime - 1.0) pushSpan(cursor, kInfTime, currentValue, currentValue, Ease{}, false);
    if (speedSpans.empty()) {
        SpeedSpan span;
        span.startTime = 0.0;
        span.endTime = kInfTime;
        span.startValue = 1.0;
        span.endValue = 1.0;
        span.floorAtStart = 0.0;
        speedSpans.push_back(span);
    }

    for (auto& note : notes) note.floorPosition = floorAt(note.time);
}

// ---- Chart helpers --------------------------------------------------------

int Chart::totalJudgements() const noexcept {
    int total = 0;
    for (const auto& note : notes) {
        if (note.fake) continue;
        total += note.type == NoteType::Hold ? 2 : 1;
    }
    return total;
}

int Chart::holdCount() const noexcept {
    int count = 0;
    for (const auto& note : notes)
        if (!note.fake && note.type == NoteType::Hold) ++count;
    return count;
}

// ---- public entry points --------------------------------------------------

ChartLoadResult parseChartText(const std::string& text, const std::string& sourceName) {
    const std::string cleaned = stripBom(text);
    json root;
    try {
        root = json::parse(cleaned);
    } catch (const std::exception& e) {
        return failure(std::string("JSON 解析失败 (JSON parse error)") +
                       (sourceName.empty() ? "" : " [" + sourceName + "]") + ": " + e.what());
    }
    if (!root.is_object()) return failure("谱面根节点必须是 JSON 对象 (chart root is not a JSON object).");

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    const bool hasFormatVersion = find(root, {"formatVersion", "FormatVersion"}) != nullptr;
    const bool hasMeta = find(root, {"META", "meta"}) != nullptr;
    const bool hasRpeBpmList = find(root, {"BPMList"}) != nullptr;
    const bool hasKpaBpmList = find(root, {"bpmList"}) != nullptr;
    const bool hasRpeVersion = find(root, {"RPEVersion", "rpeVersion"}) != nullptr;

    // Kipphi KPA (the "Kipphi" chart kernel format): recognised, not parsed.
    const bool kpaShape = find(root, {"eventNodeSequences"}) != nullptr || find(root, {"orphanLines"}) != nullptr ||
                          (!hasFormatVersion && !hasRpeBpmList && !hasRpeVersion && !lines && hasKpaBpmList &&
                              find(root, {"version"}) != nullptr && find(root, {"info"}) != nullptr);
    if (kpaShape) {
        return failure("检测到 Kipphi KPA 谱面（Kipphi / 奇谱格式），当前版本不支持解析 KPA；请转换为官方 Phigros JSON "
                       "或 RPE/PEZ 后再导入。 (Kipphi KPA charts are recognised but not supported; convert them to "
                       "official Phigros JSON or RPE/PEZ first.)");
    }

    bool hasEventLayers = false;
    bool officialShape = false;
    if (lines) {
        for (const auto& line : *lines) {
            if (!line.is_object()) continue;
            if (array(line, {"eventLayers", "EventLayers"})) hasEventLayers = true;
            if (find(line, {"notesAbove", "NotesAbove", "notesBelow", "NotesBelow", "judgeLineMoveEvents",
                    "JudgeLineMoveEvents", "judgeLineRotateEvents", "JudgeLineRotateEvents",
                    "judgeLineDisappearEvents", "JudgeLineDisappearEvents", "judgeLineAlphaEvents",
                    "JudgeLineAlphaEvents"}))
                officialShape = true;
        }
    }

    ParseOutcome outcome;
    bool recognized = false;
    const bool rpeFirst = hasMeta || hasRpeBpmList || hasEventLayers;
    if (rpeFirst) {
        outcome = parseRpe(root, recognized);
        // A few RPE exports add a formatVersion key; if the RPE reader cannot
        // make sense of the document, retry as official.
        if ((!recognized || outcome.chart.lines.empty()) && (hasFormatVersion || officialShape)) {
            bool officialRecognized = false;
            ParseOutcome officialOutcome = parseOfficial(root, officialRecognized);
            if (officialRecognized && !officialOutcome.chart.lines.empty()) {
                outcome = std::move(officialOutcome);
                recognized = true;
            }
        }
    } else if (hasFormatVersion || officialShape || lines) {
        outcome = parseOfficial(root, recognized);
        // A few PEZ/RPE exporters omit META/BPMList; retry as RPE when the
        // document has RPE style event layers.
        if ((!recognized || outcome.chart.lines.empty()) && hasEventLayers) {
            bool rpeRecognized = false;
            ParseOutcome rpeOutcome = parseRpe(root, rpeRecognized);
            if (rpeRecognized && !rpeOutcome.chart.lines.empty()) {
                outcome = std::move(rpeOutcome);
                recognized = true;
            }
        }
    } else {
        return failure("无法识别的谱面格式 (unrecognised chart format)。需要官方 Phigros JSON（formatVersion / "
                       "judgeLineList）或 RPE/PEZ JSON（META / BPMList / judgeLineList）。Kipphi KPA 暂不支持。");
    }

    if (!recognized) return failure("谱面缺少可用的 judgeLineList（应为数组）(chart file does not contain a usable judgeLineList).");
    if (outcome.chart.lines.empty()) return failure("谱面不包含任何判定线 (the chart has no judge lines).");

    outcome.chart.chartFileName = sourceName;
    finalizeChart(outcome.chart);

    ChartLoadResult result;
    result.ok = true;
    result.chart = std::move(outcome.chart);
    return result;
}

ChartLoadResult loadChartFile(const std::filesystem::path& path) {
    const std::string display = pathToUtf8(path);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return failure("无法打开谱面文件 (cannot open chart file): " + display);
    std::ifstream input(path, std::ios::binary);
    if (!input) return failure("无法打开谱面文件 (cannot open chart file): " + display);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) return failure("读取谱面文件失败 (failed to read chart file): " + display);
    ChartLoadResult result = parseChartText(buffer.str(), pathToUtf8(path.filename()));
    if (result.ok) result.chart.chartFileName = pathToUtf8(path.filename());
    return result;
}

bool parseLevelText(std::string_view text, double& difficultyOut) {
    const std::string s(text);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char ch = s[i];
        const bool numeric = std::isdigit(static_cast<unsigned char>(ch)) != 0 ||
                             (ch == '-' && i + 1 < s.size() &&
                              std::isdigit(static_cast<unsigned char>(s[i + 1])) != 0);
        if (!numeric) continue;
        char* end = nullptr;
        const double value = std::strtod(s.c_str() + i, &end);
        if (end != s.c_str() + i && std::isfinite(value)) {
            difficultyOut = value;
            return true;
        }
    }
    return false;
}

// ---- info.txt / info.yml ---------------------------------------------------

namespace {

// Keys are normalised to lower-case ASCII alphanumerics; non-ASCII (UTF-8
// Chinese) bytes are kept so Chinese key names survive.
std::string normalizeKey(std::string_view key) {
    std::string out;
    for (unsigned char ch : key) {
        if (std::isalnum(ch) != 0) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        } else if (ch >= 0x80) {
            out.push_back(static_cast<char>(ch));
        }
    }
    return out;
}

// Removes a '#' comment that starts a token (start of text or after
// whitespace), respecting single/double quotes. A '#' glued to a word (C#) is
// kept.
std::string stripInlineComment(std::string_view text) {
    bool inSingle = false;
    bool inDouble = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (inDouble) {
            if (ch == '\\' && i + 1 < text.size()) {
                ++i;
                continue;
            }
            if (ch == '"') inDouble = false;
            continue;
        }
        if (inSingle) {
            if (ch == '\'') inSingle = false;
            continue;
        }
        if (ch == '"') {
            inDouble = true;
            continue;
        }
        if (ch == '\'') {
            inSingle = true;
            continue;
        }
        if (ch == '#' && (i == 0 || std::isspace(static_cast<unsigned char>(text[i - 1])) != 0))
            return std::string(text.substr(0, i));
    }
    return std::string(text);
}

// Parses an info value: strips matching quotes / escapes / inline comments.
std::string parseInfoValue(std::string_view raw) {
    const std::string text = trim(raw);
    if (text.empty()) return {};
    if (text.front() == '"' || text.front() == '\'') {
        const char quote = text.front();
        std::string out;
        bool closed = false;
        for (std::size_t i = 1; i < text.size(); ++i) {
            const char ch = text[i];
            if (quote == '"' && ch == '\\' && i + 1 < text.size()) {
                const char next = text[i + 1];
                ++i;
                switch (next) {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    case 'r': out.push_back('\r'); break;
                    default: out.push_back(next); break;
                }
                continue;
            }
            if (ch == quote) {
                closed = true;
                break;
            }
            out.push_back(ch);
        }
        if (closed) return trim(out);
    }
    return trim(stripInlineComment(text));
}

// Splits "key: value" / "key：value" / "key = value" (full-width colon, ASCII
// colon, '=' fallback). Returns false when the line is not a key/value pair.
bool splitInfoLine(const std::string& line, std::string& keyOut, std::string& valueOut) {
    std::size_t sep = std::string::npos;
    std::size_t sepLen = 0;
    const std::size_t colon = line.find(':');
    if (colon != std::string::npos) {
        sep = colon;
        sepLen = 1;
    }
    const std::size_t fullWidth = line.find("：");
    if (fullWidth != std::string::npos && (sep == std::string::npos || fullWidth < sep)) {
        sep = fullWidth;
        sepLen = 3;
    }
    if (sep == std::string::npos) {
        const std::size_t equals = line.find('=');
        if (equals != std::string::npos) {
            sep = equals;
            sepLen = 1;
        }
    }
    if (sep == std::string::npos) return false;
    keyOut = normalizeKey(trim(std::string_view(line).substr(0, sep)));
    valueOut = parseInfoValue(std::string_view(line).substr(sep + sepLen));
    return true;
}

} // namespace

void mergeMissingMetadata(ChartMetadata& destination, const ChartMetadata& source) {
    auto mergeString = [](std::string& dst, const std::string& src) {
        if (dst.empty()) dst = src;
    };
    mergeString(destination.title, source.title);
    mergeString(destination.artist, source.artist);
    mergeString(destination.illustrator, source.illustrator);
    mergeString(destination.charter, source.charter);
    mergeString(destination.level, source.level);
    mergeString(destination.audioHint, source.audioHint);
    mergeString(destination.imageHint, source.imageHint);
    mergeString(destination.chartHint, source.chartHint);
    if (!destination.hasDifficulty && source.hasDifficulty) {
        destination.difficulty = source.difficulty;
        destination.hasDifficulty = true;
    }
}

ChartMetadata parseInfoText(const std::string& text) {
    ChartMetadata meta;
    auto setIfEmpty = [](std::string& dst, const std::string& src) {
        if (dst.empty()) dst = src;
    };
    std::istringstream stream(stripBom(text));
    std::string rawLine;
    while (std::getline(stream, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') rawLine.pop_back();
        const std::string line = trim(rawLine);
        if (line.empty()) continue;
        if (line.front() == '#' || line.front() == ';' || line.rfind("//", 0) == 0) continue;
        if (line == "---" || line == "..." || line == "{}") continue;

        std::string key;
        std::string value;
        if (!splitInfoLine(line, key, value)) continue;
        if (key.empty() || value.empty()) continue;

        if (key == "name" || key == "title" || key == "songname" || key == "songtitle" || key == "chartname" ||
            key == "musicname" || key == "曲名" || key == "名称" || key == "歌名" || key == "歌曲名" ||
            key == "歌曲名称" || key == "谱面名称") {
            setIfEmpty(meta.title, value);
        } else if (key == "composer" || key == "artist" || key == "musicartist" || key == "作曲" || key == "曲师" ||
                   key == "艺术家" || key == "作曲者") {
            // Explicit composer/artist wins over the "musician" alias.
            meta.artist = value;
        } else if (key == "musician" || key == "歌手") {
            setIfEmpty(meta.artist, value);
        } else if (key == "illustrator" || key == "illustrationartist" || key == "illustrationdesigner" ||
                   key == "画师" || key == "插画师" || key == "绘师") {
            setIfEmpty(meta.illustrator, value);
        } else if (key == "illustration" || key == "插画" || key == "曲绘") {
            if (looksLikeImageFile(value))
                setIfEmpty(meta.imageHint, value);
            else
                setIfEmpty(meta.illustrator, value);
        } else if (key == "charter" || key == "chartauthor" || key == "chartdesigner" || key == "谱师" ||
                   key == "制谱" || key == "谱面作者" || key == "谱面设计" || key == "谱面设计者" || key == "制作者") {
            // Explicit charter wins over the "designer"/"mapper" aliases.
            meta.charter = value;
        } else if (key == "designer" || key == "mapper") {
            setIfEmpty(meta.charter, value);
        } else if (key == "level" || key == "难度" || key == "等级" || key == "难度等级") {
            setIfEmpty(meta.level, value);
            double difficulty = 0.0;
            if (parseLevelText(value, difficulty)) {
                meta.difficulty = difficulty;
                meta.hasDifficulty = true;
            }
        } else if (key == "difficulty" || key == "difficultyvalue" || key == "定数" || key == "难度值") {
            try {
                const double difficulty = std::stod(value);
                if (std::isfinite(difficulty)) {
                    meta.difficulty = difficulty;
                    meta.hasDifficulty = true;
                    if (meta.level.empty()) meta.level = value;
                }
            } catch (...) {
            }
        } else if (key == "image" || key == "background" || key == "cover" || key == "bg" || key == "picture" ||
                   key == "imagefile" || key == "illustrationfile" || key == "illustrationpath" ||
                   key == "backgroundfile" || key == "coverfile" || key == "imagepath" || key == "bgfile" ||
                   key == "图片" || key == "封面" || key == "背景" || key == "曲绘文件" || key == "图片文件" ||
                   key == "封面文件" || key == "插图文件" || key == "背景文件") {
            setIfEmpty(meta.imageHint, value);
        } else if (key == "audio" || key == "audiofile" || key == "musicfile" || key == "songfile" ||
                   key == "musicpath" || key == "audiopath" || key == "音频" || key == "音乐文件" ||
                   key == "音频文件" || key == "歌曲文件" || key == "音乐路径" || key == "音频路径") {
            setIfEmpty(meta.audioHint, value);
        } else if (key == "song" || key == "music" || key == "歌曲" || key == "音乐") {
            if (endsWithAudio(value) || value.find('/') != std::string::npos || value.find('\\') != std::string::npos)
                setIfEmpty(meta.audioHint, value);
            else
                setIfEmpty(meta.title, value);
        } else if (key == "chart" || key == "chartfile" || key == "chartpath" || key == "谱面文件" ||
                   key == "谱面路径" || key == "谱面") {
            setIfEmpty(meta.chartHint, value);
        }
    }
    return meta;
}

} // namespace rb
