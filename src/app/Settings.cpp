#include "app/Settings.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace rb::app {
namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

float clampFloat(float value, float low, float high, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, low, high);
}

bool directoryExists(const fs::path& path) {
    std::error_code ec;
    return !path.empty() && fs::is_directory(path, ec) && !ec;
}

bool fileExists(const fs::path& path) {
    std::error_code ec;
    return !path.empty() && fs::is_regular_file(path, ec) && !ec;
}

fs::path findAssetsDir(const fs::path& exeDir, const fs::path& sourceDir) {
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    const fs::path candidates[] = {
        exeDir / "assets",
        exeDir.parent_path() / "assets",
        exeDir.parent_path().parent_path() / "assets",
        sourceDir / "assets",
        cwd / "assets",
    };
    for (const fs::path& candidate : candidates) {
        if (candidate.empty()) continue;
        if (directoryExists(candidate / "charts") && fileExists(candidate / "icon.png")) return candidate;
    }
    for (const fs::path& candidate : candidates) {
        if (candidate.empty()) continue;
        if (directoryExists(candidate / "charts") || fileExists(candidate / "icon.png")) return candidate;
    }
    return exeDir / "assets";
}

fs::path findIconPng(const fs::path& assetsDir, const fs::path& sourceDir, const fs::path& exeDir) {
    const fs::path candidates[] = {
        assetsDir / "icon.png",
        sourceDir / "doc" / "img" / "icon.png",
        sourceDir / "resources" / "icon.png",
        exeDir / "resources" / "icon.png",
        exeDir / "assets" / "icon.png",
    };
    for (const fs::path& candidate : candidates) {
        if (fileExists(candidate)) return candidate;
    }
    return {};
}

} // namespace

Settings defaultSettings(bool preferReducedMotion) {
    Settings settings;
    settings.theme = "dark";
    settings.audioOffsetMs = 0.0f;
    settings.volume = 0.8f;
    settings.autoplay = false;
    settings.reduceMotion = preferReducedMotion;
    settings.resourcePack.clear();
    return settings;
}

void clampSettings(Settings& settings) {
    if (settings.theme != "dark" && settings.theme != "light") settings.theme = "dark";
    settings.audioOffsetMs = clampFloat(settings.audioOffsetMs, kAudioOffsetMinMs, kAudioOffsetMaxMs, 0.0f);
    settings.volume = clampFloat(settings.volume, 0.0f, 1.0f, 0.8f);
}

bool loadSettings(const fs::path& file, Settings& out, bool& existed, std::string* error) {
    if (error) error->clear();
    out = defaultSettings();
    existed = false;
    std::error_code ec;
    if (!fs::exists(file, ec) || ec) return true;
    existed = true;

    std::ifstream input(file, std::ios::binary);
    if (!input) {
        if (error) *error = "无法读取设置文件，已使用默认设置";
        return false;
    }
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    json root;
    try {
        root = json::parse(text);
    } catch (...) {
        if (error) *error = "设置文件已损坏，已恢复默认设置";
        return false;
    }
    if (!root.is_object()) {
        if (error) *error = "设置文件格式不正确，已恢复默认设置";
        return false;
    }

    auto readNumber = [&](const char* key, float fallback) -> float {
        auto it = root.find(key);
        if (it == root.end() || !it->is_number()) return fallback;
        const double value = it->get<double>();
        if (!std::isfinite(value)) return fallback;
        return static_cast<float>(value);
    };
    auto readBool = [&](const char* key, bool fallback) -> bool {
        auto it = root.find(key);
        if (it == root.end() || !it->is_boolean()) return fallback;
        return it->get<bool>();
    };

    if (auto it = root.find("theme"); it != root.end() && it->is_string()) {
        const std::string theme = it->get<std::string>();
        if (theme == "dark" || theme == "light") out.theme = theme;
    }
    // A legacy "noteSpeed" key (removed feature) is intentionally ignored;
    // every other unknown key is ignored the same way, so old settings files
    // keep loading without losing their remaining values.
    out.audioOffsetMs = readNumber("audioOffsetMs", out.audioOffsetMs);
    out.volume = readNumber("volume", out.volume);
    out.autoplay = readBool("autoplay", out.autoplay);
    out.multiplayer = readBool("multiplayer", false);
    out.lowSpecAccepted = readBool("lowSpecAccepted", false);
    if (auto it = root.find("club"); it != root.end() && it->is_array()) {
        for (const auto& row : *it) {
            if (out.club.size() >= 32) break;
            if (row.is_array() && row.size() == 2 && row[0].is_string() && row[1].is_string() &&
                row[0].get_ref<const std::string&>().size() <= 64 && row[1].get_ref<const std::string&>().size() <= 15)
                out.club.emplace_back(row[0].get<std::string>(), row[1].get<std::string>());
        }
    }
    out.reduceMotion = readBool("reduceMotion", out.reduceMotion);
    if (auto it = root.find("resourcePack"); it != root.end() && it->is_string()) {
        out.resourcePack = it->get<std::string>();
    }
    clampSettings(out);
    return true;
}

bool saveSettings(const fs::path& file, const Settings& rawSettings, std::string* error) {
    if (error) error->clear();
    Settings settings = rawSettings;
    clampSettings(settings);
    json root;
    root["version"] = 1;
    root["theme"] = settings.theme;
    root["audioOffsetMs"] = settings.audioOffsetMs;
    root["volume"] = settings.volume;
    root["autoplay"] = settings.autoplay;
    root["multiplayer"] = settings.multiplayer;
    root["lowSpecAccepted"] = settings.lowSpecAccepted;
    root["club"] = settings.club;
    root["reduceMotion"] = settings.reduceMotion;
    root["resourcePack"] = settings.resourcePack;

    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    const fs::path temp = file.string() + ".tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        if (!output) {
            if (error) *error = "无法写入设置文件：" + file.string();
            return false;
        }
        output << root.dump(2) << "\n";
        if (!output.good()) {
            if (error) *error = "写入设置文件失败：" + file.string();
            return false;
        }
    }
    fs::rename(temp, file, ec);
    if (ec) {
        // Rename can fail if the destination is locked; fall back to a direct write.
        std::error_code ec2;
        fs::remove(file, ec2);
        ec.clear();
        fs::rename(temp, file, ec);
        if (ec) {
            fs::remove(temp, ec2);
            if (error) *error = "保存设置文件失败：" + file.string();
            return false;
        }
    }
    return true;
}

AppPaths resolvePaths(const fs::path& exeDir, const fs::path& sourceDir, const fs::path& userDirOverride) {
    AppPaths paths;
    paths.exeDir = exeDir;

    if (!userDirOverride.empty()) {
        paths.prefDir = userDirOverride;
    } else {
        char* pref = SDL_GetPrefPath("CookieTZH", "RasterBeat");
        if (pref != nullptr) {
            paths.prefDir = fs::path(pref);
            SDL_free(pref);
        } else {
            const char* appData = std::getenv("APPDATA");
            if (appData != nullptr && *appData != '\0')
                paths.prefDir = fs::path(appData) / "CookieTZH" / "RasterBeat";
            else
                paths.prefDir = exeDir / "userdata";
        }
    }
    std::error_code ec;
    fs::create_directories(paths.prefDir, ec);
    paths.chartsDir = paths.prefDir / "charts";
    fs::create_directories(paths.chartsDir, ec);
    paths.settingsFile = paths.prefDir / "settings.json";

    paths.assetsDir = findAssetsDir(exeDir, sourceDir);
    paths.bundledChartsDir = paths.assetsDir / "charts";
    paths.presetsDir = paths.assetsDir / "presets";
    paths.respacksDir = paths.prefDir / "respacks";
    fs::create_directories(paths.respacksDir, ec);
    paths.iconPng = findIconPng(paths.assetsDir, sourceDir, exeDir);
    paths.logFile = exeDir / "rasterbeat.log";
    return paths;
}

} // namespace rb::app
