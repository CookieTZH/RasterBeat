#pragma once

// RasterBeat Phigros-style song-select module: per-song / per-difficulty play
// records, persisted as `<prefDir>/records.json`.
//
// File format (UTF-8 JSON, version 1):
//
//   {
//     "version": 1,
//     "records": {
//       "glass-current": {
//         "EZ": { "played": true, "score": 987654, "accuracy": 98.76 },
//         "IN": { "played": true, "score": 987654, "accuracy": 98.76 }
//       },
//       "neon-raster": {
//         "HD": { "played": true, "score": 1000000, "accuracy": 100.0 }
//       }
//     }
//   }
//
// Keys of "records" are SongItem::id values (the LibraryEntry id with the
// "bundled:" / "user:" prefix stripped; see Catalog). Only played difficulties
// need an entry; a missing difficulty key means "not played".
//   * score    : integer 0..1000000, shown zero-padded to 7 digits
//   * accuracy : 0..100 (percent), shown as two decimals + '%' ("00.00%")
//   * played   : false / missing => 0000000 / 00.00% / NEW
//
// Two layers:
//   * persistent records_ : real play results written by recordResult() and
//     stored in records.json;
//   * demo overlay demo_  : populated by seedDemoRecords() for screenshots /
//     acceptance runs. It is memory-only by default and is NEVER written to
//     records.json, so demo seeding cannot overwrite a player's real records.
//     get()/has() consult the overlay first; recordResult() clears the overlay
//     entry for that song+difficulty so a real result always shows afterwards.
//
// Loading is tolerant: a missing file yields empty records; malformed JSON or a
// wrong shape yields empty records (never an exception / crash), and the bad
// file is left untouched until the next save. Saving writes a temporary file
// next to the target and renames it over the old one (atomic on the same
// volume); failures are reported through the bool return value and never throw.

#include "phigros/Catalog.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace rb::phigros {

struct DifficultyRecord {
    bool played = false;
    int score = 0;         // 0..1000000
    double accuracy = 0.0; // 0..100 (percent)
};

struct SongRecord {
    std::array<DifficultyRecord, kDifficultyCount> difficulty{};
};

// One entry of the demo seed set (used by seedDemoRecords() for screenshots and
// acceptance runs; it does not require real play). Entries are matched against
// the catalog by title / id / substring (lenient, case-insensitive) and fall
// back to `fallbackId` when the song is not in the current catalog.
struct DemoSeed {
    const char* songQuery;
    const char* fallbackId;
    Difficulty difficulty;
    int score;
    double accuracy;
};

// Canonical demo seeds: every seed uses the difficulty the chart really has
// (packages ship one chart each; the other difficulty slots are never shown).
//   人是猫 IN 987654 / 98.76%           (community-01-renshimao)
//   Neon Raster IN 1000000 / 100.00%    (public clone; built-in IN chart)
//   Signal Horizon IN 994321 / 99.43%   (public clone; built-in IN chart)
//   Glass Current IN 987654 / 98.76%    (public clone; built-in IN chart)
//   Chronologika (HD) HD 976543 / 97.65% (community-08-chronologika-hd)
// Songs are matched by title / id and fall back to `fallbackId`; the
// Chronologika HD seed matches by id only so it cannot hit the IN entry.
// Every other song / difficulty stays unplayed (0000000 / 00.00% / NEW).
[[nodiscard]] const std::vector<DemoSeed>& demoSeeds();

class Records {
public:
    Records() = default;

    // Loads `<prefDir>/records.json`. Never throws; missing/corrupt -> empty.
    // `loadError` (optional) receives a short diagnostic when a file existed but
    // could not be parsed.
    static Records load(const std::filesystem::path& prefDir, std::string* loadError = nullptr);

    // Directory used for records.json. Empty until set by load().
    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }
    // Full path of records.json: `<directory>/records.json`.
    [[nodiscard]] std::filesystem::path filePath() const;
    // Switches the storage directory (the in-memory records are kept). Used by
    // tests to redirect the file without reloading.
    void setDirectory(const std::filesystem::path& prefDir);

    // Persists the persistent layer to `filePath()` (creating the directory if
    // needed). The demo overlay is never written. Returns false on I/O failure;
    // never throws.
    bool save() const;

    // Clears both layers in memory (does not touch the file until save()).
    void clear();

    // Effective record: demo overlay first, else persistent layer, else default.
    [[nodiscard]] DifficultyRecord get(const std::string& songId, Difficulty difficulty) const;
    [[nodiscard]] bool has(const std::string& songId, Difficulty difficulty) const;

    // Persistent layer access (ignores the demo overlay).
    [[nodiscard]] const std::unordered_map<std::string, SongRecord>& persisted() const noexcept { return records_; }
    [[nodiscard]] const std::unordered_map<std::string, SongRecord>& demoOverlay() const noexcept { return demo_; }
    [[nodiscard]] bool demoOverlayActive() const noexcept { return !demo_.empty(); }
    // True when neither the persistent layer nor the demo overlay has a record.
    [[nodiscard]] bool empty() const noexcept { return records_.empty() && demo_.empty(); }
    // Replaces the demo overlay (used by reloadRecords() to keep an active
    // demo seed across a records.json reload; never written to disk).
    void setDemoOverlay(const std::unordered_map<std::string, SongRecord>& overlay) { demo_ = overlay; }

    // Sets one difficulty record in memory (values are clamped; played = true).
    void set(const std::string& songId, Difficulty difficulty, int score, double accuracy);

    // Records a real result: updates the persistent layer, drops the demo
    // overlay entry for that song+difficulty, and saves immediately. Returns
    // save()'s result; the in-memory record is updated even when the save fails.
    bool recordResult(const std::string& songId, Difficulty difficulty, int score, double accuracy);

    // Seeds the demo overlay from demoSeeds(), resolving each seed through
    // `catalog` when given (title/id match, then fallbackId). With
    // `persist = false` (default) nothing is written to disk; with
    // `persist = true` the seeds are also merged into the persistent layer and
    // saved. Returns true when a save was requested and succeeded (or when no
    // save was requested).
    bool seedDemo(const Catalog* catalog, bool persist = false);

    [[nodiscard]] static std::string formatScore(int score);
    [[nodiscard]] static std::string formatAccuracy(double accuracy);

private:
    std::filesystem::path directory_;
    std::unordered_map<std::string, SongRecord> records_;
    std::unordered_map<std::string, SongRecord> demo_;
};

} // namespace rb::phigros
