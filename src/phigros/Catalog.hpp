#pragma once

// RasterBeat Phigros-style song-select module: catalog model.
//
// `Catalog` turns the generic RasterBeat `rb::LibraryEntry` list into the
// song items shown by the Phigros-style song-select screen:
//
//   * Every entry becomes exactly one SongItem (community charts imported into
//     the user library show up here too; the four difficulties share the same
//     chart/audio/cover of that package).
//   * The extended `info.txt` / `info.yml` keys are read here:
//         EZRanking / HDRanking / INRanking / ATRanking   (difficulty constants)
//         SliceAudioStart                                  (preview start, seconds)
//         Illustrator / Artist (or Composer) / Charter     (credits)
//     Key matching is tolerant: case-insensitive, ignores spaces / '_' / '-',
//     accepts both "Key: value" and "Key=value". Missing values fall back:
//         ranking:  d = meta.difficulty (missing => 1)
//                   EZ = max(1, d-4), HD = max(2, d-2), IN = d, AT = d+1
//         SliceAudioStart: 0
//         Illustrator / Artist / Charter: empty (the screen then omits the
//         corresponding credit line instead of inventing text).
//   * Default order is the LibraryEntry order (bundled entries are sorted by
//     id by ChartLibrary). `Difficulty` sorts by the current difficulty's raw
//     ranking descending; `Name` sorts by title ascending (byte-wise UTF-8
//     string order, stable on ties).
//
// No original-game assets, fonts or data are referenced anywhere.

#include "chart/Library.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rb::phigros {

// Difficulty order used everywhere in the module: EZ -> HD -> IN -> AT (0..3).
enum class Difficulty : int {
    EZ = 0,
    HD = 1,
    IN = 2,
    AT = 3,
};

inline constexpr int kDifficultyCount = 4;

[[nodiscard]] const char* difficultyLabel(Difficulty difficulty) noexcept; // "EZ" / "HD" / "IN" / "AT"
[[nodiscard]] bool difficultyFromString(std::string_view text, Difficulty& out) noexcept; // "ez".."at" / "0".."3"
[[nodiscard]] int difficultyIndex(Difficulty difficulty) noexcept;
[[nodiscard]] Difficulty difficultyFromIndex(int index) noexcept;

enum class SortMode : int {
    Default = 0,    // LibraryEntry order
    Difficulty = 1, // current difficulty's ranking, descending
    Name = 2,       // title ascending
};

[[nodiscard]] const char* sortModeLabel(SortMode mode) noexcept; // "默认" / "难度" / "名称" (UTF-8)
[[nodiscard]] bool sortModeFromString(std::string_view text, SortMode& out) noexcept;
[[nodiscard]] SortMode nextSortMode(SortMode mode) noexcept; // Default -> Difficulty -> Name -> Default

// One selectable song. `id` is the stable key used by records.json and by
// SelectAction::songId; it is derived from the LibraryEntry id with the
// "bundled:" / "user:" prefix stripped, and made unique when two entries would
// collide. `libraryEntryId` is the original LibraryEntry::id (use it to look
// the entry up in the library) and `libraryIndex` its index in the vector
// passed to Catalog::setEntries(). `chartPath` / `audioPath` / `coverPath` are
// the directly usable package files (cover/audio may be empty).
struct SongItem {
    std::string id;
    std::string title;
    std::string artist;
    std::string illustrator;
    std::string charter;

    std::filesystem::path coverPath;
    std::filesystem::path audioPath;
    std::filesystem::path chartPath;

    // Raw difficulty constants (not floored); the UI shows floor(ranking).
    std::array<double, kDifficultyCount> ranking{1.0, 2.0, 1.0, 2.0};
    double sliceAudioStart = 0.0; // preview start in seconds, >= 0

    std::string libraryEntryId;
    int libraryIndex = -1;
    bool playable = true; // package has a readable chart path; all four difficulties share it

    // Display helper: floor(ranking[d]) clamped to >= 0.
    [[nodiscard]] int displayRanking(Difficulty difficulty) const noexcept;
};

// Source of truth for parsing extended info keys. Exposed for tests and for
// callers that want to pre-parse one package directory.
struct InfoExtras {
    std::optional<double> ranking[kDifficultyCount];
    std::optional<double> sliceAudioStart;
    std::optional<double> level; // numeric level parsed from "Level: IN  Lv.12" (fallback base)
    std::string illustrator;
    std::string artist;
    std::string charter;
    std::string title;
};

// Reads info.txt first and then info.yml / info.yaml from `directory`, filling
// any key that is still missing from the later file. Never throws; a missing or
// unreadable directory yields empty extras.
[[nodiscard]] InfoExtras readInfoExtras(const std::filesystem::path& directory);

class Catalog {
public:
    Catalog() = default;

    // Rebuilds the catalog. Selection/sort state lives in SongSelectScreen and
    // is re-anchored by song id, so calling setEntries() again after a rescan
    // keeps the current song selected when it still exists.
    void setEntries(const std::vector<LibraryEntry>& entries);
    [[nodiscard]] const std::vector<LibraryEntry>& entries() const noexcept { return entries_; }

    [[nodiscard]] const std::vector<SongItem>& songs() const noexcept { return songs_; }
    [[nodiscard]] int size() const noexcept { return static_cast<int>(songs_.size()); }
    [[nodiscard]] bool empty() const noexcept { return songs_.empty(); }
    [[nodiscard]] const SongItem* at(int index) const noexcept;

    // Canonical (default-order) index of a song id, or -1.
    [[nodiscard]] int indexOfSong(std::string_view songId) const noexcept;

    // Resolves a CLI / search query to a song. Match order: exact title or id
    // (case-insensitive), then title/id/artist/library id prefix, then substring.
    // Returns a canonical index or -1. Empty queries never match.
    [[nodiscard]] int findByQuery(std::string_view query) const noexcept;

    // View order for a sort mode + current difficulty. Returns canonical indices.
    // Stable: ties keep the default order.
    [[nodiscard]] std::vector<int> order(SortMode mode, Difficulty currentDifficulty) const;

    [[nodiscard]] static std::string songIdForEntry(const std::string& entryId);

private:
    std::vector<LibraryEntry> entries_; // kept so playable mappings stay resolvable
    std::vector<SongItem> songs_;
};

// Lower-cases ASCII characters; used for case-insensitive matching.
[[nodiscard]] std::string toLowerAscii(std::string_view text);

} // namespace rb::phigros
