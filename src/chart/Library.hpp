#pragma once

// RasterBeat chart library.
//
// A "chart package" is one directory that holds a chart JSON plus optional
// audio, cover image and an info.txt / info.yml descriptor. ChartLibrary scans
// the writable user chart directory and an optional read-only bundled chart
// directory, and imports loose folders or .pez / .zip archives into the user
// directory.
//
// All paths returned in LibraryEntry are rooted at the directory that was
// passed to the constructor (so they are directly usable for file I/O and do
// not depend on the process working directory). Metadata and paths are
// UTF-8. No absolute path is hard-coded anywhere.

#include "chart/Chart.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace rb {

struct LibraryEntry {
    // Stable identity used by the UI to keep a selection across rescans:
    // "user:<relative dir>" for the user library and "bundled:<relative dir>"
    // for the bundled library, with '/' as separator. Renaming the folder on
    // disk changes the id; importing a duplicate never reuses an existing id.
    std::string id;

    // Paths are root-prefixed: <root>/<relative path inside the package>.
    // audioPath / imagePath are empty when the package has no usable file.
    std::filesystem::path directory;
    std::filesystem::path chartPath;
    std::filesystem::path audioPath;
    std::filesystem::path imagePath;

    // Chart metadata (RPE META / official chart roots) first, missing fields
    // filled from the package info.txt / info.yml, then the folder name.
    ChartMetadata meta;
    std::string formatLabel;

    int totalNotes = 0;        // real notes, fake notes excluded
    int fakeNotes = 0;
    int totalJudgements = 0;   // Chart::totalJudgements(): holds count twice
    // Audio duration in seconds when the audio header could be probed
    // (ogg/mp3/wav/flac); otherwise the chart content end. See
    // audioDurationKnown to tell the two apart. 0 when neither is available.
    double duration = 0.0;
    bool audioDurationKnown = false;

    bool readOnly = false;     // true for entries from the bundled directory
    bool valid = false;        // true for every entry returned by entries()
    std::string error;         // empty for valid entries
};

struct ImportResult {
    bool ok = false;
    std::string message;                  // human readable, UTF-8, safe to show
    std::optional<LibraryEntry> entry;    // set when ok == true
    bool renamed = false;                 // final folder name differs from the preferred one
};

// A directory that looked like a chart package but was skipped by rescan().
struct LibraryScanIssue {
    std::filesystem::path directory;
    std::string error;
};

// Limits applied to imports. Defaults are generous enough for normal songs
// while still stopping zip bombs and runaway folder copies.
struct LibraryLimits {
    std::uint64_t maxFileBytes = 256ull * 1024ull * 1024ull;   // 256 MiB per file
    std::uint64_t maxTotalBytes = 1024ull * 1024ull * 1024ull; // 1 GiB per import
    std::size_t maxEntries = 4096;                             // files in one package/folder
};

class ChartLibrary {
public:
    // userChartsDir: writable root, e.g. <prefs>/charts. Created on demand by
    //   the import functions; a missing directory simply scans as empty.
    // bundledChartsDir: optional read-only root, e.g. <exe dir>/assets/charts.
    //   Every package found there is listed with readOnly = true and is never
    //   written to. Pass {} to disable.
    // The constructor performs an initial rescan(); calling rescan() again is
    // cheap and always safe.
    ChartLibrary(std::filesystem::path userChartsDir, std::filesystem::path bundledChartsDir = {});

    // Rebuilds entries() from disk. A package that fails to parse is skipped
    // and reported through scanIssues(); it never fails the whole scan.
    void rescan();

    // User entries first (sorted by id), then bundled entries (sorted by id).
    const std::vector<LibraryEntry>& entries() const noexcept;
    // Packages that looked like charts but were skipped, with the reason.
    const std::vector<LibraryScanIssue>& scanIssues() const noexcept;

    const std::filesystem::path& userChartsDir() const noexcept { return userChartsDir_; }
    const std::filesystem::path& bundledChartsDir() const noexcept { return bundledChartsDir_; }

    // Import a loose chart folder (or a folder whose single nested package
    // should be imported). The source is copied into a hidden temporary
    // directory inside userChartsDir, validated, then renamed to a unique
    // final directory. Existing charts are never overwritten. On success the
    // library is rescanned and entry is the newly created LibraryEntry.
    ImportResult importFolder(const std::filesystem::path& folder);

    // Import a .pez / .zip archive. Path traversal, absolute/drive paths,
    // oversized entries and too many entries are rejected before anything is
    // written to the user library. The archive is extracted into a hidden
    // temporary directory inside userChartsDir; the real package directory is
    // located even when it is wrapped in one or more top-level folders; the
    // chart is validated, the package is moved to a unique final directory
    // and the temporary directory is removed. Nothing is left behind on
    // failure.
    ImportResult importPackage(const std::filesystem::path& package);

    // Load the chart of an entry. Reads entry.chartPath from disk on every
    // call (no cache). Missing audio or cover is not an error: audio may be
    // empty for a playable chart, and the caller decides what to do about it.
    // Thread-safe: only reads entry and the file system.
    ChartLoadResult loadChart(const LibraryEntry& entry) const;

    // Override the import size limits (mostly useful for tests). Does not
    // affect packages that are already in the library.
    void setImportLimits(LibraryLimits limits) noexcept { limits_ = limits; }
    const LibraryLimits& importLimits() const noexcept { return limits_; }

private:
    std::filesystem::path userChartsDir_;
    std::filesystem::path bundledChartsDir_;
    LibraryLimits limits_{};
    std::vector<LibraryEntry> entries_;
    std::vector<LibraryScanIssue> scanIssues_;
};

} // namespace rb
