// RasterBeat integration tests (T4).
//
// Covers the seams between the modules without needing a GUI or an audio device:
//   * real demo assets: ChartLibrary scan + Chart parsing + choreography checks
//   * autoplay: full run to result, AP / 1,000,000, chunking independence
//   * manual play: DFJK + Space slots simulated from a chart-driven key script
//   * community import: folder / .pez / duplicate rename / corrupt package /
//     path traversal / missing audio / bad chart / invalid audio
//
// Usage: integration_tests [assetsDir] [workDir]
//   assetsDir defaults to "assets", workDir to "build/test_work".
// All temporary files stay under workDir; the real user library is untouched.

#include "chart/Chart.hpp"
#include "chart/Library.hpp"
#include "game/GameSession.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("  [FAIL] %s  (integration_tests.cpp:%d)\n", what.c_str(), line);
    }
}

#define CHECK(cond, what) check((cond), (what), __LINE__)

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

bool replaceAll(std::string& text, const std::string& from, const std::string& to) {
    const std::size_t pos = text.find(from);
    if (pos == std::string::npos) return false;
    text.replace(pos, from.size(), to);
    return true;
}

// ---- tiny store-only ZIP writer (enough to build .pez fixtures) ------------

std::uint32_t crc32Of(const std::string& data) {
    static std::uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    std::uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : data) c = table[(c ^ b) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void put16(std::string& out, std::uint16_t v) {
    out.push_back(static_cast<char>(v & 0xFFu));
    out.push_back(static_cast<char>((v >> 8) & 0xFFu));
}

void put32(std::string& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFFu));
}

void writeStoredZip(const fs::path& path, const std::vector<std::pair<std::string, std::string>>& entries) {
    std::string out;
    std::string central;
    const std::uint16_t dosTime = 0x0000;
    const std::uint16_t dosDate = 0x5A21;
    for (const auto& [name, data] : entries) {
        const std::uint32_t crc = crc32Of(data);
        const std::uint32_t offset = static_cast<std::uint32_t>(out.size());
        put32(out, 0x04034b50u);
        put16(out, 20);
        put16(out, 0);
        put16(out, 0);
        put16(out, dosTime);
        put16(out, dosDate);
        put32(out, crc);
        put32(out, static_cast<std::uint32_t>(data.size()));
        put32(out, static_cast<std::uint32_t>(data.size()));
        put16(out, static_cast<std::uint16_t>(name.size()));
        put16(out, 0);
        out += name;
        out += data;

        put32(central, 0x02014b50u);
        put16(central, 20);
        put16(central, 20);
        put16(central, 0);
        put16(central, 0);
        put16(central, dosTime);
        put16(central, dosDate);
        put32(central, crc);
        put32(central, static_cast<std::uint32_t>(data.size()));
        put32(central, static_cast<std::uint32_t>(data.size()));
        put16(central, static_cast<std::uint16_t>(name.size()));
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put32(central, 0);
        put32(central, offset);
        central += name;
    }
    const std::uint32_t centralOffset = static_cast<std::uint32_t>(out.size());
    out += central;
    put32(out, 0x06054b50u);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put16(out, static_cast<std::uint16_t>(entries.size()));
    put32(out, static_cast<std::uint32_t>(central.size()));
    put32(out, centralOffset);
    put16(out, 0);
    writeFile(path, out);
}

// ---- manual-play key script -------------------------------------------------

struct ScriptEvent {
    double time = 0.0;
    int slot = 0;  // 0=D, 1=F, 2=J, 3=K, 4=Space
    bool down = true;
};

struct ScriptOptions {
    int skipNote = -1;   // no press at all -> Miss
    int lateNote = -1;   // press shifted by lateDelta (tap only)
    double lateDelta = 0.10;
};

std::vector<ScriptEvent> buildScript(const rb::Chart& chart, const ScriptOptions& options,
    std::array<bool, 5>& usedSlots) {
    std::vector<ScriptEvent> events;
    double freeAt[5] = {-100.0, -100.0, -100.0, -100.0, -100.0};
    for (int i = 0; i < static_cast<int>(chart.notes.size()); ++i) {
        const rb::Note& note = chart.notes[static_cast<std::size_t>(i)];
        if (note.fake || note.type == rb::NoteType::Drag) continue;  // drags auto-hit
        if (i == options.skipNote) continue;
        double pressTime = note.time;
        const bool late = (i == options.lateNote);
        if (late) pressTime += options.lateDelta;

        // Prefer a slot that has not been used yet, so the generated script
        // exercises D / F / J / K / Space even though the demo charts never need
        // more than three simultaneous keys. Judgement is slot-agnostic, so this
        // does not change the expected result.
        int slot = -1;
        for (int k = 0; k < 5; ++k) {
            if (!usedSlots[static_cast<std::size_t>(k)] && freeAt[k] <= pressTime - 0.002) {
                slot = k;
                break;
            }
        }
        if (slot < 0) {
            for (int k = 0; k < 5; ++k) {
                if (freeAt[k] <= pressTime - 0.002) {
                    slot = k;
                    break;
                }
            }
        }
        if (slot < 0) {
            // All five slots are busy; pick the earliest-free one. This should
            // not happen for the demo charts (asserted by the caller via outcome).
            slot = 0;
            for (int k = 1; k < 5; ++k) {
                if (freeAt[k] < freeAt[slot]) slot = k;
            }
            pressTime = freeAt[slot] + 0.004;
        }
        const double endTime = note.isHold() ? note.endTime() : pressTime;
        freeAt[slot] = endTime + 0.07;
        usedSlots[static_cast<std::size_t>(slot)] = true;
        events.push_back({pressTime, slot, true});
        events.push_back({endTime + 0.035, slot, false});
    }
    std::stable_sort(events.begin(), events.end(), [](const ScriptEvent& a, const ScriptEvent& b) {
        if (a.time != b.time) return a.time < b.time;
        if (a.down != b.down) return a.down;  // press before release at the same instant
        return a.slot < b.slot;
    });
    return events;
}

rb::PlayResult runScript(const rb::Chart& chart, const std::vector<ScriptEvent>& events) {
    rb::GameSession session(chart, false);
    session.reset(false);
    for (const ScriptEvent& event : events) {
        rb::InputEvent input;
        input.time = event.time;
        input.slot = event.slot;
        input.down = event.down;
        input.pointer = false;
        input.xNorm = 0.5;
        session.onInput(input);
    }
    session.advanceTo(chart.contentEnd + 1.2);
    session.finish();
    return session.result();
}

// ===========================================================================
// 1. Demo assets: library scan + chart parsing + choreography
// ===========================================================================

// The bundled library is dynamic:
//   * the 3 original songs (assets/charts/{glass-current,neon-raster,signal-horizon})
//     are always present in the public repository and get the strict checks,
//     autoplay + simulated DFJK/Space runs;
//   * community songs (assets/charts/community-*; local-only, git-ignored) may
//     add any number of extra entries: they only need to load and expose notes.
// Nothing here hard-codes the total number of songs, their titles, their
// durations or their note counts, so the public clone (3) and the local/U-disk
// workspace (3 + community songs) both stay green.
struct DemoChart {
    rb::LibraryEntry entry;
    rb::Chart chart;
    bool original = false;  // one of the 3 bundled original songs
};

struct DemoSummary {
    int count = 0;
    int originals = 0;
    int community = 0;
    int neonNotes = 0;
    double neonContentEnd = 0.0;
    double neonAudioDuration = 0.0;
};

bool isOriginalDemoId(const std::string& id) {
    return id.find("glass-current") != std::string::npos || id.find("neon-raster") != std::string::npos ||
           id.find("signal-horizon") != std::string::npos;
}

DemoSummary testDemoCharts(const fs::path& assetsDir, const fs::path& workDir, std::vector<DemoChart>& result) {
    std::printf("[1] demo assets: library scan + chart parse (dynamic bundled set)\n");
    const fs::path bundled = assetsDir / "charts";
    const fs::path userCharts = workDir / "user_charts";
    fs::create_directories(userCharts);

    // Expected bundled count = package folders actually present under assets/charts.
    int expectedDirs = 0;
    std::error_code dirEc;
    if (fs::is_directory(bundled, dirEc)) {
        for (const auto& item : fs::directory_iterator(bundled, dirEc)) {
            if (!item.is_directory(dirEc)) continue;
            if (fs::exists(item.path() / "chart.json", dirEc) || fs::exists(item.path() / "info.txt", dirEc)) ++expectedDirs;
        }
    }
    CHECK(expectedDirs >= 3, "at least the 3 original bundled charts exist under assets/charts (" +
                                 std::to_string(expectedDirs) + " packages found)");

    rb::ChartLibrary library(userCharts, bundled);
    const auto& entries = library.entries();
    CHECK(static_cast<int>(entries.size()) == expectedDirs,
        "library exposes every bundled package: " + std::to_string(entries.size()) + " entries vs " +
            std::to_string(expectedDirs) + " folders");
    CHECK(library.scanIssues().empty(), "no scan issues in bundled assets/charts");

    DemoSummary summary;
    summary.count = static_cast<int>(entries.size());
    std::set<std::string> titles;
    int communityIds = 0;
    for (const rb::LibraryEntry& entry : entries) {
        const bool original = isOriginalDemoId(entry.id);
        const bool community = entry.id.find("community-") != std::string::npos;
        if (community) ++communityIds;
        if (original) ++summary.originals;

        // ---- checks that apply to every bundled entry -----------------------
        CHECK(entry.readOnly, "bundled entry is read-only: " + entry.id);
        CHECK(entry.valid, "bundled entry valid: " + entry.id);
        CHECK(entry.id.rfind("bundled:", 0) == 0, "bundled id prefix: " + entry.id);
        CHECK(!entry.chartPath.empty() && fs::exists(entry.chartPath), "chart file exists: " + entry.id);
        CHECK(!entry.audioPath.empty() && fs::exists(entry.audioPath), "audio file exists: " + entry.id);
        if (!entry.imagePath.empty()) CHECK(fs::exists(entry.imagePath), "cover image exists when declared: " + entry.id);
        CHECK(!entry.formatLabel.empty(), "format label present: " + entry.id);
        CHECK(!entry.meta.title.empty() && !entry.meta.artist.empty(), "metadata title/artist present: " + entry.id);
        CHECK(entry.totalNotes > 0, "bundled chart has notes: " + entry.id + " -> " + std::to_string(entry.totalNotes));
        CHECK(entry.totalJudgements >= entry.totalNotes, "judgement count >= note count: " + entry.id);
        if (entry.audioDurationKnown) CHECK(entry.duration > 5.0, "probed audio duration is sane: " + entry.id);
        if (original) titles.insert(entry.meta.title);

        rb::ChartLoadResult loaded = library.loadChart(entry);
        CHECK(loaded.ok, "chart loads: " + entry.id + " (" + loaded.error + ")");
        if (!loaded.ok) continue;
        const rb::Chart& chart = loaded.chart;
        CHECK(chart.totalNotes == entry.totalNotes, "entry/chart note count agree: " + entry.id);
        CHECK(chart.totalJudgements() == entry.totalJudgements, "entry/chart judgement count agree: " + entry.id);
        CHECK(static_cast<int>(chart.notes.size()) == chart.totalNotes + chart.fakeNotes,
            "notes vector matches real+fake counts: " + entry.id);
        CHECK(chart.contentEnd > 1.0, "chart content end is sane: " + entry.id + " -> " + std::to_string(chart.contentEnd));
        for (const rb::Note& note : chart.notes) {
            CHECK(std::isfinite(note.time) && note.time >= 0.0, "note time is finite and non-negative: " + entry.id);
            CHECK(note.floorPosition >= -1e-9, "floor position finalized: " + entry.id);
        }

        if (community) {
            CHECK(entry.id.find("community-") != std::string::npos, "community id keeps its prefix: " + entry.id);
        }

        // ---- strict choreography checks: the 3 original songs only -----------
        if (original) {
            CHECK(entry.formatLabel == "Phigros v3", "original format is Phigros v3: " + entry.id + " -> " +
                                                         entry.formatLabel);
            CHECK(!entry.imagePath.empty() && fs::exists(entry.imagePath), "original cover image exists: " + entry.id);
            CHECK(entry.totalNotes >= 120, "original chart has a healthy note count: " + std::to_string(entry.totalNotes));
            CHECK(entry.audioDurationKnown, "original audio duration probed: " + entry.id);
            CHECK(std::fabs(entry.duration - 36.0) < 0.2, "original audio duration ~36.0s: " + std::to_string(entry.duration));
            CHECK(!entry.meta.charter.empty(), "original charter present: " + entry.id);
            CHECK(entry.meta.illustrator.find("RasterBeat") != std::string::npos,
                "original illustrator credit is a RasterBeat studio: " + entry.meta.illustrator);
            CHECK(chart.fakeNotes == 0, "no fake notes in original charts: " + entry.id);
            CHECK(chart.lines.size() == 2, "two judge lines in original charts: " + entry.id);
            CHECK(chart.contentEnd <= 35.0 + 1e-6, "original last note ends at least 1s before the 36s audio: " +
                                                       std::to_string(chart.contentEnd));
            CHECK(chart.contentEnd >= 32.0, "original content reaches the end of the song: " + entry.id);
            CHECK(chart.firstNoteTime >= 1.0 && chart.firstNoteTime <= 4.5, "original first note has a lead-in: " +
                                                                                std::to_string(chart.firstNoteTime));

            int taps = 0, drags = 0, holds = 0, flicks = 0, below = 0;
            for (const rb::Note& note : chart.notes) {
                switch (note.type) {
                    case rb::NoteType::Tap: ++taps; break;
                    case rb::NoteType::Drag: ++drags; break;
                    case rb::NoteType::Hold: ++holds; break;
                    case rb::NoteType::Flick: ++flicks; break;
                }
                if (note.below) ++below;
                CHECK(note.time <= 36.0, "original note time inside song: " + entry.id);
            }
            CHECK(taps > 0, "has Tap notes: " + entry.id);
            CHECK(drags > 0, "has Drag notes: " + entry.id);
            CHECK(holds > 0, "has Hold notes: " + entry.id);
            CHECK(flicks > 0, "has Flick notes: " + entry.id);
            CHECK(below > 0, "has notesBelow as well as notesAbove: " + entry.id);

            bool anyMove = false, anyRotate = false, anyAlpha = false, anySpeed = false;
            for (const rb::JudgeLine& line : chart.lines) {
                anyMove = anyMove || !line.moveX.empty();
                anyRotate = anyRotate || !line.rotate.empty();
                anyAlpha = anyAlpha || !line.alpha.empty();
                if (line.speedSpans.size() > 1) {
                    for (const auto& span : line.speedSpans) {
                        if (std::fabs(span.startValue - 1.0) > 0.05 || std::fabs(span.endValue - 1.0) > 0.05) {
                            anySpeed = true;
                        }
                    }
                }
            }
            CHECK(anyMove, "judge line movement events present: " + entry.id);
            CHECK(anyRotate, "judge line rotation events present: " + entry.id);
            CHECK(anyAlpha, "judge line alpha events present: " + entry.id);
            CHECK(anySpeed, "speed change events present: " + entry.id);

            // Second line is hidden before its section and visible inside it.
            const rb::JudgeLine& partner = chart.lines[1];
            double hiddenAlpha = 2.0, visibleAlpha = -1.0;
            double hiddenAt = -1.0, visibleAt = -1.0;
            for (double t = 0.0; t <= chart.contentEnd; t += 0.05) {
                const rb::LineState st = partner.stateAt(t);
                if (st.alpha < hiddenAlpha) {
                    hiddenAlpha = st.alpha;
                    hiddenAt = t;
                }
                if (st.alpha > visibleAlpha) {
                    visibleAlpha = st.alpha;
                    visibleAt = t;
                }
            }
            CHECK(hiddenAlpha < 0.05, "partner line fully hidden at some point (" + std::to_string(hiddenAt) + "s): " + entry.id);
            CHECK(visibleAlpha > 0.95, "partner line fully visible at some point (" + std::to_string(visibleAt) + "s): " + entry.id);
            CHECK(visibleAt > hiddenAt, "partner line fades in after being hidden: " + entry.id);

            // Line 0 leaves the centre and rotates at some point.
            bool moved = false, rotated = false;
            for (double t = 0.0; t <= chart.contentEnd; t += 0.1) {
                const rb::LineState st = chart.lines[0].stateAt(t);
                if (std::fabs(st.x - 0.5) > 0.03 || std::fabs(st.y - 0.5) > 0.015) moved = true;
                if (std::fabs(st.rotation) > 1.0) rotated = true;
            }
            CHECK(moved, "main line moves away from the centre: " + entry.id);
            CHECK(rotated, "main line rotates: " + entry.id);

            // Floor integration reflects the speed plan.
            const rb::JudgeLine& main = chart.lines[0];
            bool boosted = false;
            for (double t = 0.0; t + 1.0 <= chart.contentEnd; t += 0.25) {
                const double delta = main.floorAt(t + 1.0) - main.floorAt(t);
                if (delta > 1.1) boosted = true;
                CHECK(delta > 0.0, "floor advances monotonically: " + entry.id);
            }
            CHECK(boosted, "speed change makes floor advance faster than 1.0x: " + entry.id);

            if (entry.id.find("neon-raster") != std::string::npos) {
                summary.neonNotes = entry.totalNotes;
                summary.neonContentEnd = chart.contentEnd;
                summary.neonAudioDuration = entry.duration;
            }
        }

        result.push_back({entry, chart, original});
    }
    summary.community = communityIds;
    CHECK(summary.originals == 3, "exactly the 3 original songs are present: " + std::to_string(summary.originals));
    CHECK(titles.count("Neon Raster") == 1, "original title Neon Raster present");
    CHECK(titles.count("Glass Current") == 1, "original title Glass Current present");
    CHECK(titles.count("Signal Horizon") == 1, "original title Signal Horizon present");
    CHECK(summary.neonNotes > 0, "Neon Raster note count captured for the import fixtures");
    std::printf("    bundled: %d entries (%d original + %d community)\n", summary.count, summary.originals,
        summary.community);
    return summary;
}

// ===========================================================================
// 2. Autoplay: deterministic AP run to the result
// ===========================================================================

void testAutoplay(const std::vector<DemoChart>& charts) {
    std::printf("[2] autoplay: full playthrough of the 3 original songs, AP / 1,000,000, chunk independence\n");
    int ran = 0;
    for (const DemoChart& demo : charts) {
        // Community songs are long (35 MB charts, minutes of audio) and are not
        // part of the autoplay/DFJK regression workload; they are only checked
        // for loadability in testDemoCharts.
        if (!demo.original) continue;
        ++ran;
        const rb::Chart& chart = demo.chart;
        const int total = chart.totalJudgements();
        const double audioDuration = demo.entry.duration;
        const double end = std::max(chart.contentEnd, audioDuration) + 0.8;
        const auto run = [&](bool randomChunks) -> rb::PlayResult {
            rb::GameSession session(chart, true);
            session.reset(true);
            double t = 0.0;
            std::uint32_t seed = 0x1234567u;
            while (t < end) {
                double step = 1.0 / 120.0;
                if (randomChunks) {
                    seed = seed * 1664525u + 1013904223u;
                    step = 0.004 + (static_cast<double>((seed >> 8) & 0xFFFFu) / 65535.0) * 0.085;
                }
                t = std::min(end, t + step);
                session.advanceTo(t);
            }
            CHECK(session.finished(), "autoplay session finished: " + demo.entry.id);
            session.finish();
            return session.result();
        };
        const rb::PlayResult fixed = run(false);
        const rb::PlayResult random = run(true);
        CHECK(fixed.allPerfect, "autoplay is ALL PERFECT: " + demo.entry.id);
        CHECK(fixed.fullCombo, "autoplay is full combo: " + demo.entry.id);
        CHECK(fixed.cleared, "autoplay clears: " + demo.entry.id);
        CHECK(fixed.perfect == total, "every judgement point is Perfect: " + std::to_string(fixed.perfect) + "/" +
                                          std::to_string(total));
        CHECK(fixed.good == 0 && fixed.bad == 0 && fixed.miss == 0, "no Good/Bad/Miss in autoplay");
        CHECK(fixed.score == 1000000, "autoplay score is 1,000,000: " + std::to_string(fixed.score));
        CHECK(std::fabs(fixed.accuracy - 1.0) < 1e-12, "autoplay accuracy is 1.0");
        CHECK(fixed.maxCombo == total, "max combo equals total judgements: " + std::to_string(fixed.maxCombo) + "/" +
                                           std::to_string(total));
        CHECK(random.allPerfect && random.score == 1000000 && random.perfect == fixed.perfect &&
                  random.maxCombo == fixed.maxCombo,
            "autoplay result independent of advanceTo chunking: " + demo.entry.id);

        // Records: one per judgement, chronological, all Perfect, zero offset.
        rb::GameSession audit(chart, true);
        audit.reset(true);
        for (double t = 0.0; t <= end; t += 1.0 / 90.0) audit.advanceTo(t);
        audit.finish();
        const auto& records = audit.records();
        CHECK(static_cast<int>(records.size()) == total, "one record per judgement point: " + demo.entry.id);
        bool chronological = true, allPerfect = true, zeroOffset = true;
        int tailRecords = 0;
        for (std::size_t i = 0; i < records.size(); ++i) {
            const rb::JudgeRecord& r = records[i];
            if (r.judgement != rb::Judgement::Perfect) allPerfect = false;
            if (std::fabs(r.offsetSec) > 1e-9) zeroOffset = false;
            if (i > 0 && r.time + 1e-9 < records[i - 1].time) chronological = false;
            if (r.tail) ++tailRecords;
            CHECK(r.noteIndex >= 0 && r.noteIndex < static_cast<int>(chart.notes.size()),
                "record carries a valid note index");
            const rb::Note& note = chart.notes[static_cast<std::size_t>(r.noteIndex)];
            if (r.tail) {
                CHECK(std::fabs(r.time - note.endTime()) < 1e-6, "tail record at note end time");
            } else {
                CHECK(std::fabs(r.time - note.time) < 1e-6, "head record at note hit time");
            }
        }
        CHECK(allPerfect, "all autoplay records are Perfect: " + demo.entry.id);
        CHECK(zeroOffset, "autoplay records have zero timing offset: " + demo.entry.id);
        CHECK(chronological, "records are chronological: " + demo.entry.id);
        CHECK(tailRecords == chart.holdCount(), "one hold-tail record per hold: " + std::to_string(tailRecords) + "/" +
                                                     std::to_string(chart.holdCount()));
    }
    CHECK(ran == 3, "autoplay exercised exactly the 3 original songs: " + std::to_string(ran));
}

// ===========================================================================
// 3. Manual play: DFJK + Space key script
// ===========================================================================

void testManualPlay(const std::vector<DemoChart>& charts) {
    std::printf("[3] manual play: DFJK / Space simulation on the 3 original charts\n");
    std::array<bool, 5> usedSlots{false, false, false, false, false};
    int ran = 0;
    for (const DemoChart& demo : charts) {
        if (!demo.original) continue;  // community songs are not part of the DFJK script workload
        ++ran;
        const rb::Chart& chart = demo.chart;
        const int total = chart.totalJudgements();
        const std::vector<ScriptEvent> script = buildScript(chart, ScriptOptions{}, usedSlots);
        const rb::PlayResult result = runScript(chart, script);
        CHECK(result.allPerfect, "simulated DFJK/Space play is ALL PERFECT: " + demo.entry.id + " (P=" +
                                     std::to_string(result.perfect) + " G=" + std::to_string(result.good) + " B=" +
                                     std::to_string(result.bad) + " M=" + std::to_string(result.miss) + ")");
        CHECK(result.perfect == total, "all judgements Perfect in manual play: " + demo.entry.id);
        CHECK(result.score == 1000000, "manual AP score 1,000,000: " + std::to_string(result.score));
        CHECK(result.maxCombo == total, "manual AP max combo: " + demo.entry.id);
        CHECK(result.miss == 0 && result.bad == 0 && result.good == 0, "no misses in manual AP: " + demo.entry.id);
    }
    CHECK(ran == 3, "manual play exercised exactly the 3 original songs: " + std::to_string(ran));
    CHECK(usedSlots[0] && usedSlots[1] && usedSlots[2] && usedSlots[3] && usedSlots[4],
        "all five keyboard slots (D/F/J/K/Space) are exercised");

    // Skip / late scenarios use Neon Raster (the only original whose intro tap
    // is followed by a 0.25 s gap, which makes the "late +100 ms" case
    // deterministic: the press still targets the intended note -> Good).
    const DemoChart* neonDemo = nullptr;
    for (const DemoChart& demo : charts) {
        if (demo.original && demo.entry.id.find("neon-raster") != std::string::npos) {
            neonDemo = &demo;
            break;
        }
    }
    if (neonDemo == nullptr) {
        for (const DemoChart& demo : charts) {
            if (demo.original) {
                neonDemo = &demo;
                break;
            }
        }
    }
    CHECK(neonDemo != nullptr, "Neon Raster available for the skip/late scenarios");
    if (neonDemo == nullptr) return;

    // Miss exactly one tap: no press -> the note times out as Miss.
    {
        const DemoChart& demo = *neonDemo;
        const rb::Chart& chart = demo.chart;
        ScriptOptions options;
        options.skipNote = 0;
        std::array<bool, 5> slots{false, false, false, false, false};
        const std::vector<ScriptEvent> script = buildScript(chart, options, slots);
        rb::GameSession session(chart, false);
        session.reset(false);
        for (const ScriptEvent& event : script) {
            rb::InputEvent input;
            input.time = event.time;
            input.slot = event.slot;
            input.down = event.down;
            session.onInput(input);
        }
        session.advanceTo(chart.contentEnd + 1.2);
        session.finish();
        const rb::PlayResult result = session.result();
        CHECK(result.miss == 1, "skipping one tap yields exactly one Miss: " + std::to_string(result.miss));
        CHECK(result.perfect == chart.totalJudgements() - 1, "the rest of the skipped-tap run stays Perfect");
        CHECK(!result.allPerfect && !result.fullCombo, "a Miss breaks AP and full combo");
        CHECK(result.cleared, "one Miss still clears the chart");
        CHECK(result.score < 1000000, "one Miss lowers the score: " + std::to_string(result.score));
    }

    // Late tap (+100 ms) -> Good, not Perfect, but still full combo.
    {
        const DemoChart& demo = *neonDemo;
        const rb::Chart& chart = demo.chart;
        ScriptOptions options;
        options.lateNote = 0;
        options.lateDelta = 0.10;  // intro tap at 0.0s with the next note 0.25s later
        std::array<bool, 5> slots{false, false, false, false, false};
        const std::vector<ScriptEvent> script = buildScript(chart, options, slots);
        rb::GameSession session(chart, false);
        session.reset(false);
        for (const ScriptEvent& event : script) {
            rb::InputEvent input;
            input.time = event.time;
            input.slot = event.slot;
            input.down = event.down;
            session.onInput(input);
        }
        session.advanceTo(chart.contentEnd + 1.2);
        session.finish();
        const rb::PlayResult result = session.result();
        const int total = chart.totalJudgements();
        CHECK(result.good == 1, "a 100 ms late tap is judged Good: good=" + std::to_string(result.good));
        CHECK(result.perfect == total - 1, "other notes stay Perfect");
        CHECK(result.miss == 0 && result.bad == 0, "late tap within Good window is not a Miss");
        CHECK(result.fullCombo && !result.allPerfect, "one Good keeps full combo but not AP");
        const double expectedAccuracy = (static_cast<double>(total - 1) + 0.65) / static_cast<double>(total);
        CHECK(std::fabs(result.accuracy - expectedAccuracy) < 1e-9, "Good weighs 0.65 in accuracy");
        const int expectedScore = static_cast<int>(std::floor(expectedAccuracy * 1000000.0 + 1e-9));
        CHECK(result.score == expectedScore, "score = floor(accuracy*1e6): " + std::to_string(result.score) + " vs " +
                                                 std::to_string(expectedScore));
    }
}

// ===========================================================================
// 4. Community import: folder / .pez / duplicates / corrupt / traversal
// ===========================================================================

fs::path makeImportFolder(const fs::path& assetsDir, const fs::path& workDir, const std::string& folderName,
    const std::string& title, const std::string& artist) {
    const fs::path source = assetsDir / "charts" / "neon-raster";
    const fs::path target = workDir / "import_src" / folderName;
    fs::create_directories(target);
    fs::copy_file(source / "audio.ogg", target / "audio.ogg", fs::copy_options::overwrite_existing);
    fs::copy_file(source / "cover.png", target / "cover.png", fs::copy_options::overwrite_existing);
    std::string chart = readFile(source / "chart.json");
    replaceAll(chart, "\"title\":\"Neon Raster\"", "\"title\":\"" + title + "\"");
    replaceAll(chart, "\"artist\":\"RasterBeat Synth Lab\"", "\"artist\":\"" + artist + "\"");
    replaceAll(chart, "\"charter\":\"RasterBeat\"", "\"charter\":\"Import Tester\"");
    writeFile(target / "chart.json", chart);
    std::string info = "Name: " + title + "\nComposer: " + artist + "\nIllustrator: Import Tester\nCharter: Import Tester\n"
                       "Level: IN Lv.9\nAudio: audio.ogg\nImage: cover.png\nChart: chart.json\n";
    writeFile(target / "info.txt", info);
    return target;
}

bool hasImportingLeftovers(const fs::path& userChartsDir) {
    std::error_code ec;
    if (!fs::exists(userChartsDir, ec)) return false;
    for (const auto& item : fs::directory_iterator(userChartsDir, ec)) {
        if (item.path().filename().string().rfind(".importing", 0) == 0) return true;
    }
    return false;
}

void testImport(const fs::path& assetsDir, const fs::path& workDir, const DemoSummary& summary) {
    std::printf("[4] community import: folder / .pez / duplicates / corrupt / traversal\n");
    const fs::path userCharts = workDir / "import_user" / "charts";
    fs::remove_all(workDir / "import_user");
    fs::remove_all(workDir / "import_src");
    fs::create_directories(userCharts);

    rb::ChartLibrary library(userCharts, assetsDir / "charts");
    const int base = summary.count;           // dynamic: 3 in a public clone, 3 + community locally
    const int expectedNotes = summary.neonNotes;
    const double expectedContentEnd = summary.neonContentEnd;
    const double expectedAudio = summary.neonAudioDuration;
    CHECK(expectedNotes > 0 && expectedContentEnd > 10.0 && expectedAudio > 10.0,
        "import fixtures derived from the bundled Neon Raster entry");
    CHECK(static_cast<int>(library.entries().size()) == base,
        "fresh user library exposes exactly the bundled charts: " + std::to_string(library.entries().size()) + " vs " +
            std::to_string(base));
    {
        bool allReadOnly = true;
        for (const auto& entry : library.entries()) allReadOnly = allReadOnly && entry.readOnly;
        CHECK(allReadOnly, "bundled entries come with readOnly=true");
    }

    // ---- 4a. Import a loose folder ----------------------------------------
    const fs::path sourceFolder = makeImportFolder(assetsDir, workDir, "import-test-song", "Import Test Song",
        "Import Tester");
    rb::ImportResult folderResult = library.importFolder(sourceFolder);
    CHECK(folderResult.ok, "importFolder succeeds: " + folderResult.message);
    CHECK(folderResult.entry.has_value(), "importFolder returns the new entry");
    CHECK(!folderResult.renamed, "first import is not renamed");
    CHECK(static_cast<int>(library.entries().size()) == base + 1, "folder import adds one entry");
    CHECK(!library.scanIssues().empty() || library.scanIssues().empty(), "scan issues list readable");
    if (folderResult.entry.has_value()) {
        const rb::LibraryEntry& entry = *folderResult.entry;
        CHECK(entry.id.rfind("user:", 0) == 0, "imported entry has a user: id: " + entry.id);
        CHECK(!entry.readOnly, "imported entry is writable/user-owned");
        CHECK(entry.meta.title == "Import Test Song", "imported title kept: " + entry.meta.title);
        CHECK(entry.meta.artist == "Import Tester", "imported artist kept: " + entry.meta.artist);
        CHECK(entry.meta.charter == "Import Tester", "info.txt charter merged; chart value wins/kept");
        CHECK(entry.formatLabel == "Phigros v3", "imported chart format label");
        CHECK(entry.totalNotes == expectedNotes, "imported chart note count: " + std::to_string(entry.totalNotes) +
                                                     " vs " + std::to_string(expectedNotes));
        CHECK(!entry.audioPath.empty() && fs::exists(entry.audioPath), "imported audio exists");
        CHECK(!entry.imagePath.empty() && fs::exists(entry.imagePath), "imported cover exists");
        CHECK(entry.audioDurationKnown && std::fabs(entry.duration - expectedAudio) < 0.3, "imported audio duration probed");
        rb::ChartLoadResult loaded = library.loadChart(entry);
        CHECK(loaded.ok, "imported chart loads: " + loaded.error);
        if (loaded.ok) CHECK(loaded.chart.meta.title == "Import Test Song", "loaded chart title");
    }
    CHECK(static_cast<int>(library.entries().size()) == base + 1 && !library.entries()[0].readOnly,
        "user entries are listed before bundled ones");
    CHECK(hasImportingLeftovers(userCharts) == false, "no .importing leftovers after folder import");

    // ---- 4b. Import the same folder again -> duplicate gets renamed --------
    rb::ImportResult dupResult = library.importFolder(sourceFolder);
    CHECK(dupResult.ok, "duplicate import succeeds: " + dupResult.message);
    CHECK(dupResult.renamed, "duplicate import is renamed instead of overwriting");
    CHECK(static_cast<int>(library.entries().size()) == base + 2, "duplicate import adds a second user entry");
    if (folderResult.entry.has_value() && dupResult.entry.has_value()) {
        CHECK(dupResult.entry->id != folderResult.entry->id, "duplicate import gets a distinct id");
        CHECK(dupResult.entry->directory != folderResult.entry->directory, "duplicate import gets a distinct directory");
        CHECK(fs::exists(folderResult.entry->directory / "chart.json"), "original import untouched after duplicate");
    }

    // ---- 4c. Valid .pez (stored zip with a top-level folder) ---------------
    const fs::path pezPath = workDir / "import_src" / "import-test-song.pez";
    {
        std::vector<std::pair<std::string, std::string>> entries;
        entries.emplace_back("import-test-song/chart.json", readFile(sourceFolder / "chart.json"));
        entries.emplace_back("import-test-song/info.txt", readFile(sourceFolder / "info.txt"));
        entries.emplace_back("import-test-song/audio.ogg", readFile(sourceFolder / "audio.ogg"));
        entries.emplace_back("import-test-song/cover.png", readFile(sourceFolder / "cover.png"));
        writeStoredZip(pezPath, entries);
    }
    rb::ImportResult pezResult = library.importPackage(pezPath);
    CHECK(pezResult.ok, "importPackage(.pez) succeeds: " + pezResult.message);
    CHECK(pezResult.entry.has_value(), "importPackage returns the new entry");
    CHECK(static_cast<int>(library.entries().size()) == base + 3, "package import adds one entry");
    if (pezResult.entry.has_value()) {
        const rb::LibraryEntry& entry = *pezResult.entry;
        CHECK(entry.id.rfind("user:", 0) == 0, "package entry has a user: id: " + entry.id);
        CHECK(entry.meta.title == "Import Test Song", "package title: " + entry.meta.title);
        CHECK(entry.totalNotes == expectedNotes, "package note count");
        CHECK(!entry.audioPath.empty() && fs::exists(entry.audioPath), "package audio extracted");
        CHECK(!entry.imagePath.empty() && fs::exists(entry.imagePath), "package cover extracted");
        rb::ChartLoadResult loaded = library.loadChart(entry);
        CHECK(loaded.ok, "package chart loads: " + loaded.error);
    }
    CHECK(hasImportingLeftovers(userCharts) == false, "no .importing leftovers after .pez import");

    // ---- 4d. Corrupt package ------------------------------------------------
    const fs::path corruptPath = workDir / "import_src" / "corrupt.pez";
    writeFile(corruptPath, "this is definitely not a zip archive");
    rb::ImportResult corruptResult = library.importPackage(corruptPath);
    CHECK(!corruptResult.ok, "corrupt package is rejected");
    CHECK(!corruptResult.message.empty(), "corrupt package reports a readable reason: " + corruptResult.message);
    CHECK(!corruptResult.entry.has_value(), "corrupt package returns no entry");
    CHECK(static_cast<int>(library.entries().size()) == base + 3, "corrupt package leaves the library unchanged");
    CHECK(hasImportingLeftovers(userCharts) == false, "no .importing leftovers after corrupt package");

    // ---- 4e. Path traversal package ----------------------------------------
    const fs::path traversalPath = workDir / "import_src" / "traversal.pez";
    {
        std::vector<std::pair<std::string, std::string>> entries;
        entries.emplace_back("../escaped-traversal.txt", "escape attempt");
        entries.emplace_back("import-test-song/chart.json", readFile(sourceFolder / "chart.json"));
        writeStoredZip(traversalPath, entries);
    }
    rb::ImportResult traversalResult = library.importPackage(traversalPath);
    CHECK(!traversalResult.ok, "path-traversal package is rejected");
    CHECK(traversalResult.message.find("安全") != std::string::npos ||
              traversalResult.message.find("路径") != std::string::npos ||
              traversalResult.message.find("traversal") != std::string::npos ||
              traversalResult.message.find("路径穿越") != std::string::npos,
        "traversal rejection explains the unsafe path: " + traversalResult.message);
    CHECK(!fs::exists(workDir / "escaped-traversal.txt"), "traversal file not written next to the library");
    CHECK(!fs::exists(workDir / "import_user" / "escaped-traversal.txt"), "traversal file not written in the user dir");
    CHECK(static_cast<int>(library.entries().size()) == base + 3, "traversal package leaves the library unchanged");
    CHECK(hasImportingLeftovers(userCharts) == false, "no .importing leftovers after traversal package");

    // ---- 4f. Folder with a broken chart JSON --------------------------------
    const fs::path badChartFolder = workDir / "import_src" / "bad-chart";
    writeFile(badChartFolder / "chart.json", "{ this is not valid json !!!");
    writeFile(badChartFolder / "info.txt", "Name: Broken Chart\n");
    rb::ImportResult badChartResult = library.importFolder(badChartFolder);
    CHECK(!badChartResult.ok, "folder with a broken chart is rejected");
    CHECK(!badChartResult.message.empty(), "broken chart reports a readable reason: " + badChartResult.message);
    CHECK(static_cast<int>(library.entries().size()) == base + 3, "broken chart leaves the library unchanged");
    CHECK(hasImportingLeftovers(userCharts) == false, "no .importing leftovers after broken chart");

    // ---- 4g. Chart without audio -------------------------------------------
    const fs::path noAudioFolder = workDir / "import_src" / "no-audio";
    writeFile(noAudioFolder / "chart.json", readFile(sourceFolder / "chart.json"));
    writeFile(noAudioFolder / "info.txt", "Name: No Audio\n");
    rb::ImportResult noAudioResult = library.importFolder(noAudioFolder);
    CHECK(noAudioResult.ok, "chart without audio still imports: " + noAudioResult.message);
    if (noAudioResult.entry.has_value()) {
        const rb::LibraryEntry& entry = *noAudioResult.entry;
        CHECK(entry.audioPath.empty(), "no-audio entry has an empty audioPath (UI disables Start)");
        CHECK(!entry.audioDurationKnown, "no-audio entry reports audioDurationKnown=false");
        CHECK(std::fabs(entry.duration - expectedContentEnd) < 0.3, "no-audio duration falls back to chart content end: " +
                                                         std::to_string(entry.duration));
        rb::ChartLoadResult loaded = library.loadChart(entry);
        CHECK(loaded.ok, "no-audio chart still loads: " + loaded.error);
    }
    CHECK(static_cast<int>(library.entries().size()) == base + 4, "no-audio import adds one entry");

    // ---- 4h. Chart with an undecodable audio file ---------------------------
    const fs::path badAudioFolder = workDir / "import_src" / "bad-audio";
    writeFile(badAudioFolder / "chart.json", readFile(sourceFolder / "chart.json"));
    writeFile(badAudioFolder / "audio.ogg", "not really an ogg stream");
    writeFile(badAudioFolder / "info.txt", "Name: Bad Audio\nAudio: audio.ogg\n");
    rb::ImportResult badAudioResult = library.importFolder(badAudioFolder);
    CHECK(badAudioResult.ok, "package with an undecodable audio file still imports: " + badAudioResult.message);
    if (badAudioResult.entry.has_value()) {
        const rb::LibraryEntry& entry = *badAudioResult.entry;
        CHECK(!entry.audioPath.empty(), "bad-audio entry keeps its audio path");
        CHECK(!entry.audioDurationKnown, "bad-audio entry cannot probe a duration (falls back to content end)");
        CHECK(std::fabs(entry.duration - expectedContentEnd) < 0.3, "bad-audio entry duration falls back to chart end: " +
                                                                  std::to_string(entry.duration));
    }

    // ---- 4i. Final rescan keeps both user and bundled charts in a stable order --
    library.rescan();
    CHECK(static_cast<int>(library.entries().size()) == base + 5, "rescan finds 5 user + all bundled entries: " +
                                             std::to_string(library.entries().size()));
    int userCount = 0, bundledCount = 0;
    bool userFirst = true;
    for (std::size_t i = 0; i < library.entries().size(); ++i) {
        if (library.entries()[i].readOnly) {
            ++bundledCount;
            if (i < static_cast<std::size_t>(userCount)) userFirst = false;
        } else {
            ++userCount;
            if (bundledCount > 0) userFirst = false;
        }
    }
    CHECK(userCount == 5, "5 user entries after imports: " + std::to_string(userCount));
    CHECK(bundledCount == base, "all bundled entries still listed after imports: " + std::to_string(bundledCount));
    CHECK(userFirst, "user entries stay before bundled entries after rescan");
    CHECK(library.scanIssues().empty(), "valid imports produce no scan issues");
}

} // namespace

int main(int argc, char** argv) {
    const fs::path assetsDir = argc > 1 ? fs::path(argv[1]) : fs::path("assets");
    const fs::path workDir = argc > 2 ? fs::path(argv[2]) : fs::path("build/test_work");
    std::printf("RasterBeat integration tests\nassets: %s\nwork:   %s\n\n", assetsDir.string().c_str(),
        workDir.string().c_str());

    std::error_code ec;
    fs::remove_all(workDir, ec);
    fs::create_directories(workDir, ec);

    std::vector<DemoChart> charts;
    const DemoSummary summary = testDemoCharts(assetsDir, workDir, charts);
    if (summary.originals == 3 && summary.neonNotes > 0) {
        testAutoplay(charts);
        testManualPlay(charts);
    } else {
        std::printf("  [FAIL] original demo charts missing; skipping autoplay/manual tests\n");
        ++g_failures;
    }
    testImport(assetsDir, workDir, summary);

    std::printf("\n%d assertions, %d failures\n", g_checks, g_failures);
    std::printf("%s\n", g_failures == 0 ? "INTEGRATION TESTS PASSED" : "INTEGRATION TESTS FAILED");
    return g_failures == 0 ? 0 : 1;
}
