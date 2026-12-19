// RasterBeat T1 chart tests: official Phigros v1/v3, RPE/PEZ parsing,
// info.txt/info.yml, easing and ChartLibrary (scan / folder import / .pez/.zip
// import / security / limits).
//
// No test framework: plain checks, a non-zero exit code on failure.
// Build from the repository root (see the T1 completion report for the full
// command); under CMake it is simply the `chart_tests` target, which compiles
// this file, src/chart/*.cpp and third_party/miniz/miniz.c.
//
// Temp files: the tests prefer the system temp directory; in sandboxes that
// refuse writes outside the workspace for child processes they fall back to
// <cwd>/build_t1/rb_chart_tests_* (or <cwd>/rb_chart_tests_*). Every temp tree
// is removed when the run finishes. Override with RB_CHART_TEST_TMP.

#include "chart/Chart.hpp"
#include "chart/Library.hpp"
#include "core/Motion.hpp"
#include "game/NoteGeometry.hpp"

#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include "miniz.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace rb;

int gChecks = 0;
int gFailures = 0;
std::string gCurrentTest;

void reportFail(const char* file, int line, const std::string& what) {
    ++gFailures;
    std::cout << "FAIL [" << gCurrentTest << "] " << file << ":" << line << "  " << what << "\n";
}

#define CHECK(cond) \
    do { \
        ++gChecks; \
        if (!(cond)) reportFail(__FILE__, __LINE__, #cond); \
    } while (0)

#define CHECK_MSG(cond, msg) \
    do { \
        ++gChecks; \
        if (!(cond)) { \
            std::ostringstream oss_; \
            oss_ << #cond << "  [" << msg << "]"; \
            reportFail(__FILE__, __LINE__, oss_.str()); \
        } \
    } while (0)

#define CHECK_NEAR(a, b, eps) \
    do { \
        ++gChecks; \
        const double a_ = (a); \
        const double b_ = (b); \
        if (!(std::fabs(a_ - b_) <= (eps))) { \
            std::ostringstream oss_; \
            oss_ << #a << " = " << a_ << " vs " << #b << " = " << b_ << " (eps " << (eps) << ")"; \
            reportFail(__FILE__, __LINE__, oss_.str()); \
        } \
    } while (0)

#define CHECK_STR(a, b) \
    do { \
        ++gChecks; \
        const std::string a_ = (a); \
        const std::string b_ = (b); \
        if (a_ != b_) { \
            std::ostringstream oss_; \
            oss_ << #a << " = \"" << a_ << "\" vs " << #b << " = \"" << b_ << "\""; \
            reportFail(__FILE__, __LINE__, oss_.str()); \
        } \
    } while (0)

void runTest(const char* name, void (*fn)()) {
    gCurrentTest = name;
    const int before = gFailures;
    std::cout << "== " << name << "\n";
    fn();
    if (gFailures == before) std::cout << "   ok\n";
}

// ---------------------------------------------------------------------------
// file / zip helpers
// ---------------------------------------------------------------------------

bool writeFile(const fs::path& path, const std::string& content) {
    std::error_code ec;
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(out);
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

fs::path makeDir(const fs::path& path) {
    std::error_code ec;
    fs::create_directories(path, ec);
    return path;
}

std::string jsonQuote(const std::string& text) {
    std::string out = "\"";
    for (char ch : text) {
        if (ch == '"' || ch == '\\') out.push_back('\\');
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

// Minimal valid official v3 chart: one judge line, `notes` taps at ticks
// 32, 64, ... (0.5 s, 1.0 s, ... at 120 BPM). Root metadata is optional.
std::string simpleChart(const std::string& name = "", const std::string& artist = "", int notes = 1) {
    std::string s = "{";
    if (!name.empty()) s += "\"name\":" + jsonQuote(name) + ",";
    if (!artist.empty()) s += "\"artist\":" + jsonQuote(artist) + ",";
    s += "\"formatVersion\":3,\"judgeLineList\":[{\"bpm\":120.0,\"notesAbove\":[";
    for (int i = 0; i < notes; ++i) {
        if (i != 0) s += ",";
        s += "{\"type\":1,\"time\":" + std::to_string(32 * (i + 1)) + "}";
    }
    s += "]}]}";
    return s;
}

// A WAV file of `seconds` (8000 Hz, mono, 8-bit) so the audio duration probe
// can be tested without any real audio assets.
std::string makeWav(double seconds) {
    const std::uint32_t sampleRate = 8000;
    const std::uint32_t dataSize = static_cast<std::uint32_t>(seconds * sampleRate);
    std::string out;
    auto put32 = [&out](std::uint32_t v) {
        out.push_back(static_cast<char>(v & 0xFF));
        out.push_back(static_cast<char>((v >> 8) & 0xFF));
        out.push_back(static_cast<char>((v >> 16) & 0xFF));
        out.push_back(static_cast<char>((v >> 24) & 0xFF));
    };
    auto put16 = [&out](std::uint16_t v) {
        out.push_back(static_cast<char>(v & 0xFF));
        out.push_back(static_cast<char>((v >> 8) & 0xFF));
    };
    out += "RIFF";
    put32(36 + dataSize);
    out += "WAVE";
    out += "fmt ";
    put32(16);
    put16(1);      // PCM
    put16(1);      // mono
    put32(sampleRate);
    put32(sampleRate); // byte rate (8-bit mono)
    put16(1);      // block align
    put16(8);      // bits per sample
    out += "data";
    put32(dataSize);
    out.append(dataSize, '\0');
    return out;
}

// Builds a real ZIP archive in memory with miniz's writer and writes it to
// disk with std::ofstream (so non-ASCII paths are fine).
bool buildZip(const fs::path& zipPath, const std::vector<std::pair<std::string, std::string>>& entries,
    int level = MZ_DEFAULT_COMPRESSION) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_writer_init_heap(&zip, 0, 0) == 0) return false;
    bool ok = true;
    for (const auto& entry : entries) {
        if (mz_zip_writer_add_mem(&zip, entry.first.c_str(), entry.second.data(), entry.second.size(),
                static_cast<mz_uint>(level)) == 0) {
            ok = false;
            break;
        }
    }
    void* buffer = nullptr;
    size_t size = 0;
    if (ok && mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size) == 0) ok = false;
    if (ok) {
        std::error_code ec;
        fs::create_directories(zipPath.parent_path(), ec);
        std::ofstream out(zipPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            ok = false;
        } else {
            out.write(static_cast<const char*>(buffer), static_cast<std::streamsize>(size));
            ok = static_cast<bool>(out);
        }
    }
    if (buffer != nullptr) mz_free(buffer);
    mz_zip_writer_end(&zip);
    return ok;
}

// Hand-built stored (uncompressed) ZIP: lets the security tests create archive
// entry names that miniz's writer refuses to produce (absolute paths, "..",
// backslash traversal, directory entries).
bool buildRawZip(const fs::path& zipPath, const std::vector<std::pair<std::string, std::string>>& entries) {
    struct Central {
        std::string name;
        std::uint32_t crc = 0;
        std::uint32_t size = 0;
        std::uint32_t offset = 0;
        bool dir = false;
    };
    std::string out;
    std::vector<Central> central;
    auto put16 = [&out](std::uint16_t v) {
        out.push_back(static_cast<char>(v & 0xFF));
        out.push_back(static_cast<char>((v >> 8) & 0xFF));
    };
    auto put32 = [&out](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    for (const auto& entry : entries) {
        const bool isDir = !entry.first.empty() && entry.first.back() == '/';
        const std::uint32_t size = static_cast<std::uint32_t>(entry.second.size());
        const std::uint32_t crc = size > 0
            ? static_cast<std::uint32_t>(mz_crc32(0, reinterpret_cast<const unsigned char*>(entry.second.data()), size))
            : 0;
        Central c;
        c.name = entry.first;
        c.crc = crc;
        c.size = size;
        c.offset = static_cast<std::uint32_t>(out.size());
        c.dir = isDir;
        put32(0x04034b50u); // local file header
        put16(20);          // version needed
        put16(0);           // flags
        put16(0);           // method: store
        put16(0);
        put16(0); // time, date
        put32(crc);
        put32(size);
        put32(size);
        put16(static_cast<std::uint16_t>(c.name.size()));
        put16(0);
        out += c.name;
        out += entry.second;
        central.push_back(c);
    }
    const std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
    for (const auto& c : central) {
        put32(0x02014b50u); // central directory header
        put16(20);
        put16(20);
        put16(0);
        put16(0);
        put16(0);
        put16(0);
        put32(c.crc);
        put32(c.size);
        put32(c.size);
        put16(static_cast<std::uint16_t>(c.name.size()));
        put16(0);
        put16(0);
        put16(0);
        put16(0);
        put32(c.dir ? 0x10u : 0u);
        put32(c.offset);
        out += c.name;
    }
    const std::uint32_t centralSize = static_cast<std::uint32_t>(out.size()) - centralOffset;
    put32(0x06054b50u); // end of central directory
    put16(0);
    put16(0);
    put16(static_cast<std::uint16_t>(central.size()));
    put16(static_cast<std::uint16_t>(central.size()));
    put32(centralSize);
    put32(centralOffset);
    put16(0);
    return writeFile(zipPath, out);
}

bool dirHasImportingLeftovers(const fs::path& dir) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.rfind(".importing", 0) == 0) return true;
    }
    return false;
}

const LibraryEntry* findEntry(const ChartLibrary& library, const std::string& id) {
    for (const auto& entry : library.entries())
        if (entry.id == id) return &entry;
    return nullptr;
}

// Creates a unique writable temp root. Returns {} when nothing is writable.
fs::path createTempRoot() {
    std::vector<fs::path> bases;
    if (const char* env = std::getenv("RB_CHART_TEST_TMP"); env != nullptr && *env != '\0') bases.emplace_back(env);
    std::error_code ec;
    const fs::path systemTemp = fs::temp_directory_path(ec);
    if (!ec && !systemTemp.empty()) bases.push_back(systemTemp);
    bases.push_back(fs::current_path() / "build_t1");
    bases.push_back(fs::current_path());
    const auto stamp = static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::random_device random;
    for (const auto& base : bases) {
        const fs::path root = base / ("rb_chart_tests_" + std::to_string(stamp & 0xFFFFFF) + "_" +
                                      std::to_string(random() & 0xFFFF));
        std::error_code createEc;
        fs::create_directories(root, createEc);
        if (createEc || !fs::is_directory(root)) continue;
        {
            std::ofstream probe(root / "probe.tmp", std::ios::binary);
            probe << "ok";
            if (!probe) continue;
        }
        std::error_code removeEc;
        fs::remove(root / "probe.tmp", removeEc);
        std::cout << "[temp] " << root.string() << " (base: " << base.string() << ")\n";
        return root;
    }
    return {};
}

fs::path gTempRoot;

// ---------------------------------------------------------------------------
// official Phigros v3
// ---------------------------------------------------------------------------

void testOfficialV3Basic() {
    const char* chart = R"JSON({
      "formatVersion": 3,
      "offset": 0,
      "judgeLineList": [{
        "bpm": 120.0,
        "notesAbove": [
          {"type": 1, "time": 32, "positionX": 1.0, "speed": 1.0},
          {"type": 3, "time": 64, "holdTime": 32, "positionX": -2.0, "speed": 1.5}
        ],
        "notesBelow": [
          {"type": 2, "time": 96, "positionX": 0.0},
          {"type": 4, "time": 128, "positionX": 3.0}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart, "basic.json");
    CHECK(result.ok);
    CHECK_MSG(result.error.empty(), result.error);
    const Chart& c = result.chart;
    CHECK(c.formatVersion == 3);
    CHECK_STR(c.formatLabel, "Phigros v3");
    CHECK(!c.rpe);
    CHECK(c.lines.size() == 1);
    CHECK(c.notes.size() == 4);
    CHECK(c.totalNotes == 4);
    CHECK(c.fakeNotes == 0);
    CHECK(c.totalJudgements() == 5); // Tap 1 + Hold 2 + Drag 1 + Flick 1
    CHECK(c.holdCount() == 1);
    CHECK_STR(c.chartFileName, "basic.json");

    // 1/32 beat ticks at 120 BPM: tick * 1.875 / 120 = tick / 64 seconds.
    CHECK_NEAR(c.notes[0].time, 0.5, 1e-9);
    CHECK(c.notes[0].type == NoteType::Tap);
    CHECK(!c.notes[0].below);
    CHECK_NEAR(c.notes[0].positionX, 1.0, 1e-9);
    CHECK_NEAR(c.notes[0].speed, 1.0, 1e-9);

    CHECK_NEAR(c.notes[1].time, 1.0, 1e-9);
    CHECK(c.notes[1].type == NoteType::Hold);
    CHECK_NEAR(c.notes[1].holdTime, 0.5, 1e-9);
    CHECK_NEAR(c.notes[1].endTime(), 1.5, 1e-9);
    CHECK_NEAR(c.notes[1].positionX, -2.0, 1e-9);
    CHECK_NEAR(c.notes[1].speed, 1.5, 1e-9);
    CHECK(!c.notes[1].below);

    CHECK_NEAR(c.notes[2].time, 1.5, 1e-9);
    CHECK(c.notes[2].type == NoteType::Drag);
    CHECK(c.notes[2].below);

    CHECK_NEAR(c.notes[3].time, 2.0, 1e-9);
    CHECK(c.notes[3].type == NoteType::Flick);
    CHECK(c.notes[3].below);
    CHECK_NEAR(c.notes[3].positionX, 3.0, 1e-9);

    CHECK(c.notes[0].lineIndex == 0);
    CHECK_NEAR(c.firstNoteTime, 0.5, 1e-9);
    CHECK_NEAR(c.lastNoteTime, 2.0, 1e-9);
    CHECK_NEAR(c.contentEnd, 2.0, 1e-9);

    // No speed events: the default speed is 1.0, so floorPosition == time.
    for (std::size_t i = 0; i < c.notes.size(); ++i) {
        CHECK_NEAR(c.notes[i].floorPosition, c.notes[i].time, 1e-9);
        CHECK_NEAR(c.notes[i].floorPosition, c.lines[0].floorAt(c.notes[i].time), 1e-9);
    }
    CHECK_NEAR(c.lines[0].floorAt(0.0), 0.0, 1e-12);
    CHECK_NEAR(c.lines[0].floorAt(0.75), 0.75, 1e-9);

    // Missing event arrays: identity line state.
    const LineState state = c.lines[0].stateAt(0.5);
    CHECK_NEAR(state.x, 0.0, 1e-12);
    CHECK_NEAR(state.y, 0.0, 1e-12);
    CHECK_NEAR(state.rotation, 0.0, 1e-12);
    CHECK_NEAR(state.alpha, 1.0, 1e-12);
}

void testOfficialV3Speed() {
    // 0.0-0.5 s: 2x, 0.5-1.0 s: 0.5x, 1.0-1.5 s: 1x, afterwards 1x.
    // floor: 0.5 -> 1.0, 1.0 -> 1.25, 1.5 -> 1.75, 2.0 -> 2.25.
    const char* chart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "speedEvents": [
          {"startTime": 0, "endTime": 32, "value": 2.0},
          {"startTime": 32, "endTime": 64, "value": 0.5},
          {"startTime": 64, "endTime": 96, "value": 1.0}
        ],
        "notesAbove": [
          {"type": 1, "time": 48},
          {"type": 1, "time": 96},
          {"type": 1, "time": 128}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    const Chart& c = result.chart;
    CHECK(c.notes.size() == 3);
    CHECK_NEAR(c.notes[0].time, 0.75, 1e-9);
    CHECK_NEAR(c.notes[0].floorPosition, 1.125, 1e-9);
    CHECK_NEAR(c.notes[1].time, 1.5, 1e-9);
    CHECK_NEAR(c.notes[1].floorPosition, 1.75, 1e-9);
    CHECK_NEAR(c.notes[2].time, 2.0, 1e-9);
    CHECK_NEAR(c.notes[2].floorPosition, 2.25, 1e-9);
    CHECK_NEAR(c.lines[0].floorAt(0.0), 0.0, 1e-12);
    CHECK_NEAR(c.lines[0].floorAt(0.5), 1.0, 1e-9);
    CHECK_NEAR(c.lines[0].floorAt(0.75), 1.125, 1e-9);
    CHECK_NEAR(c.lines[0].floorAt(1.25), 1.5, 1e-9);
    CHECK_NEAR(c.lines[0].floorAt(2.0), 2.25, 1e-9);
    CHECK_NEAR(c.lines[0].floorAt(3.0), 3.25, 1e-9);
    CHECK_NEAR(c.contentEnd, 2.0, 1e-9);

    // Gap: speed holds the previous end value (2x) between 0.5 s and 1.0 s.
    const char* gapChart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "speedEvents": [
          {"startTime": 0, "endTime": 32, "value": 2.0},
          {"startTime": 64, "endTime": 96, "value": 4.0}
        ],
        "notesAbove": [{"type": 1, "time": 96}]
      }]
    })JSON";
    const ChartLoadResult gap = parseChartText(gapChart);
    CHECK(gap.ok);
    CHECK_NEAR(gap.chart.lines[0].floorAt(0.25), 0.5, 1e-9);  // 2 * 0.25
    CHECK_NEAR(gap.chart.lines[0].floorAt(0.5), 1.0, 1e-9);   // 2 * 0.5
    CHECK_NEAR(gap.chart.lines[0].floorAt(0.75), 1.5, 1e-9);  // gap holds 2x
    CHECK_NEAR(gap.chart.lines[0].floorAt(1.0), 2.0, 1e-9);
    CHECK_NEAR(gap.chart.lines[0].floorAt(1.5), 4.0, 1e-9);
    CHECK_NEAR(gap.chart.notes[0].floorPosition, 4.0, 1e-9);

    // Overlap: the event with the later start takes over at its start and its
    // end value holds afterwards (later keyframe wins).
    // A: [0, 1.0] speed 2x; B: [0.5, 1.5] speed 4x.
    // floor: 0.25 -> 0.5, 0.5 -> 1.0, 1.0 -> 3.0, 1.5 -> 5.0, 2.0 -> 7.0.
    const char* overlapChart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "speedEvents": [
          {"startTime": 0, "endTime": 64, "value": 2.0},
          {"startTime": 32, "endTime": 96, "value": 4.0}
        ],
        "notesAbove": [
          {"type": 1, "time": 32},
          {"type": 1, "time": 64},
          {"type": 1, "time": 96},
          {"type": 1, "time": 128}
        ]
      }]
    })JSON";
    const ChartLoadResult overlap = parseChartText(overlapChart);
    CHECK(overlap.ok);
    const JudgeLine& line = overlap.chart.lines[0];
    CHECK_NEAR(line.floorAt(0.25), 0.5, 1e-9);
    CHECK_NEAR(line.floorAt(0.5), 1.0, 1e-9);
    CHECK_NEAR(line.floorAt(1.0), 3.0, 1e-9);
    CHECK_NEAR(line.floorAt(1.5), 5.0, 1e-9);
    CHECK_NEAR(line.floorAt(2.0), 7.0, 1e-9);
    CHECK_NEAR(overlap.chart.notes[0].floorPosition, 1.0, 1e-9);
    CHECK_NEAR(overlap.chart.notes[1].floorPosition, 3.0, 1e-9);
    CHECK_NEAR(overlap.chart.notes[2].floorPosition, 5.0, 1e-9);
    CHECK_NEAR(overlap.chart.notes[3].floorPosition, 7.0, 1e-9);

    // Infinite ending: a sentinel endTime (999999 ticks) runs to the end and
    // must not extend contentEnd; a missing endTime behaves the same.
    const char* infiniteChart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "speedEvents": [{"startTime": 0, "endTime": 999999, "value": 2.0}],
        "notesAbove": [{"type": 1, "time": 64}]
      }]
    })JSON";
    const ChartLoadResult infinite = parseChartText(infiniteChart);
    CHECK(infinite.ok);
    CHECK_NEAR(infinite.chart.notes[0].floorPosition, 2.0, 1e-9);
    CHECK_NEAR(infinite.chart.contentEnd, 1.0, 1e-9);
    CHECK_NEAR(infinite.chart.lines[0].floorAt(5.0), 10.0, 1e-9);

    const char* openEndedChart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "speedEvents": [{"startTime": 0, "value": 2.0}],
        "notesAbove": [{"type": 1, "time": 64}]
      }]
    })JSON";
    const ChartLoadResult openEnded = parseChartText(openEndedChart);
    CHECK(openEnded.ok);
    CHECK_NEAR(openEnded.chart.notes[0].floorPosition, 2.0, 1e-9);
    CHECK_NEAR(openEnded.chart.contentEnd, 1.0, 1e-9);
    CHECK_NEAR(openEnded.chart.lines[0].floorAt(5.0), 10.0, 1e-9);
}

void testOfficialV3Offset() {
    // Official offset is in seconds and shifts notes and events together.
    const char* chart = R"JSON({
      "formatVersion": 3,
      "offset": 0.25,
      "judgeLineList": [{
        "bpm": 120.0,
        "judgeLineMoveEvents": [
          {"startTime": 0, "endTime": 32, "start": 0.25, "end": 0.75, "start2": 0.5, "end2": 0.5}
        ],
        "notesAbove": [
          {"type": 1, "time": 0},
          {"type": 1, "time": 32}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    const Chart& c = result.chart;
    CHECK_NEAR(c.offset, 0.25, 1e-12);
    CHECK(c.notes.size() == 2);
    CHECK_NEAR(c.notes[0].time, 0.25, 1e-9);
    CHECK_NEAR(c.notes[1].time, 0.75, 1e-9);
    // floorPosition is integrated on the offset-shifted timeline from 0.
    CHECK_NEAR(c.notes[0].floorPosition, 0.25, 1e-9);
    CHECK_NEAR(c.notes[1].floorPosition, 0.75, 1e-9);
    CHECK_NEAR(c.lines[0].stateAt(0.25).x, -0.25, 1e-9);
    CHECK_NEAR(c.lines[0].stateAt(0.5).x, 0.0, 1e-9);
    CHECK_NEAR(c.lines[0].stateAt(0.75).x, 0.25, 1e-9);
    CHECK_NEAR(c.contentEnd, 0.75, 1e-9);
    CHECK_NEAR(c.firstNoteTime, 0.25, 1e-9);
}

void testOfficialV3StateEvents() {
    // move: x 0.25 -> 0.75, y 0.5 -> 1.0 (0.5 is centre). rotate: 0 -> +90
    // official (counter-clockwise) => 0 -> -90 screen-clockwise-positive.
    // alpha via judgeLineDisappearEvents fallback: 1 -> 0.
    const char* chart = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "judgeLineMoveEvents": [
          {"startTime": 0, "endTime": 64, "start": 0.25, "end": 0.75, "start2": 0.5, "end2": 1.0}
        ],
        "judgeLineRotateEvents": [
          {"startTime": 0, "endTime": 64, "start": 0, "end": 90}
        ],
        "judgeLineDisappearEvents": [
          {"startTime": 0, "endTime": 64, "start": 1, "end": 0}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    const JudgeLine& line = result.chart.lines[0];
    LineState s = line.stateAt(0.0);
    CHECK_NEAR(s.x, -0.25, 1e-9);
    CHECK_NEAR(s.y, 0.0, 1e-9);
    CHECK_NEAR(s.rotation, 0.0, 1e-9);
    CHECK_NEAR(s.alpha, 1.0, 1e-9);
    s = line.stateAt(0.5); // middle of 0..1 s
    CHECK_NEAR(s.x, 0.0, 1e-9);
    CHECK_NEAR(s.y, 0.25, 1e-9);
    CHECK_NEAR(s.rotation, -45.0, 1e-9);
    CHECK_NEAR(s.alpha, 0.5, 1e-9);
    s = line.stateAt(1.0);
    CHECK_NEAR(s.x, 0.25, 1e-9);
    CHECK_NEAR(s.y, 0.5, 1e-9);
    CHECK_NEAR(s.rotation, -90.0, 1e-9);
    CHECK_NEAR(s.alpha, 0.0, 1e-9);

    // judgeLineAlphaEvents wins when both alpha and disappear arrays exist.
    const char* both = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "judgeLineDisappearEvents": [{"startTime": 0, "endTime": 64, "start": 0, "end": 0}],
        "judgeLineAlphaEvents": [{"startTime": 0, "endTime": 64, "start": 1, "end": 0.5}]
      }]
    })JSON";
    const ChartLoadResult bothResult = parseChartText(both);
    CHECK(bothResult.ok);
    CHECK_NEAR(bothResult.chart.lines[0].stateAt(0.0).alpha, 1.0, 1e-9);
    CHECK_NEAR(bothResult.chart.lines[0].stateAt(0.5).alpha, 0.75, 1e-9);
    CHECK_NEAR(bothResult.chart.lines[0].stateAt(1.0).alpha, 0.5, 1e-9);

    // alpha declared as 0..255 is tolerated in official charts.
    const char* scaled = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "judgeLineAlphaEvents": [{"startTime": 0, "endTime": 64, "start": 255, "end": 0}]
      }]
    })JSON";
    const ChartLoadResult scaledResult = parseChartText(scaled);
    CHECK(scaledResult.ok);
    CHECK_NEAR(scaledResult.chart.lines[0].stateAt(0.0).alpha, 1.0, 1e-9);
    CHECK_NEAR(scaledResult.chart.lines[0].stateAt(0.5).alpha, 0.5, 1e-9);
    CHECK_NEAR(scaledResult.chart.lines[0].stateAt(1.0).alpha, 0.0, 1e-9);
}

void testOfficialV3Edges() {
    // Merged notes array: side comes from each note's above flag (1/true above,
    // 0/2/false below, missing defaults to above); unknown types are skipped.
    const char* merged = R"JSON({
      "formatVersion": 3,
      "judgeLineList": [{
        "bpm": 120.0,
        "notes": [
          {"type": 1, "time": 0, "above": true},
          {"type": 1, "time": 32, "above": false},
          {"type": 2, "time": 64, "above": 2},
          {"type": 1, "time": 96},
          {"type": 7, "time": 128},
          {"type": 1, "time": 160, "above": 0}
        ]
      }]
    })JSON";
    const ChartLoadResult mergedResult = parseChartText(merged);
    CHECK(mergedResult.ok);
    CHECK(mergedResult.chart.notes.size() == 5);
    CHECK(mergedResult.chart.totalNotes == 5);
    CHECK(!mergedResult.chart.notes[0].below);
    CHECK(mergedResult.chart.notes[1].below);
    CHECK(mergedResult.chart.notes[2].below);
    CHECK(!mergedResult.chart.notes[3].below);
    CHECK(mergedResult.chart.notes[4].below);
    CHECK_NEAR(mergedResult.chart.notes[4].time, 2.5, 1e-9);

    // Empty judgeLineList is an error with a readable message (no crash).
    {
        const ChartLoadResult r = parseChartText(R"JSON({"formatVersion":3,"judgeLineList":[]})JSON");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    // judgeLineList of the wrong type.
    {
        const ChartLoadResult r = parseChartText(R"JSON({"formatVersion":3,"judgeLineList":{}})JSON");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    // A chart with no notes at all is valid; contentEnd follows its events.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "judgeLineList": [{
            "bpm": 120,
            "judgeLineMoveEvents": [{"startTime": 0, "endTime": 128, "start": 0.5, "end": 0.5, "start2": 0.5, "end2": 0.5}]
          }]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.totalNotes == 0);
        CHECK(r.chart.notes.empty());
        CHECK_NEAR(r.chart.contentEnd, 2.0, 1e-9);
        CHECK_NEAR(r.chart.firstNoteTime, 0.0, 1e-12);
        CHECK_NEAR(r.chart.lastNoteTime, 0.0, 1e-12);
    }
    // A completely empty judge line object still gives a safe identity line.
    {
        const ChartLoadResult r = parseChartText(R"JSON({"judgeLineList":[{}]})JSON");
        CHECK(r.ok);
        CHECK(r.chart.lines.size() == 1);
        CHECK(r.chart.lines[0].stateAt(1.0).alpha == 1.0);
        CHECK_NEAR(r.chart.lines[0].floorAt(2.0), 2.0, 1e-9); // default 120 BPM, default speed 1
    }
    // Missing / invalid bpm falls back to 120 BPM.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "judgeLineList": [
            {"bpm": 0, "notesAbove": [{"type": 1, "time": 64}]},
            {"bpm": -30, "notesAbove": [{"type": 1, "time": 64}]},
            {"notesAbove": [{"type": 1, "time": 64}]}
          ]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 3);
        for (const auto& note : r.chart.notes) CHECK_NEAR(note.time, 1.0, 1e-9);
    }
    // Malformed JSON / non-object roots / unrecognised shapes: errors, no crash.
    {
        const ChartLoadResult r = parseChartText("{ this is not json", "bad.json");
        CHECK(!r.ok);
        CHECK_MSG(r.error.find("JSON") != std::string::npos, r.error);
        CHECK_MSG(r.error.find("bad.json") != std::string::npos, r.error);
    }
    {
        const ChartLoadResult r = parseChartText("[1, 2, 3]");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    {
        const ChartLoadResult r = parseChartText("{\"hello\": \"world\"}");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    // Kipphi KPA is recognised and rejected with a clear, non-empty message.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "version": 1,
          "offset": 0,
          "info": {"name": "KPA Song"},
          "eventNodeSequences": [],
          "orphanLines": [],
          "bpmList": [{"bpm": 120, "startTime": [0, 0, 1]}]
        })JSON");
        CHECK(!r.ok);
        CHECK_MSG(r.error.find("KPA") != std::string::npos, r.error);
    }
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "version": 1,
          "info": {"name": "KPA Song"},
          "bpmList": [],
          "orphanLines": []
        })JSON");
        CHECK(!r.ok);
        CHECK_MSG(r.error.find("KPA") != std::string::npos, r.error);
    }
    // Fake notes and time+1e9 sentinel fakes: excluded from totalNotes and from
    // contentEnd, counted in fakeNotes.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "judgeLineList": [{
            "bpm": 120,
            "notesAbove": [
              {"type": 1, "time": 0, "isFake": true},
              {"type": 1, "time": 1000000000},
              {"type": 1, "time": 64}
            ]
          }]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.totalNotes == 1);
        CHECK(r.chart.fakeNotes == 2);
        CHECK_NEAR(r.chart.firstNoteTime, 1.0, 1e-9);
        CHECK_NEAR(r.chart.lastNoteTime, 1.0, 1e-9);
        CHECK_NEAR(r.chart.contentEnd, 1.0, 1e-9);
        CHECK(r.chart.notes.size() == 3);
        CHECK(r.chart.notes[0].fake);  // explicit isFake at 0.0 s
        CHECK(!r.chart.notes[1].fake); // the real note at 1.0 s
        CHECK(r.chart.notes[2].fake);  // sentinel fake at 1e9 ticks
    }
    // Absurd hold length: clamped, finite, no crash.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "judgeLineList": [{"bpm": 120, "notesAbove": [
            {"type": 3, "time": 0, "holdTime": 1000000000000},
            {"type": 3, "time": 64, "holdTime": -100}
          ]}]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 2);
        CHECK(std::isfinite(r.chart.notes[0].holdTime));
        CHECK_MSG(r.chart.notes[0].holdTime <= 1000000.0 + 1e-6, r.chart.notes[0].holdTime);
        CHECK(r.chart.notes[0].holdTime > 0.0);
        CHECK(std::isfinite(r.chart.notes[0].endTime()));
        CHECK_NEAR(r.chart.notes[1].holdTime, 0.0, 1e-12);
    }
    // Non-finite / weird values: safe defaults, no crash.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "offset": "nan",
          "judgeLineList": [{
            "bpm": "inf",
            "judgeLineMoveEvents": [
              {"startTime": "nan", "endTime": "nan", "start": "inf", "end": "nan", "start2": "nan", "end2": "inf"}
            ],
            "judgeLineRotateEvents": [{"startTime": 0, "endTime": 64, "start": "nan", "end": "inf"}],
            "judgeLineAlphaEvents": [{"startTime": 0, "endTime": 64, "start": "nan", "end": "nan"}],
            "speedEvents": [{"startTime": 0, "endTime": 64, "value": "nan"}],
            "notesAbove": [
              {"type": 1, "time": "nan", "positionX": "inf", "speed": "nan", "size": "inf", "alpha": "nan", "yOffset": "nan"}
            ]
          }]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 1);
        const Note& n = r.chart.notes[0];
        CHECK(std::isfinite(n.time));
        CHECK_NEAR(n.time, 0.0, 1e-12);
        CHECK_NEAR(n.positionX, 0.0, 1e-12);
        CHECK_NEAR(n.speed, 1.0, 1e-12);
        CHECK_NEAR(n.size, 1.0, 1e-12);
        CHECK_NEAR(n.alpha, 1.0, 1e-12);
        CHECK_NEAR(n.yOffset, 0.0, 1e-12);
        CHECK(std::isfinite(n.floorPosition));
        const LineState s = r.chart.lines[0].stateAt(0.5);
        CHECK(std::isfinite(s.x));
        CHECK(std::isfinite(s.y));
        CHECK(std::isfinite(s.rotation));
        CHECK(std::isfinite(s.alpha));
        CHECK_NEAR(s.alpha, 1.0, 1e-12);
    }
    // Huge finite coordinates are clamped, never turned into infinity.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "formatVersion": 3,
          "judgeLineList": [{
            "bpm": 120,
            "judgeLineMoveEvents": [{"startTime": 0, "endTime": 64, "start": 1e300, "end": -1e300, "start2": 1e300, "end2": 0.5}],
            "notesAbove": [{"type": 1, "time": 0, "positionX": 1e300}]
          }]
        })JSON");
        CHECK(r.ok);
        CHECK(std::isfinite(r.chart.lines[0].stateAt(0.5).x));
        CHECK(std::isfinite(r.chart.lines[0].stateAt(0.5).y));
        CHECK(std::isfinite(r.chart.notes[0].positionX));
    }
}

// ---------------------------------------------------------------------------
// official Phigros v1
// ---------------------------------------------------------------------------

void testOfficialV1PackedMove() {
    // bpm 100: tick * 1.875 / 100 = 0.01875 s; 64 ticks = 1.2 s.
    // packed 220390 -> x = floor(220390/1000)/880 - 0.5 = 220/880 - 0.5 = -0.25
    //                  y = (220390 % 1000)/520 - 0.5 = 390/520 - 0.5 = +0.25
    // packed 660130 -> x = 660/880 - 0.5 = +0.25; y = 130/520 - 0.5 = -0.25
    const char* chart = R"JSON({
      "formatVersion": 1,
      "offset": 0,
      "judgeLineList": [{
        "bpm": 100.0,
        "notesAbove": [
          {"type": 1, "time": 32},
          {"type": 3, "time": 64, "holdTime": 32}
        ],
        "notesBelow": [],
        "judgeLineMoveEvents": [
          {"startTime": 0, "endTime": 64, "start": 220390, "end": 660130}
        ],
        "judgeLineRotateEvents": [
          {"startTime": 0, "endTime": 64, "start": 0, "end": 45}
        ],
        "judgeLineDisappearEvents": [
          {"startTime": 0, "endTime": 64, "start": 1, "end": 0}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart, "v1.json");
    CHECK(result.ok);
    const Chart& c = result.chart;
    CHECK(c.formatVersion == 1);
    CHECK_STR(c.formatLabel, "Phigros v1");
    CHECK(c.notes.size() == 2);
    CHECK_NEAR(c.notes[0].time, 0.6, 1e-9); // 32 * 0.01875
    CHECK_NEAR(c.notes[1].time, 1.2, 1e-9); // 64 * 0.01875
    CHECK_NEAR(c.notes[1].holdTime, 0.6, 1e-9);
    CHECK_NEAR(c.notes[1].endTime(), 1.8, 1e-9);
    CHECK_NEAR(c.notes[0].floorPosition, 0.6, 1e-9);
    CHECK_NEAR(c.notes[1].floorPosition, 1.2, 1e-9);
    CHECK_NEAR(c.contentEnd, 1.8, 1e-9);

    const JudgeLine& line = c.lines[0];
    LineState s = line.stateAt(0.0);
    CHECK_NEAR(s.x, -0.25, 1e-9);
    CHECK_NEAR(s.y, 0.25, 1e-9);
    CHECK_NEAR(s.rotation, 0.0, 1e-9);
    CHECK_NEAR(s.alpha, 1.0, 1e-9);
    s = line.stateAt(0.6); // exact midpoint
    CHECK_NEAR(s.x, 0.0, 1e-9);
    CHECK_NEAR(s.y, 0.0, 1e-9);
    CHECK_NEAR(s.rotation, -22.5, 1e-9);
    CHECK_NEAR(s.alpha, 0.5, 1e-9);
    s = line.stateAt(1.2);
    CHECK_NEAR(s.x, 0.25, 1e-9);
    CHECK_NEAR(s.y, -0.25, 1e-9);
    CHECK_NEAR(s.rotation, -45.0, 1e-9);
    CHECK_NEAR(s.alpha, 0.0, 1e-9);

    // Missing packed move fields default to the screen centre (0.5, 0.5).
    const ChartLoadResult defaults = parseChartText(R"JSON({
      "formatVersion": 1,
      "judgeLineList": [{"bpm": 120, "judgeLineMoveEvents": [{"startTime": 0}]}]
    })JSON");
    CHECK(defaults.ok);
    CHECK_NEAR(defaults.chart.lines[0].stateAt(0.0).x, 0.0, 1e-9);
    CHECK_NEAR(defaults.chart.lines[0].stateAt(0.0).y, 0.0, 1e-9);

    // Packed x/y are independent of the tiling: x = 440 -> 0.0, y = 0 -> -0.5.
    const ChartLoadResult edge = parseChartText(R"JSON({
      "formatVersion": 1,
      "judgeLineList": [{"bpm": 120, "judgeLineMoveEvents": [
        {"startTime": 0, "endTime": 64, "start": 440000, "end": 880520}
      ]}]
    })JSON");
    CHECK(edge.ok);
    CHECK_NEAR(edge.chart.lines[0].stateAt(0.0).x, 0.0, 1e-9);
    CHECK_NEAR(edge.chart.lines[0].stateAt(0.0).y, -0.5, 1e-9);
    CHECK_NEAR(edge.chart.lines[0].stateAt(1.0).x, 0.5, 1e-9);  // 880/880 - 0.5
    CHECK_NEAR(edge.chart.lines[0].stateAt(1.0).y, 0.5, 1e-9);  // 520/520 - 0.5
}

// ---------------------------------------------------------------------------
// RPE / PEZ
// ---------------------------------------------------------------------------

void testRpeBpmAndBpmfactor() {
    // BPMList: 120 at beat 0, 240 at beat 2, 60 at beat 4.
    // seconds: beat 1 = 0.5, beat 1.5 = 0.75, beat 2 = 1.0, beat 3 = 1.25,
    // beat 4 = 1.5, beat 5 = 2.5.
    const char* chart = R"JSON({
      "META": {"RPEVersion": 160, "offset": 0, "name": "BPM Test", "composer": "Composer A",
               "charter": "Charter B", "illustrator": "Ill C", "level": "IN Lv.15"},
      "BPMList": [
        {"bpm": 120, "startTime": [0, 0, 1]},
        {"bpm": 240, "startTime": [2, 0, 1]},
        {"bpm": 60, "startTime": [4, 0, 1]}
      ],
      "judgeLineList": [{
        "bpmfactor": 1.0,
        "eventLayers": [{
          "moveXEvents": [
            {"startTime": [1, 0, 1], "endTime": [3, 0, 1], "start": -675, "end": 675, "easingType": 1}
          ]
        }],
        "notes": [
          {"type": 1, "startTime": [1, 0, 1], "positionX": 0, "above": 1},
          {"type": 1, "startTime": [1, 1, 2], "positionX": 0, "above": 1},
          {"type": 2, "startTime": [1, 0, 1], "endTime": [5, 0, 1], "positionX": 0, "above": 1},
          {"type": 1, "startTime": [5, 0, 1], "positionX": 0, "above": 1}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart, "rpe.json");
    CHECK(result.ok);
    CHECK_MSG(result.error.empty(), result.error);
    const Chart& c = result.chart;
    CHECK(c.rpe);
    CHECK(c.formatVersion == 160);
    CHECK_STR(c.formatLabel, "RPE v1.6");
    CHECK_STR(c.meta.title, "BPM Test");
    CHECK_STR(c.meta.artist, "Composer A");
    CHECK_STR(c.meta.charter, "Charter B");
    CHECK_STR(c.meta.illustrator, "Ill C");
    CHECK_STR(c.meta.level, "IN Lv.15");
    CHECK(c.meta.hasDifficulty);
    CHECK_NEAR(c.meta.difficulty, 15.0, 1e-9);
    CHECK(c.notes.size() == 4);
    CHECK(c.totalNotes == 4);

    // Notes: merged array sorted by time, then line, then source order.
    CHECK_NEAR(c.notes[0].time, 0.5, 1e-9); // beat 1
    CHECK(c.notes[0].type == NoteType::Tap);
    CHECK_NEAR(c.notes[1].time, 0.5, 1e-9); // hold head, beat 1
    CHECK(c.notes[1].type == NoteType::Hold);
    CHECK_NEAR(c.notes[1].holdTime, 2.0, 1e-9); // beat 1 -> beat 5 = 2.5 - 0.5
    CHECK_NEAR(c.notes[1].endTime(), 2.5, 1e-9);
    CHECK_NEAR(c.notes[2].time, 0.75, 1e-9); // beat 1.5
    CHECK_NEAR(c.notes[3].time, 2.5, 1e-9);  // beat 5

    // Event: beat 1 -> beat 3, i.e. 0.5 s -> 1.25 s; -675 -> +675 => -0.5 -> +0.5.
    const JudgeLine& line = c.lines[0];
    CHECK_NEAR(line.stateAt(0.5).x, -0.5, 1e-9);
    CHECK_NEAR(line.stateAt(0.875).x, 0.0, 1e-9);
    CHECK_NEAR(line.stateAt(1.25).x, 0.5, 1e-9);
    CHECK_NEAR(c.contentEnd, 2.5, 1e-9);

    // Numeric (non-array) BPM startTime is accepted too.
    const ChartLoadResult numeric = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": 0}, {"bpm": 240, "startTime": 2}],
      "judgeLineList": [{"notes": [{"type": 1, "startTime": 2, "above": 1}, {"type": 1, "startTime": 3, "above": 1}]}]
    })JSON");
    CHECK(numeric.ok);
    CHECK(numeric.chart.notes.size() == 2);
    CHECK_NEAR(numeric.chart.notes[0].time, 1.0, 1e-9); // beat 2 at 120
    CHECK_NEAR(numeric.chart.notes[1].time, 1.25, 1e-9); // beat 3 at 240

    // bpmfactor stretches events, note starts and hold durations:
    // base 120 BPM, line 0 has bpmfactor 2.0, line 1 has 0.5.
    const char* factorChart = R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [
        {
          "bpmfactor": 2.0,
          "eventLayers": [{"moveXEvents": [
            {"startTime": [1, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675, "easingType": 1}
          ]}],
          "notes": [
            {"type": 2, "startTime": [1, 0, 1], "endTime": [2, 0, 1], "above": 1},
            {"type": 1, "startTime": [3, 0, 1], "above": 1}
          ]
        },
        {"bpmfactor": 0.5, "notes": [{"type": 1, "startTime": [2, 0, 1], "above": 1}]}
      ]
    })JSON";
    const ChartLoadResult factor = parseChartText(factorChart);
    CHECK(factor.ok);
    CHECK(factor.chart.lines.size() == 2);
    CHECK_NEAR(factor.chart.lines[0].bpmFactor, 2.0, 1e-12);
    CHECK_NEAR(factor.chart.lines[1].bpmFactor, 0.5, 1e-12);
    // Sorted by time: [0] line 1 tap at 0.5 s, [1] line 0 hold at 1.0 s,
    // [2] line 0 tap at 3.0 s.
    // line 1: beat 2 * 0.5 = base beat 1 -> 0.5 s.
    CHECK_NEAR(factor.chart.notes[0].time, 0.5, 1e-9);
    CHECK(factor.chart.notes[0].type == NoteType::Tap);
    // line 0: beat 1 * 2 = base beat 2 -> 1.0 s; beat 2 -> 2.0 s; beat 3 -> 3.0 s.
    CHECK_NEAR(factor.chart.notes[1].time, 1.0, 1e-9);
    CHECK(factor.chart.notes[1].type == NoteType::Hold);
    CHECK_NEAR(factor.chart.notes[1].holdTime, 1.0, 1e-9);
    CHECK_NEAR(factor.chart.notes[2].time, 3.0, 1e-9);
    CHECK_NEAR(factor.chart.lines[0].stateAt(1.0).x, 0.0, 1e-9);
    CHECK_NEAR(factor.chart.lines[0].stateAt(1.5).x, 0.25, 1e-9);
    CHECK_NEAR(factor.chart.lines[0].stateAt(2.0).x, 0.5, 1e-9);
}

void testRpeTypesAndSides() {
    const char* chart = R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "notes": [
          {"type": 1, "startTime": [0, 0, 1], "positionX": 0, "above": 1},
          {"type": 2, "startTime": [0, 0, 1], "endTime": [1, 0, 1], "above": 2},
          {"type": 3, "startTime": [1, 0, 1], "above": 1},
          {"type": 4, "startTime": [1, 0, 1], "above": 0},
          {"type": 2, "startTime": [2, 0, 1], "endTime": [2, 0, 1], "above": 1},
          {"type": 1, "startTime": [3, 0, 1], "above": 2, "isFake": 1},
          {"type": 1, "startTime": [4, 0, 1]}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    const Chart& c = result.chart;
    CHECK(c.notes.size() == 7);
    CHECK(c.totalNotes == 6);
    CHECK(c.fakeNotes == 1);
    CHECK(c.holdCount() == 1);
    CHECK(c.totalJudgements() == 7); // 1 + 2(hold) + 1 + 1 + 1(drag) + 0(fake) + 1

    // RPE types: 1 Tap, 2 Hold, 3 Flick, 4 Drag.
    CHECK(c.notes[0].type == NoteType::Tap);
    CHECK(c.notes[1].type == NoteType::Hold);
    CHECK(c.notes[2].type == NoteType::Flick);
    CHECK(c.notes[3].type == NoteType::Drag);
    CHECK(c.notes[4].type == NoteType::Drag); // zero-length Hold degrades to Drag
    CHECK(c.notes[5].type == NoteType::Tap);
    CHECK(c.notes[6].type == NoteType::Tap);

    // above: 1 => above, 2 / 0 => below, missing => above.
    CHECK(!c.notes[0].below);
    CHECK(c.notes[1].below);
    CHECK(!c.notes[2].below);
    CHECK(c.notes[3].below);
    CHECK(!c.notes[4].below);
    CHECK(c.notes[5].below);
    CHECK(!c.notes[6].below);
    CHECK(c.notes[5].fake);
    CHECK(!c.notes[6].fake);

    // Times at 120 BPM: beat 0 -> 0, beat 1 -> 0.5, beat 2 -> 1.0, beat 3 -> 1.5,
    // beat 4 -> 2.0.
    CHECK_NEAR(c.notes[0].time, 0.0, 1e-9);
    CHECK_NEAR(c.notes[1].time, 0.0, 1e-9);
    CHECK_NEAR(c.notes[1].holdTime, 0.5, 1e-9);
    CHECK_NEAR(c.notes[2].time, 0.5, 1e-9);
    CHECK_NEAR(c.notes[3].time, 0.5, 1e-9);
    CHECK_NEAR(c.notes[4].time, 1.0, 1e-9);
    CHECK_NEAR(c.notes[5].time, 1.5, 1e-9);
    CHECK_NEAR(c.notes[6].time, 2.0, 1e-9);

    // notesAbove / notesBelow arrays are accepted for RPE notes as well.
    const ChartLoadResult sides = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "notesAbove": [{"type": 1, "startTime": [0, 0, 1]}],
        "notesBelow": [{"type": 4, "startTime": [1, 0, 1]}]
      }]
    })JSON");
    CHECK(sides.ok);
    CHECK(sides.chart.notes.size() == 2);
    CHECK(!sides.chart.notes[0].below);
    CHECK(sides.chart.notes[1].below);
    CHECK(sides.chart.notes[1].type == NoteType::Drag);
}

void testRpeEasing() {
    // --- direct easing table checks -------------------------------------
    CHECK_NEAR(rpeEase(1, 0.3), 0.3, 1e-12);
    CHECK_NEAR(rpeEase(2, 0.5), std::sin(3.14159265358979323846 / 4.0), 1e-12); // outSine
    CHECK_NEAR(rpeEase(6, 0.25), 0.1464466094067262, 1e-9);  // inOutSine
    CHECK_NEAR(rpeEase(7, 0.25), 0.125, 1e-12);              // inOutQuad
    CHECK_NEAR(rpeEase(8, 0.5), 0.875, 1e-12);               // outCubic
    CHECK_NEAR(rpeEase(9, 0.5), 0.125, 1e-12);               // inCubic
    CHECK_NEAR(rpeEase(10, 0.5), 0.9375, 1e-12);             // outQuart
    CHECK_NEAR(rpeEase(11, 0.5), 0.0625, 1e-12);             // inQuart
    CHECK_NEAR(rpeEase(12, 0.25), 0.0625, 1e-12);            // inOutCubic
    CHECK_NEAR(rpeEase(13, 0.25), 0.03125, 1e-12);           // inOutQuart
    CHECK_NEAR(rpeEase(14, 0.5), 0.96875, 1e-12);            // outQuint
    CHECK_NEAR(rpeEase(15, 0.5), 0.03125, 1e-12);            // inQuint
    CHECK_NEAR(rpeEase(16, 1.0), 1.0, 1e-12);                // outExpo
    CHECK_NEAR(rpeEase(17, 0.0), 0.0, 1e-12);                // inExpo
    CHECK_NEAR(rpeEase(18, 0.5), 0.8660254037844386, 1e-9);  // outCirc
    CHECK_NEAR(rpeEase(19, 0.5), 0.1339745962155614, 1e-9);  // inCirc
    CHECK_NEAR(rpeEase(101, 0.25), 0.015625, 1e-12);         // inOutExpo
    CHECK_NEAR(rpeEase(101, 0.75), 0.984375, 1e-12);
    CHECK_NEAR(rpeEase(26, 0.5), 0.765625, 1e-12);           // outBounce
    CHECK_NEAR(rpeEase(27, 0.5), 0.234375, 1e-12);           // inBounce
    CHECK_NEAR(rpeEase(30, 0.4), 0.4, 1e-12);                // unknown => linear
    CHECK_NEAR(rpeEase(102, 0.4), 0.4, 1e-12);               // not in the supported set
    CHECK_NEAR(rpeEase(2, 0.0), 0.0, 1e-12);
    CHECK_NEAR(rpeEase(2, 1.0), 1.0, 1e-12);
    CHECK_NEAR(rpeEase(24, 0.0), 0.0, 1e-12);
    CHECK_NEAR(rpeEase(24, 1.0), 1.0, 1e-12);
    CHECK_NEAR(rpeEase(25, 0.0), 0.0, 1e-12);
    CHECK_NEAR(rpeEase(25, 1.0), 1.0, 1e-12);
    CHECK_NEAR(rpeEase(29, 0.0), 0.0, 1e-12);
    CHECK_NEAR(rpeEase(29, 1.0), 1.0, 1e-12);

    // --- makeRpeEase / Ease::eval ---------------------------------------
    CHECK_NEAR(makeRpeEase(2, false, {0, 0, 1, 1}, 0.0f, 1.0f).eval(0.5), 0.7071067811865476, 1e-9);
    CHECK_NEAR(makeRpeEase(2, false, {0, 0, 1, 1}, 0.25f, 0.75f).eval(0.5), 0.599456183689829, 1e-9);
    CHECK_NEAR(makeRpeEase(1, false, {0, 0, 1, 1}, 0.25f, 0.75f).eval(0.5), 0.5, 1e-9); // linear ignores clip
    CHECK_NEAR(makeRpeEase(2, false, {0, 0, 1, 1}, 0.5f, 0.5f).eval(0.5), 0.5, 1e-9);   // empty range => linear
    CHECK_NEAR(makeRpeEase(30, false, {0, 0, 1, 1}, 0.0f, 1.0f).eval(0.5), 0.5, 1e-9);  // unknown => linear
    CHECK_NEAR(makeRpeEase(102, false, {0, 0, 1, 1}, 0.0f, 1.0f).eval(0.5), 0.5, 1e-9); // unknown => linear
    CHECK_NEAR(makeRpeEase(2, false, {0, 0, 1, 1}, 0.0f, 1.0f).eval(0.0), 0.0, 1e-12);
    CHECK_NEAR(makeRpeEase(2, false, {0, 0, 1, 1}, 0.0f, 1.0f).eval(1.0), 1.0, 1e-12);

    // --- event wiring: easingType 2 --------------------------------------
    // moveX 0 -> 675 = 0 .. 0.5 screen units over 0 .. 1.0 s.
    const ChartLoadResult sine = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675, "easingType": 2}
      ]}]}]
    })JSON");
    CHECK(sine.ok);
    CHECK_NEAR(sine.chart.lines[0].stateAt(0.0).x, 0.0, 1e-9);
    CHECK_NEAR(sine.chart.lines[0].stateAt(0.5).x, 0.3535533905932738, 1e-9); // 0.5 * sin(pi/4)
    CHECK_NEAR(sine.chart.lines[0].stateAt(1.0).x, 0.5, 1e-9);

    // --- easingLeft / easingRight: sub-range normalised over the event -----
    // outSine on [0.25, 0.75]: at 50% -> 0.599456..., value 0.5 * that.
    const ChartLoadResult clipped = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675,
         "easingType": 2, "easingLeft": 0.25, "easingRight": 0.75}
      ]}]}]
    })JSON");
    CHECK(clipped.ok);
    CHECK_NEAR(clipped.chart.lines[0].stateAt(0.0).x, 0.0, 1e-9);
    CHECK_NEAR(clipped.chart.lines[0].stateAt(0.5).x, 0.2997280918449145, 1e-9);
    CHECK_NEAR(clipped.chart.lines[0].stateAt(1.0).x, 0.5, 1e-9);

    // Linear easing ignores easingLeft/easingRight.
    const ChartLoadResult linearClip = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675,
         "easingType": 1, "easingLeft": 0.25, "easingRight": 0.75}
      ]}]}]
    })JSON");
    CHECK(linearClip.ok);
    CHECK_NEAR(linearClip.chart.lines[0].stateAt(0.25).x, 0.125, 1e-9);
    CHECK_NEAR(linearClip.chart.lines[0].stateAt(0.5).x, 0.25, 1e-9);

    // --- bezier: bezierPoints drive the curve; easingType/left/right ignored -
    const ChartLoadResult bezier = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675,
         "bezier": 1, "bezierPoints": [0.25, 0.1, 0.25, 1.0],
         "easingType": 99, "easingLeft": 0.2, "easingRight": 0.8}
      ]}]}]
    })JSON");
    CHECK(bezier.ok);
    const rb::motion::CubicBezier curve{0.25f, 0.1f, 0.25f, 1.0f};
    const double expectedMid = 0.5 * static_cast<double>(curve.eval(0.5f));
    CHECK_NEAR(bezier.chart.lines[0].stateAt(0.5).x, expectedMid, 1e-7);
    CHECK(std::fabs(bezier.chart.lines[0].stateAt(0.5).x - 0.25) > 1e-3); // not linear
    CHECK_NEAR(bezier.chart.lines[0].stateAt(0.0).x, 0.0, 1e-9);
    CHECK_NEAR(bezier.chart.lines[0].stateAt(1.0).x, 0.5, 1e-9);

    // --- unknown easing number falls back to linear ----------------------
    const ChartLoadResult unknown = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675, "easingType": 30}
      ]}]}]
    })JSON");
    CHECK(unknown.ok);
    CHECK_NEAR(unknown.chart.lines[0].stateAt(0.5).x, 0.25, 1e-9);

    // Unknown easing name also falls back to linear; a known name works.
    const ChartLoadResult nameSine = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675, "easingType": "outSine"}
      ]}]}]
    })JSON");
    CHECK(nameSine.ok);
    CHECK_NEAR(nameSine.chart.lines[0].stateAt(0.5).x, 0.3535533905932738, 1e-9);
    const ChartLoadResult nameUnknown = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"eventLayers": [{"moveXEvents": [
        {"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 675, "easingType": "mysteryEase"}
      ]}]}]
    })JSON");
    CHECK(nameUnknown.ok);
    CHECK_NEAR(nameUnknown.chart.lines[0].stateAt(0.5).x, 0.25, 1e-9);
}

void testRpeNormalization() {
    // RPE 2.0 (RPEVersion 200): note positionX 75.9375 -> 1.0 screen unit;
    // moveX 675 -> 0.5; moveY 450 -> 0.5; rotate 90 stays +90 (RPE is already
    // clockwise-positive on screen); alpha 255 -> 1.0; speed 9 -> 2.0x and
    // 4.5 -> 1.0x. Event spans beat 0..1 = 0 .. 0.5 s at 120 BPM; note at
    // beat 0.5 = 0.25 s.
    const char* chart = R"JSON({
      "META": {"RPEVersion": 200, "offset": 0},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "eventLayers": [{
          "moveXEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 675, "end": 675, "easingType": 1}],
          "moveYEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 450, "end": -450, "easingType": 1}],
          "rotateEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 90, "end": 90, "easingType": 1}],
          "alphaEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 255, "end": 0, "easingType": 1}],
          "speedEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 9, "end": 4.5}]
        }],
        "notes": [
          {"type": 1, "startTime": [0, 1, 2], "positionX": 75.9375, "above": 1,
           "speed": 2.0, "alpha": 128, "size": 1.5, "yOffset": 5}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    CHECK(result.chart.formatVersion == 200);
    CHECK_STR(result.chart.formatLabel, "RPE v2.0");
    const Chart& c = result.chart;
    const JudgeLine& line = c.lines[0];
    CHECK_NEAR(line.stateAt(0.0).x, 0.5, 1e-9);
    CHECK_NEAR(line.stateAt(0.0).y, 0.5, 1e-9);
    CHECK_NEAR(line.stateAt(0.0).rotation, 90.0, 1e-9);
    CHECK_NEAR(line.stateAt(0.0).alpha, 1.0, 1e-9);
    CHECK_NEAR(line.stateAt(0.25).y, 0.0, 1e-9);
    CHECK_NEAR(line.stateAt(0.25).alpha, 0.5, 1e-9);
    CHECK_NEAR(line.stateAt(0.5).y, -0.5, 1e-9);
    CHECK_NEAR(line.stateAt(0.5).alpha, 0.0, 1e-9);

    CHECK(c.notes.size() == 1);
    const Note& n = c.notes[0];
    CHECK_NEAR(n.time, 0.25, 1e-9); // beat 0.5 at 120 BPM
    CHECK_NEAR(n.positionX, 1.0, 1e-9);
    CHECK_NEAR(n.speed, 2.0, 1e-9);
    CHECK_NEAR(n.alpha, 128.0 / 255.0, 1e-9);
    CHECK_NEAR(n.size, 1.5, 1e-9);
    CHECK_NEAR(n.yOffset, 5.0, 1e-9);
    // speed(t) = 2 - 2t over 0..0.5 s; integral 0..0.25 = 2*0.25 - 0.25^2 = 0.4375.
    CHECK_NEAR(n.floorPosition, 0.4375, 1e-9);
    CHECK_NEAR(line.floorAt(0.25), 0.4375, 1e-9);
    CHECK_NEAR(line.floorAt(0.5), 0.75, 1e-9);

    // RPE < 200: note positionX 75.375 -> 1.0; RPEVersion may also be a string
    // like "1.6.0"; alpha defaults to 1.0 and alpha 0 is fully hidden.
    const ChartLoadResult old = parseChartText(R"JSON({
      "META": {"RPEVersion": "1.6.0", "offset": 0},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"notes": [
        {"type": 1, "startTime": [0, 0, 1], "positionX": 75.375, "above": 1},
        {"type": 1, "startTime": [0, 0, 1], "positionX": 670, "above": 1, "alpha": 0}
      ]}]
    })JSON");
    CHECK(old.ok);
    CHECK(old.chart.formatVersion == 160);
    CHECK_STR(old.chart.formatLabel, "RPE v1.6");
    CHECK(old.chart.notes.size() == 2);
    CHECK_NEAR(old.chart.notes[0].positionX, 1.0, 1e-9);
    CHECK_NEAR(old.chart.notes[0].alpha, 1.0, 1e-9);
    CHECK_NEAR(old.chart.notes[1].positionX, 670.0 / 75.375, 1e-9);
    CHECK_NEAR(old.chart.notes[1].alpha, 0.0, 1e-12);

    // RPE 2.0 horizontal unit for the upper range: 675 -> 675/75.9375.
    const ChartLoadResult wide = parseChartText(R"JSON({
      "META": {"RPEVersion": "2.0.0"},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"notes": [{"type": 1, "startTime": [0, 0, 1], "positionX": 675, "above": 1}]}]
    })JSON");
    CHECK(wide.ok);
    CHECK(wide.chart.formatVersion == 200);
    CHECK_STR(wide.chart.formatLabel, "RPE v2.0");
    CHECK_NEAR(wide.chart.notes[0].positionX, 675.0 / 75.9375, 1e-9);

    // RPEVersion 170 -> "RPE v1.7".
    const ChartLoadResult v170 = parseChartText(R"JSON({
      "META": {"RPEVersion": 170},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{"notes": [{"type": 1, "startTime": [0, 0, 1], "above": 1}]}]
    })JSON");
    CHECK(v170.ok);
    CHECK(v170.chart.formatVersion == 170);
    CHECK_STR(v170.chart.formatLabel, "RPE v1.7");

    // RPE offset is in milliseconds and shifts notes and events.
    const ChartLoadResult offset = parseChartText(R"JSON({
      "META": {"RPEVersion": 160, "offset": 250},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "eventLayers": [{"moveXEvents": [
          {"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 0, "end": 0, "easingType": 1}
        ]}],
        "notes": [{"type": 1, "startTime": [0, 0, 1], "above": 1}]
      }]
    })JSON");
    CHECK(offset.ok);
    CHECK_NEAR(offset.chart.offset, 0.25, 1e-12);
    CHECK_NEAR(offset.chart.notes[0].time, 0.25, 1e-9);
    // contentEnd is note content: the note ends at 0.25 s (the event runs to
    // 0.75 s but events do not extend playable content).
    CHECK_NEAR(offset.chart.contentEnd, 0.25, 1e-9);
}

void testSignedAlpha() {
    // RPE alpha is authored in -255..255: 0..255 only fades the judge line
    // (its notes keep rendering), a negative value hides the judge line AND
    // every note on it. `alpha` stays the plain 0..1 line opacity; `rawAlpha`
    // keeps the sign so renderers can tell the two cases apart.
    const char* chart = R"JSON({
      "META": {"RPEVersion": 170, "offset": 0},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "eventLayers": [{
          "alphaEvents": [
            {"startTime": [0, 0, 1], "endTime": [0, 2, 1], "start": 255, "end": -255, "easingType": 1},
            {"startTime": [0, 2, 1], "endTime": [4, 0, 1], "start": -255, "end": 255, "easingType": 1}
          ]
        }],
        "notes": [
          {"type": 1, "startTime": [0, 0, 1], "positionX": 450, "above": 1},
          {"type": 1, "startTime": [0, 1, 1], "positionX": 450, "above": 1},
          {"type": 1, "startTime": [0, 2, 1], "positionX": 450, "above": 1},
          {"type": 1, "startTime": [0, 3, 1], "positionX": 450, "above": 1},
          {"type": 1, "startTime": [0, 4, 1], "positionX": 450, "above": 1}
        ]
      }]
    })JSON";
    const ChartLoadResult result = parseChartText(chart);
    CHECK(result.ok);
    const Chart& c = result.chart;
    CHECK(c.notes.size() == 5);
    const JudgeLine& line = c.lines[0];

    // 0..1 s: 255 -> -255 (raw 1 -> -1); 1..2 s: -255 -> 255 (raw -1 -> 1).
    LineState s = line.stateAt(0.0); // raw 1: normal
    CHECK_NEAR(s.alpha, 1.0, 1e-9);
    CHECK_NEAR(s.rawAlpha, 1.0, 1e-9);
    s = line.stateAt(0.5); // raw 0: faded out, notes still shown
    CHECK_NEAR(s.alpha, 0.0, 1e-9);
    CHECK_NEAR(s.rawAlpha, 0.0, 1e-9);
    s = line.stateAt(0.75); // raw -0.5: negative => hide line and notes
    CHECK_NEAR(s.alpha, 0.0, 1e-9);
    CHECK_NEAR(s.rawAlpha, -0.5, 1e-9);
    s = line.stateAt(1.0); // raw -1
    CHECK_NEAR(s.alpha, 0.0, 1e-9);
    CHECK_NEAR(s.rawAlpha, -1.0, 1e-9);
    s = line.stateAt(1.5); // raw 0 again
    CHECK_NEAR(s.rawAlpha, 0.0, 1e-9);
    s = line.stateAt(2.0); // raw 1
    CHECK_NEAR(s.alpha, 1.0, 1e-9);
    CHECK_NEAR(s.rawAlpha, 1.0, 1e-9);

    // NoteGeometry carries the "hidden by the line" flag to the renderer:
    // note 1 at 0.5 s (raw 0) is still drawn; note 2 at 1.0 s (raw -1) is not.
    CHECK(!rb::noteGeometryAt(c, 0, 0.0).lineHidesNote);
    CHECK(!rb::noteGeometryAt(c, 1, 0.5).lineHidesNote);
    CHECK(rb::noteGeometryAt(c, 2, 1.0).lineHidesNote);
    CHECK(rb::noteGeometryAt(c, 3, 1.5).lineHidesNote == false); // raw 0 at 1.5 s
    CHECK(!rb::noteGeometryAt(c, 4, 2.0).lineHidesNote);

    // Hidden notes stay playable: hit testing ignores the visibility flag
    // (Phira judges notes on a hidden line, it only skips drawing them).
    const rb::NoteGeometry hidden = rb::noteGeometryAt(c, 2, 1.0);
    CHECK(rb::hitTestNote(hidden, hidden.headX / rb::kNoteStageAspect, hidden.headY, false));

    // Official charts use 0..1 alpha; values exported as 0..255 are rescaled.
    // A negative value there is likewise kept (hidden line + notes), and
    // 100..255 inputs still map onto 0..1 magnitudes.
    const ChartLoadResult official = parseChartText(R"JSON({
      "formatVersion": 1,
      "offset": 0,
      "judgeLineList": [{
        "bpm": 120,
        "judgeLineMoveEvents": [{"startTime": 0, "endTime": 1, "start": 0, "end": 0}],
        "judgeLineAlphaEvents": [
          {"startTime": 0, "endTime": 64, "start": -0.25, "end": -0.25},
          {"startTime": 64, "endTime": 128, "start": 1, "end": 1}
        ],
        "notes": [{"type": 1, "time": 32, "positionX": 0, "above": 1}]
      }]
    })JSON");
    CHECK(official.ok);
    const LineState hiddenLine = official.chart.lines[0].stateAt(0.5);
    CHECK_NEAR(hiddenLine.alpha, 0.0, 1e-9);
    CHECK_NEAR(hiddenLine.rawAlpha, -0.25, 1e-9);
    CHECK(hiddenLine.rawAlpha < 0.0);
    CHECK(rb::noteGeometryAt(official.chart, 0, 0.5).lineHidesNote);
    const LineState visibleLine = official.chart.lines[0].stateAt(1.5);
    CHECK_NEAR(visibleLine.alpha, 1.0, 1e-9);
    CHECK_NEAR(visibleLine.rawAlpha, 1.0, 1e-9);
}

void testRpeLayersAndFallbacks() {
    // Each track takes the first non-empty layer; a track missing from all
    // layers falls back to judge-line-level arrays.
    const ChartLoadResult layers = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "eventLayers": [
          {"moveXEvents": [],
           "moveYEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 450, "end": 450, "easingType": 1}]},
          {"moveXEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 675, "end": 675, "easingType": 1}]},
          {"moveXEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": -675, "end": -675, "easingType": 1}]}
        ],
        "rotateEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 45, "end": 45, "easingType": 1}]
      }]
    })JSON");
    CHECK(layers.ok);
    CHECK(layers.chart.lines.size() == 1);
    const LineState s = layers.chart.lines[0].stateAt(0.25);
    CHECK_NEAR(s.x, 0.5, 1e-9);         // layer 1 (layer 2 ignored)
    CHECK_NEAR(s.y, 0.5, 1e-9);         // layer 0
    CHECK_NEAR(s.rotation, 45.0, 1e-9); // line-level fallback
    CHECK_NEAR(layers.chart.contentEnd, 0.5, 1e-9);

    // No eventLayers at all: all tracks come from the judge-line-level fields.
    const ChartLoadResult flat = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "moveXEvents": [{"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": -675, "end": 675, "easingType": 1}],
        "moveYEvents": [{"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 450, "end": 450, "easingType": 1}],
        "rotateEvents": [{"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 0, "end": 90, "easingType": 1}],
        "alphaEvents": [{"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 255, "end": 0, "easingType": 1}],
        "speedEvents": [{"startTime": [0, 0, 1], "endTime": [2, 0, 1], "start": 9, "end": 9}],
        "notes": [{"type": 1, "startTime": [1, 0, 1], "above": 1}]
      }]
    })JSON");
    CHECK(flat.ok);
    CHECK_NEAR(flat.chart.lines[0].stateAt(0.5).x, 0.0, 1e-9); // midpoint of -0.5..0.5
    CHECK_NEAR(flat.chart.lines[0].stateAt(0.5).y, 0.5, 1e-9);
    CHECK_NEAR(flat.chart.lines[0].stateAt(0.5).rotation, 45.0, 1e-9);
    CHECK_NEAR(flat.chart.lines[0].stateAt(0.5).alpha, 0.5, 1e-9);
    CHECK_NEAR(flat.chart.notes[0].time, 0.5, 1e-9);
    CHECK_NEAR(flat.chart.notes[0].floorPosition, 1.0, 1e-9); // speed 2x over 0.5 s
    CHECK_NEAR(flat.chart.contentEnd, 0.5, 1e-9); // note content (events run to 1.0 s)

    // null layers / non-object entries are skipped safely.
    const ChartLoadResult nulls = parseChartText(R"JSON({
      "META": {"RPEVersion": 160},
      "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
      "judgeLineList": [{
        "eventLayers": [null, "junk", {"moveXEvents": [{"startTime": [0, 0, 1], "endTime": [1, 0, 1], "start": 675, "end": 675, "easingType": 1}]}],
        "notes": [{"type": 1, "startTime": [0, 0, 1], "above": 1}]
      }]
    })JSON");
    CHECK(nulls.ok);
    CHECK_NEAR(nulls.chart.lines[0].stateAt(0.25).x, 0.5, 1e-9);
    CHECK(nulls.chart.notes.size() == 1);
}

void testRpeEdgesAndInvalid() {
    // Invalid / missing judgeLineList / empty judgeLineList.
    {
        const ChartLoadResult r = parseChartText(R"JSON({"META":{"RPEVersion":160},"BPMList":[{"bpm":120,"startTime":[0,0,1]}],"judgeLineList":[]})JSON");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    {
        const ChartLoadResult r = parseChartText(R"JSON({"META":{"RPEVersion":160},"BPMList":[{"bpm":120,"startTime":[0,0,1]}]})JSON");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    {
        const ChartLoadResult r = parseChartText(R"JSON({"META":{"RPEVersion":160}})JSON");
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    // Invalid BPM entries fall back to 120 BPM.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160},
          "BPMList": [{"bpm": 0, "startTime": [0, 0, 1]}, {"bpm": -5, "startTime": [1, 0, 1]}],
          "judgeLineList": [{"notes": [{"type": 1, "startTime": 2, "above": 1}]}]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 1);
        CHECK_NEAR(r.chart.notes[0].time, 1.0, 1e-9);
    }
    // Missing BPMList -> default 120 BPM.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160},
          "judgeLineList": [{"notes": [{"type": 1, "startTime": 1, "above": 1}]}]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 1);
        CHECK_NEAR(r.chart.notes[0].time, 0.5, 1e-9);
    }
    // Unknown note type is skipped, not fatal.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160},
          "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
          "judgeLineList": [{"notes": [{"type": 9, "startTime": 0, "above": 1}, {"type": 1, "startTime": 1, "above": 1}]}]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 1);
        CHECK(r.chart.totalNotes == 1);
    }
    // Hold without endTime uses holdTime (in beats); a tiny/negative tail or a
    // missing tail degrades to Drag.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160},
          "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
          "judgeLineList": [{"notes": [
            {"type": 2, "startTime": [0, 0, 1], "holdTime": [1, 0, 1], "above": 1},
            {"type": 2, "startTime": [2, 0, 1], "above": 1},
            {"type": 2, "startTime": [3, 0, 1], "endTime": [1, 0, 1], "above": 1}
          ]}]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 3);
        CHECK(r.chart.notes[0].type == NoteType::Hold);
        CHECK_NEAR(r.chart.notes[0].holdTime, 0.5, 1e-9);
        CHECK(r.chart.notes[1].type == NoteType::Drag);
        CHECK_NEAR(r.chart.notes[1].holdTime, 0.0, 1e-12);
        CHECK(r.chart.notes[2].type == NoteType::Drag);
    }
    // Numeric level + non-finite note fields.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160, "offset": "nan", "level": 15},
          "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
          "judgeLineList": [{"notes": [
            {"type": 1, "startTime": "nan", "positionX": "nan", "speed": "nan", "alpha": "nan", "yOffset": "inf"}
          ]}]
        })JSON");
        CHECK(r.ok);
        CHECK_NEAR(r.chart.offset, 0.0, 1e-12);
        CHECK_STR(r.chart.meta.level, "15");
        CHECK_NEAR(r.chart.meta.difficulty, 15.0, 1e-9);
        CHECK(r.chart.meta.hasDifficulty);
        CHECK(r.chart.notes.size() == 1);
        const Note& n = r.chart.notes[0];
        CHECK(std::isfinite(n.time));
        CHECK_NEAR(n.time, 0.0, 1e-12);
        CHECK_NEAR(n.positionX, 0.0, 1e-12);
        CHECK_NEAR(n.speed, 1.0, 1e-12);
        CHECK_NEAR(n.alpha, 1.0, 1e-12);
        CHECK_NEAR(n.yOffset, 0.0, 1e-12);
    }
    // Hold with a huge endTime is clamped and finite; RPE infinite speed end
    // (1e9 beats) does not blow up contentEnd.
    {
        const ChartLoadResult r = parseChartText(R"JSON({
          "META": {"RPEVersion": 160},
          "BPMList": [{"bpm": 120, "startTime": [0, 0, 1]}],
          "judgeLineList": [{
            "eventLayers": [{"speedEvents": [{"startTime": [0, 0, 1], "endTime": [1000000000, 0, 1], "start": 9, "end": 9}]}],
            "notes": [
              {"type": 2, "startTime": [0, 0, 1], "endTime": [100000000, 0, 1], "above": 1},
              {"type": 1, "startTime": [1, 0, 1], "above": 1}
            ]
          }]
        })JSON");
        CHECK(r.ok);
        CHECK(r.chart.notes.size() == 2);
        CHECK(std::isfinite(r.chart.notes[0].holdTime));
        CHECK_MSG(r.chart.notes[0].holdTime <= 1000000.0 + 1e-6, r.chart.notes[0].holdTime);
        CHECK_NEAR(r.chart.notes[1].floorPosition, 1.0, 1e-9); // 2x * 0.5 s
        CHECK_MSG(r.chart.contentEnd < 1000000.0 + 1.0, r.chart.contentEnd);
    }
}

// ---------------------------------------------------------------------------
// info.txt / info.yml, metadata helpers
// ---------------------------------------------------------------------------

void testInfoParsing() {
    // info.txt: BOM, comments (full line + inline), quotes, Chinese keys,
    // full-width colon, key = value fallback, ignored unknown keys.
    const std::string infoTxt = std::string("\xEF\xBB\xBF") +
        "# comment line\r\n" +
        "曲名： \"星尘 旅行\"   # inline comment\r\n" +
        "曲师: 张三\r\n" +
        "谱师：李四\r\n" +
        "难度: IN Lv.15\r\n" +
        "定数: 15.4\r\n" +
        "Audio: \"audio/song.ogg\"\r\n" +
        "Image: 'cover.png'\r\n" +
        "Chart: mychart.json\r\n" +
        "Song: 被忽略的歌曲名\r\n" + // audio hint already set from Audio, title already set
        "Illustrator = 王五\r\n" +
        "UnknownKey: whatever\r\n" +
        "Chart:\r\n";
    const ChartMetadata meta = parseInfoText(infoTxt);
    CHECK_STR(meta.title, "星尘 旅行");
    CHECK_STR(meta.artist, "张三");
    CHECK_STR(meta.charter, "李四");
    CHECK_STR(meta.illustrator, "王五");
    CHECK_STR(meta.level, "IN Lv.15");
    CHECK(meta.hasDifficulty);
    CHECK_NEAR(meta.difficulty, 15.4, 1e-9);
    CHECK_STR(meta.audioHint, "audio/song.ogg");
    CHECK_STR(meta.imageHint, "cover.png");
    CHECK_STR(meta.chartHint, "mychart.json");

    // info.yml: document markers, quoted colon, comments, aliases, song/music
    // disambiguation, Chinese key, single-quoted value.
    const char* infoYml = R"YAML(---
# chart metadata
name: "My: Song"  # trailing comment
composer: 'Artist Name'
illustrator: 画师甲
designer: 谱师乙
charter: 谱师丙
level: Hard 10
difficulty: 12.5
music: song.ogg
song: Not A File
image: cover.png
chart: chart.json
name: second name should not override
)YAML";
    const ChartMetadata yml = parseInfoText(infoYml);
    CHECK_STR(yml.title, "My: Song");
    CHECK_STR(yml.artist, "Artist Name");
    CHECK_STR(yml.illustrator, "画师甲");
    CHECK_STR(yml.charter, "谱师丙"); // explicit charter wins over designer
    CHECK_STR(yml.level, "Hard 10");
    CHECK(yml.hasDifficulty);
    CHECK_NEAR(yml.difficulty, 12.5, 1e-9);
    CHECK_STR(yml.audioHint, "song.ogg");
    CHECK_STR(yml.imageHint, "cover.png");
    CHECK_STR(yml.chartHint, "chart.json");

    // '#' glued to a word is not a comment; a quoted '#' is preserved.
    {
        const ChartMetadata m = parseInfoText("name: C# Song\n");
        CHECK_STR(m.title, "C# Song");
    }
    {
        const ChartMetadata m = parseInfoText("name: \"Song # not a comment\"\n");
        CHECK_STR(m.title, "Song # not a comment");
    }
    {
        const ChartMetadata m = parseInfoText("name: Song # comment\n");
        CHECK_STR(m.title, "Song");
    }
    // "Song: x.ogg" is an audio hint; "Song: A Title" is a title.
    {
        const ChartMetadata m = parseInfoText("Song: track.ogg\n");
        CHECK_STR(m.audioHint, "track.ogg");
        CHECK(m.title.empty());
    }
    {
        const ChartMetadata m = parseInfoText("Song: A Title\n");
        CHECK_STR(m.title, "A Title");
        CHECK(m.audioHint.empty());
    }
    // "illustration" is a picture when it looks like one, otherwise the illustrator.
    {
        const ChartMetadata m = parseInfoText("illustration: bg.png\n");
        CHECK_STR(m.imageHint, "bg.png");
        CHECK(m.illustrator.empty());
    }
    {
        const ChartMetadata m = parseInfoText("illustration: 画师小张\n");
        CHECK_STR(m.illustrator, "画师小张");
        CHECK(m.imageHint.empty());
    }
    // Empty / garbage input is harmless.
    {
        const ChartMetadata m = parseInfoText("");
        CHECK(m.empty());
        const ChartMetadata m2 = parseInfoText("\xEF\xBB\xBF###\nno colon here\n: value\nkey:\n");
        CHECK(m2.empty());
    }
}

void testMetadataMergeAndLevel() {
    double difficulty = -1.0;
    CHECK(parseLevelText("IN Lv.15", difficulty));
    CHECK_NEAR(difficulty, 15.0, 1e-9);
    CHECK(parseLevelText("15.4", difficulty));
    CHECK_NEAR(difficulty, 15.4, 1e-9);
    CHECK(parseLevelText("Hard 10", difficulty));
    CHECK_NEAR(difficulty, 10.0, 1e-9);
    CHECK(parseLevelText("AT Lv.16", difficulty));
    CHECK_NEAR(difficulty, 16.0, 1e-9);
    CHECK(parseLevelText("Lv.12.5", difficulty));
    CHECK_NEAR(difficulty, 12.5, 1e-9);
    CHECK(!parseLevelText("no number here", difficulty));
    CHECK_STR(noteTypeName(NoteType::Tap), "Tap");
    CHECK_STR(noteTypeName(NoteType::Drag), "Drag");
    CHECK_STR(noteTypeName(NoteType::Hold), "Hold");
    CHECK_STR(noteTypeName(NoteType::Flick), "Flick");

    ChartMetadata dest;
    dest.title = "Chart Title";
    dest.artist = "Chart Artist";
    dest.hasDifficulty = true;
    dest.difficulty = 14.0;
    dest.chartHint = "chart.json";
    ChartMetadata source;
    source.title = "Info Title";
    source.artist = "Info Artist";
    source.illustrator = "Info Ill";
    source.charter = "Info Charter";
    source.level = "IN Lv.16";
    source.difficulty = 16.0;
    source.hasDifficulty = true;
    source.audioHint = "a.ogg";
    source.imageHint = "c.png";
    source.chartHint = "other.json";
    mergeMissingMetadata(dest, source);
    CHECK_STR(dest.title, "Chart Title"); // existing valid fields win
    CHECK_STR(dest.artist, "Chart Artist");
    CHECK_STR(dest.illustrator, "Info Ill"); // missing fields are filled
    CHECK_STR(dest.charter, "Info Charter");
    CHECK_STR(dest.level, "IN Lv.16");
    CHECK(dest.hasDifficulty);
    CHECK_NEAR(dest.difficulty, 14.0, 1e-9); // existing difficulty wins
    CHECK_STR(dest.audioHint, "a.ogg");
    CHECK_STR(dest.imageHint, "c.png");
    CHECK_STR(dest.chartHint, "chart.json");

    ChartMetadata empty;
    mergeMissingMetadata(empty, source);
    CHECK_STR(empty.title, "Info Title");
    CHECK_STR(empty.artist, "Info Artist");
    CHECK_STR(empty.illustrator, "Info Ill");
    CHECK_STR(empty.charter, "Info Charter");
    CHECK_STR(empty.level, "IN Lv.16");
    CHECK_NEAR(empty.difficulty, 16.0, 1e-9);
    CHECK(empty.hasDifficulty);
}

// ---------------------------------------------------------------------------
// ChartLibrary: scanning
// ---------------------------------------------------------------------------

void testLibraryScan() {
    const fs::path root = gTempRoot / "scan";
    const fs::path user = root / "user";
    const fs::path bundled = root / "bundled";
    makeDir(user);
    makeDir(bundled);

    // good1: chart metadata wins over info; info fills the rest; WAV audio
    // (1.0 s) and PNG cover present.
    {
        const fs::path dir = user / "good1";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("Chart Title", "Chart Artist", 1));
        writeFile(dir / "info.txt",
            "Name: Info Title\nComposer: Info Artist\nIllustrator: Info Ill\nCharter: Info Charter\nLevel: IN Lv.14\n");
        writeFile(dir / "audio.wav", makeWav(1.0));
        writeFile(dir / "cover.png", "not-a-real-png");
    }
    // good2: no chart metadata; info provides title/artist/charter/level; no
    // audio and no image (still a valid, listed entry).
    {
        const fs::path dir = user / "good2";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("", "", 1));
        writeFile(dir / "info.txt", "Name: Info Only Title\nComposer: Composer2\nCharter: Charter2\nLevel: 12\n");
    }
    // good3: Chinese folder name as title fallback; dummy audio.ogg/cover.gif.
    {
        const fs::path dir = user / "无名曲";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("", "", 1));
        writeFile(dir / "audio.ogg", "OggS-not-really");
        writeFile(dir / "cover.gif", "GIF89a");
    }
    // chartPriority: info's Chart hint picks alt.json; extra.json is ignored
    // even though it is a valid chart; chart.json is not used.
    {
        const fs::path dir = user / "chartPriority";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("Main Title", "", 1));
        writeFile(dir / "alt.json", simpleChart("Alt Title", "", 2));
        writeFile(dir / "extra.json", simpleChart("Extra Title", "", 3));
        writeFile(dir / "info.txt", "Chart: alt.json\nName: Info Title\n");
    }
    // chartFallback: no hint, no chart.json; broken.json comes first but is
    // not parseable, so zzz.json is selected.
    {
        const fs::path dir = user / "chartFallback";
        makeDir(dir);
        writeFile(dir / "broken.json", "{ not json at all");
        writeFile(dir / "zzz.json", simpleChart("Fallback Title", "", 2));
        writeFile(dir / "info.txt", "Name: Info Fallback\n");
    }
    // noNotes: valid chart with zero notes, events only.
    {
        const fs::path dir = user / "noNotes";
        makeDir(dir);
        writeFile(dir / "chart.json", R"JSON({"formatVersion":3,"judgeLineList":[{"bpm":120,
            "judgeLineMoveEvents":[{"startTime":0,"endTime":64,"start":0.5,"end":0.5,"start2":0.5,"end2":0.5}]}]})JSON");
    }
    // brokenDir: bad JSON -> skipped + reported in scanIssues().
    {
        const fs::path dir = user / "brokenDir";
        makeDir(dir);
        writeFile(dir / "chart.json", "{ definitely broken");
        writeFile(dir / "info.txt", "Name: Broken\n");
    }
    // infoOnly: looks like a package but has no chart -> skipped + reported.
    {
        const fs::path dir = user / "infoOnly";
        makeDir(dir);
        writeFile(dir / "info.txt", "Name: No Chart At All\n");
    }
    // Hidden dirs / .importing / __MACOSX / non-package folder are ignored.
    {
        makeDir(user / ".hidden");
        writeFile(user / ".hidden" / "chart.json", simpleChart("Hidden Song"));
        makeDir(user / ".importing-abc");
        writeFile(user / ".importing-abc" / "chart.json", simpleChart("Importing Song"));
        makeDir(user / "__MACOSX");
        writeFile(user / "__MACOSX" / "chart.json", simpleChart("Mac Song"));
        makeDir(user / "notachart");
        writeFile(user / "notachart" / "readme.txt", "nothing here");
    }
    // Nested package: user/collection/song.
    {
        makeDir(user / "collection" / "nested");
        writeFile(user / "collection" / "nested" / "chart.json", simpleChart("Nested Title", "", 1));
    }
    // Bundled read-only package with WAV audio (2.0 s).
    {
        const fs::path dir = bundled / "b1";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("Bundled One", "", 1));
        writeFile(dir / "audio.wav", makeWav(2.0));
    }

    ChartLibrary library(user, bundled);
    CHECK(library.userChartsDir() == user);
    CHECK(library.bundledChartsDir() == bundled);

    // Expected user entries (sorted by id), then the bundled entry.
    const std::vector<std::string> expectedUser = {
        "user:chartFallback", "user:chartPriority", "user:collection/nested", "user:good1",
        "user:good2", "user:noNotes", "user:无名曲"};
    const std::size_t expectedTotal = expectedUser.size() + 1;
    CHECK_MSG(library.entries().size() == expectedTotal,
        "entries=" << library.entries().size() << " expected=" << expectedTotal);
    for (std::size_t i = 0; i < expectedUser.size() && i < library.entries().size(); ++i)
        CHECK_STR(library.entries()[i].id, expectedUser[i]);
    CHECK(!library.entries().empty());
    if (!library.entries().empty()) CHECK_STR(library.entries().back().id, "bundled:b1");

    // All listed entries are valid; readOnly marks the bundled one.
    for (const auto& entry : library.entries()) {
        CHECK(entry.valid);
        CHECK(entry.error.empty());
        CHECK(fs::is_regular_file(entry.chartPath));
        CHECK(entry.readOnly == (entry.id.rfind("bundled:", 0) == 0));
    }

    // ---- good1 -----------------------------------------------------------
    if (const LibraryEntry* e = findEntry(library, "user:good1")) {
        CHECK(e->directory == user / "good1");
        CHECK(e->chartPath == user / "good1" / "chart.json");
        CHECK(e->audioPath == user / "good1" / "audio.wav");
        CHECK(e->imagePath == user / "good1" / "cover.png");
        CHECK_STR(e->meta.title, "Chart Title");     // chart root beats info
        CHECK_STR(e->meta.artist, "Chart Artist");
        CHECK_STR(e->meta.illustrator, "Info Ill");  // filled from info
        CHECK_STR(e->meta.charter, "Info Charter");
        CHECK_STR(e->meta.level, "IN Lv.14");
        CHECK(e->meta.hasDifficulty);
        CHECK_NEAR(e->meta.difficulty, 14.0, 1e-9);
        CHECK_STR(e->formatLabel, "Phigros v3");
        CHECK(e->totalNotes == 1);
        CHECK(e->fakeNotes == 0);
        CHECK(e->totalJudgements == 1);
        CHECK(e->audioDurationKnown);
        CHECK_NEAR(e->duration, 1.0, 1e-6);
        CHECK(!e->readOnly);
    } else {
        CHECK_MSG(false, "user:good1 missing");
    }

    // ---- good2: missing audio/image are fine; duration falls back to chart --
    if (const LibraryEntry* e = findEntry(library, "user:good2")) {
        CHECK(e->audioPath.empty());
        CHECK(e->imagePath.empty());
        CHECK_STR(e->meta.title, "Info Only Title");
        CHECK_STR(e->meta.artist, "Composer2");
        CHECK_STR(e->meta.charter, "Charter2");
        CHECK_STR(e->meta.level, "12");
        CHECK(e->meta.hasDifficulty);
        CHECK_NEAR(e->meta.difficulty, 12.0, 1e-9);
        CHECK(e->totalNotes == 1);
        CHECK(!e->audioDurationKnown);
        CHECK_NEAR(e->duration, 0.5, 1e-9); // chart content end (one tap at 0.5 s)
        CHECK(e->valid);
    } else {
        CHECK_MSG(false, "user:good2 missing");
    }

    // ---- good3: UTF-8 folder name, .gif recorded, unreadable audio gives chart length
    if (const LibraryEntry* e = findEntry(library, "user:无名曲")) {
        CHECK(e->directory == user / "无名曲");
        CHECK_STR(e->meta.title, "无名曲");
        CHECK_STR(e->formatLabel, "Phigros v3");
        CHECK(e->audioPath == user / "无名曲" / "audio.ogg");
        CHECK(e->imagePath == user / "无名曲" / "cover.gif");
        CHECK(!e->audioDurationKnown);
        CHECK_NEAR(e->duration, 0.5, 1e-9);
        CHECK(e->totalNotes == 1);
    } else {
        CHECK_MSG(false, "user:无名曲 missing");
    }

    // ---- chartPriority: info chart hint wins; extra.json ignored ----------
    if (const LibraryEntry* e = findEntry(library, "user:chartPriority")) {
        CHECK(e->chartPath == user / "chartPriority" / "alt.json");
        CHECK_STR(e->meta.title, "Alt Title");
        CHECK(e->totalNotes == 2);
    } else {
        CHECK_MSG(false, "user:chartPriority missing");
    }

    // ---- chartFallback: first parseable JSON wins --------------------------
    if (const LibraryEntry* e = findEntry(library, "user:chartFallback")) {
        CHECK(e->chartPath == user / "chartFallback" / "zzz.json");
        CHECK_STR(e->meta.title, "Fallback Title");
        CHECK(e->totalNotes == 2);
        CHECK(e->meta.artist.empty());
    } else {
        CHECK_MSG(false, "user:chartFallback missing");
    }

    // ---- noNotes: zero-note chart is still listed --------------------------
    if (const LibraryEntry* e = findEntry(library, "user:noNotes")) {
        CHECK(e->totalNotes == 0);
        CHECK(e->fakeNotes == 0);
        CHECK(e->totalJudgements == 0);
        CHECK_STR(e->meta.title, "noNotes");
        CHECK_NEAR(e->duration, 1.0, 1e-9); // event end 1.0 s, no audio
        CHECK(!e->audioDurationKnown);
    } else {
        CHECK_MSG(false, "user:noNotes missing");
    }

    // ---- nested package ----------------------------------------------------
    if (const LibraryEntry* e = findEntry(library, "user:collection/nested")) {
        CHECK(e->directory == user / "collection" / "nested");
        CHECK_STR(e->meta.title, "Nested Title");
    } else {
        CHECK_MSG(false, "user:collection/nested missing");
    }

    // ---- bundled -----------------------------------------------------------
    if (const LibraryEntry* e = findEntry(library, "bundled:b1")) {
        CHECK(e->readOnly);
        CHECK(e->directory == bundled / "b1");
        CHECK(e->audioPath == bundled / "b1" / "audio.wav");
        CHECK(e->audioDurationKnown);
        CHECK_NEAR(e->duration, 2.0, 1e-6);
        CHECK_STR(e->meta.title, "Bundled One");
        CHECK_STR(e->formatLabel, "Phigros v3");
        CHECK(e->totalNotes == 1);
    } else {
        CHECK_MSG(false, "bundled:b1 missing");
    }

    // ---- skipped packages are reported, never fatal ------------------------
    CHECK(library.scanIssues().size() == 2);
    bool sawBroken = false;
    bool sawInfoOnly = false;
    for (const auto& issue : library.scanIssues()) {
        CHECK(!issue.error.empty());
        if (issue.directory == user / "brokenDir") sawBroken = true;
        if (issue.directory == user / "infoOnly") sawInfoOnly = true;
    }
    CHECK(sawBroken);
    CHECK(sawInfoOnly);

    // rescan is stable (same ids/order), including after adding a new package.
    const std::size_t before = library.entries().size();
    library.rescan();
    CHECK(library.entries().size() == before);
    for (std::size_t i = 0; i < expectedUser.size() && i < library.entries().size(); ++i)
        CHECK_STR(library.entries()[i].id, expectedUser[i]);

    // ---- loadChart ---------------------------------------------------------
    if (const LibraryEntry* good1 = findEntry(library, "user:good1")) {
        const ChartLoadResult loaded = library.loadChart(*good1);
        CHECK(loaded.ok);
        CHECK_MSG(loaded.error.empty(), loaded.error);
        CHECK_STR(loaded.chart.meta.title, "Chart Title");
        CHECK(loaded.chart.totalNotes == good1->totalNotes);
        CHECK(loaded.chart.notes.size() == 1);
        CHECK_NEAR(loaded.chart.notes[0].time, 0.5, 1e-9);
    } else {
        CHECK_MSG(false, "user:good1 missing for loadChart");
    }
    if (const LibraryEntry* bundledEntry = findEntry(library, "bundled:b1")) {
        const ChartLoadResult loaded = library.loadChart(*bundledEntry);
        CHECK(loaded.ok);
        CHECK_STR(loaded.chart.meta.title, "Bundled One");
    }
    // Invalid / broken entries: readable errors, no crash.
    {
        LibraryEntry noChart;
        noChart.id = "user:none";
        noChart.valid = true;
        const ChartLoadResult r = library.loadChart(noChart);
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    {
        LibraryEntry invalid;
        invalid.chartPath = user / "good1" / "chart.json";
        invalid.valid = false;
        invalid.error = "test reason";
        const ChartLoadResult r = library.loadChart(invalid);
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
    {
        LibraryEntry missing;
        missing.chartPath = user / "good1" / "does-not-exist.json";
        missing.valid = true;
        const ChartLoadResult r = library.loadChart(missing);
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }

    // ---- bundled dir as a single package, and user == bundled --------------
    {
        ChartLibrary single(user / "good1", bundled / "b1");
        CHECK(single.entries().size() == 2);
        bool sawUserRoot = false;
        bool sawBundledRoot = false;
        for (const auto& entry : single.entries()) {
            if (entry.id == "user:good1") {
                sawUserRoot = true;
                CHECK(!entry.readOnly);
                CHECK(entry.directory == user / "good1");
            }
            if (entry.id == "bundled:b1") {
                sawBundledRoot = true;
                CHECK(entry.readOnly);
                CHECK(entry.directory == bundled / "b1");
            }
        }
        CHECK(sawUserRoot);
        CHECK(sawBundledRoot);
    }
    {
        ChartLibrary same(user, user);
        CHECK(same.entries().size() == expectedUser.size());
        for (const auto& entry : same.entries()) {
            CHECK(!entry.readOnly);
            CHECK(entry.id.rfind("bundled:", 0) != 0);
        }
    }
    // Missing library directories simply scan as empty.
    {
        ChartLibrary none(root / "nope-user", root / "nope-bundled");
        CHECK(none.entries().empty());
        CHECK(none.scanIssues().empty());
    }
}

// ---------------------------------------------------------------------------
// ChartLibrary: folder import
// ---------------------------------------------------------------------------

void testLibraryImportFolder() {
    const fs::path root = gTempRoot / "impfolder";
    const fs::path user = root / "user";
    const fs::path src = root / "src";
    makeDir(user);
    makeDir(src);

    // Source package: info metadata, WAV audio (1.5 s), cover.
    {
        const fs::path dir = src / "MySong";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("", "", 1));
        writeFile(dir / "info.txt",
            "Name: Folder Song\nComposer: Folder Artist\nCharter: Folder Charter\nLevel: IN Lv.13\n");
        writeFile(dir / "audio.wav", makeWav(1.5));
        writeFile(dir / "cover.png", "cover-bytes");
    }

    ChartLibrary library(user);
    CHECK(library.entries().empty());

    // ---- basic import ------------------------------------------------------
    {
        const ImportResult result = library.importFolder(src / "MySong");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        CHECK(!result.renamed);
        CHECK_MSG(result.message.find("Folder Song") != std::string::npos, result.message);
        if (result.entry) {
            const LibraryEntry& e = *result.entry;
            CHECK_STR(e.id, "user:MySong");
            CHECK(e.directory == user / "MySong");
            CHECK(e.chartPath == user / "MySong" / "chart.json");
            CHECK(e.audioPath == user / "MySong" / "audio.wav");
            CHECK(e.imagePath == user / "MySong" / "cover.png");
            CHECK_STR(e.meta.title, "Folder Song");
            CHECK_STR(e.meta.artist, "Folder Artist");
            CHECK_STR(e.meta.charter, "Folder Charter");
            CHECK_STR(e.meta.level, "IN Lv.13");
            CHECK(e.meta.hasDifficulty);
            CHECK_NEAR(e.meta.difficulty, 13.0, 1e-9);
            CHECK(e.audioDurationKnown);
            CHECK_NEAR(e.duration, 1.5, 1e-6);
            CHECK(e.totalNotes == 1);
            CHECK(e.valid);
            CHECK(!e.readOnly);
            CHECK(fs::is_regular_file(user / "MySong" / "chart.json"));
            CHECK(fs::is_regular_file(user / "MySong" / "audio.wav"));
            CHECK(fs::is_regular_file(user / "MySong" / "cover.png"));
        }
        CHECK(findEntry(library, "user:MySong") != nullptr);
        CHECK(fs::is_directory(src / "MySong")); // source untouched
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- duplicate folder name: unique directory, never overwrite ----------
    {
        const fs::path dir = src / "MySong2" / "MySong"; // same folder name, different content
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("Second Song", "", 2));
        const ImportResult result = library.importFolder(src / "MySong2" / "MySong");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        CHECK(result.renamed);
        CHECK_MSG(result.message.find("MySong-2") != std::string::npos, result.message);
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:MySong-2");
            CHECK(result.entry->directory == user / "MySong-2");
            CHECK_STR(result.entry->meta.title, "Second Song");
            CHECK(result.entry->totalNotes == 2);
            CHECK_STR(result.entry->formatLabel, "Phigros v3");
        }
        // Original still intact and unchanged.
        const LibraryEntry* first = findEntry(library, "user:MySong");
        CHECK(first != nullptr);
        if (first != nullptr) {
            CHECK_STR(first->meta.title, "Folder Song");
            CHECK(first->totalNotes == 1);
            CHECK_STR(readFile(user / "MySong" / "chart.json"), simpleChart("", "", 1));
        }
        CHECK(findEntry(library, "user:MySong-2") != nullptr);
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- wrapper folder holding exactly one nested package -----------------
    {
        const fs::path inner = src / "Wrapper" / "Inner";
        makeDir(inner);
        writeFile(inner / "chart.json", simpleChart("Inner Song", "", 1));
        writeFile(inner / "audio.wav", makeWav(0.5));
        const ImportResult result = library.importFolder(src / "Wrapper");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:Inner");
            CHECK(result.entry->directory == user / "Inner");
            CHECK(result.entry->chartPath == user / "Inner" / "chart.json");
            CHECK_STR(result.entry->meta.title, "Inner Song");
            CHECK(result.entry->audioPath == user / "Inner" / "audio.wav");
            CHECK(result.entry->audioDurationKnown);
            CHECK_NEAR(result.entry->duration, 0.5, 1e-6);
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- folder with multiple packages is rejected as ambiguous -------------
    {
        makeDir(src / "Multi" / "A");
        writeFile(src / "Multi" / "A" / "chart.json", simpleChart("A Song"));
        makeDir(src / "Multi" / "B");
        writeFile(src / "Multi" / "B" / "chart.json", simpleChart("B Song"));
        const std::size_t before = library.entries().size();
        const ImportResult result = library.importFolder(src / "Multi");
        CHECK(!result.ok);
        CHECK(!result.entry.has_value());
        CHECK_MSG(result.message.find("多个") != std::string::npos, result.message);
        CHECK(library.entries().size() == before);
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- bad package folder: fails cleanly, no leftovers, library untouched -
    {
        makeDir(src / "Bad");
        writeFile(src / "Bad" / "chart.json", "{ this is broken");
        writeFile(src / "Bad" / "info.txt", "Name: Bad Song\n");
        const std::size_t before = library.entries().size();
        const ImportResult result = library.importFolder(src / "Bad");
        CHECK(!result.ok);
        CHECK(!result.entry.has_value());
        CHECK(!result.message.empty());
        CHECK_MSG(result.message.find("导入失败") != std::string::npos, result.message);
        CHECK(library.entries().size() == before);
        CHECK(!dirHasImportingLeftovers(user));
    }
    // Nonexistent folder / empty folder.
    {
        const ImportResult r1 = library.importFolder(src / "does-not-exist");
        CHECK(!r1.ok);
        CHECK(!r1.message.empty());
        makeDir(src / "Empty");
        writeFile(src / "Empty" / "readme.txt", "no chart");
        const ImportResult r2 = library.importFolder(src / "Empty");
        CHECK(!r2.ok);
        CHECK(!r2.message.empty());
        CHECK(library.entries().size() == 3); // MySong, MySong-2, Inner
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- folder without audio: imported, audioPath empty, message notes it --
    {
        const fs::path dir = src / "NoAudio";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("No Audio Song", "", 1));
        const ImportResult result = library.importFolder(src / "NoAudio");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            CHECK(result.entry->audioPath.empty());
            CHECK(!result.entry->audioDurationKnown);
            CHECK_NEAR(result.entry->duration, 0.5, 1e-9); // chart content end
            CHECK_MSG(result.message.find("未找到音频文件") != std::string::npos, result.message);
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- Chinese folder name + Chinese metadata -----------------------------
    {
        const fs::path dir = src / "中文曲目";
        makeDir(dir);
        writeFile(dir / "chart.json", simpleChart("", "", 1));
        writeFile(dir / "info.txt", "曲名：中文标题\n曲师：中文曲师\n");
        const ImportResult result = library.importFolder(dir);
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:中文曲目");
            CHECK(result.entry->directory == user / "中文曲目");
            CHECK_STR(result.entry->meta.title, "中文标题");
            CHECK_STR(result.entry->meta.artist, "中文曲师");
            CHECK(fs::is_regular_file(user / "中文曲目" / "chart.json"));
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // Final library state: 5 imports, every directory present, rescan agrees.
    library.rescan();
    CHECK_MSG(library.entries().size() == 5, "entries=" << library.entries().size());
    for (const char* id : {"user:MySong", "user:MySong-2", "user:Inner", "user:NoAudio", "user:中文曲目"})
        CHECK_MSG(findEntry(library, id) != nullptr, id);
    CHECK(library.scanIssues().empty());
    CHECK(!dirHasImportingLeftovers(user));

    // Imported entries load back through loadChart().
    if (const LibraryEntry* e = findEntry(library, "user:MySong-2")) {
        const ChartLoadResult loaded = library.loadChart(*e);
        CHECK(loaded.ok);
        CHECK_STR(loaded.chart.meta.title, "Second Song");
        CHECK(loaded.chart.notes.size() == 2);
    }
}

// ---------------------------------------------------------------------------
// ChartLibrary: .pez / .zip import
// ---------------------------------------------------------------------------

void testLibraryImportPackage() {
    const fs::path root = gTempRoot / "imppkg";
    const fs::path user = root / "user";
    const fs::path src = root / "src";
    makeDir(user);
    makeDir(src);

    const std::string nestedInfo =
        "Name: Nested Song\nComposer: Nested Artist\nCharter: Nested Charter\nLevel: IN Lv.15\n"
        "Audio: audio.wav\nImage: cover.png\nChart: chart.json\n";

    // nested.pez: package inside a wrapper folder; extra.json is ignored.
    {
        const bool built = buildZip(src / "nested.pez",
            {{"TopFolder/chart.json", simpleChart("", "", 2)},
                {"TopFolder/info.txt", nestedInfo},
                {"TopFolder/audio.wav", makeWav(2.0)},
                {"TopFolder/cover.png", "cover-bytes"},
                {"TopFolder/extra.json", "{ not a chart"}});
        CHECK(built);
    }
    // direct.zip: chart + info at the archive root; no audio.
    {
        const bool built = buildZip(src / "direct.zip",
            {{"chart.json", simpleChart("Direct Song", "", 1)},
                {"info.txt", "Name: Info Name\nComposer: Direct Artist\n"},
                {"cover.jpg", "jpg-bytes"}});
        CHECK(built);
    }
    // deep.pez: package two folders down.
    {
        const bool built = buildZip(src / "deep.pez", {{"A/B/chart.json", simpleChart("Deep Song", "", 1)}});
        CHECK(built);
    }

    ChartLibrary library(user);
    CHECK(library.entries().empty());

    // ---- nested .pez -------------------------------------------------------
    {
        const ImportResult result = library.importPackage(src / "nested.pez");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        CHECK(!result.renamed);
        CHECK_MSG(result.message.find("Nested Song") != std::string::npos, result.message);
        if (result.entry) {
            const LibraryEntry& e = *result.entry;
            CHECK_STR(e.id, "user:nested");
            CHECK(e.directory == user / "nested");
            CHECK(e.chartPath == user / "nested" / "chart.json");
            CHECK(e.audioPath == user / "nested" / "audio.wav");
            CHECK(e.imagePath == user / "nested" / "cover.png");
            CHECK_STR(e.meta.title, "Nested Song");
            CHECK_STR(e.meta.artist, "Nested Artist");
            CHECK_STR(e.meta.charter, "Nested Charter");
            CHECK_STR(e.meta.level, "IN Lv.15");
            CHECK(e.meta.hasDifficulty);
            CHECK_NEAR(e.meta.difficulty, 15.0, 1e-9);
            CHECK(e.audioDurationKnown);
            CHECK_NEAR(e.duration, 2.0, 1e-6);
            CHECK(e.totalNotes == 2);
            CHECK(e.totalJudgements == 2);
            CHECK_STR(e.formatLabel, "Phigros v3");
            CHECK(e.valid);
            CHECK(!e.readOnly);
            CHECK(!e.audioPath.empty());
            CHECK(!e.imagePath.empty());
        }
        // Wrapper folder and extra.json must not leak into the library.
        CHECK(!fs::exists(user / "TopFolder"));
        CHECK(fs::is_regular_file(user / "nested" / "chart.json"));
        CHECK(!dirHasImportingLeftovers(user));
        CHECK(findEntry(library, "user:nested") != nullptr);
        CHECK(fs::is_regular_file(src / "nested.pez")); // archive untouched
    }

    // ---- direct .zip at the archive root ------------------------------------
    {
        const ImportResult result = library.importPackage(src / "direct.zip");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            const LibraryEntry& e = *result.entry;
            CHECK_STR(e.id, "user:direct");
            CHECK(e.directory == user / "direct");
            CHECK(e.chartPath == user / "direct" / "chart.json");
            CHECK(e.imagePath == user / "direct" / "cover.jpg");
            CHECK(e.audioPath.empty());
            CHECK_STR(e.meta.title, "Direct Song"); // chart root wins over info
            CHECK_STR(e.meta.artist, "Direct Artist");
            CHECK(!e.audioDurationKnown);
            CHECK_NEAR(e.duration, 0.5, 1e-9);
            CHECK_MSG(result.message.find("未找到音频文件") != std::string::npos, result.message);
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- deeply nested .pez -------------------------------------------------
    {
        const ImportResult result = library.importPackage(src / "deep.pez");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:deep");
            CHECK(result.entry->directory == user / "deep");
            CHECK_STR(result.entry->meta.title, "Deep Song");
            CHECK(result.entry->audioPath.empty());
        }
        CHECK(!fs::exists(user / "A"));
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- archive with explicit directory entries (as zip tools create) ------
    // The package sits under Top/; Top/ and Top/sub/ are directory entries that
    // must be skipped/validated without breaking extraction.
    {
        const bool built = buildRawZip(src / "withdirs.pez",
            {{"Top/", ""},
                {"Top/sub/", ""},
                {"Top/chart.json", simpleChart("Dir Entry Song", "", 1)},
                {"Top/sub/note.txt", "hello"}});
        CHECK(built);
        const ImportResult result = library.importPackage(src / "withdirs.pez");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:withdirs");
            CHECK(result.entry->directory == user / "withdirs");
            CHECK(result.entry->chartPath == user / "withdirs" / "chart.json");
            CHECK_STR(result.entry->meta.title, "Dir Entry Song");
            CHECK(fs::is_regular_file(user / "withdirs" / "sub" / "note.txt"));
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- duplicate archive: unique directory, no overwrite -------------------
    {
        const ImportResult result = library.importPackage(src / "nested.pez");
        CHECK_MSG(result.ok, result.message);
        CHECK(result.ok && result.entry.has_value());
        CHECK(result.renamed);
        CHECK_MSG(result.message.find("nested-2") != std::string::npos, result.message);
        if (result.entry) {
            CHECK_STR(result.entry->id, "user:nested-2");
            CHECK(result.entry->directory == user / "nested-2");
            CHECK(result.entry->audioPath == user / "nested-2" / "audio.wav");
            CHECK(fs::is_regular_file(user / "nested-2" / "chart.json"));
            CHECK(fs::is_regular_file(user / "nested" / "chart.json"));
        }
        CHECK(!dirHasImportingLeftovers(user));
    }

    // ---- failure cases: readable messages, no leftovers, library unchanged ---
    const std::size_t before = library.entries().size();
    CHECK(before == 5); // nested, direct, deep, withdirs, nested-2

    // Corrupt archive (not a zip at all).
    {
        writeFile(src / "broken.pez", "this is definitely not a zip archive");
        const ImportResult r = library.importPackage(src / "broken.pez");
        CHECK(!r.ok);
        CHECK(!r.entry.has_value());
        CHECK_MSG(r.message.find("压缩包") != std::string::npos, r.message);
    }
    // Empty file.
    {
        writeFile(src / "empty.zip", "");
        const ImportResult r = library.importPackage(src / "empty.zip");
        CHECK(!r.ok);
        CHECK(!r.message.empty());
    }
    // Truncated archive.
    {
        const std::string bytes = readFile(src / "nested.pez");
        CHECK(bytes.size() > 40);
        writeFile(src / "truncated.pez", bytes.substr(0, bytes.size() / 2));
        const ImportResult r = library.importPackage(src / "truncated.pez");
        CHECK(!r.ok);
        CHECK(!r.message.empty());
    }
    // Unsupported extension.
    {
        writeFile(src / "song.txt", "whatever");
        const ImportResult r = library.importPackage(src / "song.txt");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("仅支持") != std::string::npos, r.message);
    }
    // Nonexistent archive.
    {
        const ImportResult r = library.importPackage(src / "nope.pez");
        CHECK(!r.ok);
        CHECK(!r.message.empty());
    }
    // Valid zip without any chart.
    {
        buildZip(src / "nochart.pez", {{"Top/info.txt", "Name: Nothing\n"}, {"Top/audio.ogg", "data"}});
        const ImportResult r = library.importPackage(src / "nochart.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("未找到") != std::string::npos || r.message.find("谱面") != std::string::npos, r.message);
    }
    // Valid zip with a broken chart JSON.
    {
        buildZip(src / "badchart.pez", {{"Top/chart.json", "{ nope"}, {"Top/info.txt", "Name: Bad\n"}});
        const ImportResult r = library.importPackage(src / "badchart.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("谱面") != std::string::npos, r.message);
    }
    // KPA chart inside an archive: clear unsupported message, no import.
    {
        buildZip(src / "kpa.pez",
            {{"Top/chart.json",
                 R"JSON({"version":1,"info":{"name":"KPA"},"eventNodeSequences":[],"orphanLines":[],"bpmList":[]})JSON"}});
        const ImportResult r = library.importPackage(src / "kpa.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("KPA") != std::string::npos, r.message);
    }
    CHECK(library.entries().size() == before);
    CHECK(!dirHasImportingLeftovers(user));
    CHECK(!fs::exists(user / "Top"));
    CHECK(!fs::exists(user / "nochart"));
    CHECK(!fs::exists(user / "badchart"));
    CHECK(!fs::exists(user / "kpa"));
    CHECK(!fs::exists(user / "broken"));
    CHECK(!fs::exists(user / "truncated"));

    // rescan agrees with the five imported packages.
    library.rescan();
    CHECK_MSG(library.entries().size() == 5, "entries=" << library.entries().size());
    CHECK(findEntry(library, "user:nested") != nullptr);
    CHECK(findEntry(library, "user:nested-2") != nullptr);
    CHECK(findEntry(library, "user:direct") != nullptr);
    CHECK(findEntry(library, "user:deep") != nullptr);
    CHECK(findEntry(library, "user:withdirs") != nullptr);
}

// ---------------------------------------------------------------------------
// ChartLibrary: archive security (path traversal etc.)
// ---------------------------------------------------------------------------

void testLibraryPackageSecurity() {
    const fs::path root = gTempRoot / "security";
    const fs::path user = root / "user";
    const fs::path src = root / "src";
    makeDir(user);
    makeDir(src);
    ChartLibrary library(user);

    struct Case {
        const char* name;
        const char* entry; // malicious archive entry name
    };
    const Case cases[] = {
        {"dotdot", "../evil.txt"},
        {"dotdot_backslash", "..\\evil.txt"},
        {"absolute", "/abs.txt"},
        {"drive", "C:/evil.txt"},
        {"nested_dotdot", "Top/../../evil.txt"},
        {"nested_dotdot_backslash", "Top\\..\\..\\evil.txt"},
        {"dotdot_dir", "../evil/"},
        {"mixed_dotdot", "Top/./../evil.txt"},
    };
    for (const auto& c : cases) {
        const fs::path zipPath = src / (std::string("trav_") + c.name + ".pez");
        const bool built = buildRawZip(zipPath,
            {{"Top/chart.json", simpleChart("Evil Song", "", 1)}, {"Top/info.txt", "Name: Evil\n"},
                {c.entry, "pwned"}});
        CHECK_MSG(built, c.name);
        const ImportResult r = library.importPackage(zipPath);
        CHECK_MSG(!r.ok, c.name);
        CHECK_MSG(!r.entry.has_value(), c.name);
        CHECK_MSG(!r.message.empty(), c.name);
        CHECK_MSG(r.message.find("不安全") != std::string::npos || r.message.find("路径穿越") != std::string::npos,
            std::string(c.name) + ": " + r.message);
        CHECK_MSG(!dirHasImportingLeftovers(user), c.name);
    }

    // Nothing escaped: no evil/abs files anywhere near the library or temp root.
    for (const fs::path& dir : {root, user, gTempRoot, src}) {
        for (const char* name : {"evil.txt", "abs.txt", "evil"}) {
            CHECK_MSG(!fs::exists(dir / name), (dir / name).string());
        }
    }
    // No package was imported, user dir is still empty.
    CHECK(library.entries().empty());
    CHECK(fs::is_empty(user));
    library.rescan();
    CHECK(library.entries().empty());
    CHECK(library.scanIssues().empty());

    // A safe nested path with "." components is normalized and accepted.
    {
        const fs::path zipPath = src / "safe_dot.pez";
        const bool built = buildRawZip(zipPath,
            {{"Top/./chart.json", simpleChart("Safe Dot Song", "", 1)},
                {"Top/sub/../info.txt", "Name: Nope\n"}});
        CHECK(built);
        // The second entry has a ".." component and must be rejected even
        // though it resolves inside the package.
        const ImportResult r = library.importPackage(zipPath);
        CHECK(!r.ok);
        CHECK(!r.message.empty());
    }
    {
        const fs::path zipPath = src / "safe_ok.pez";
        const bool built = buildZip(zipPath, {{"Top/./chart.json", simpleChart("Safe Dot Song", "", 1)}});
        CHECK(built);
        const ImportResult r = library.importPackage(zipPath);
        CHECK_MSG(r.ok, r.message);
        if (r.entry) CHECK_STR(r.entry->id, "user:safe_ok");
    }
    CHECK(!dirHasImportingLeftovers(user));
}

// ---------------------------------------------------------------------------
// ChartLibrary: import limits
// ---------------------------------------------------------------------------

void testLibraryImportLimits() {
    const fs::path root = gTempRoot / "limits";
    const fs::path user = root / "user";
    const fs::path src = root / "src";
    makeDir(user);
    makeDir(src);
    ChartLibrary library(user);
    LibraryLimits limits;
    limits.maxFileBytes = 4096;
    limits.maxTotalBytes = 8192;
    limits.maxEntries = 8;
    library.setImportLimits(limits);
    CHECK(library.importLimits().maxFileBytes == 4096);
    CHECK(library.importLimits().maxTotalBytes == 8192);
    CHECK(library.importLimits().maxEntries == 8);

    // Single file larger than maxFileBytes (declared in the central directory).
    {
        buildZip(src / "bigfile.pez",
            {{"Top/chart.json", simpleChart("Big File")}, {"Top/audio.ogg", std::string(5000, 'a')}});
        const ImportResult r = library.importPackage(src / "bigfile.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("上限") != std::string::npos, r.message);
    }
    // Total uncompressed size over maxTotalBytes (each file under maxFileBytes).
    {
        buildZip(src / "bigtotal.pez", {{"Top/chart.json", simpleChart("Big Total")},
                                           {"Top/audio.ogg", std::string(4000, 'a')},
                                           {"Top/cover.png", std::string(4000, 'b')},
                                           {"Top/extra.bin", std::string(500, 'c')}});
        const ImportResult r = library.importPackage(src / "bigtotal.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("总大小") != std::string::npos || r.message.find("上限") != std::string::npos, r.message);
    }
    // Too many entries.
    {
        std::vector<std::pair<std::string, std::string>> files;
        files.emplace_back("Top/chart.json", simpleChart("Many Entries"));
        for (int i = 0; i < 10; ++i) files.emplace_back("Top/f" + std::to_string(i) + ".txt", "x");
        buildZip(src / "many.pez", files);
        const ImportResult r = library.importPackage(src / "many.pez");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("数量") != std::string::npos, r.message);
    }
    // Folder import applies the same limits.
    {
        makeDir(src / "BigFolder");
        writeFile(src / "BigFolder" / "chart.json", simpleChart("Big Folder Song"));
        writeFile(src / "BigFolder" / "audio.ogg", std::string(5000, 'a'));
        const ImportResult r = library.importFolder(src / "BigFolder");
        CHECK(!r.ok);
        CHECK_MSG(r.message.find("上限") != std::string::npos, r.message);
    }
    CHECK(library.entries().empty());
    CHECK(!dirHasImportingLeftovers(user));
    CHECK(fs::is_empty(user));

    // Restoring default limits lets the same folder import successfully.
    library.setImportLimits(LibraryLimits{});
    {
        const ImportResult r = library.importFolder(src / "BigFolder");
        CHECK_MSG(r.ok, r.message);
        if (r.entry) CHECK_STR(r.entry->id, "user:BigFolder");
    }
    CHECK(!dirHasImportingLeftovers(user));
}

} // namespace

int main() {
    std::cout << "RasterBeat chart tests\n";
    gTempRoot = createTempRoot();
    if (gTempRoot.empty()) {
        std::cout << "FATAL: no writable temporary directory (set RB_CHART_TEST_TMP)\n";
        return 2;
    }
    try {
        runTest("official v3 basic", testOfficialV3Basic);
        runTest("official v3 speed/floor/overlap/infinite", testOfficialV3Speed);
        runTest("official v3 offset", testOfficialV3Offset);
        runTest("official v3 state events", testOfficialV3StateEvents);
        runTest("official v3 edges", testOfficialV3Edges);
        runTest("official v1 packed move", testOfficialV1PackedMove);
        runTest("RPE BPM + bpmfactor", testRpeBpmAndBpmfactor);
        runTest("RPE types + above/below", testRpeTypesAndSides);
        runTest("RPE easing", testRpeEasing);
        runTest("RPE normalisation", testRpeNormalization);
        runTest("signed alpha (hide line + notes)", testSignedAlpha);
        runTest("RPE layers + fallbacks", testRpeLayersAndFallbacks);
        runTest("RPE edges/invalid", testRpeEdgesAndInvalid);
        runTest("info.txt/info.yml", testInfoParsing);
        runTest("metadata merge + level text", testMetadataMergeAndLevel);
        runTest("ChartLibrary scan", testLibraryScan);
        runTest("ChartLibrary import folder", testLibraryImportFolder);
        runTest("ChartLibrary import package", testLibraryImportPackage);
        runTest("ChartLibrary archive security", testLibraryPackageSecurity);
        runTest("ChartLibrary import limits", testLibraryImportLimits);
    } catch (const std::exception& e) {
        ++gFailures;
        std::cout << "FAIL [exception] " << gCurrentTest << ": " << e.what() << "\n";
    } catch (...) {
        ++gFailures;
        std::cout << "FAIL [exception] " << gCurrentTest << ": unknown exception\n";
    }
    std::error_code ec;
    fs::remove_all(gTempRoot, ec);
    if (ec) std::cout << "WARN: could not remove temp root " << gTempRoot.string() << ": " << ec.message() << "\n";
    else std::cout << "[temp] removed " << gTempRoot.string() << "\n";
    std::cout << "==== " << gChecks << " checks, " << gFailures << " failed ====\n";
    return gFailures == 0 ? 0 : 1;
}
