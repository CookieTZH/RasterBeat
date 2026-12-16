#include "chart/Chart.hpp"

#include "core/Json.hpp"
#include "core/Motion.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>

namespace rb {
namespace {

using json = nlohmann::json;
using namespace jsonutil;

constexpr double kPi = 3.14159265358979323846;
constexpr double kInfTime = 1.0e9;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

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

double normalizeAlpha(double value) {
    if (!std::isfinite(value)) return 1.0;
    if (value > 1.5 || value < -0.5) value /= 255.0;
    return clamp01(value);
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

double rpeTypeFromName(std::string_view name) {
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
        if (points.empty()) return beat * 60.0 / 120.0;
        if (beat <= points.front().beat) {
            return points.front().seconds + (beat - points.front().beat) * 60.0 / points.front().bpm;
        }
        for (std::size_t i = 1; i < points.size(); ++i) {
            if (beat <= points[i].beat) {
                return points[i - 1].seconds +
                       (beat - points[i - 1].beat) * 60.0 / points[i - 1].bpm;
            }
        }
        const Point& last = points.back();
        return last.seconds + (beat - last.beat) * 60.0 / last.bpm;
    }
};

double rpeBeatValue(const json& value) {
    if (value.is_number()) return value.get<double>();
    if (value.is_string()) {
        try {
            return std::stod(value.get<std::string>());
        } catch (...) {
            return 0.0;
        }
    }
    if (!value.is_array() || value.empty()) return 0.0;
    const double whole = value[0].is_number() ? value[0].get<double>() : 0.0;
    double numerator = 0.0;
    double denominator = 1.0;
    if (value.size() > 1 && value[1].is_number()) numerator = value[1].get<double>();
    if (value.size() > 2 && value[2].is_number()) denominator = value[2].get<double>();
    if (std::abs(denominator) < 1e-12) denominator = 1.0;
    return whole + numerator / denominator;
}

double rpeBeatField(const json& object, std::initializer_list<const char*> keys, double fallback = 0.0) {
    const json* value = find(object, keys);
    return value ? rpeBeatValue(*value) : fallback;
}

BpmTimeline parseBpmTimeline(const json& root) {
    BpmTimeline timeline;
    const json* list = array(root, {"BPMList", "bpmList"});
    if (list) {
        for (const auto& item : *list) {
            if (!item.is_object()) continue;
            const double bpm = number(item, {"bpm", "BPM"}, 0.0);
            if (!std::isfinite(bpm) || bpm <= 0.0) continue;
            const double beat = rpeBeatField(item, {"startTime", "StartTime", "time", "beat"}, 0.0);
            timeline.points.push_back({beat, bpm, 0.0});
        }
    }
    if (timeline.points.empty()) timeline.points.push_back({0.0, 120.0, 0.0});
    std::stable_sort(timeline.points.begin(), timeline.points.end(),
        [](const BpmTimeline::Point& a, const BpmTimeline::Point& b) { return a.beat < b.beat; });

    std::vector<BpmTimeline::Point> unique;
    for (const auto& point : timeline.points) {
        if (!unique.empty() && std::abs(unique.back().beat - point.beat) < 1e-9)
            unique.back() = point;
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

const json* arrayOrNull(const json& object, std::initializer_list<const char*> keys) {
    return array(object, keys);
}

const json* arrayOrEmpty(const json& object, std::initializer_list<const char*> keys) {
    static const json empty = json::array();
    const json* value = array(object, keys);
    return value ? value : &empty;
}

void sortCurveEvents(std::vector<CurveEvent>& events) {
    std::stable_sort(events.begin(), events.end(),
        [](const CurveEvent& a, const CurveEvent& b) { return a.startTime < b.startTime; });
    for (auto& event : events) {
        if (!std::isfinite(event.startTime)) event.startTime = 0.0;
        if (!std::isfinite(event.endTime) || event.endTime < event.startTime) event.endTime = event.startTime;
        if (!std::isfinite(event.startValue)) event.startValue = 0.0;
        if (!std::isfinite(event.endValue)) event.endValue = event.startValue;
    }
}

double spanValueAt(const JudgeLine::SpeedSpan& span, double time) {
    if (span.endTime <= span.startTime + 1e-12) return span.endValue;
    const double u = clamp01((time - span.startTime) / (span.endTime - span.startTime));
    const double eased = span.ease.eval(u);
    return span.startValue + (span.endValue - span.startValue) * eased;
}

double integrateSpan(const JudgeLine::SpeedSpan& span, double from, double to) {
    from = std::clamp(from, span.startTime, span.endTime);
    to = std::clamp(to, span.startTime, span.endTime);
    if (to <= from) return 0.0;
    const double v0 = spanValueAt(span, from);
    const double v1 = spanValueAt(span, to);
    const bool linearish = span.ease.kind == Ease::Kind::Linear ||
                           (span.ease.kind == Ease::Kind::Rpe && span.ease.rpeType == 1);
    if (linearish) return (v0 + v1) * 0.5 * (to - from);
    constexpr int steps = 24; // even, Simpson
    const double h = (to - from) / steps;
    double sum = v0 + v1;
    for (int i = 1; i < steps; ++i) {
        const double t = from + h * i;
        sum += spanValueAt(span, t) * ((i % 2 == 0) ? 2.0 : 4.0);
    }
    return sum * h / 3.0;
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
    chart.formatVersion = static_cast<int>(std::llround(number(root, {"formatVersion", "FormatVersion"}, 3.0)));
    if (chart.formatVersion != 1 && chart.formatVersion != 3) chart.formatVersion = 3;
    chart.formatLabel = "Phigros v" + std::to_string(chart.formatVersion);
    chart.offset = number(root, {"offset", "Offset"}, 0.0);
    if (!std::isfinite(chart.offset)) chart.offset = 0.0;

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    if (!lines) {
        recognized = false;
        return outcome;
    }
    const int parseVersion = chart.formatVersion == 1 ? 1 : 3;

    namespace j = jsonutil;
    for (const auto& lineJson : *lines) {
        if (!lineJson.is_object()) continue;
        JudgeLine line;
        line.rpe = false;
        line.bpm = number(lineJson, {"bpm", "BPM"}, 120.0);
        if (!std::isfinite(line.bpm) || line.bpm <= 0.0) line.bpm = 120.0;
        line.bpmFactor = 1.0;

        auto parseNoteItem = [&](const json& item, bool above, int sourceIndex) {
            Note note;
            if (!item.is_object()) return false;
            const int typeInt = static_cast<int>(std::llround(number(item, {"type", "Type"}, 0.0)));
            switch (typeInt) {
                case 1: note.type = NoteType::Tap; break;
                case 2: note.type = NoteType::Drag; break;
                case 3: note.type = NoteType::Hold; break;
                case 4: note.type = NoteType::Flick; break;
                default: return false;
            }
            const double tickTime = number(item, {"time", "Time"}, 0.0);
            const double tickHold = number(item, {"holdTime", "HoldTime"}, 0.0);
            note.time = sanitizeSeconds(officialSeconds(tickTime, line.bpm) + chart.offset);
            note.holdTime = sanitizeSeconds(officialSeconds(std::max(0.0, tickHold), line.bpm));
            note.positionX = number(item, {"positionX", "PositionX", "x"}, 0.0);
            note.speed = number(item, {"speed", "Speed"}, 1.0);
            if (!std::isfinite(note.speed)) note.speed = 1.0;
            note.below = !above;
            note.fake = boolean(item, {"isFake", "IsFake", "fake", "Fake"}, false);
            note.alpha = normalizeAlpha(number(item, {"alpha", "Alpha"}, 1.0));
            note.size = number(item, {"size", "Size", "xScale", "XScale"}, 1.0);
            if (!std::isfinite(note.size)) note.size = 1.0;
            note.yOffset = number(item, {"yOffset", "YOffset", "offsetY"}, 0.0);
            note.sourceIndex = sourceIndex;
            line.notes.push_back(note);
            return true;
        };

        int sourceIndex = 0;
        const json* above = array(lineJson, {"notesAbove", "NotesAbove"});
        const json* below = array(lineJson, {"notesBelow", "NotesBelow"});
        const json* combined = array(lineJson, {"notes", "Notes"});
        if (above || below) {
            if (above)
                for (const auto& item : *above) {
                    parseNoteItem(item, true, sourceIndex);
                    ++sourceIndex;
                }
            if (below)
                for (const auto& item : *below) {
                    parseNoteItem(item, false, sourceIndex);
                    ++sourceIndex;
                }
        } else if (combined) {
            for (const auto& item : *combined) {
                bool aboveFlag = true;
                if (const json* side = find(item, {"above", "Above"})) {
                    if (side->is_boolean())
                        aboveFlag = side->get<bool>();
                    else if (side->is_number())
                        aboveFlag = side->get<double>() == 1.0;
                    else if (side->is_string())
                        aboveFlag = side->get<std::string>() == "1" || side->get<std::string>() == "true";
                }
                parseNoteItem(item, aboveFlag, sourceIndex);
                ++sourceIndex;
            }
        }

        if (const json* moves = array(lineJson, {"judgeLineMoveEvents", "JudgeLineMoveEvents"})) {
            for (const auto& item : *moves) {
                if (!item.is_object()) continue;
                const double startSec = sanitizeSeconds(
                    officialSeconds(number(item, {"startTime", "StartTime"}, 0.0), line.bpm) + chart.offset);
                const double endTicks = number(item, {"endTime", "EndTime"},
                    number(item, {"startTime", "StartTime"}, 0.0));
                double endSec = sanitizeSeconds(officialSeconds(endTicks, line.bpm) + chart.offset);
                if (endSec < startSec) endSec = startSec;

                double startX = 0.0, endX = 0.0, startY = 0.0, endY = 0.0;
                if (parseVersion == 1) {
                    const long long packedStart =
                        static_cast<long long>(std::llround(number(item, {"start", "Start"}, 0.0)));
                    const long long packedEnd = static_cast<long long>(
                        std::llround(number(item, {"end", "End"}, static_cast<double>(packedStart))));
                    const double sx = static_cast<double>(packedStart - packedStart % 1000) / 1000.0;
                    const double sy = static_cast<double>(packedStart % 1000);
                    const double ex = static_cast<double>(packedEnd - packedEnd % 1000) / 1000.0;
                    const double ey = static_cast<double>(packedEnd % 1000);
                    startX = sx / 880.0 - 0.5;
                    endX = ex / 880.0 - 0.5;
                    startY = sy / 520.0 - 0.5;
                    endY = ey / 520.0 - 0.5;
                } else {
                    const double rawStartX = number(item, {"start", "Start"}, 0.5);
                    const double rawEndX = number(item, {"end", "End"}, rawStartX);
                    const double rawStartY = number(item, {"start2", "Start2"}, 0.5);
                    const double rawEndY = number(item, {"end2", "End2"}, rawStartY);
                    startX = rawStartX - 0.5;
                    endX = rawEndX - 0.5;
                    startY = rawStartY - 0.5;
                    endY = rawEndY - 0.5;
                }
                line.moveX.push_back({startSec, endSec, startX, endX, linearEase()});
                line.moveY.push_back({startSec, endSec, startY, endY, linearEase()});
            }
        }

        if (const json* rotates = array(lineJson, {"judgeLineRotateEvents", "JudgeLineRotateEvents", "rotateEvents"})) {
            for (const auto& item : *rotates) {
                if (!item.is_object()) continue;
                const double startSec = sanitizeSeconds(
                    officialSeconds(number(item, {"startTime", "StartTime"}, 0.0), line.bpm) + chart.offset);
                const double endTicks = number(item, {"endTime", "EndTime"},
                    number(item, {"startTime", "StartTime"}, 0.0));
                double endSec = sanitizeSeconds(officialSeconds(endTicks, line.bpm) + chart.offset);
                if (endSec < startSec) endSec = startSec;
                const double rawStart = number(item, {"start", "Start"}, 0.0);
                const double rawEnd = number(item, {"end", "End"}, rawStart);
                // Normalise the official winding to screen-clockwise-positive.
                line.rotate.push_back({startSec, endSec, -rawStart, -rawEnd, linearEase()});
            }
        }

        const json* alphaEvents = arrayOrNull(lineJson, {"judgeLineAlphaEvents", "JudgeLineAlphaEvents"});
        if (!alphaEvents || alphaEvents->empty()) {
            alphaEvents = arrayOrNull(lineJson,
                {"judgeLineDisappearEvents", "JudgeLineDisappearEvents", "disappearEvents"});
        }
        if (alphaEvents) {
            for (const auto& item : *alphaEvents) {
                if (!item.is_object()) continue;
                const double startSec = sanitizeSeconds(
                    officialSeconds(number(item, {"startTime", "StartTime"}, 0.0), line.bpm) + chart.offset);
                const double endTicks = number(item, {"endTime", "EndTime"},
                    number(item, {"startTime", "StartTime"}, 0.0));
                double endSec = sanitizeSeconds(officialSeconds(endTicks, line.bpm) + chart.offset);
                if (endSec < startSec) endSec = startSec;
                const double rawStart = number(item, {"start", "Start"}, 1.0);
                const double rawEnd = number(item, {"end", "End"}, rawStart);
                line.alpha.push_back(
                    {startSec, endSec, normalizeAlpha(rawStart), normalizeAlpha(rawEnd), linearEase()});
            }
        }

        if (const json* speeds = array(lineJson, {"speedEvents", "SpeedEvents"})) {
            for (const auto& item : *speeds) {
                if (!item.is_object()) continue;
                const double startSec = sanitizeSeconds(
                    officialSeconds(number(item, {"startTime", "StartTime"}, 0.0), line.bpm) + chart.offset);
                const double endTicks = number(item, {"endTime", "EndTime"},
                    number(item, {"startTime", "StartTime"}, 0.0) + 1.0e9);
                double endSec = officialSeconds(endTicks, line.bpm) + chart.offset;
                if (!std::isfinite(endSec) || endSec < startSec) endSec = std::max(startSec, kInfTime);
                const double value = number(item, {"value", "Value", "start", "Start", "speed", "Speed"}, 1.0);
                const double endValue = number(item, {"endValue", "EndValue", "end", "End"}, value);
                line.speed.push_back({startSec, endSec, value, endValue, linearEase()});
            }
        }

        line.sortEvents();
        line.finalize();
        chart.lines.push_back(std::move(line));
    }

    // Some exporters mirror metadata at the root of the chart object.
    if (const json* v = find(root, {"name", "title", "songName"}); v && v->is_string())
        chart.meta.title = v->get<std::string>();
    if (const json* v = find(root, {"artist", "composer"}); v && v->is_string())
        chart.meta.artist = v->get<std::string>();
    if (const json* v = find(root, {"charter"}); v && v->is_string())
        chart.meta.charter = v->get<std::string>();
    if (const json* v = find(root, {"illustrator"}); v && v->is_string())
        chart.meta.illustrator = v->get<std::string>();
    if (const json* v = find(root, {"level"}); v && v->is_string()) {
        chart.meta.level = v->get<std::string>();
        double difficulty = 0.0;
        if (parseLevelText(chart.meta.level, difficulty)) {
            chart.meta.difficulty = difficulty;
            chart.meta.hasDifficulty = true;
        }
    }
    return outcome;
}

// ---- RPE / PEZ format parser ----------------------------------------------

Ease parseRpeEase(const json& event) {
    float left = static_cast<float>(number(event, {"easingLeft"}, 0.0));
    float right = static_cast<float>(number(event, {"easingRight"}, 1.0));
    if (!std::isfinite(left)) left = 0.0f;
    if (!std::isfinite(right)) right = 1.0f;
    if (right <= left + 1e-6f) {
        left = 0.0f;
        right = 1.0f;
    }
    const bool bezier = boolean(event, {"bezier"}, false);
    std::array<float, 4> points{0.0f, 0.0f, 1.0f, 1.0f};
    if (const json* bp = find(event, {"bezierPoints", "bezier_control"}); bp && bp->is_array() && bp->size() >= 4) {
        for (int i = 0; i < 4; ++i) {
            if ((*bp)[i].is_number()) points[i] = (*bp)[i].get<float>();
        }
    }
    int type = 1;
    std::string name;
    if (const json* easing = find(event, {"easingType", "easeType"})) {
        if (easing->is_number()) {
            type = static_cast<int>(std::llround(easing->get<double>()));
        } else if (easing->is_string()) {
            name = easing->get<std::string>();
            try {
                type = std::stoi(name);
            } catch (...) {
                type = 0;
            }
        }
    }
    return makeRpeEase(type, bezier, points, left, right, name);
}

void normalizeRpeSpeedEnds(std::vector<CurveEvent>& events) {
    sortCurveEvents(events);
    for (std::size_t i = 0; i < events.size(); ++i) {
        if (events[i].endTime <= events[i].startTime + 1e-9) {
            const double next = (i + 1 < events.size()) ? events[i + 1].startTime : kInfTime;
            events[i].endTime = std::max(events[i].startTime + 1e-9, next);
        }
    }
}

ParseOutcome parseRpe(const json& root, bool& recognized) {
    recognized = true;
    ParseOutcome outcome;
    Chart& chart = outcome.chart;
    chart.rpe = true;

    const json* meta = find(root, {"META", "meta"});
    double rpeVersion = 160.0;
    if (meta && meta->is_object()) {
        rpeVersion = number(*meta, {"RPEVersion", "rpeVersion"}, 160.0);
        chart.offset = number(*meta, {"offset", "Offset"}, 0.0) / 1000.0;
        if (!std::isfinite(chart.offset)) chart.offset = 0.0;
        chart.meta.title = string(*meta, {"name", "Name", "title"}, {});
        chart.meta.artist = string(*meta, {"composer", "Composer", "artist", "Artist"}, {});
        chart.meta.illustrator = string(*meta, {"illustrator", "Illustrator"}, {});
        if (chart.meta.illustrator.empty()) {
            const std::string maybeIllustration = string(*meta, {"illustration", "Illustration"}, {});
            if (!maybeIllustration.empty() && !looksLikeImageFile(maybeIllustration))
                chart.meta.illustrator = maybeIllustration;
        }
        chart.meta.charter = string(*meta, {"charter", "Charter"}, {});
        chart.meta.level = string(*meta, {"level", "Level"}, {});
        if (const json* level = find(*meta, {"level", "Level"}); level) {
            if (level->is_number()) {
                chart.meta.difficulty = level->get<double>();
                chart.meta.hasDifficulty = true;
            } else if (level->is_string()) {
                double difficulty = 0.0;
                if (parseLevelText(level->get<std::string>(), difficulty)) {
                    chart.meta.difficulty = difficulty;
                    chart.meta.hasDifficulty = true;
                }
            }
        }
        chart.meta.audioHint = string(*meta, {"song", "Song", "music", "audio"}, {});
        if (endsWithAudio(chart.meta.audioHint) || chart.meta.audioHint.find('.') != std::string::npos) {
            // keep as an audio hint
        } else {
            chart.meta.audioHint.clear();
        }
        const std::string background = string(*meta, {"background", "Background", "illustration", "Illustration", "image"}, {});
        if (looksLikeImageFile(background)) chart.meta.imageHint = background;
    } else {
        rpeVersion = number(root, {"RPEVersion", "rpeVersion"}, 160.0);
        chart.offset = number(root, {"offset"}, 0.0);
    }
    if (!std::isfinite(rpeVersion)) rpeVersion = 160.0;
    chart.formatVersion = static_cast<int>(std::llround(rpeVersion));
    if (chart.formatVersion >= 100) {
        std::ostringstream label;
        label << "RPE v" << (chart.formatVersion / 100) << ".";
        const int minor = chart.formatVersion % 100;
        if (minor < 10) label << '0';
        label << minor;
        chart.formatLabel = label.str();
    } else {
        chart.formatLabel = "RPE";
    }

    const BpmTimeline timeline = parseBpmTimeline(root);
    const double horizontalUnit = (rpeVersion >= 200.0) ? (static_cast<double>(kPgrWidth) * 1350.0)
                                                      : (670.0 * (9.0 / 80.0));

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    if (!lines) {
        recognized = false;
        return outcome;
    }

    for (const auto& lineJson : *lines) {
        if (!lineJson.is_object()) continue;
        JudgeLine line;
        line.rpe = true;
        line.bpmFactor = number(lineJson, {"bpmfactor", "bpmFactor", "BPMFactor"}, 1.0);
        if (!std::isfinite(line.bpmFactor) || line.bpmFactor <= 0.0) line.bpmFactor = 1.0;
        line.bpm = timeline.points.empty() ? 120.0 : timeline.points.front().bpm / line.bpmFactor;

        std::vector<const json*> layers;
        if (const json* layerArray = array(lineJson, {"eventLayers", "EventLayers", "layers"})) {
            for (const auto& layer : *layerArray)
                if (layer.is_object()) layers.push_back(&layer);
        }
        if (layers.empty()) layers.push_back(&lineJson);

        auto findTrack = [&](std::initializer_list<const char*> keys) -> const json* {
            for (const json* layer : layers) {
                const json* events = array(*layer, keys);
                if (events && !events->empty()) return events;
            }
            return nullptr;
        };

        auto parseTrack = [&](const json* events, std::vector<CurveEvent>& out, int kind) {
            if (!events) return;
            for (const auto& item : *events) {
                if (!item.is_object()) continue;
                const double startBeat = rpeBeatField(item, {"startTime", "StartTime"}, 0.0);
                const double startSec = sanitizeSeconds(
                    timeline.beatToSec(startBeat * line.bpmFactor) + chart.offset);
                double endSec = startSec;
                if (const json* end = find(item, {"endTime", "EndTime"})) {
                    endSec = sanitizeSeconds(
                        timeline.beatToSec(rpeBeatValue(*end) * line.bpmFactor) + chart.offset);
                }
                if (endSec < startSec) endSec = startSec;
                double startValue = number(item, {"start", "Start"}, 1.0);
                double endValue = number(item, {"end", "End"}, startValue);
                if (!std::isfinite(startValue)) startValue = 0.0;
                if (!std::isfinite(endValue)) endValue = startValue;
                switch (kind) {
                    case 0: // moveX: [-675, 675] -> [-0.5, 0.5] of the stage width
                        startValue /= 1350.0;
                        endValue /= 1350.0;
                        break;
                    case 1: // moveY: [-450, 450] -> [-0.5, 0.5] of the stage height, positive up
                        startValue /= 900.0;
                        endValue /= 900.0;
                        break;
                    case 2: // rotation degrees
                        break;
                    case 3: // alpha: mostly 0..255, some exporters already use 0..1
                        startValue = normalizeAlpha(startValue);
                        endValue = normalizeAlpha(endValue);
                        break;
                    case 4: // RPE speed: 4.5 is the neutral multiplier
                        startValue /= 4.5;
                        endValue /= 4.5;
                        break;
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

        auto parseRpeNote = [&](const json& item, bool fromAboveArray, bool forceBelow, int sourceIndex) -> bool {
            if (!item.is_object()) return false;
            Note note;
            const int typeInt = static_cast<int>(std::llround(number(item, {"type", "noteType", "note"}, 0.0)));
            switch (typeInt) {
                case 1: note.type = NoteType::Tap; break;
                case 2: note.type = NoteType::Hold; break;
                case 3: note.type = NoteType::Flick; break;
                case 4: note.type = NoteType::Drag; break;
                default: return false;
            }
            const double startBeat = rpeBeatField(item, {"startTime", "time", "t"}, 0.0);
            note.time = sanitizeSeconds(timeline.beatToSec(startBeat * line.bpmFactor) + chart.offset);
            note.holdTime = 0.0;
            if (note.type == NoteType::Hold) {
                if (const json* end = find(item, {"endTime", "end"})) {
                    const double endSec =
                        timeline.beatToSec(rpeBeatValue(*end) * line.bpmFactor) + chart.offset;
                    note.holdTime = sanitizeSeconds(endSec - note.time);
                } else if (const json* hold = find(item, {"holdTime", "hold", "duration"})) {
                    const double endSec =
                        timeline.beatToSec((startBeat + rpeBeatValue(*hold)) * line.bpmFactor) + chart.offset;
                    note.holdTime = sanitizeSeconds(endSec - note.time);
                }
                if (note.holdTime <= 1e-6) note.type = NoteType::Drag;
            }
            note.positionX = number(item, {"positionX", "x", "posX"}, 0.0) / horizontalUnit;
            note.speed = number(item, {"speed", "noteSpeed"}, 1.0);
            if (!std::isfinite(note.speed)) note.speed = 1.0;
            note.fake = boolean(item, {"isFake", "fake", "Fake"}, false);
            note.alpha = normalizeAlpha(number(item, {"alpha", "opacity"}, 1.0));
            note.size = number(item, {"size", "xScale", "width"}, 1.0);
            if (!std::isfinite(note.size)) note.size = 1.0;
            note.sourceIndex = sourceIndex;

            bool above = true;
            if (forceBelow) {
                above = false;
            } else if (fromAboveArray) {
                above = true;
            } else if (const json* side = find(item, {"above", "Above"})) {
                if (side->is_boolean())
                    above = side->get<bool>();
                else if (side->is_number())
                    above = side->get<double>() == 1.0;
                else if (side->is_string())
                    above = side->get<std::string>() == "1" || side->get<std::string>() == "true";
            }
            note.below = !above;
            line.notes.push_back(note);
            return true;
        };

        const json* combinedNotes = array(lineJson, {"notes", "Notes"});
        int sourceIndex = 0;
        if (combinedNotes && !combinedNotes->empty()) {
            for (const auto& item : *combinedNotes) {
                parseRpeNote(item, false, false, sourceIndex);
                ++sourceIndex;
            }
        } else {
            for (const auto& item : *arrayOrEmpty(lineJson, {"notesAbove", "NotesAbove"})) {
                parseRpeNote(item, true, false, sourceIndex);
                ++sourceIndex;
            }
            for (const auto& item : *arrayOrEmpty(lineJson, {"notesBelow", "NotesBelow"})) {
                parseRpeNote(item, false, true, sourceIndex);
                ++sourceIndex;
            }
        }

        line.sortEvents();
        normalizeRpeSpeedEnds(line.speed);
        line.finalize();
        chart.lines.push_back(std::move(line));
    }

    if (chart.meta.title.empty())
        chart.meta.title = string(root, {"name", "title", "songName"}, {});
    if (chart.meta.artist.empty())
        chart.meta.artist = string(root, {"artist", "composer"}, {});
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
    for (const auto& note : chart.notes) {
        chart.contentEnd = std::max(chart.contentEnd, note.endTime());
        if (note.fake) {
            ++chart.fakeNotes;
            continue;
        }
        ++chart.totalNotes;
        chart.firstNoteTime = std::min(chart.firstNoteTime, note.time);
        chart.lastNoteTime = std::max(chart.lastNoteTime, note.endTime());
    }
    if (!std::isfinite(chart.firstNoteTime)) chart.firstNoteTime = 0.0;
    for (const auto& line : chart.lines) {
        auto consider = [&](const std::vector<CurveEvent>& events) {
            for (const auto& event : events) {
                if (event.endTime < kInfTime * 0.5)
                    chart.contentEnd = std::max(chart.contentEnd, event.endTime);
            }
        };
        consider(line.moveX);
        consider(line.moveY);
        consider(line.rotate);
        consider(line.alpha);
        consider(line.speed);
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

double Ease::eval(double u) const {
    double v = std::clamp(u, 0.0, 1.0);
    if (kind == Kind::Bezier) {
        const motion::CubicBezier curve{x1, y1, x2, y2};
        const float remapped = (right > left + 1e-6f)
            ? static_cast<float>(std::clamp((v - left) / (right - left), 0.0, 1.0))
            : 1.0f;
        return static_cast<double>(curve.eval(remapped));
    }
    if (right > left + 1e-6f) v = std::clamp((v - left) / (right - left), 0.0, 1.0);
    if (kind == Kind::Rpe) return rpeEase(rpeType, v);
    return v;
}

Ease makeRpeEase(int type, bool bezier, std::array<float, 4> points, float left, float right,
    std::string_view easingName) {
    Ease ease;
    ease.left = left;
    ease.right = right;
    if (bezier) {
        ease.kind = Ease::Kind::Bezier;
        // Keep x control points inside [0, 1] so x(t) stays monotonic and the
        // bezier timing solver always converges.
        ease.x1 = std::clamp(points[0], 0.0f, 1.0f);
        ease.y1 = points[1];
        ease.x2 = std::clamp(points[2], 0.0f, 1.0f);
        ease.y2 = points[3];
        return ease;
    }
    int resolved = type;
    if (resolved != 101 && (resolved < 1 || resolved > 29)) resolved = 0;
    if (resolved == 0 && !easingName.empty()) resolved = static_cast<int>(rpeTypeFromName(easingName));
    if (resolved <= 0) resolved = 1;
    if (resolved != 101 && (resolved < 1 || resolved > 29)) resolved = 1;
    if (resolved == 1) {
        ease.kind = Ease::Kind::Linear;
        return ease;
    }
    ease.kind = Ease::Kind::Rpe;
    ease.rpeType = resolved;
    return ease;
}

// ---- JudgeLine ------------------------------------------------------------

double JudgeLine::valueAt(const std::vector<CurveEvent>& events, double time, double fallback) const {
    if (events.empty()) return fallback;
    if (time < events.front().startTime) return events.front().startValue;
    auto it = std::upper_bound(events.begin(), events.end(), time,
        [](double t, const CurveEvent& event) { return t < event.startTime; });
    if (it == events.begin()) return events.front().startValue;
    --it;
    const double duration = it->endTime - it->startTime;
    double progress = duration > 1e-12 ? (time - it->startTime) / duration : 1.0;
    progress = clamp01(progress);
    const double eased = it->ease.eval(progress);
    return it->startValue + (it->endValue - it->startValue) * eased;
}

double JudgeLine::floorAt(double time) const {
    if (time <= 0.0 || speedSpans.empty()) return 0.0;
    auto it = std::upper_bound(speedSpans.begin(), speedSpans.end(), time,
        [](double t, const SpeedSpan& span) { return t < span.startTime; });
    if (it == speedSpans.begin()) return 0.0;
    --it;
    if (time >= it->endTime) {
        return it->floorAtStart + integrateSpan(*it, it->startTime, it->endTime);
    }
    return it->floorAtStart + integrateSpan(*it, it->startTime, time);
}

LineState JudgeLine::stateAt(double time) const {
    LineState state;
    state.x = valueAt(moveX, time, 0.0);
    state.y = valueAt(moveY, time, 0.0);
    state.rotation = valueAt(rotate, time, 0.0);
    state.alpha = clamp01(valueAt(alpha, time, 1.0));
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

void JudgeLine::finalize() {
    sortEvents();

    speedSpans.clear();
    double cursor = 0.0;
    double cumulative = 0.0;
    double currentValue = 1.0;

    auto addSpan = [&](double start, double end, double startValue, double endValue, const Ease& ease,
                       bool integrates) {
        if (end <= start + 1e-12) return;
        SpeedSpan span;
        span.startTime = start;
        span.endTime = end;
        span.startValue = startValue;
        span.endValue = endValue;
        span.ease = ease;
        span.floorAtStart = cumulative;
        if (integrates) cumulative += integrateSpan(span, start, end);
        speedSpans.push_back(span);
        cursor = end;
        currentValue = endValue;
    };

    for (const auto& event : speed) {
        double start = event.startTime;
        double end = event.endTime;
        if (!std::isfinite(start) || !std::isfinite(end)) continue;
        if (end <= 0.0) continue;
        start = std::max(0.0, start);
        end = std::min(std::max(start, end), kInfTime);
        if (start >= kInfTime) break;
        if (end <= cursor + 1e-12) continue;

        if (start > cursor + 1e-12) {
            addSpan(cursor, std::min(start, kInfTime), currentValue, currentValue, linearEase(), true);
        }
        const double from = std::max(cursor, start);
        if (from < end) {
            const bool full = from <= start + 1e-9;
            const bool infinite = end >= kInfTime - 1.0;
            if (full) {
                addSpan(from, end, event.startValue, event.endValue, event.ease, !infinite);
            } else {
                const double u = clamp01((from - start) / (end - start));
                const double vFrom =
                    event.startValue + (event.endValue - event.startValue) * event.ease.eval(u);
                addSpan(from, end, vFrom, event.endValue, linearEase(), !infinite);
            }
        }
        if (end >= kInfTime - 1.0) {
            cursor = kInfTime;
            break;
        }
    }
    if (cursor < kInfTime) {
        addSpan(cursor, kInfTime, currentValue, currentValue, linearEase(), false);
    }
    if (speedSpans.empty()) {
        SpeedSpan span;
        span.startTime = 0.0;
        span.endTime = kInfTime;
        span.startValue = 1.0;
        span.endValue = 1.0;
        span.floorAtStart = 0.0;
        speedSpans.push_back(span);
    }

    for (auto& note : notes) {
        note.floorPosition = floorAt(note.time);
    }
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
    json root;
    try {
        root = json::parse(stripBom(text));
    } catch (const std::exception& e) {
        return failure(std::string("JSON parse error") + (sourceName.empty() ? "" : " (" + sourceName + ")") +
                       ": " + e.what());
    }
    if (!root.is_object()) return failure("Chart root is not a JSON object.");

    const json* lines = array(root, {"judgeLineList", "JudgeLineList"});
    bool hasFormatVersion = find(root, {"formatVersion", "FormatVersion"}) != nullptr;
    bool hasMetaBlock = find(root, {"META", "meta"}) != nullptr || find(root, {"BPMList", "bpmList"}) != nullptr;
    bool hasEventLayers = false;
    bool officialShape = false;
    if (lines) {
        for (const auto& line : *lines) {
            if (!line.is_object()) continue;
            if (array(line, {"eventLayers", "EventLayers", "layers"})) hasEventLayers = true;
            if (find(line, {"notesAbove", "notesBelow", "NotesAbove", "notesBelow", "judgeLineMoveEvents",
                    "judgeLineRotateEvents", "judgeLineDisappearEvents", "judgeLineAlphaEvents",
                    "moveXEvents", "notes", "Notes"}))
                officialShape = true;
        }
    }

    if (!hasFormatVersion && (find(root, {"eventNodeSequences"}) != nullptr ||
                              (find(root, {"version"}) != nullptr && find(root, {"info"}) != nullptr))) {
        return failure("This looks like a Kipphi KPA chart, which is not supported yet. "
                       "Convert it to official Phigros JSON or RPE/PEZ first.");
    }

    ParseOutcome outcome;
    bool recognized = false;
    if (hasMetaBlock || (!hasFormatVersion && hasEventLayers)) {
        outcome = parseRpe(root, recognized);
    } else if (hasFormatVersion || officialShape) {
        outcome = parseOfficial(root, recognized);
        // A few PEZ/RPE exporters add a formatVersion key. If the official
        // reader could not make sense of the document, retry as RPE.
        if ((!recognized || outcome.chart.lines.empty()) && hasEventLayers) {
            bool rpeRecognized = false;
            ParseOutcome rpeOutcome = parseRpe(root, rpeRecognized);
            if (rpeRecognized && !rpeOutcome.chart.lines.empty()) outcome = std::move(rpeOutcome);
        }
    } else {
        return failure("Unrecognised chart format. Expected official Phigros JSON (formatVersion / judgeLineList) "
                       "or RPE JSON (.pez).");
    }

    if (!recognized) return failure("Chart file does not contain a usable judgeLineList.");
    if (outcome.chart.lines.empty()) return failure("The chart has no judge lines.");

    outcome.chart.chartFileName = sourceName;
    finalizeChart(outcome.chart);

    ChartLoadResult result;
    result.ok = true;
    result.chart = std::move(outcome.chart);
    return result;
}

ChartLoadResult loadChartFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return failure("Cannot open chart file: " + path.string());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    ChartLoadResult result = parseChartText(buffer.str(), path.filename().string());
    if (result.ok) result.chart.chartFileName = path.filename().string();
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

namespace {

std::string normalizeKey(std::string_view key) {
    std::string out;
    for (char ch : key) {
        if (std::isalnum(static_cast<unsigned char>(ch)) != 0)
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string unquote(std::string value) {
    value = trim(value);
    if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                              (value.front() == '\'' && value.back() == '\''))) {
        value = value.substr(1, value.size() - 2);
    }
    return trim(value);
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
    std::istringstream stream(stripBom(text));
    std::string rawLine;
    while (std::getline(stream, rawLine)) {
        const std::string line = trim(rawLine);
        if (line.empty() || line.front() == '#') continue;
        if (line == "Chart:" || line == "Chart") continue;

        std::size_t colon = line.find(':');
        std::size_t fullWidthColon = line.find("：");
        if (fullWidthColon != std::string::npos && (colon == std::string::npos || fullWidthColon < colon))
            colon = fullWidthColon;
        if (colon == std::string::npos) continue;
        const std::string key = normalizeKey(trim(std::string_view(line).substr(0, colon)));
        const std::size_t valueStart = colon + ((line[colon] == ':') ? 1 : 3);
        const std::string value = unquote(valueStart <= line.size() ? line.substr(valueStart) : std::string{});
        if (value.empty()) continue;

        if (key == "name" || key == "title" || key == "songname" || key == "songtitle" ||
            key == "chartname" || key == "musicname" || key == "曲名" || key == "名称" ||
            key == "歌名" || key == "谱面名称") {
            if (meta.title.empty()) meta.title = value;
        } else if (key == "composer" || key == "artist" || key == "musicartist" || key == "曲师" ||
                   key == "艺术家" || key == "作曲") {
            if (meta.artist.empty()) meta.artist = value;
        } else if (key == "illustrator" || key == "illustrationartist" || key == "画师" ||
                   key == "插画" || key == "插画师") {
            if (meta.illustrator.empty()) meta.illustrator = value;
        } else if (key == "charter" || key == "chartauthor" || key == "chartdesigner" ||
                   key == "mapper" || key == "谱师" || key == "制谱" || key == "谱面作者") {
            if (meta.charter.empty()) meta.charter = value;
        } else if (key == "level" || key == "难度" || key == "等级") {
            meta.level = value;
            double difficulty = 0.0;
            if (parseLevelText(value, difficulty)) {
                meta.difficulty = difficulty;
                meta.hasDifficulty = true;
            }
        } else if (key == "difficulty" || key == "difficultyvalue" || key == "定数") {
            try {
                meta.difficulty = std::stod(value);
                meta.hasDifficulty = true;
                if (meta.level.empty()) meta.level = value;
            } catch (...) {
            }
        } else if (key == "illustration") {
            if (looksLikeImageFile(value))
                meta.imageHint = value;
            else if (meta.illustrator.empty())
                meta.illustrator = value;
        } else if (key == "image" || key == "background" || key == "cover" || key == "bg" ||
                   key == "picture" || key == "imagefile" || key == "illustrationfile" ||
                   key == "backgroundfile" || key == "illustrationpath") {
            if (looksLikeImageFile(value)) meta.imageHint = value;
        } else if (key == "audio" || key == "audiofile" || key == "musicfile" || key == "songfile" ||
                   key == "musicpath" || key == "audiopath" || key == "音频" || key == "音乐文件") {
            meta.audioHint = value;
        } else if (key == "song" || key == "music") {
            if (endsWithAudio(value) || value.find('/') != std::string::npos || value.find('\\') != std::string::npos)
                meta.audioHint = value;
            else if (meta.title.empty())
                meta.title = value;
        } else if (key == "chart" || key == "chartfile" || key == "chartpath" || key == "谱面文件") {
            if (endsWithInsensitive(value, ".json") || endsWithInsensitive(value, ".pec"))
                meta.chartHint = value;
        }
    }
    return meta;
}

} // namespace rb
