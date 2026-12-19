#pragma once

// Persistent user settings and well-known paths for RasterBeat.
//
// Settings live in <pref>/settings.json (pref = SDL_GetPrefPath("CookieTZH",
// "RasterBeat")). The loader is deliberately tolerant: a missing or corrupt file
// falls back to the defaults and reports a human-readable message instead of
// failing. All values are clamped to the ranges advertised in the settings page.

#include <filesystem>
#include <vector>
#include <utility>
#include <string>

namespace rb::app {

struct Settings {
    std::string theme = "dark";   // "dark" | "light"
    // Note: there is deliberately no player "note speed" setting. Note/Hold
    // scroll speed is defined by the chart author's judge-line speed events
    // (Phigros/RPE), so a player multiplier would make Hold length and note
    // spacing disagree with the chart. A legacy "noteSpeed" key in an older
    // settings.json is ignored by the tolerant loader.
    float audioOffsetMs = 0.0f;   // -200 .. 200; positive delays the chart against the audio
    float volume = 0.8f;          // 0 .. 1
    bool multiplayer = false;
    bool lowSpecAccepted = false;
    std::vector<std::pair<std::string, std::string>> club; // local friend label + LAN IP
    bool autoplay = false;        // auto demo mode
    bool reduceMotion = false;    // collapse UI animations
    std::string resourcePack;     // "" = built-in Fluent drawing; otherwise a respack id
};

inline constexpr float kAudioOffsetMinMs = -200.0f;
inline constexpr float kAudioOffsetMaxMs = 200.0f;

struct AppPaths {
    std::filesystem::path exeDir;
    std::filesystem::path prefDir;          // SDL_GetPrefPath("CookieTZH", "RasterBeat")
    std::filesystem::path chartsDir;        // <pref>/charts (writable user library)
    std::filesystem::path settingsFile;     // <pref>/settings.json
    std::filesystem::path assetsDir;        // <exe>/assets (or source fallback)
    std::filesystem::path bundledChartsDir; // <assets>/charts (read-only demo library)
    std::filesystem::path presetsDir;       // <assets>/presets (local dev resource packs, not in git)
    std::filesystem::path respacksDir;      // <pref>/respacks (user-provided resource packs)
    std::filesystem::path iconPng;          // brand icon copied from doc/img/icon.png
    std::filesystem::path logFile;          // default log destination
};

// Defaults for a first run. `preferReducedMotion` seeds the reduceMotion toggle
// from the Windows "show animations" preference; the documented default is off.
Settings defaultSettings(bool preferReducedMotion = false);

void clampSettings(Settings& settings);

// Loads settings from `file`.
//   * missing file   -> out = defaults, existed = false, returns true
//   * corrupt file   -> out = defaults, existed = true, returns false, *error set
//   * valid file     -> out = clamped values (unknown/missing keys use defaults)
bool loadSettings(const std::filesystem::path& file, Settings& out, bool& existed, std::string* error);

// Writes settings atomically (temp file + rename). Returns false and sets *error
// on I/O failure.
bool saveSettings(const std::filesystem::path& file, const Settings& settings, std::string* error);

// Resolves user/assets paths. `exeDir` comes from SDL_GetBasePath() (or the
// current directory fallback); `sourceDir` is the repository root compiled in
// as a last-resort asset fallback. When `userDirOverride` is non-empty it
// replaces the whole user data root (charts + settings.json) - useful for
// `--user-dir` so import tests never touch the real user library.
AppPaths resolvePaths(const std::filesystem::path& exeDir, const std::filesystem::path& sourceDir,
    const std::filesystem::path& userDirOverride = {});

} // namespace rb::app
