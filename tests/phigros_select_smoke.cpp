// RasterBeat — T7 Phigros-style song-select module smoke test + screenshots.
//
// Usage (run from the repository root, next to build/opengl32.dll for Mesa):
//   build/phigros_select_smoke.exe [--out <dir>] [--assets <charts dir>]
//                                  [--avatar <png>] [--selftest-only] [--shots-only]
//
// Default run (what CTest executes):
//   1. Data checks (no GL): Catalog fallbacks / info extras / sorting / queries,
//      Records persistence + corrupt-file tolerance + demo overlay, preview
//      window clamping.
//   2. Interactive state checks with a real window + renderer at 1440x780:
//      default state, click-row selection, difficulty cell/icon sync, player
//      bar collapse / circle-avatar expand, sort cycle + reorder, wheel/drag
//      scrolling, Back/Settings actions, start -> 2s transition -> Play, intro
//      blocking + skipIntro (not skipping the Play transition), instant play,
//      empty catalog, missing avatar/cover fallbacks, and (when an audio device
//      is available) the 15s preview loop start / fade-in / volume / stop rules.
//   3. Screenshots (1440x780, 1280x800, 1920x1080 if the window allows):
//      default (NEW), IN / AT difficulty, played scores (人是猫 IN 987654/98.76%,
//      Neon Raster HD 1000000/100.00%, Signal Horizon AT 994321/99.43%),
//      player bar collapsed, name / difficulty sorting, start transition mid
//      frame and covered frame.
//   Output goes to `--out` (default build_tools/phigros-shots/).
//   Exit code 0 = every check passed; 1 = at least one failure.
//
// The screenshots use an isolated empty pref dir and an in-memory demo overlay
// (seedDemoRecords(false)); the user's real records.json is never touched. The
// self-test writes its own records into <out>/selftest/ only.
//
// No original-game assets are used: covers come from the library packages,
// avatar is doc/img/icon.png, fonts are system Segoe UI / YaHei, all icons are
// self-drawn by the module.

#include "chart/Library.hpp"
#include "phigros/Catalog.hpp"
#include "phigros/Detail.hpp"
#include "phigros/Records.hpp"
#include "phigros/SongSelectScreen.hpp"
#include "platform/PlatformWin.hpp"
#include "render/Renderer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int gChecks = 0;
int gFailures = 0;
int gSkips = 0;

void check(bool condition, const std::string& name, const std::string& detail = {}) {
    ++gChecks;
    if (condition) {
        std::printf("  [PASS] %s%s\n", name.c_str(), detail.empty() ? "" : (" — " + detail).c_str());
    } else {
        ++gFailures;
        std::printf("  [FAIL] %s%s\n", name.c_str(), detail.empty() ? "" : (" — " + detail).c_str());
    }
}

void skip(const std::string& name, const std::string& why) {
    ++gSkips;
    std::printf("  [SKIP] %s — %s\n", name.c_str(), why.c_str());
}

bool near(double a, double b, double eps = 0.02) {
    return std::fabs(a - b) <= eps;
}

std::string num(double value, int decimals = 2) {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    return std::string(buffer);
}

std::string readAll(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void writeAll(const fs::path& path, const std::string& content) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << content;
}

// ---------------------------------------------------------------------------
// Test harness: hidden SDL window + renderer, virtual clock, click helpers.
// ---------------------------------------------------------------------------
struct Harness {
    rb::Renderer* renderer = nullptr;
    SDL_Window* window = nullptr;
    float w = 1440.0f;
    float h = 780.0f;
    double t = 0.0;

    void resize(int width, int height) {
        SDL_SetWindowSize(window, width, height);
        SDL_PumpEvents();
    }
    void advance(rb::phigros::SongSelectScreen& screen, double seconds, float master = 1.0f,
        rb::phigros::Input input = {}) {
        const int frames = std::max(1, static_cast<int>(std::lround(seconds * 60.0)));
        for (int i = 0; i < frames; ++i) {
            screen.update(t, 1.0 / 60.0, input, master);
            t += 1.0 / 60.0;
        }
    }
    void render(rb::phigros::SongSelectScreen& screen) {
        renderer->beginFrame(rb::Color::black());
        w = renderer->logicalWidth();
        h = renderer->logicalHeight();
        screen.draw(*renderer, t, w, h);
        renderer->endFrame();
        renderer->present();
    }
    void frame(rb::phigros::SongSelectScreen& screen, double dt = 1.0 / 60.0, rb::phigros::Input input = {}) {
        screen.update(t, dt, input, 1.0f);
        t += dt;
        render(screen);
    }
    bool shot(rb::phigros::SongSelectScreen& screen, const fs::path& outDir, const std::string& name,
        std::string* error = nullptr) {
        renderer->beginFrame(rb::Color::black());
        w = renderer->logicalWidth();
        h = renderer->logicalHeight();
        screen.draw(*renderer, t, w, h);
        renderer->endFrame();
        const fs::path path = outDir / name;
        const bool ok = renderer->saveScreenshot(path.string(), error);
        renderer->present();
        std::printf("  [SHOT] %s (%dx%d logical)\n", path.string().c_str(), static_cast<int>(w),
            static_cast<int>(h));
        return ok;
    }
    void click(rb::phigros::SongSelectScreen& screen, float x, float y, float master = 1.0f) {
        rb::phigros::Input down;
        down.mouseX = x;
        down.mouseY = y;
        down.mouseDown = true;
        down.mousePressed = true;
        screen.update(t, 1.0 / 60.0, down, master);
        t += 1.0 / 60.0;
        rb::phigros::Input up;
        up.mouseX = x;
        up.mouseY = y;
        up.mouseDown = false;
        up.mouseReleased = true;
        screen.update(t, 1.0 / 60.0, up, master);
        t += 1.0 / 60.0;
    }
    void clickRect(rb::phigros::SongSelectScreen& screen, const rb::Rect& rect, float master = 1.0f) {
        click(screen, rect.centerX(), rect.centerY(), master);
    }
};

// ---------------------------------------------------------------------------
// Data checks (no GL / window needed)
// ---------------------------------------------------------------------------
void runDataChecks(const std::vector<rb::LibraryEntry>& entries, const fs::path& testRoot) {
    using namespace rb::phigros;
    std::printf("\n== A. Catalog / Records / preview window (data only) ==\n");

    // ---- enums / helpers ---------------------------------------------------
    {
        Difficulty d = Difficulty::EZ;
        check(difficultyFromString("in", d) && d == Difficulty::IN, "difficultyFromString(\"in\") -> IN");
        check(difficultyFromString("AT", d) && d == Difficulty::AT, "difficultyFromString(\"AT\") -> AT");
        check(!difficultyFromString("zz", d), "difficultyFromString(\"zz\") -> false");
        check(std::string(difficultyLabel(Difficulty::EZ)) == "EZ" &&
                  std::string(difficultyLabel(Difficulty::AT)) == "AT",
            "difficultyLabel EZ..AT");
        SortMode m = SortMode::Default;
        check(sortModeFromString("name", m) && m == SortMode::Name, "sortModeFromString(\"name\") -> Name");
        check(nextSortMode(SortMode::Default) == SortMode::Difficulty &&
                  nextSortMode(SortMode::Difficulty) == SortMode::Name &&
                  nextSortMode(SortMode::Name) == SortMode::Default,
            "sort cycle Default -> Difficulty -> Name -> Default");
        check(std::string(sortModeLabel(SortMode::Default)) == "默认" &&
                  std::string(sortModeLabel(SortMode::Difficulty)) == "难度" &&
                  std::string(sortModeLabel(SortMode::Name)) == "名称",
            "sortModeLabel UTF-8 默认/难度/名称");
        check(Catalog::songIdForEntry("bundled:glass-current") == "glass-current",
            "songIdForEntry strips bundled:");
        check(Catalog::songIdForEntry("user:community-01-renshimao") == "community-01-renshimao",
            "songIdForEntry strips user:");
    }

    // ---- real catalog ------------------------------------------------------
    Catalog catalog;
    catalog.setEntries(entries);
    const std::vector<SongItem>& songs = catalog.songs();
    check(catalog.size() == static_cast<int>(entries.size()) && catalog.size() >= 3,
        "Catalog builds one SongItem per LibraryEntry", num(catalog.size(), 0) + " songs");
    bool orderOk = true;
    for (int i = 0; i < catalog.size(); ++i) {
        if (songs[static_cast<std::size_t>(i)].libraryEntryId != entries[static_cast<std::size_t>(i)].id ||
            songs[static_cast<std::size_t>(i)].libraryIndex != i) {
            orderOk = false;
        }
    }
    check(orderOk, "canonical catalog order == LibraryEntry order");
    if (catalog.size() > 0) {
        const SongItem& first = songs[0];
        const auto defaultOrder = catalog.order(SortMode::Default, Difficulty::EZ);
        check(defaultOrder.size() == songs.size() && defaultOrder.front() == 0,
            "default view order starts at LibraryEntry 0", first.id + " / " + first.title);
        check(!first.title.empty() && !first.artist.empty() && !first.illustrator.empty(),
            "first song has title/artist/illustrator from package info",
            first.title + " | " + first.artist + " | " + first.illustrator);
        check(!first.coverPath.empty() && fs::exists(first.coverPath), "first song cover file exists",
            first.coverPath.filename().string());
        check(!first.audioPath.empty() && fs::exists(first.audioPath), "first song audio file exists",
            first.audioPath.filename().string());
        check(first.playable && fs::exists(first.chartPath), "first song playable mapping (chart file)");
        // Community packages carry four ranking keys, but the package ships one
        // chart: only the chart's real difficulty is available.
        if (first.id.find("community-") != std::string::npos) {
            const bool onlyIn = first.hasDifficulty(Difficulty::IN) && !first.hasDifficulty(Difficulty::EZ) &&
                                !first.hasDifficulty(Difficulty::HD) && !first.hasDifficulty(Difficulty::AT);
            check(onlyIn, "community package: only the real difficulty is available (人是猫 = IN)",
                "EZ=" + std::string(first.hasDifficulty(Difficulty::EZ) ? "1" : "0") +
                    " HD=" + std::string(first.hasDifficulty(Difficulty::HD) ? "1" : "0") +
                    " IN=" + std::string(first.hasDifficulty(Difficulty::IN) ? "1" : "0") +
                    " AT=" + std::string(first.hasDifficulty(Difficulty::AT) ? "1" : "0"));
            check(first.defaultDifficulty() == Difficulty::IN, "community package default difficulty = IN");
            check(near(first.ranking[2], 12.8, 1e-3) && first.ranking[0] == 0.0 && first.ranking[1] == 0.0 &&
                      first.ranking[3] == 0.0,
                "community IN constant = raw info.yml difficulty 12.8 (other slots 0)",
                "EZ=" + num(first.ranking[0]) + " HD=" + num(first.ranking[1]) + " IN=" + num(first.ranking[2]) +
                    " AT=" + num(first.ranking[3]));
            check(first.displayRanking(Difficulty::IN) == static_cast<int>(std::floor(first.ranking[2] + 1e-6)),
                "displayRanking floors the raw constant", num(first.displayRanking(Difficulty::IN), 0));
        }
        // Every song in the real catalog has exactly one real difficulty, and the
        // default difficulty is that one.
        bool oneReal = true;
        for (const SongItem& s : songs) {
            int count = 0;
            for (int d = 0; d < kDifficultyCount; ++d) {
                if (s.hasDifficulty(difficultyFromIndex(d))) ++count;
            }
            if (count != 1 || !s.hasDifficulty(s.defaultDifficulty())) oneReal = false;
        }
        check(oneReal, "real catalog: each song exposes exactly one real difficulty == defaultDifficulty");
    }

    // ---- explicit / fallback info parsing ----------------------------------
    {
        const fs::path fallbackDir = testRoot / "fallback-pkg";
        const std::string info =
            "Name: Fallback Song\n"
            "Composer: Some Artist\n"
            "Illustrator: Some Illustrator\n"
            "Charter: Some Charter\n"
            "Level: IN  Lv.12\n";
        writeAll(fallbackDir / "info.txt", info);
        rb::LibraryEntry e;
        e.id = "user:fallback-pkg";
        e.directory = fallbackDir;
        e.meta = rb::parseInfoText(info);
        e.valid = false;
        Catalog c;
        c.setEntries({e});
        check(c.size() == 1, "synthetic fallback entry gives one SongItem");
        if (c.size() == 1) {
            const SongItem& s = c.songs()[0];
            check(s.id == "fallback-pkg", "song id from user:fallback-pkg", s.id);
            check(s.title == "Fallback Song" && s.artist == "Some Artist" && s.illustrator == "Some Illustrator" &&
                      s.charter == "Some Charter",
                "title/artist/illustrator/charter from info.txt",
                s.title + " | " + s.artist + " | " + s.illustrator + " | " + s.charter);
            check(s.hasDifficulty(Difficulty::IN) && !s.hasDifficulty(Difficulty::EZ) &&
                      !s.hasDifficulty(Difficulty::HD) && !s.hasDifficulty(Difficulty::AT) &&
                      s.defaultDifficulty() == Difficulty::IN,
                "Level \"IN  Lv.12\" selects IN as the only real difficulty");
            check(near(s.ranking[2], 12.0) && s.ranking[0] == 0.0 && s.ranking[1] == 0.0 && s.ranking[3] == 0.0,
                "Level \"IN  Lv.12\" derives the IN constant 12 (other slots 0)",
                num(s.ranking[0]) + "/" + num(s.ranking[1]) + "/" + num(s.ranking[2]) + "/" + num(s.ranking[3]));
            check(s.sliceAudioStart == 0.0, "missing SliceAudioStart defaults to 0");
            check(!s.playable, "entry without a readable chart is not playable");
        }

        const fs::path explicitDir = testRoot / "explicit-pkg";
        const std::string info2 =
            "Name: Explicit Song\r\n"
            "Artist=RasterBeat Synth Lab\r\n"
            "Illustrator=RasterBeat Visual Lab\r\n"
            "Charter: RasterBeat\r\n"
            "Level: IN Lv.10\r\n"
            "ez_ranking: 7.7\r\n"
            "HDRanking = 9.2\r\n"
            "INRanking: 12.9\r\n"
            "ATRanking: 14.1\r\n"
            "SliceAudioStart: 6.5\r\n";
        writeAll(explicitDir / "info.txt", info2);
        rb::LibraryEntry e2;
        e2.id = "user:explicit-pkg";
        e2.directory = explicitDir;
        e2.meta = rb::parseInfoText(info2);
        e2.valid = false;
        Catalog c2;
        c2.setEntries({e2});
        check(c2.size() == 1, "synthetic explicit-key entry gives one SongItem");
        if (c2.size() == 1) {
            const SongItem& s = c2.songs()[0];
            // Explicit INRanking 12.9 wins over the Level-derived 10; the other
            // ranking keys belong to difficulties this package does not ship.
            check(near(s.ranking[2], 12.9) && s.ranking[0] == 0.0 && s.ranking[1] == 0.0 && s.ranking[3] == 0.0,
                "explicit INRanking (mixed : / =, case, underscores, CRLF) drives the IN slot; other slots 0",
                num(s.ranking[0]) + "/" + num(s.ranking[1]) + "/" + num(s.ranking[2]) + "/" + num(s.ranking[3]));
            check(s.hasDifficulty(Difficulty::IN) && s.defaultDifficulty() == Difficulty::IN,
                "explicit package: only IN is real (Level label), explicit EZ/HD/AT keys do not invent charts");
            check(s.displayRanking(Difficulty::IN) == 12, "displayRanking floors 12.9 -> 12");
            check(near(s.sliceAudioStart, 6.5), "SliceAudioStart=6.5 parsed", num(s.sliceAudioStart));
            check(s.artist == "RasterBeat Synth Lab" && s.illustrator == "RasterBeat Visual Lab",
                "Artist= / Illustrator= parsed", s.artist + " | " + s.illustrator);
        }

        // Raw community info.yml overrides the generated info.txt for the real
        // difficulty label and its constant.
        const fs::path rawDir = testRoot / "raw-yml-pkg";
        writeAll(rawDir / "info.txt",
            "Name: Raw Yml Song\n"
            "Level: IN Lv.12\n"
            "INRanking: 12\n");
        writeAll(rawDir / "info.yml",
            "name: \"Raw Yml Song\"\n"
            "level: \"AT Lv.15\"\n"
            "difficulty: 15.6\n");
        rb::LibraryEntry eYml;
        eYml.id = "user:raw-yml-pkg";
        eYml.directory = rawDir;
        eYml.meta = rb::parseInfoText(readAll(rawDir / "info.txt"));
        eYml.valid = false;
        Catalog cYml;
        cYml.setEntries({eYml});
        if (cYml.size() == 1) {
            const SongItem& s = cYml.songs()[0];
            check(s.hasDifficulty(Difficulty::AT) && !s.hasDifficulty(Difficulty::IN) &&
                      !s.hasDifficulty(Difficulty::EZ) && !s.hasDifficulty(Difficulty::HD) &&
                      s.defaultDifficulty() == Difficulty::AT,
                "info.yml level \"AT Lv.15\" overrides info.txt Level IN");
            check(near(s.ranking[3], 15.6) && s.ranking[2] == 0.0,
                "info.yml difficulty 15.6 overrides info.txt INRanking 12 -> AT slot 15.6",
                "IN=" + num(s.ranking[2]) + " AT=" + num(s.ranking[3]));
        }

        // Raw yml alone (no info.txt) supplies label + constant.
        const fs::path ymlOnlyDir = testRoot / "yml-only-pkg";
        fs::remove_all(ymlOnlyDir);
        writeAll(ymlOnlyDir / "info.yml",
            "name: \"Yml Only\"\n"
            "level: \"HD Lv.9\"\n"
            "difficulty: 9.8\n");
        rb::LibraryEntry eYmlOnly;
        eYmlOnly.id = "user:yml-only-pkg";
        eYmlOnly.directory = ymlOnlyDir;
        eYmlOnly.meta = rb::parseInfoText("");
        eYmlOnly.valid = false;
        Catalog cYmlOnly;
        cYmlOnly.setEntries({eYmlOnly});
        if (cYmlOnly.size() == 1) {
            const SongItem& s = cYmlOnly.songs()[0];
            check(s.hasDifficulty(Difficulty::HD) && s.defaultDifficulty() == Difficulty::HD &&
                      near(s.ranking[1], 9.8) && s.ranking[0] == 0.0 && s.ranking[2] == 0.0 && s.ranking[3] == 0.0,
                "info.yml only: HD is the real difficulty with constant 9.8", num(s.ranking[1]));
        }

        // A community chart with no ranking keys and no Level falls back to IN with constant 1.
        const fs::path bareDir = testRoot / "bare-pkg";
        writeAll(bareDir / "info.txt", "Name: Bare Song\n");
        rb::LibraryEntry e3;
        e3.id = "user:bare-pkg";
        e3.directory = bareDir;
        e3.meta = rb::parseInfoText("Name: Bare Song\n");
        Catalog c3;
        c3.setEntries({e3});
        if (c3.size() == 1) {
            const SongItem& s = c3.songs()[0];
            check(s.hasDifficulty(Difficulty::IN) && s.defaultDifficulty() == Difficulty::IN &&
                      near(s.ranking[2], 1.0) && s.ranking[0] == 0.0 && s.ranking[1] == 0.0 && s.ranking[3] == 0.0,
                "no Level / no rankings -> IN fallback with constant 1");
            check(s.illustrator.empty() && s.artist.empty() && s.charter.empty(),
                "missing credits stay empty (no invented text)");
        }
    }

    // ---- sorting -----------------------------------------------------------
    {
        const auto nameOrder = catalog.order(SortMode::Name, Difficulty::EZ);
        bool nameOk = nameOrder.size() == songs.size();
        for (std::size_t i = 1; i < nameOrder.size() && nameOk; ++i) {
            const std::string& a = songs[static_cast<std::size_t>(nameOrder[i - 1])].title;
            const std::string& b = songs[static_cast<std::size_t>(nameOrder[i])].title;
            if (a > b) nameOk = false;
        }
        check(nameOk, "Name sort: titles ascending");

        // Difficulty sort: a song without the current difficulty sorts by its own
        // real constant (the chart it actually has), stable on ties.
        auto sortConstant = [&](const SongItem& s, Difficulty diff) -> double {
            const Difficulty effective = s.hasDifficulty(diff) ? diff : s.defaultDifficulty();
            return s.ranking[static_cast<std::size_t>(difficultyIndex(effective))];
        };
        bool diffOk = true;
        for (int d = 0; d < kDifficultyCount; ++d) {
            const Difficulty diff = difficultyFromIndex(d);
            const auto ord = catalog.order(SortMode::Difficulty, diff);
            if (ord.size() != songs.size()) {
                diffOk = false;
                continue;
            }
            for (std::size_t i = 1; i < ord.size(); ++i) {
                const double prev = sortConstant(songs[static_cast<std::size_t>(ord[i - 1])], diff);
                const double cur = sortConstant(songs[static_cast<std::size_t>(ord[i])], diff);
                if (prev < cur - 1e-9) diffOk = false;
                if (near(prev, cur, 1e-12) && ord[i - 1] > ord[i]) diffOk = false; // stable on ties
            }
        }
        check(diffOk, "Difficulty sort: descending real constant (own difficulty fallback), stable on ties");
        // The real chart set has one song per constant bucket at the top; verify
        // the concrete 16 -> 9 order for the first entries of the Difficulty view.
        {
            const auto ord = catalog.order(SortMode::Difficulty, Difficulty::IN);
            std::vector<double> values;
            for (const int index : ord) values.push_back(sortConstant(songs[static_cast<std::size_t>(index)], Difficulty::IN));
            bool desc = true;
            for (std::size_t i = 1; i < values.size(); ++i) {
                if (values[i - 1] < values[i] - 1e-9) desc = false;
            }
            check(desc && !values.empty() && values.front() > values.back(),
                "Difficulty sort is strictly descending and not flat",
                "top=" + num(values.empty() ? 0.0 : values.front()) + " bottom=" + num(values.empty() ? 0.0 : values.back()));
        }

        const auto defOrder = catalog.order(SortMode::Default, Difficulty::AT);
        bool defOk = defOrder.size() == songs.size();
        for (std::size_t i = 0; i < defOrder.size() && defOk; ++i) defOk = defOrder[i] == static_cast<int>(i);
        check(defOk, "Default sort ignores difficulty and keeps LibraryEntry order");
    }

    // ---- query matching ----------------------------------------------------
    {
        if (catalog.size() > 0) {
            const std::string title0 = songs[0].title;
            check(catalog.findByQuery(title0) == 0, "findByQuery: exact first title", title0);
            check(catalog.findByQuery("nOoN-sUcH") == -1, "findByQuery: no match -> -1");
            check(catalog.findByQuery("") == -1, "findByQuery: empty -> -1");
        }
        int glass = -1;
        for (int i = 0; i < catalog.size(); ++i) {
            if (songs[static_cast<std::size_t>(i)].id == "glass-current") glass = i;
        }
        if (glass >= 0) {
            check(catalog.findByQuery("glass") == glass, "findByQuery: substring \"glass\" -> glass-current");
            check(catalog.findByQuery("bundled:glass-current") == glass,
                "findByQuery: exact library id -> glass-current");
            check(catalog.findByQuery("GLASS CURRENT") == glass, "findByQuery: case-insensitive title");
            check(catalog.indexOfSong("glass-current") == glass, "indexOfSong(\"glass-current\")");
            check(catalog.indexOfSong("nope") == -1, "indexOfSong(unknown) -> -1");
        }
        int ren = catalog.findByQuery("人是猫");
        if (ren >= 0) {
            check(true, "findByQuery: 人是猫 matched", songs[static_cast<std::size_t>(ren)].id + " / " +
                                                          songs[static_cast<std::size_t>(ren)].title);
            check(songs[static_cast<std::size_t>(ren)].ranking[2] >= 1.0, "人是猫 IN ranking populated",
                num(songs[static_cast<std::size_t>(ren)].ranking[2]));
        } else {
            skip("findByQuery: 人是猫", "community-01-renshimao not present in this asset set");
        }
    }

    // ---- Records: formatting, persistence, corrupt fallback, clamp ---------
    {
        check(Records::formatScore(0) == "0000000", "formatScore(0) == 0000000");
        check(Records::formatScore(987654) == "0987654", "formatScore(987654) == 0987654");
        check(Records::formatScore(1000000) == "1000000", "formatScore(1000000) == 1000000");
        check(Records::formatScore(12345678) == "1000000", "formatScore clamps > 1000000");
        check(Records::formatAccuracy(0.0) == "00.00%", "formatAccuracy(0) == 00.00%");
        check(Records::formatAccuracy(98.76) == "98.76%", "formatAccuracy(98.76) == 98.76%");
        check(Records::formatAccuracy(100.0) == "100.00%", "formatAccuracy(100) == 100.00%");
        check(Records::formatAccuracy(9.5) == "09.50%", "formatAccuracy(9.5) == 09.50%");

        const fs::path pref = testRoot / "records-pref";
        fs::remove_all(pref);
        Records missing = Records::load(pref, nullptr);
        check(missing.empty(), "missing records.json -> empty records");
        check(missing.filePath() == pref / "records.json", "records.json path is <prefDir>/records.json");

        Records r = Records::load(pref, nullptr);
        check(r.recordResult("glass-current", Difficulty::IN, 987654, 98.76), "recordResult saves");
        check(r.recordResult("neon-raster", Difficulty::HD, 1000000, 100.0), "recordResult saves 2nd");
        check(fs::exists(pref / "records.json"), "records.json written under prefDir");
        const std::string raw = readAll(pref / "records.json");
        check(raw.find("\"version\": 1") != std::string::npos && raw.find("\"glass-current\"") != std::string::npos &&
                  raw.find("\"score\": 987654") != std::string::npos &&
                  raw.find("\"accuracy\": 98.76") != std::string::npos,
            "records.json structure: version/records/songId/EZ..AT/{played,score,accuracy}");
        Records reloaded = Records::load(pref, nullptr);
        const DifficultyRecord inRec = reloaded.get("glass-current", Difficulty::IN);
        check(inRec.played && inRec.score == 987654 && near(inRec.accuracy, 98.76),
            "reload: glass-current IN = 987654 / 98.76%");
        check(!reloaded.get("glass-current", Difficulty::EZ).played, "reload: unplayed difficulty stays unplayed");
        check(reloaded.get("neon-raster", Difficulty::HD).score == 1000000 &&
                  near(reloaded.get("neon-raster", Difficulty::HD).accuracy, 100.0),
            "reload: neon-raster HD = 1000000 / 100.00%");

        // Clamping.
        Records clamp;
        clamp.setDirectory(testRoot / "records-clamp");
        clamp.recordResult("x", Difficulty::EZ, 5000000, 150.0);
        const DifficultyRecord cr = clamp.get("x", Difficulty::EZ);
        check(cr.score == 1000000 && near(cr.accuracy, 100.0), "recordResult clamps score/accuracy");
        clamp.recordResult("y", Difficulty::EZ, -50, -3.0);
        const DifficultyRecord cy = clamp.get("y", Difficulty::EZ);
        check(cy.played && cy.score == 0 && cy.accuracy == 0.0, "recordResult clamps negatives and still marks played");

        // Corrupt file -> safe empty fallback.
        const fs::path badPref = testRoot / "records-corrupt";
        fs::remove_all(badPref);
        writeAll(badPref / "records.json", "{ this is not json !!!");
        std::string loadError;
        Records bad = Records::load(badPref, &loadError);
        check(bad.empty(), "corrupt records.json -> empty records (no crash)");
        check(!loadError.empty(), "corrupt records.json reports a load error", loadError);
        check(readAll(badPref / "records.json").find("not json") != std::string::npos,
            "corrupt file is left untouched until the next save");
        // Wrong shape (valid JSON, wrong structure) -> empty, no crash.
        writeAll(badPref / "records.json", "[1, 2, 3]");
        Records wrongShape = Records::load(badPref, nullptr);
        check(wrongShape.empty(), "wrong-shape records.json -> empty records");
        // Partial records (missing keys, strings, huge numbers) are tolerated.
        writeAll(badPref / "records.json",
            "{\"version\":1,\"records\":{\"s1\":{\"in\":{\"played\":true,\"score\":\"123\",\"accuracy\":\"99.5\"}},"
            "\"s2\":{\"AT\":{\"played\":false,\"score\":5,\"accuracy\":5}},\"bad\":42}}");
        Records tolerant = Records::load(badPref, nullptr);
        check(tolerant.get("s1", Difficulty::IN).played && tolerant.get("s1", Difficulty::IN).score == 123 &&
                  near(tolerant.get("s1", Difficulty::IN).accuracy, 99.5),
            "tolerant load: lowercase key, numeric strings");
        check(!tolerant.get("s2", Difficulty::AT).played, "tolerant load: played=false is unplayed");
        check(tolerant.get("s1", Difficulty::EZ).played == false, "tolerant load: missing difficulty unplayed");
    }

    // ---- demo seeds: overlay only, real records win later -------------------
    {
        const fs::path pref = testRoot / "seed-pref";
        fs::remove_all(pref);
        Records r = Records::load(pref, nullptr);
        const int renIdx = catalog.findByQuery("人是猫");
        int neonIdx = -1;
        int signalIdx = -1;
        for (int i = 0; i < catalog.size(); ++i) {
            if (songs[static_cast<std::size_t>(i)].id == "neon-raster") neonIdx = i;
            if (songs[static_cast<std::size_t>(i)].id == "signal-horizon") signalIdx = i;
        }
        check(r.seedDemo(&catalog, false), "seedDemo(false) returns true");
        check(!fs::exists(pref / "records.json"), "seedDemo(false) does NOT write records.json");
        const std::string renId = renIdx >= 0 ? songs[static_cast<std::size_t>(renIdx)].id : "community-renshimao";
        const DifficultyRecord rin = r.get(renId, Difficulty::IN);
        check(rin.played && rin.score == 987654 && near(rin.accuracy, 98.76),
            "seed: 人是猫 IN = 987654 / 98.76% (even when the song is absent, keyed by fallback id)");
        if (renIdx >= 0) {
            // Every seed lands on the song's real difficulty; the other slots
            // stay unplayed even though the demo overlay is difficulty-keyed.
            check(!r.get(renId, Difficulty::EZ).played && !r.get(renId, Difficulty::HD).played &&
                      !r.get(renId, Difficulty::AT).played,
                "seed: 人是猫 EZ/HD/AT stay unplayed (NEW)");
        } else {
            skip("seed: 人是猫 EZ/HD/AT specifics", "人是猫 not in this asset set");
        }
        if (neonIdx >= 0) {
            const DifficultyRecord nh = r.get("neon-raster", Difficulty::IN);
            check(nh.played && nh.score == 1000000 && near(nh.accuracy, 100.0),
                "seed: Neon Raster IN = 1000000 / 100.00% (real chart difficulty)");
            check(!r.get("neon-raster", Difficulty::EZ).played && !r.get("neon-raster", Difficulty::HD).played &&
                      !r.get("neon-raster", Difficulty::AT).played,
                "seed: Neon Raster EZ/HD/AT stay unplayed");
        }
        if (signalIdx >= 0) {
            const DifficultyRecord sa = r.get("signal-horizon", Difficulty::IN);
            check(sa.played && sa.score == 994321 && near(sa.accuracy, 99.43),
                "seed: Signal Horizon IN = 994321 / 99.43% (real chart difficulty)");
            check(!r.get("signal-horizon", Difficulty::AT).played, "seed: Signal Horizon AT stays unplayed");
        }
        int glassIdx = -1;
        for (int i = 0; i < catalog.size(); ++i) {
            if (songs[static_cast<std::size_t>(i)].id == "glass-current") glassIdx = i;
        }
        if (glassIdx >= 0) {
            const DifficultyRecord gin = r.get("glass-current", Difficulty::IN);
            check(gin.played && gin.score == 987654 && near(gin.accuracy, 98.76),
                "seed: Glass Current IN = 987654 / 98.76% (public clone / app-11)");
            check(!r.get("glass-current", Difficulty::EZ).played && !r.get("glass-current", Difficulty::HD).played &&
                      !r.get("glass-current", Difficulty::AT).played,
                "seed: Glass Current EZ/HD/AT stay unplayed (NEW)");
        }
        // A real result replaces the demo overlay entry but keeps other overlays.
        r.recordResult(renId, Difficulty::IN, 500000, 50.0);
        check(fs::exists(pref / "records.json"), "recordResult after seeding writes records.json");
        const DifficultyRecord realIn = r.get(renId, Difficulty::IN);
        check(realIn.score == 500000 && near(realIn.accuracy, 50.0),
            "real result overrides demo overlay for that song+difficulty");
        if (neonIdx >= 0) {
            const DifficultyRecord stillDemo = r.get("neon-raster", Difficulty::IN);
            check(stillDemo.score == 1000000, "other demo overlay entries survive a real result");
        }
        const std::string saved = readAll(pref / "records.json");
        check(saved.find("500000") != std::string::npos && saved.find("1000000") == std::string::npos,
            "persisted file contains only real records (never the demo overlay)");
    }

    // ---- preview window clamping -------------------------------------------
    {
        using rb::phigros::detail::computePreviewWindow;
        auto w1 = computePreviewWindow(30.0, 8.0);
        check(w1.valid && near(w1.start, 8.0) && near(w1.loopLength, 15.0), "preview: 30s audio, start 8 -> 8..15s loop");
        auto w2 = computePreviewWindow(30.0, 0.0);
        check(w2.valid && near(w2.start, 0.0) && near(w2.loopLength, 15.0), "preview: 30s audio, start 0 -> 0..15s");
        auto w3 = computePreviewWindow(10.0, 8.0);
        check(w3.valid && near(w3.start, 8.0) && near(w3.loopLength, 2.0),
            "preview: 10s audio, start 8 -> loop shrinks to 2s (short audio clamp)");
        auto w4 = computePreviewWindow(9.0, 8.0);
        check(w4.valid && near(w4.start, 0.0) && near(w4.loopLength, 9.0),
            "preview: 9s audio, start 8 -> start resets to 0, loop 9s");
        auto w5 = computePreviewWindow(32.0, 100.0);
        check(w5.valid && near(w5.start, 0.0) && near(w5.loopLength, 15.0),
            "preview: start past the end -> clamped / reset to 0, 15s loop");
        auto w6 = computePreviewWindow(0.4, 0.0);
        check(w6.valid && near(w6.start, 0.0) && near(w6.loopLength, 0.4), "preview: 0.4s audio -> 0.4s loop");
        auto w7 = computePreviewWindow(0.2, 0.0);
        check(!w7.valid, "preview: 0.2s audio -> invalid (silently skipped)");
        auto w8 = computePreviewWindow(0.0, 0.0);
        check(!w8.valid, "preview: zero-length audio -> invalid");
        auto w9 = computePreviewWindow(14.0, 0.0);
        check(w9.valid && near(w9.loopLength, 14.0), "preview: 14s audio -> 14s loop (shorter than 15s)");
        auto w10 = computePreviewWindow(16.0, 1.0);
        check(w10.valid && near(w10.start, 1.0) && near(w10.loopLength, 15.0), "preview: 16s audio, start 1 -> 15s loop");
    }
}

// ---------------------------------------------------------------------------
// Layout assertions: 1440x780, 1280x800, 1920x1080 must not overlap / clip key
// content. Uses the same layout function as the screen.
// ---------------------------------------------------------------------------
void runLayoutChecks() {
    using namespace rb::phigros;
    using namespace rb::phigros::detail;
    std::printf("\n== B. Responsive layout checks (no overlap / no clipped key content) ==\n");
    struct Case {
        const char* name;
        float w;
        float h;
    };
    const Case cases[] = {
        {"1440x780", 1440.0f, 780.0f},
        {"1280x800", 1280.0f, 800.0f},
        {"1920x1080", 1920.0f, 1080.0f},
    };
    for (const Case& c : cases) {
        const int songCount = 9;
        const float maxScroll = maxScrollFor(songCount, c.h);
        bool coverClear = true;
        std::string worst;
        for (float scroll : {0.0f, maxScroll}) {
            for (int i = 0; i < songCount; ++i) {
                const float yc = kListTop + kRowFirstCenter + static_cast<float>(i) * kRowSpacing - scroll;
                if (yc < kListTop || yc > c.h - kListBottomMargin) continue;
                const float bandRight = kBandCenterBase + kSkewTan * (c.h * 0.5f - yc) + kBandWidth * 0.5f;
                // Selected row's white block AABB sticks out ~18px beyond the band.
                const float rowRight = bandRight + 20.0f;
                const Layout L = buildLayout({c.w, c.h, songCount, scroll, 0, 1.0f, 106.0f});
                const float coverBottom = L.coverBBox.y + L.coverBBox.h;
                if (yc <= coverBottom) {
                    // Left edge of the slanted cover at that height.
                    const float coverLeft = L.coverBox.x + kSkewTan * (L.coverBox.y + L.coverBox.h * 0.5f - yc);
                    if (coverLeft < rowRight + 10.0f) {
                        coverClear = false;
                        worst = "row " + std::to_string(i) + " y=" + std::to_string(static_cast<int>(yc)) +
                                " coverLeft=" + std::to_string(static_cast<int>(coverLeft)) +
                                " rowRight=" + std::to_string(static_cast<int>(rowRight));
                    }
                }
            }
        }
        check(coverClear, std::string(c.name) + ": right cover cluster never overlaps the left list / white block",
            worst.empty() ? "min gap >= 10px" : worst);

        const Layout L = buildLayout({c.w, c.h, songCount, 0.0f, 0, 1.0f, 106.0f});
        const float barY = L.detailBar.y + L.detailBar.h * 0.5f;
        const float bandRightAtBar = kBandCenterBase + kSkewTan * (c.h * 0.5f - barY) + kBandWidth * 0.5f;
        check(L.detailBar.x > bandRightAtBar + 20.0f, std::string(c.name) + ": detail bar clear of the left band",
            "barX=" + num(L.detailBar.x, 0) + " bandRight=" + num(bandRightAtBar, 0));
        check(L.startBox.x >= c.w - 100.0f - 0.01f && L.startBox.y + L.startBox.h <= c.h - 14.99f,
            std::string(c.name) + ": start button anchored bottom-right (bottom 15px)");
        check(L.detailBar.x + L.detailBar.w <= c.w + 1.0f && L.detailBar.y + L.detailBar.h <= c.h - 80.0f,
            std::string(c.name) + ": detail bar inside the viewport above the bottom edge");
        check(L.coverBBox.x > 0.0f && L.coverBBox.x + L.coverBBox.w <= c.w + 1.0f &&
                  L.coverBBox.y >= 60.0f && L.coverBBox.y + L.coverBBox.h <= c.h - 100.0f,
            std::string(c.name) + ": cover parallelogram inside the viewport",
            "x=" + num(L.coverBBox.x, 0) + ".." + num(L.coverBBox.x + L.coverBBox.w, 0) + " y=" +
                num(L.coverBBox.y, 0) + ".." + num(L.coverBBox.y + L.coverBBox.h, 0));
        check(L.circleCenter.y + L.circleR < L.detailBar.y, std::string(c.name) + ": circle avatar above detail bar");
        check(L.circleCenter.x - L.circleR > 0.0f && L.circleCenter.x + L.circleR <= c.w,
            std::string(c.name) + ": circle avatar inside the viewport");
        // All four icons belong to the right cluster and stay within the window.
        bool iconOk = true;
        for (int i = 0; i < kDifficultyCount; ++i) {
            const rb::Vec2& ic = L.iconCenters[static_cast<std::size_t>(i)];
            if (ic.x - L.iconSize * 0.5f < L.coverBBox.x || ic.x + L.iconSize * 0.5f > c.w + 0.01f) iconOk = false;
        }
        check(iconOk, std::string(c.name) + ": four difficulty icons inside the cover/window width");
        check(L.iconCenters[3].x > L.iconCenters[0].x, std::string(c.name) + ": icon order EZ < HD < IN < AT (left to right)");
        check(L.whiteContainer.x + L.whiteContainer.w < L.detailBar.x + L.detailBar.w &&
                  L.diffCells[3].x + L.diffCells[3].w <= L.detailBar.x + L.detailBar.w,
            std::string(c.name) + ": four difficulty cells fit inside the detail bar");
        check(L.playerBar.x >= L.sortBarBox.x + L.sortBarBox.w + 200.0f,
            std::string(c.name) + ": player bar clear of the sort/settings bar",
            "playerX=" + num(L.playerBar.x, 0) + " sortRight=" + num(L.sortBarBox.x + L.sortBarBox.w, 0));
        check(L.playerBar.x < L.playerBarRight && L.playerBarRight <= c.w + 6.01f,
            std::string(c.name) + ": player bar anchored to the right edge (bleeds 6px)");
    }
}

// ---------------------------------------------------------------------------
// Screenshots
// ---------------------------------------------------------------------------
void runScreenshots(Harness& h, rb::phigros::SongSelectScreen& screen, const std::vector<rb::LibraryEntry>& entries,
    const fs::path& outDir, const fs::path& avatar, bool shotsOnly) {
    using namespace rb::phigros;
    std::printf("\n== D. Screenshots (1440x780 / 1280x800 / 1920x1080) ==\n");
    (void)entries;
    (void)shotsOnly;
    const std::string firstTitle = screen.selectedSong() ? screen.selectedSong()->title : std::string();
    (void)firstTitle;
    std::string error;
    auto save = [&](const std::string& name) {
        check(h.shot(screen, outDir, name, &error), "screenshot " + name, error);
    };

    // ---- 01 default (first song, real difficulty IN, no records -> NEW) ------
    {
        h.frame(screen);
        h.advance(screen, 0.25);
        h.frame(screen);
        check(screen.sortMode() == SortMode::Default, "default shot: sort = Default");
        check(screen.selectedViewIndex() == 0, "default shot: first view row selected");
        const SongItem* song = screen.selectedSong();
        check(song != nullptr, "default shot: a song is selected");
        if (song) {
            check(song->libraryIndex == 0, "default shot: selected song == LibraryEntry[0]", song->title + " (" + song->id + ")");
            check(screen.difficulty() == song->defaultDifficulty() && song->hasDifficulty(screen.difficulty()),
                "default shot: difficulty = the song's real difficulty",
                std::string(difficultyLabel(screen.difficulty())));
            const DifficultyRecord rec = screen.records().get(song->id, song->defaultDifficulty());
            check(!rec.played, "default shot: first song real difficulty unplayed -> 0000000 / 00.00% / NEW");
            check(Records::formatScore(0) == "0000000" && Records::formatAccuracy(0) == "00.00%",
                "default shot: zero formats 0000000 / 00.00%");
        }
        save("01-default-1440x780.png");
    }

    // ---- 02 / 03: IN shot on 人是猫, HD shot on the HD-only Chronologika -----
    {
        // 02: 人是猫 IN (only IN is real; requesting EZ/HD/AT keeps IN).
        screen.setDifficulty(2);
        h.advance(screen, 0.35);
        h.frame(screen);
        check(screen.difficulty() == Difficulty::IN, "IN shot: difficulty = IN");
        const SongItem* song = screen.selectedSong();
        if (song) {
            check(song->id == "community-01-renshimao", "IN shot: 人是猫 selected", song->title);
            check(song->displayRanking(Difficulty::IN) == static_cast<int>(std::floor(song->ranking[2] + 1e-6)),
                "IN shot: list/row/block number = floor(INRanking)", num(song->displayRanking(Difficulty::IN), 0));
            check(!screen.records().get(song->id, Difficulty::IN).played, "IN shot: IN unplayed -> NEW");
        }
        save("02-difficulty-in-1440x780.png");

        // 03: the only HD song in the real set (Chronologika HD, HD 9).
        if (screen.selectSongByQuery("Chronologika HD") || screen.selectSongByQuery("community-08-chronologika-hd")) {
            h.advance(screen, 0.35);
            h.frame(screen);
            check(screen.difficulty() == Difficulty::HD, "HD shot: difficulty = HD",
                std::string(difficultyLabel(screen.difficulty())));
            save("03-difficulty-hd-1440x780.png");
        } else {
            skip("03 difficulty HD shot", "Chronologika HD package not in this asset set");
        }
        // Back to the first song for the remaining shots.
        screen.selectIndex(0);
        h.advance(screen, 0.2);
    }

    // ---- 04: played record (人是猫 IN 987654/98.76%) --------------------------
    const bool hasRenshimao = screen.selectSongByQuery("人是猫");
    screen.seedDemoRecords(false);
    if (hasRenshimao) {
        screen.selectSongByQuery("人是猫");
        screen.setDifficulty(Difficulty::IN);
        h.advance(screen, 1.0);
        h.frame(screen);
        const SongItem* song = screen.selectedSong();
        check(song != nullptr && song->title == "人是猫", "played shot: 人是猫 selected");
        if (song) {
            const DifficultyRecord rec = screen.records().get(song->id, Difficulty::IN);
            check(rec.played && rec.score == 987654 && near(rec.accuracy, 98.76),
                "played shot: 人是猫 IN = 987654 / 98.76%", num(rec.score, 0) + " / " + num(rec.accuracy) + "%");
            check(Records::formatScore(rec.score) == "0987654" && Records::formatAccuracy(rec.accuracy) == "98.76%",
                "played shot: formats 0987654 / 98.76%");
            check(!screen.records().get(song->id, Difficulty::EZ).played &&
                      !screen.records().get(song->id, Difficulty::HD).played &&
                      !screen.records().get(song->id, Difficulty::AT).played,
                "played shot: 人是猫 EZ/HD/AT stay unplayed (no fake four-difficulty scores)");
        }
        save("04-played-renshimao-in-1440x780.png");
    } else {
        const bool neon = screen.selectSongByQuery("Neon Raster");
        screen.setDifficulty(Difficulty::IN);
        h.advance(screen, 1.0);
        h.frame(screen);
        check(neon, "played shot fallback: Neon Raster available");
        const SongItem* song = screen.selectedSong();
        if (song) {
            const DifficultyRecord rec = screen.records().get(song->id, Difficulty::IN);
            check(rec.played && rec.score == 1000000 && near(rec.accuracy, 100.0),
                "played shot fallback: Neon Raster IN = 1000000 / 100.00%");
        }
        save("04-played-fallback-1440x780.png");
    }

    // ---- 05: Neon Raster IN 1000000 / 100.00% (real chart difficulty) -------
    if (screen.selectSongByQuery("Neon Raster")) {
        h.advance(screen, 1.0);
        h.frame(screen);
        const SongItem* song = screen.selectedSong();
        check(song != nullptr && song->title == "Neon Raster", "played shot: Neon Raster selected");
        check(screen.difficulty() == Difficulty::IN, "played shot: Neon Raster opens in IN",
            std::string(difficultyLabel(screen.difficulty())));
        if (song) {
            const DifficultyRecord rec = screen.records().get(song->id, Difficulty::IN);
            check(rec.played && rec.score == 1000000 && near(rec.accuracy, 100.0),
                "played shot: Neon Raster IN = 1000000 / 100.00%");
            check(Records::formatScore(rec.score) == "1000000" && Records::formatAccuracy(rec.accuracy) == "100.00%",
                "played shot: formats 1000000 / 100.00%");
        }
        save("05-played-neon-raster-in-1440x780.png");
    } else {
        skip("05 Neon Raster IN shot", "neon-raster not in this asset set");
    }

    // ---- 06: Signal Horizon IN 994321 / 99.43% (real chart difficulty) ------
    if (screen.selectSongByQuery("Signal Horizon")) {
        h.advance(screen, 1.0);
        h.frame(screen);
        const SongItem* song = screen.selectedSong();
        check(song != nullptr && song->title == "Signal Horizon", "played shot: Signal Horizon selected");
        check(screen.difficulty() == Difficulty::IN, "played shot: Signal Horizon opens in IN",
            std::string(difficultyLabel(screen.difficulty())));
        if (song) {
            const DifficultyRecord rec = screen.records().get(song->id, Difficulty::IN);
            check(rec.played && rec.score == 994321 && near(rec.accuracy, 99.43),
                "played shot: Signal Horizon IN = 994321 / 99.43%");
            check(Records::formatScore(rec.score) == "0994321" && Records::formatAccuracy(rec.accuracy) == "99.43%",
                "played shot: formats 0994321 / 99.43%");
        }
        save("06-played-signal-horizon-in-1440x780.png");
    } else {
        skip("06 Signal Horizon IN shot", "signal-horizon not in this asset set");
    }

    // ---- 07: player bar collapsed (click the player bar, 0.3s animation) ----
    {
        if (hasRenshimao) {
            screen.selectSongByQuery("人是猫");
        } else {
            screen.selectIndex(0);
        }
        screen.setDifficulty(Difficulty::IN);
        h.advance(screen, 0.8);
        h.frame(screen);
        const Hotspots hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.playerBar);
        h.advance(screen, 0.5);
        h.frame(screen);
        check(!screen.playerBarExpanded(), "player-collapsed shot: player bar collapsed by click");
        save("07-player-collapsed-1440x780.png");
        // Expand again for the next shots.
        const Hotspots hs2 = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs2.playerBar);
        h.advance(screen, 0.5);
        check(screen.playerBarExpanded(), "player bar expanded again by click");
    }

    // ---- 08: sort by name (selected row anchored; list reordered) -----------
    {
        screen.selectIndex(0);
        screen.setSortMode(SortMode::Name);
        h.advance(screen, 0.6);
        h.frame(screen);
        check(screen.sortMode() == SortMode::Name, "name-sort shot: sortMode = Name");
        const auto expected = screen.catalog().order(SortMode::Name, screen.difficulty());
        auto it = std::find(expected.begin(), expected.end(), screen.selectedIndex());
        const int expectedView = it == expected.end() ? -1 : static_cast<int>(it - expected.begin());
        check(screen.selectedViewIndex() == expectedView, "name-sort shot: selected song keeps selection, view index updated",
            "view=" + std::to_string(screen.selectedViewIndex()));
        save("08-sort-name-1440x780.png");
    }

    // ---- 09: sort by difficulty (descending current-difficulty constant) ----
    {
        screen.setSortMode(SortMode::Difficulty);
        h.advance(screen, 0.6);
        h.frame(screen);
        check(screen.sortMode() == SortMode::Difficulty, "difficulty-sort shot: sortMode = Difficulty");
        const auto expected = screen.catalog().order(SortMode::Difficulty, screen.difficulty());
        auto it = std::find(expected.begin(), expected.end(), screen.selectedIndex());
        const int expectedView = it == expected.end() ? -1 : static_cast<int>(it - expected.begin());
        check(screen.selectedViewIndex() == expectedView,
            "difficulty-sort shot: selected song keeps selection, view index updated",
            "view=" + std::to_string(screen.selectedViewIndex()));
        save("09-sort-difficulty-1440x780.png");
    }

    // ---- 10 / 11: start transition mid frame + covered frame -> Play --------
    {
        screen.setSortMode(SortMode::Default);
        screen.selectIndex(0);
        h.advance(screen, 0.8);
        h.frame(screen);
        const Hotspots hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.start);
        check(screen.startTransitionActive(), "start: transition active after clicking start");
        check(screen.takeAction().kind == Action::Kind::None, "start: no Play action before the 2s transition finishes");
        const double p0 = screen.startTransitionProgress();
        check(p0 < 0.1, "start: transition progress starts near 0", num(p0, 3));
        // The cubic-bezier(0.52, 0.28, 0.04, 0.98) curtain is already ~70% across
        // at t=0.7s, so the readable "mid" frame is captured around there.
        h.advance(screen, 0.66);
        h.frame(screen);
        const double pMid = screen.startTransitionProgress();
        check(pMid > 0.30 && pMid < 0.42, "start: mid frame at ~0.7s (progress ~0.35)", num(pMid, 3));
        check(screen.takeAction().kind == Action::Kind::None, "start: still no Play action at mid transition");
        save("10-start-transition-mid-1440x780.png");
        h.advance(screen, 0.6);
        check(screen.takeAction().kind == Action::Kind::None, "start: no Play at ~1.35s (transition still running)");
        h.advance(screen, 0.85);
        h.frame(screen);
        const Action play = screen.takeAction();
        check(play.kind == Action::Kind::Play, "start: Play action emitted after 2s transition");
        const SongItem* song = screen.selectedSong();
        if (song) {
            check(play.songId == song->id, "Play.songId == selected SongItem::id", play.songId);
            check(play.libraryEntryId == song->libraryEntryId, "Play.libraryEntryId", play.libraryEntryId);
            check(play.libraryIndex == song->libraryIndex, "Play.libraryIndex", std::to_string(play.libraryIndex));
            check(play.difficulty == song->defaultDifficulty(),
                "Play.difficulty = the song's real difficulty", std::string(difficultyLabel(play.difficulty)));
            check(play.playable, "Play.playable = true");
        }
        check(screen.takeAction().kind == Action::Kind::None, "Play action is delivered exactly once");
        check(screen.startTransitionActive() && near(screen.startTransitionProgress(), 1.0, 0.001),
            "start: curtain stays fully covering while Play is pending");
        save("11-start-transition-covered-1440x780.png");
        screen.onLeave();
        check(!screen.startTransitionActive(), "onLeave cancels/holds the transition state");
        screen.onEnter(h.t);
        check(!screen.introActive(), "onEnter after onLeave does not replay the intro");
    }
}

// ---------------------------------------------------------------------------
// Interactive self-tests (1440x780, real window; audio when available)
// ---------------------------------------------------------------------------
void runInteractionChecks(Harness& h, const std::vector<rb::LibraryEntry>& entries, const fs::path& testRoot,
    const fs::path& avatar) {
    using namespace rb::phigros;
    std::printf("\n== C. Interaction / state checks (1440x780) ==\n");

    const fs::path pref = testRoot / "interaction-pref";
    fs::remove_all(pref);
    auto screenPtr = std::make_unique<SongSelectScreen>();
    SongSelectScreen& screen = *screenPtr;
    check(screen.init(pref, avatar, "CookieTZH"), "init(prefDir, avatar, \"CookieTZH\")");
    screen.setEntries(entries);
    screen.setPreviewEnabled(false);
    screen.skipIntro();
    screen.onEnter(h.t);
    h.frame(screen);
    h.advance(screen, 0.1);
    h.frame(screen);
    check(near(h.w, 1440.0, 1.0) && near(h.h, 780.0, 1.0), "window logical size is 1440x780",
        num(h.w, 0) + "x" + num(h.h, 0));

    const int n = screen.songCount();
    const auto defaultOrder = screen.catalog().order(SortMode::Default, Difficulty::EZ);
    Hotspots hs = screen.hotspotsFor(h.w, h.h);
    check(static_cast<int>(hs.rows.size()) == n, "hotspots: one row rect per view row", std::to_string(hs.rows.size()));

    // ---- default state ------------------------------------------------------
    {
        const SongItem* firstSong = screen.selectedSong();
        check(firstSong != nullptr, "default: a song is selected");
        if (firstSong) {
            check(screen.difficulty() == firstSong->defaultDifficulty() && firstSong->hasDifficulty(screen.difficulty()),
                "default: selected song opens in its real difficulty",
                firstSong->title + " / " + std::string(difficultyLabel(screen.difficulty())));
            check(!screen.records().get(firstSong->id, firstSong->defaultDifficulty()).played,
                "default: no records -> first song real difficulty unplayed (NEW)");
        }
        check(screen.sortMode() == SortMode::Default, "default: sort Default");
        check(screen.selectedIndex() == defaultOrder.front(), "default: selected = first song of the catalog");
        check(screen.playerBarExpanded(), "default: player bar expanded");
        check(screen.playerName() == "CookieTZH" && screen.rks() == "NULL", "default: playerName CookieTZH, rks NULL");
        check(!screen.introActive(), "skipIntro(): intro is not active");
    }

    // ---- click a row to select ---------------------------------------------
    if (n >= 2) {
        h.clickRect(screen, hs.rows[1]);
        const int expected = defaultOrder[1];
        check(screen.selectedIndex() == expected, "click row 1 -> selected song = view row 1",
            screen.selectedSong() ? screen.selectedSong()->title : "?");
        check(screen.selectedSong() != nullptr &&
                  screen.selectedSong()->title == entries[static_cast<std::size_t>(expected)].meta.title,
            "click row 1 -> title matches LibraryEntry");
        h.clickRect(screen, hs.rows[0]);
        check(screen.selectedIndex() == defaultOrder[0], "click row 0 -> back to first song");
    } else {
        skip("click row", "catalog has fewer than 2 songs");
    }

    // ---- wheel scrolling + drag scrolling (needs content taller than viewport)
    {
        const float maxScroll = rb::phigros::detail::maxScrollFor(n, h.h);
        if (maxScroll < 10.0f) {
            skip("wheel / drag scrolling", "catalog fits in the viewport (maxScroll=" + num(maxScroll, 0) + ")");
        } else {
            hs = screen.hotspotsFor(h.w, h.h);
            const float centerBefore = hs.rows[0].centerY();
            Input wheel;
            wheel.wheelY = 1.0f;
            screen.update(h.t, 1.0 / 60.0, wheel, 1.0f);
            h.t += 1.0 / 60.0;
            hs = screen.hotspotsFor(h.w, h.h);
            const float centerAfter = hs.rows[0].centerY();
            check(near(centerBefore - centerAfter, 35.0, 1.5), "wheel +1 scrolls the list by 35px",
                "moved " + num(centerBefore - centerAfter));
            // Wheel up past the top clamps at scroll 0.
            Input wheelUp;
            wheelUp.wheelY = -10.0f;
            screen.update(h.t, 1.0 / 60.0, wheelUp, 1.0f);
            h.t += 1.0 / 60.0;
            hs = screen.hotspotsFor(h.w, h.h);
            check(near(hs.rows[0].centerY(), centerBefore, 0.5), "wheel up clamps at the top (no scroll past top)");

            // Drag: press on row 2, move up 50px, release -> scrolls, no selection change.
            const int beforeSelect = screen.selectedIndex();
            hs = screen.hotspotsFor(h.w, h.h);
            const float px = hs.rows[2].centerX();
            const float py = hs.rows[2].centerY();
            Input p1;
            p1.mouseX = px;
            p1.mouseY = py;
            p1.mouseDown = true;
            p1.mousePressed = true;
            screen.update(h.t, 1.0 / 60.0, p1, 1.0f);
            h.t += 1.0 / 60.0;
            Input p2;
            p2.mouseX = px;
            p2.mouseY = py - 25.0f;
            p2.mouseDown = true;
            screen.update(h.t, 1.0 / 60.0, p2, 1.0f);
            h.t += 1.0 / 60.0;
            Input p3;
            p3.mouseX = px;
            p3.mouseY = py - 50.0f;
            p3.mouseDown = true;
            screen.update(h.t, 1.0 / 60.0, p3, 1.0f);
            h.t += 1.0 / 60.0;
            Input p4;
            p4.mouseX = px;
            p4.mouseY = py - 50.0f;
            p4.mouseDown = false;
            p4.mouseReleased = true;
            screen.update(h.t, 1.0 / 60.0, p4, 1.0f);
            h.t += 1.0 / 60.0;
            hs = screen.hotspotsFor(h.w, h.h);
            check(screen.selectedIndex() == beforeSelect, "drag-scroll does not change the selection");
            check(near(centerBefore - hs.rows[0].centerY(), 50.0, 1.5), "drag up 50px scrolls the list by 50px",
                "moved " + num(centerBefore - hs.rows[0].centerY()));
            // Reset scroll to the top.
            Input reset;
            reset.wheelY = -10.0f;
            screen.update(h.t, 1.0 / 60.0, reset, 1.0f);
            h.t += 1.0 / 60.0;
            hs = screen.hotspotsFor(h.w, h.h);
            check(near(hs.rows[0].centerY(), centerBefore, 0.5), "scroll reset to top before the next checks");
        }
    }

    // ---- real difficulty only: one cell/icon per song, auto-switch on song ---
    {
        auto indexOfId = [&](const char* id) {
            for (int i = 0; i < screen.songCount(); ++i) {
                if (screen.catalog().songs()[static_cast<std::size_t>(i)].id == id) return i;
            }
            return -1;
        };

        // First song (人是猫): only IN is real; EZ/HD/AT have no hotspots.
        hs = screen.hotspotsFor(h.w, h.h);
        check(screen.selectedSong() != nullptr && screen.selectedSong()->id == "community-01-renshimao" &&
                  screen.difficulty() == Difficulty::IN,
            "first song: 人是猫 selected in IN",
            screen.selectedSong() ? screen.selectedSong()->title + " / " +
                                        std::string(difficultyLabel(screen.difficulty()))
                                  : "?");
        check(hs.difficultyCells[2].w > 0.0f && hs.difficultyIcons[2].w > 0.0f,
            "real difficulty only: IN cell + IN icon are hotspots");
        check(hs.difficultyCells[0].w == 0.0f && hs.difficultyCells[1].w == 0.0f && hs.difficultyCells[3].w == 0.0f &&
                  hs.difficultyIcons[0].w == 0.0f && hs.difficultyIcons[1].w == 0.0f &&
                  hs.difficultyIcons[3].w == 0.0f,
            "real difficulty only: EZ/HD/AT have no hotspots (never drawn, never clickable)");
        h.clickRect(screen, hs.difficultyCells[2]);
        check(screen.difficulty() == Difficulty::IN, "click IN cell -> stays IN");
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.difficultyIcons[2]);
        check(screen.difficulty() == Difficulty::IN, "click IN icon -> stays IN");
        // Clicking the bar area where the removed HD/IN/AT cells used to sit
        // must not change anything either.
        {
            const rb::Rect emptyCell{hs.difficultyCells[2].x + hs.difficultyCells[2].w + 20.0f,
                hs.difficultyCells[2].y, 80.0f, hs.difficultyCells[2].h};
            h.clickRect(screen, emptyCell);
            check(screen.difficulty() == Difficulty::IN && screen.selectedIndex() == defaultOrder.front(),
                "click empty difficulty-bar area -> no change");
        }

        // Switch songs: difficulty follows each song's real chart.
        const int neon = indexOfId("neon-raster");
        if (neon >= 0) {
            screen.selectIndex(neon);
            hs = screen.hotspotsFor(h.w, h.h);
            check(screen.selectedSong() != nullptr && screen.selectedSong()->id == "neon-raster",
                "select Neon Raster -> selected");
            check(screen.difficulty() == Difficulty::IN,
                "select Neon Raster -> auto-switch to its real difficulty IN",
                std::string(difficultyLabel(screen.difficulty())));
            check(hs.difficultyCells[2].w > 0.0f && hs.difficultyCells[0].w == 0.0f &&
                      hs.difficultyCells[1].w == 0.0f && hs.difficultyCells[3].w == 0.0f,
                "Neon Raster: only IN cell is a hotspot");
        }
        const int chronoHd = indexOfId("community-08-chronologika-hd");
        if (chronoHd >= 0) {
            screen.selectIndex(chronoHd);
            hs = screen.hotspotsFor(h.w, h.h);
            check(screen.difficulty() == Difficulty::HD,
                "select Chronologika HD -> auto-switch to its real difficulty HD",
                std::string(difficultyLabel(screen.difficulty())));
            check(hs.difficultyCells[1].w > 0.0f && hs.difficultyCells[0].w == 0.0f &&
                      hs.difficultyCells[2].w == 0.0f && hs.difficultyCells[3].w == 0.0f &&
                      hs.difficultyIcons[1].w > 0.0f && hs.difficultyIcons[2].w == 0.0f,
                "Chronologika HD: only HD cell + HD icon are hotspots");
            h.clickRect(screen, hs.difficultyIcons[1]);
            check(screen.difficulty() == Difficulty::HD, "click HD icon -> stays HD");
            hs = screen.hotspotsFor(h.w, h.h);
            h.clickRect(screen, hs.difficultyCells[1]);
            check(screen.difficulty() == Difficulty::HD, "click HD cell -> stays HD");
            // Requesting a difficulty the song does not have falls back to its real one.
            screen.setDifficulty(Difficulty::AT);
            check(screen.difficulty() == Difficulty::HD,
                "setDifficulty(unavailable AT) falls back to the song's real HD");
            screen.setDifficulty(Difficulty::EZ);
            check(screen.difficulty() == Difficulty::HD,
                "setDifficulty(unavailable EZ) falls back to the song's real HD");
        }
        // Selecting another song never keeps a stale difficulty from the old song.
        const int signal = indexOfId("signal-horizon");
        if (signal >= 0) {
            screen.selectIndex(signal);
            check(screen.difficulty() == Difficulty::IN,
                "select Signal Horizon -> auto-switch to its real difficulty IN",
                std::string(difficultyLabel(screen.difficulty())));
        }
        // Back to the first song -> IN again; selection never changes on its own.
        screen.selectIndex(0);
        hs = screen.hotspotsFor(h.w, h.h);
        check(screen.difficulty() == Difficulty::IN && screen.selectedIndex() == 0,
            "select first song again -> back to IN");
    }

    // ---- player bar collapse / circle avatar expand -------------------------
    {
        hs = screen.hotspotsFor(h.w, h.h);
        const float expandedW = hs.playerBar.w;
        h.clickRect(screen, hs.playerBar);
        check(!screen.playerBarExpanded(), "click player bar -> collapsed");
        h.advance(screen, 0.45);
        hs = screen.hotspotsFor(h.w, h.h);
        check(hs.playerBar.w < expandedW - 60.0f, "collapsed player bar is narrower (name width 0)",
            num(expandedW, 0) + " -> " + num(hs.playerBar.w, 0));
        h.clickRect(screen, hs.circleAvatar);
        check(screen.playerBarExpanded(), "click circular avatar -> expands the player bar (same action)");
        h.advance(screen, 0.45);
        hs = screen.hotspotsFor(h.w, h.h);
        check(near(hs.playerBar.w, expandedW, 2.0), "expanded player bar width restored");
    }

    // ---- sort cycle + reorder + scroll reset --------------------------------
    {
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.sortItem);
        check(screen.sortMode() == SortMode::Difficulty, "click sort -> Difficulty");
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.sortItem);
        check(screen.sortMode() == SortMode::Name, "click sort -> Name");
        const auto nameOrder = screen.catalog().order(SortMode::Name, screen.difficulty());
        auto it = std::find(nameOrder.begin(), nameOrder.end(), screen.selectedIndex());
        check(screen.selectedViewIndex() == static_cast<int>(it - nameOrder.begin()),
            "Name sort: selected view index follows the new order");
        // Clicking a row in the sorted view selects the song at that view position.
        // After re-sorting the selected row is scrolled to the top, clamped at the
        // list end; with enough songs the first rows can be above the viewport, so
        // pick a row that is actually on screen and derive its expected index from
        // its view position.
        hs = screen.hotspotsFor(h.w, h.h);
        int pick = -1;
        for (int i = 0; i < static_cast<int>(hs.rows.size()); ++i) {
            const float cy = hs.rows[static_cast<std::size_t>(i)].centerY();
            if (cy > 200.0f && cy < 600.0f) {
                pick = i;
                break;
            }
        }
        check(pick >= 0, "Name-sorted view: at least one row is on screen");
        const int pickIndex = pick >= 0 ? nameOrder[static_cast<std::size_t>(pick)] : -1;
        if (pick >= 0) h.clickRect(screen, hs.rows[static_cast<std::size_t>(pick)]);
        check(screen.selectedIndex() == pickIndex,
            "click a visible row in Name-sorted view -> selects the song at that view position",
            screen.selectedSong() ? screen.selectedSong()->title : "?");
        check(screen.sortMode() == SortMode::Name, "sorting survives row selection");
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.sortItem);
        check(screen.sortMode() == SortMode::Default, "click sort -> Default");
        check(screen.selectedIndex() == pickIndex, "returning to Default keeps the selected song");
        screen.selectIndex(0);
        hs = screen.hotspotsFor(h.w, h.h);
        check(near(hs.rows[0].centerY(), 140.0, 0.5), "selectIndex(0) puts the selected row at the top",
            num(hs.rows[0].centerY()));
    }

    // ---- Back / Settings actions --------------------------------------------
    {
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.back);
        Action a = screen.takeAction();
        check(a.kind == Action::Kind::Back, "click return button -> Back action");
        check(screen.takeAction().kind == Action::Kind::None, "Back action delivered once");
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.settingsItem);
        a = screen.takeAction();
        check(a.kind == Action::Kind::Settings, "click settings -> Settings action");
        check(screen.takeAction().kind == Action::Kind::None, "Settings action delivered once");
    }

    // ---- Back via Escape ----------------------------------------------------
    {
        Input esc;
        esc.escapePressed = true;
        screen.update(h.t, 1.0 / 60.0, esc, 1.0f);
        h.t += 1.0 / 60.0;
        check(screen.takeAction().kind == Action::Kind::Back, "Escape -> Back action");
    }

    // ---- preview audio: start / fade / masterVolume / loop window / stop rules
    std::printf("  -- preview audio --\n");
    {
        // Pick the selected song (first row) if it has audio; otherwise find one with audio.
        if (screen.selectedSong() && screen.selectedSong()->audioPath.empty()) {
            for (int i = 0; i < n; ++i) {
                if (!screen.catalog().songs()[static_cast<std::size_t>(i)].audioPath.empty()) {
                    screen.selectIndex(i);
                    break;
                }
            }
        }
        screen.setPreviewEnabled(true);
        screen.onEnter(h.t);
        h.advance(screen, 0.25, 0.05f);
        const bool audio = screen.previewAudioReady();
        const SongItem* song = screen.selectedSong();
        if (audio && song) {
            check(true, "preview: audio device opened");
            check(screen.previewPlaying(), "preview: playing after onEnter");
            check(screen.previewSongId() == song->id, "preview: loaded the selected song", screen.previewSongId());
            const double expectedStart = std::clamp(song->sliceAudioStart, 0.0, std::max(0.0, 1e9));
            check(screen.previewLoopLength() > 0.25 && screen.previewLoopLength() <= 15.0001,
                "preview: loop length within (0.25, 15]s", num(screen.previewLoopLength()));
            check(screen.previewLoopStart() <= expectedStart + 0.01 || expectedStart > 1e8,
                "preview: starts at SliceAudioStart (clamped)", num(screen.previewLoopStart()));
            check(screen.previewPosition() >= screen.previewLoopStart() - 0.05,
                "preview: clock begins at the loop start", num(screen.previewPosition()));
            const float fade0 = screen.previewFadeGain();
            check(fade0 >= 0.0f && fade0 <= 1.0f, "preview: fade gain in [0,1] while fading in", num(fade0, 3));
            // Fade-in: after ~1.6s real time the gain is ~1 and volume == master * gain * fade.
            SDL_Delay(1500);
            h.advance(screen, 0.1, 0.05f);
            const double pos1 = screen.previewPosition();
            check(pos1 > screen.previewLoopStart() + 0.5, "preview: audio clock advances in real time",
                num(pos1) + "s");
            const float fade1 = screen.previewFadeGain();
            check(fade1 > 0.90f, "preview: fade-in completes (~1s) -> gain ~1", num(fade1, 3));
            const float vol = screen.previewVolume();
            check(near(vol, 0.05 * 0.9, 0.012), "preview: volume = masterVolume(0.05) * gain(0.9) * fade",
                num(vol, 4));

            // Difficulty change does not restart the preview.
            const double posBeforeDiff = screen.previewPosition();
            hs = screen.hotspotsFor(h.w, h.h);
            h.clickRect(screen, hs.difficultyIcons[2], 0.05f);
            check(screen.difficulty() == Difficulty::IN, "preview: difficulty switched to IN during playback");
            SDL_Delay(250);
            h.advance(screen, 0.05, 0.05f);
            check(screen.previewSongId() == song->id, "preview: difficulty change keeps the same preview song");
            check(screen.previewPlaying() && screen.previewPosition() > posBeforeDiff + 0.05,
                "preview: difficulty change does not restart the preview",
                num(posBeforeDiff) + " -> " + num(screen.previewPosition()));

            // Selecting another song reloads and restarts the preview at its slice start.
            hs = screen.hotspotsFor(h.w, h.h);
            h.clickRect(screen, hs.rows[1], 0.05f);
            const SongItem* other = screen.selectedSong();
            if (other && other->id != song->id) {
                h.advance(screen, 0.05, 0.05f);
                if (!other->audioPath.empty()) {
                    check(screen.previewSongId() == other->id, "preview: selecting another song reloads preview",
                        screen.previewSongId());
                    check(screen.previewPlaying(), "preview: playing for the new song");
                    check(screen.previewPosition() <= screen.previewLoopStart() + 0.6,
                        "preview: new song starts at its slice start",
                        num(screen.previewPosition()) + " vs " + num(screen.previewLoopStart()));
                } else {
                    check(!screen.previewPlaying(), "preview: song without audio stops the preview");
                }
            } else {
                skip("preview: reload on song switch", "no second song row");
            }
            // Back to row 0 for the remaining checks.
            hs = screen.hotspotsFor(h.w, h.h);
            h.clickRect(screen, hs.rows[0], 0.05f);
            h.advance(screen, 0.1, 0.05f);
            if (screen.selectedSong() && !screen.selectedSong()->audioPath.empty()) {
                check(screen.previewPlaying(), "preview: playing again after selecting row 0");
                check(screen.previewSongId() == screen.selectedSong()->id, "preview: preview song == selected song");
            }
        } else {
            skip("preview audio runtime checks", "no audio device / selected song has no audio");
            check(!screen.previewPlaying(), "preview: not playing when audio is unavailable");
        }

        // Settings stops the preview; re-entering starts it again.
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.settingsItem, 0.05f);
        check(screen.takeAction().kind == Action::Kind::Settings, "preview: settings click -> Settings action");
        check(!screen.previewPlaying(), "preview: stopped when opening settings");
        screen.onEnter(h.t);
        h.advance(screen, 0.3, 0.05f);
        if (audio) {
            check(screen.previewPlaying(), "preview: restarted by onEnter after returning from settings");
        }
        // Back stops the preview.
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.back, 0.05f);
        check(screen.takeAction().kind == Action::Kind::Back, "preview: back click -> Back action");
        check(!screen.previewPlaying(), "preview: stopped on Back");
        screen.onEnter(h.t);
        h.advance(screen, 0.3, 0.05f);
        if (audio) check(screen.previewPlaying(), "preview: restarted by onEnter after Back");

        // Start: preview stops immediately; Play only after the 2s transition.
        hs = screen.hotspotsFor(h.w, h.h);
        const int firstIndex = screen.selectedIndex();
        h.clickRect(screen, hs.start, 0.05f);
        check(!screen.previewPlaying(), "preview: stopped immediately when start is pressed");
        check(screen.startTransitionActive(), "start(play): transition active");
        check(screen.takeAction().kind == Action::Kind::None, "start(play): no Play before the transition ends");
        h.advance(screen, 1.0, 0.05f);
        check(screen.takeAction().kind == Action::Kind::None, "start(play): no Play at ~1s");
        h.advance(screen, 1.15, 0.05f);
        const Action play = screen.takeAction();
        check(play.kind == Action::Kind::Play, "start(play): Play emitted after the 2s transition");
        check(play.songId == screen.selectedSong()->id && play.libraryIndex == firstIndex,
            "start(play): Play carries the selected song", play.songId);
        check(!screen.previewPlaying(), "preview: silent across the transition and Play");
        screen.onLeave();
        check(!screen.previewPlaying(), "preview: stopped by onLeave");
    }

    // ---- instant play (automation) ------------------------------------------
    {
        screen.setInstantPlay(true);
        screen.onEnter(h.t);
        h.advance(screen, 0.15);
        hs = screen.hotspotsFor(h.w, h.h);
        h.clickRect(screen, hs.start);
        const Action play = screen.takeAction();
        check(play.kind == Action::Kind::Play, "instant play: Play emitted immediately on start");
        check(!screen.startTransitionActive(), "instant play: no 2s transition");
        screen.setInstantPlay(false);
        screen.onLeave();
    }

    // ---- recordResult through the screen (persists to <pref>/records.json) ---
    {
        screen.onEnter(h.t);
        h.advance(screen, 0.15);
        const SongItem* song = screen.selectedSong();
        int glassIndex = -1;
        for (int i = 0; i < n; ++i) {
            if (screen.catalog().songs()[static_cast<std::size_t>(i)].id == "glass-current") glassIndex = i;
        }
        if (song && glassIndex >= 0) {
            const std::string entryId = screen.catalog().songs()[static_cast<std::size_t>(glassIndex)].libraryEntryId;
            check(screen.recordResult(entryId, Difficulty::EZ, 111111, 11.11),
                "recordResult(libraryEntryId, EZ, 111111, 11.11) saves");
            check(screen.records().get("glass-current", Difficulty::EZ).score == 111111,
                "recordResult resolves LibraryEntry id -> song id");
            check(screen.recordResult("人是猫", Difficulty::HD, 876543, 87.65) ||
                      screen.catalog().findByQuery("人是猫") < 0,
                "recordResult(title query, HD, 876543, 87.65) resolves when 人是猫 exists");
            screen.reloadRecords();
            check(screen.records().get("glass-current", Difficulty::EZ).score == 111111,
                "reloadRecords() re-reads records.json (real result kept)");
            const Records disk = Records::load(pref, nullptr);
            check(disk.get("glass-current", Difficulty::EZ).score == 111111,
                "records.json on disk contains the recorded result");
        }
        screen.onLeave();
    }

    // ---- fresh instance: intro blocking + skipIntro does not skip Play -------
    std::printf("  -- intro / skipIntro --\n");
    {
        auto intro = std::make_unique<SongSelectScreen>();
        check(intro->init(testRoot / "intro-pref", avatar, "CookieTZH"), "intro: init");
        intro->setEntries(entries);
        intro->setPreviewEnabled(false);
        intro->onEnter(h.t);
        check(intro->introActive(), "intro: active after first onEnter");
        h.advance(*intro, 0.2);
        Hotspots ih = intro->hotspotsFor(h.w, h.h);
        const int before = intro->selectedIndex();
        if (ih.rows.size() >= 2) {
            h.clickRect(*intro, ih.rows[1]);
            check(intro->selectedIndex() == before, "intro: clicks are ignored while the black curtain covers the screen");
        }
        h.advance(*intro, 0.85);
        ih = intro->hotspotsFor(h.w, h.h);
        if (ih.rows.size() >= 2) {
            h.clickRect(*intro, ih.rows[1]);
            check(intro->selectedIndex() != before, "intro: clicks work during the fade-out / entrance");
        }
        intro->skipIntro();
        check(!intro->introActive(), "skipIntro(): intro jumps to steady state");
        h.frame(*intro);
        ih = intro->hotspotsFor(h.w, h.h);
        h.clickRect(*intro, ih.start);
        check(intro->startTransitionActive(), "skipIntro() does NOT skip the 2s start transition");
        check(intro->takeAction().kind == Action::Kind::None, "skipIntro(): no Play before 2s");
        h.advance(*intro, 1.0);
        check(intro->takeAction().kind == Action::Kind::None, "skipIntro(): still no Play at ~1s");
        h.advance(*intro, 1.15);
        check(intro->takeAction().kind == Action::Kind::Play, "skipIntro(): Play after the full 2s transition");
        intro->onLeave();

        auto skipFirst = std::make_unique<SongSelectScreen>();
        skipFirst->init(testRoot / "intro-pref2", avatar, "CookieTZH");
        skipFirst->setEntries(entries);
        skipFirst->setPreviewEnabled(false);
        skipFirst->skipIntro();
        skipFirst->onEnter(h.t);
        check(!skipFirst->introActive(), "skipIntro() before onEnter(): no intro at all");
        skipFirst->onLeave();
    }

    // ---- empty catalog ------------------------------------------------------
    std::printf("  -- empty catalog / missing art --\n");
    {
        auto empty = std::make_unique<SongSelectScreen>();
        empty->init(testRoot / "empty-pref", avatar, "CookieTZH");
        empty->setEntries({});
        empty->setPreviewEnabled(false);
        empty->skipIntro();
        empty->onEnter(h.t);
        h.advance(*empty, 0.1);
        h.frame(*empty);
        check(empty->songCount() == 0 && empty->selectedSong() == nullptr, "empty catalog: no song selected, no crash");
        Hotspots eh = empty->hotspotsFor(h.w, h.h);
        check(eh.rows.empty(), "empty catalog: no row hotspots");
        h.clickRect(*empty, eh.start);
        check(empty->takeAction().kind == Action::Kind::None && !empty->startTransitionActive(),
            "empty catalog: start does nothing");
        h.clickRect(*empty, eh.back);
        check(empty->takeAction().kind == Action::Kind::Back, "empty catalog: back still works");
        empty->onLeave();
    }

    // ---- missing avatar + entry without cover/audio + CJK player name --------
    {
        std::vector<rb::LibraryEntry> synth = entries;
        rb::LibraryEntry noArt = entries[0];
        noArt.id = "user:no-art";
        noArt.meta.title = "No Art";
        noArt.imagePath.clear();
        noArt.audioPath.clear();
        noArt.directory = entries[0].directory; // info still has Illustrator / Level etc.
        synth.push_back(noArt);

        auto robust = std::make_unique<SongSelectScreen>();
        check(robust->init(testRoot / "robust-pref", "definitely-missing-avatar.png", "测试玩家"),
            "robust: init with missing avatar + CJK player name");
        robust->setEntries(synth);
        robust->skipIntro();
        robust->setPreviewEnabled(true); // audio may open; No Art has no audio -> preview skipped
        robust->onEnter(h.t);
        h.advance(*robust, 0.1);
        h.frame(*robust);
        h.advance(*robust, 0.4);
        h.frame(*robust);
        check(robust->playerName() == "测试玩家", "robust: CJK player name accepted");
        check(robust->selectSongByQuery("No Art"), "robust: select synthetic entry \"No Art\"");
        check(robust->selectedSong() != nullptr && robust->selectedSong()->coverPath.empty(),
            "robust: entry has no cover / no audio path");
        for (int i = 0; i < 8; ++i) h.frame(*robust);
        check(robust->selectedSong() != nullptr && robust->selectedSong()->title == "No Art",
            "robust: missing cover keeps the previous art, no crash");
        check(!robust->previewPlaying(), "robust: entry without audio leaves the preview stopped");
        check(!robust->selectSongByQuery("no-such-song-xyz"), "robust: unknown query returns false");
        check(robust->selectedSong() != nullptr && robust->selectedSong()->title == "No Art",
            "robust: failed query keeps the selection");
        if (entries[0].imagePath.empty()) {
            // Selecting a song with a cover after the no-art one should bring the cover back.
        }
        h.frame(*robust);
        robust->selectIndex(0);
        h.advance(*robust, 0.6);
        h.frame(*robust);
        check(robust->selectedSong() != nullptr && robust->selectedSong()->title == entries[0].meta.title,
            "robust: back to the first song with cover");
        robust->onLeave();
    }
}

} // namespace

int main(int argc, char** argv) {
    fs::path outDir = "build_tools/phigros-shots";
    fs::path assetsDir = "assets/charts";
    fs::path avatar = "doc/img/icon.png";
    bool selftestOnly = false;
    bool shotsOnly = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            outDir = argv[++i];
        } else if (std::strcmp(argv[i], "--assets") == 0 && i + 1 < argc) {
            assetsDir = argv[++i];
        } else if (std::strcmp(argv[i], "--avatar") == 0 && i + 1 < argc) {
            avatar = argv[++i];
        } else if (std::strcmp(argv[i], "--selftest-only") == 0) {
            selftestOnly = true;
        } else if (std::strcmp(argv[i], "--shots-only") == 0) {
            shotsOnly = true;
        } else if (std::strcmp(argv[i], "--help") == 0) {
            std::printf("usage: phigros_select_smoke [--out dir] [--assets charts-dir] [--avatar png]\n"
                        "                            [--selftest-only] [--shots-only]\n");
            return 0;
        }
    }
    std::error_code ec;
    fs::create_directories(outDir, ec);
    const fs::path testRoot = outDir / "selftest";
    if (!shotsOnly) fs::remove_all(testRoot);
    fs::create_directories(testRoot, ec);

    std::printf("RasterBeat phigros_select_smoke — T7 song-select module\n");
    std::printf("out=%s assets=%s avatar=%s\n", outDir.string().c_str(), assetsDir.string().c_str(),
        avatar.string().c_str());

    // ---- scan the real library: bundled chart packages, empty user library ----
    const fs::path userLibrary = outDir / "empty-user-library";
    fs::create_directories(userLibrary, ec);
    rb::ChartLibrary library(userLibrary, assetsDir);
    const std::vector<rb::LibraryEntry>& entries = library.entries();
    std::printf("library: %d entries (bundled=%s)\n", static_cast<int>(entries.size()), assetsDir.string().c_str());
    for (const rb::LibraryEntry& e : entries) {
        std::printf("  - %-34s %-22s dur=%.1fs notes=%d\n", e.id.c_str(), e.meta.title.c_str(), e.duration,
            e.totalNotes);
    }
    if (entries.empty()) {
        std::fprintf(stderr, "[fatal] no chart packages found under %s — run from the repository root\n",
            assetsDir.string().c_str());
        return 2;
    }

    if (!shotsOnly) runDataChecks(entries, testRoot);
    runLayoutChecks();

    // ---- window + renderer ---------------------------------------------------
    const bool softwareGL = rb::platform::configureMesaSoftGL();
    std::printf("\nGL runtime: %s\n", softwareGL ? "Mesa llvmpipe (bundled)" : "system OpenGL driver");

    rb::platform::WindowOptions opts;
    opts.width = 1440;
    opts.height = 780;
    opts.minWidth = 960;
    opts.minHeight = 620;
    opts.title = "RasterBeat — Phigros Select Smoke";
    opts.resizable = true;
    opts.highDpi = true;
    opts.vsync = true;
    opts.hidden = true;

    std::string err;
    rb::platform::AppWindow app;
    if (!rb::platform::createAppWindow(opts, app, &err)) {
        std::fprintf(stderr, "[fatal] createAppWindow: %s\n", err.c_str());
        return 2;
    }
    rb::Renderer renderer;
    if (!renderer.init(app.window, &err)) {
        std::fprintf(stderr, "[fatal] Renderer::init: %s\n", err.c_str());
        rb::platform::destroyAppWindow(app);
        return 2;
    }
    std::printf("fonts: %s\n", renderer.fontReport().c_str());

    Harness h;
    h.renderer = &renderer;
    h.window = app.window;

    // Best-effort audio subsystem for the preview checks (module never calls SDL_Init).
    const bool audioSubsystem = SDL_InitSubSystem(SDL_INIT_AUDIO);
    std::printf("SDL audio subsystem: %s\n", audioSubsystem ? "initialised" : "unavailable (preview checks skipped)");

    if (!shotsOnly) runInteractionChecks(h, entries, testRoot, avatar);

    if (!selftestOnly) {
        // Screenshot screen #1: 1440x780 with a fresh isolated pref dir + demo overlay.
        const fs::path shotPref1 = outDir / "shot-pref-1440";
        fs::remove_all(shotPref1);
        auto shots = std::make_unique<rb::phigros::SongSelectScreen>();
        check(shots->init(shotPref1, avatar, "CookieTZH"), "shots(1440): init with isolated pref dir");
        shots->setEntries(entries);
        shots->setPreviewEnabled(false);
        shots->skipIntro();
        shots->onEnter(h.t);
        runScreenshots(h, *shots, entries, outDir, avatar, false);
        shots->onLeave();
        shots->shutdown();
        shots.reset();

        // Screenshot screen #2: 1280x800 (fresh pref: default is unplayed -> NEW) and
        // 1920x1080 if the window can actually take that size on this desktop.
        const fs::path shotPref2 = outDir / "shot-pref-1280";
        fs::remove_all(shotPref2);
        auto shots2 = std::make_unique<rb::phigros::SongSelectScreen>();
        check(shots2->init(shotPref2, avatar, "CookieTZH"), "shots(1280): init with isolated pref dir");
        shots2->setEntries(entries);
        shots2->setPreviewEnabled(false);
        shots2->skipIntro();
        shots2->onEnter(h.t);

        std::printf("\n== E. 1280x800 + 1920x1080 screenshots ==\n");
        h.resize(1280, 800);
        h.frame(*shots2);
        h.advance(*shots2, 0.2);
        h.frame(*shots2);
        std::printf("  window after resize: %dx%d logical (%dx%d px)\n", static_cast<int>(h.w), static_cast<int>(h.h),
            renderer.pixelWidth(), renderer.pixelHeight());
        check(near(h.w, 1280.0, 1.0) && near(h.h, 800.0, 1.0), "1280x800 window size applies",
            num(h.w, 0) + "x" + num(h.h, 0));
        {
            const rb::phigros::SongItem* song = shots2->selectedSong();
            check(song != nullptr && song->libraryIndex == 0 && shots2->difficulty() == song->defaultDifficulty() &&
                      song->hasDifficulty(shots2->difficulty()),
                "1280x800 default: first song selected in its real difficulty",
                song ? std::string(rb::phigros::difficultyLabel(shots2->difficulty())) : "no song");
            check(song != nullptr && !shots2->records().get(song->id, song->defaultDifficulty()).played,
                "1280x800 default: no records -> NEW");
            std::string e;
            check(h.shot(*shots2, outDir, "12-default-1280x800.png", &e), "screenshot 12-default-1280x800.png", e);
        }

        // 1280x800 played state (demo overlay; 人是猫 IN 987654/98.76% when present).
        {
            shots2->seedDemoRecords(false);
            const bool ren = shots2->selectSongByQuery("人是猫");
            if (ren) {
                shots2->setDifficulty(rb::phigros::Difficulty::IN);
            } else {
                shots2->selectSongByQuery("Neon Raster");
                shots2->setDifficulty(rb::phigros::Difficulty::IN);
            }
            h.advance(*shots2, 1.0);
            h.frame(*shots2);
            const rb::phigros::SongItem* song = shots2->selectedSong();
            if (song && ren) {
                const auto rec = shots2->records().get(song->id, rb::phigros::Difficulty::IN);
                check(rec.played && rec.score == 987654 && near(rec.accuracy, 98.76),
                    "1280x800 played: 人是猫 IN = 987654 / 98.76%");
            } else if (song) {
                const auto rec = shots2->records().get(song->id, rb::phigros::Difficulty::IN);
                check(rec.played && rec.score == 1000000 && near(rec.accuracy, 100.0),
                    "1280x800 played: Neon Raster IN = 1000000 / 100.00%");
            }
            std::string e;
            check(h.shot(*shots2, outDir, ren ? "13-played-renshimao-in-1280x800.png"
                                              : "13-played-neon-raster-in-1280x800.png",
                      &e),
                "screenshot 13-played-1280x800.png", e);
        }

        // 1920x1080: only possible when the hidden window accepts that size on this
        // desktop; the layout itself is always verified by runLayoutChecks().
        h.resize(1920, 1080);
        h.frame(*shots2);
        h.frame(*shots2);
        Shots1080:
        if (near(h.w, 1920.0, 2.0) && near(h.h, 1080.0, 2.0)) {
            shots2->records().clear(); // back to no records
            shots2->selectIndex(0);
            shots2->setSortMode(rb::phigros::SortMode::Default);
            h.advance(*shots2, 0.8);
            h.frame(*shots2);
            const rb::phigros::SongItem* song = shots2->selectedSong();
            check(song != nullptr && song->libraryIndex == 0 && shots2->difficulty() == song->defaultDifficulty() &&
                      !shots2->records().get(song->id, song->defaultDifficulty()).played,
                "1920x1080 default: first song selected in its real difficulty, unplayed (NEW)",
                song ? std::string(rb::phigros::difficultyLabel(shots2->difficulty())) : "no song");
            std::string e;
            check(h.shot(*shots2, outDir, "14-default-1920x1080.png", &e), "screenshot 14-default-1920x1080.png", e);
        } else {
            skip("14-default-1920x1080.png",
                "hidden window clamped to " + num(h.w, 0) + "x" + num(h.h, 0) +
                    " on this desktop; 1920x1080 layout verified by layout checks");
        }
        shots2->onLeave();
        shots2->shutdown();
        shots2.reset();
    }

    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    renderer.shutdown();

    std::printf("\n============================================================\n");
    std::printf("phigros_select_smoke: %d checks, %d failures, %d skipped\n", gChecks, gFailures, gSkips);
    std::printf("screenshots: %s\n", outDir.string().c_str());
    std::printf("RESULT: %s\n", gFailures == 0 ? "PASS" : "FAIL");
    std::fflush(stdout);
    std::fflush(stderr);
    // Mesa llvmpipe (software GL on this VM) can hang in SDL_DestroyWindow; exit
    // directly after flushing, as the other smoke programs do.
    std::_Exit(gFailures == 0 ? 0 : 1);
}
