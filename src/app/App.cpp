// App.cpp calls SDL_SetMainReady(), which lives in SDL_main.h. SDL_MAIN_HANDLED
// keeps SDL_main.h from injecting its own WinMain/main shim into this TU (the
// real entry point is the WinMain in src/main.cpp).
#define SDL_MAIN_HANDLED

#include "app/App.hpp"

#include "app/PathUtil.hpp"
#include "core/Motion.hpp"
#include "core/Version.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>
#include <utility>

namespace rb::app {
namespace {

namespace fs = std::filesystem;

constexpr double kClockBase = 10.0;  // UI time starts slightly above 0 (time <= 0 means "use internal clock")

double appTime() {
    static const auto epoch = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - epoch).count();
}

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

float easeOutCubic(float t) {
    t = clamp01(t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

std::string lowerAscii(std::string text) {
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return text;
}

std::string formatDuration(double seconds) {
    if (!(seconds > 0.0)) return "0:00";
    const int total = static_cast<int>(std::llround(seconds));
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", total / 60, total % 60);
    return buffer;
}

// Cuts a UTF-8 string to at most `maxCodepoints` code points, adding an ellipsis.
std::string shortenUtf8(const std::string& text, std::size_t maxCodepoints) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0u) != 0x80u) {
            if (count == maxCodepoints) return text.substr(0, i) + "…";
            ++count;
        }
    }
    return text;
}

bool isDirectory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) && !ec;
}

std::string readTextFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

} // namespace

// ===========================================================================
// Construction / logging
// ===========================================================================

App::App(AppOptions options)
    : cli_(std::move(options.cli)), exeDir_(std::move(options.exeDir)), sourceDir_(std::move(options.sourceDir)) {
    screenshotMode_ = cli_.screenshot;
    hiddenWindow_ = cli_.screenshot || cli_.autoplayRun || cli_.localDuoTest;
}

App::~App() { shutdown(); }

bool App::openLog() {
    fs::path target;
    if (!cli_.logPath.empty()) {
        std::error_code ec;
        target = fs::absolute(pathFromUtf8(cli_.logPath), ec);
    } else {
        target = exeDir_ / "rasterbeat.log";
    }
    std::error_code ec;
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    log_.open(target, std::ios::binary | std::ios::trunc);
    logOpen_ = log_.is_open();
    if (logOpen_) {
        log(std::string("RasterBeat v") + rb::kVersionString);
        log("log file: " + pathToUtf8(target));
    }
    return logOpen_;
}

void App::log(const std::string& line) {
    if (logOpen_) {
        log_ << line << "\n";
        log_.flush();
    }
    std::fputs(line.c_str(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

// ===========================================================================
// Initialization
// ===========================================================================

bool App::initAudio() {
    audioReady_ = audio_.init();
    if (audioReady_) {
        audioError_.clear();
        audio_.setVolume(settings_.volume);
        log("[audio] device opened");
    } else {
        audioError_ = audio_.lastError();
        if (audioError_.empty()) audioError_ = "无法打开默认音频设备";
        log("[audio] device open FAILED: " + audioError_);
    }
    return audioReady_;
}

bool App::initLibrary() {
    try {
        library_ = std::make_unique<ChartLibrary>(paths_.chartsDir, paths_.bundledChartsDir);
    } catch (const std::exception& e) {
        library_.reset();
        entries_.clear();
        scanIssues_.clear();
        log(std::string("[library] init failed: ") + e.what());
        return false;
    }
    rescanLibrary(false);
    log("[library] user dir: " + pathToUtf8(paths_.chartsDir));
    log("[library] bundled dir: " + pathToUtf8(paths_.bundledChartsDir) + " (exists=" +
        (isDirectory(paths_.bundledChartsDir) ? "yes" : "no") + ")");
    return true;
}

void App::applyWindowChrome() {
    if (!window_.window) return;
    platform::applyWindowChrome(window_.window, theme_.isDark, true, false);
    bool iconSet = false;
    if (!paths_.iconPng.empty()) iconSet = platform::setWindowIconFromPng(window_.window, pathToUtf8(paths_.iconPng));
    if (!iconSet) {
        const fs::path ico = exeDir_ / "resources" / "rasterbeat.ico";
        if (fs::exists(ico)) iconSet = platform::setWindowIconFromFile(window_.window, pathToUtf8(ico));
    }
    log(std::string("[window] icon: ") + (iconSet ? "set from " + pathToUtf8(paths_.iconPng) : "not set (fallback)"));
}

void App::applySettings(bool rebuildTheme) {
    theme_ = ui::Theme::make(settings_.theme != "light");
    theme_.reduceMotion = settings_.reduceMotion;
    gameTheme_ = ui::Theme::darkTheme();
    gameTheme_.reduceMotion = settings_.reduceMotion;
    if (audioReady_) audio_.setVolume(settings_.volume);
    if (rebuildTheme && window_.window) {
        renderer_.setClearColor(theme_.background);
        platform::setDarkTitleBar(window_.window, theme_.isDark);
    }
}

bool App::initWindow() {
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        log(std::string("[init] SDL_Init failed: ") + SDL_GetError());
        return false;
    }
    paths_ = resolvePaths(exeDir_, sourceDir_, cli_.userDir.empty() ? fs::path{} : pathFromUtf8(cli_.userDir));
    log("[paths] pref: " + pathToUtf8(paths_.prefDir));
    log("[paths] assets: " + pathToUtf8(paths_.assetsDir) + " | icon: " + pathToUtf8(paths_.iconPng));

    bool existed = false;
    settingsLoadFailed_ = !loadSettings(paths_.settingsFile, settings_, existed, &settingsLoadError_);
    if (settingsLoadFailed_) log("[settings] load failed: " + settingsLoadError_);
    lowSpec_ = community::belowRecommendation(SDL_GetSystemRAM(), SDL_GetNumLogicalCPUCores());
    if (lowSpec_ && !settings_.lowSpecAccepted) settings_.multiplayer = false;
    profile_.load(paths_.prefDir / "local-rks.json");
    if (!existed) {
        // First run: seed "reduce motion" from the Windows animation preference.
        settings_.reduceMotion = platform::systemPrefersReducedMotion();
    }
    log("[settings] " + pathToUtf8(paths_.settingsFile) + " existed=" + (existed ? "yes" : "no") +
        " theme=" + settings_.theme +
        " offset=" + std::to_string(settings_.audioOffsetMs) + " volume=" + std::to_string(settings_.volume) +
        " autoplay=" + (settings_.autoplay ? "1" : "0") + " reduceMotion=" + (settings_.reduceMotion ? "1" : "0"));
    if (!cli_.theme.empty()) {
        settings_.theme = cli_.theme;
        themeOverride_ = true;
    }
    applySettings(false);

    initAudio();
    initLibrary();
    refreshPacks(false);
    {
        // Active resource pack: --pack overrides for this run only, otherwise the
        // persisted settings value. An unknown id falls back to built-in drawing
        // with a readable notice (never a crash, never a blank stage).
        const std::string want = !cli_.pack.empty() ? cli_.pack : settings_.resourcePack;
        if (!want.empty()) {
            bool found = false;
            for (const auto& pack : packs_) {
                if (pack.id == want || pack.name == want || pack.root.filename().string() == want) {
                    activePackId_ = pack.id;
                    found = true;
                    break;
                }
            }
            if (found) {
                log("[respack] active: " + activePackId_ + (cli_.pack.empty() ? " (settings)" : " (--pack)"));
            } else {
                activePackId_.clear();
                packNotice_ = "未找到资源包「" + want + "」，已回退内置绘制";
                log("[respack] " + packNotice_);
            }
        } else {
            log("[respack] active: <builtin> (Fluent drawing)");
        }
    }

    // Resolve the select-page CLI state (--song / --difficulty / --sort /
    // --demo-records) once the library entries are known.
    applySelectCliOptions();

    platform::WindowOptions windowOptions;
    windowOptions.width = cli_.width;
    windowOptions.height = cli_.height;
    windowOptions.minWidth = 1120;
    windowOptions.minHeight = 700;
    windowOptions.title = "RasterBeat";
    windowOptions.resizable = true;
    windowOptions.highDpi = true;
    windowOptions.vsync = true;
    windowOptions.darkTitleBar = theme_.isDark;
    windowOptions.roundedCorners = true;
    windowOptions.mica = false;
    windowOptions.hidden = hiddenWindow_;

    std::string error;
    if (!platform::createAppWindow(windowOptions, window_, &error)) {
        log("[init] createAppWindow failed: " + error);
        return false;
    }
    applyWindowChrome();
    if (!renderer_.init(window_.window, &error)) {
        log("[init] Renderer::init failed: " + error);
        return false;
    }
    renderer_.setClearColor(theme_.background);
    log("[render] renderer ready; fonts: " + renderer_.fontReport());
    log(std::string("[render] iconsAvailable=") + (renderer_.iconsAvailable() ? "1" : "0") +
        " fontsAvailable=" + (renderer_.fontsAvailable() ? "1" : "0"));
    log("[render] logical=" + std::to_string(static_cast<int>(renderer_.logicalWidth())) + "x" +
        std::to_string(static_cast<int>(renderer_.logicalHeight())) + " pixels=" +
        std::to_string(renderer_.pixelWidth()) + "x" + std::to_string(renderer_.pixelHeight()) +
        " scale=" + std::to_string(renderer_.contentScale()));

    clock_ = kClockBase + appTime();
    lastClock_ = clock_;
    winW_ = renderer_.logicalWidth();
    winH_ = renderer_.logicalHeight();
    pageChangedAt_ = -10.0;
    selectionChangedAt_ = -10.0;
    savedAt_ = -10.0;
    // Create the Phigros song-select screen after the renderer exists (record
    // loading + avatar are safe before the first frame either way). Preview
    // audio is disabled in --screenshot mode; --demo-records is an in-memory
    // overlay and never writes records.json.
    initSelectScreen();
    return true;
}

void App::shutdown() {
    closeLocalDuo();
    room_.close();
    profile_.disconnectTapTap();
    if (playSession_ || playChart_) {
        audio_.stop();
        playSession_.reset();
        playChart_.reset();
    }
    // The Phigros screen owns preview audio + cover textures: release them
    // before the renderer/audio teardown (safe when it was never created).
    if (selectScreen_) {
        selectScreen_->onLeave();
        selectScreen_->shutdown();
        selectScreen_.reset();
    }
    audio_.shutdown();
    textures_.clear();
    library_.reset();
    renderer_.shutdown();
    // NOTE: SDL_DestroyWindow()/SDL_Quit() are intentionally skipped. With the
    // Mesa llvmpipe software OpenGL runtime used for headless/CI screenshots the
    // process hangs inside SDL_DestroyWindow after the GL context is released;
    // the OS reclaims the window/process resources when run() finishes with
    // std::_Exit() right after this cleanup (settings and logs are already
    // flushed, the audio device is closed). On a normal GPU driver the same
    // fast-exit path is equally safe because no state is left on disk.
    if (logOpen_) {
        log("shutdown (fast exit; window resources reclaimed by the OS)");
        log_.flush();
        log_.close();
        logOpen_ = false;
    }
}

// ===========================================================================
// Library helpers
// ===========================================================================

void App::rescanLibrary(bool announce) {
    if (!library_) return;
    library_->rescan();
    entries_ = library_->entries();
    scanIssues_ = library_->scanIssues();
    refreshPacks(false);

    int index = -1;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == selectedId_) {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index < 0) {
        index = entries_.empty() ? -1 : 0;
        if (index >= 0) {
            selectedId_ = entries_[0].id;
            selectionChangedAt_ = screenshotMode_ ? -10.0 : clock_;
        } else {
            selectedId_.clear();
        }
    }
    selectedIndex_ = index;
    // Keep the song-select selection valid across rescans / imports and hand the
    // refreshed catalog to the Phigros screen (it keeps the selected song when
    // its id still exists, otherwise selects the first one).
    if (findEntry(selectSongId_) == nullptr) {
        selectSongId_ = entries_.empty() ? std::string() : entries_[0].id;
    }
    if (selectScreen_) {
        selectScreen_->setEntries(entries_);
        syncSelectFromScreen();
    }
    log("[library] " + std::to_string(entries_.size()) + " entries, " + std::to_string(scanIssues_.size()) +
        " issues, selected=" + (selectedIndex_ >= 0 ? entries_[static_cast<std::size_t>(selectedIndex_)].id : "<none>"));
    for (const auto& issue : scanIssues_) {
        log("[library] skipped " + pathToUtf8(issue.directory) + ": " + issue.error);
    }
    if (announce) {
        if (entries_.empty()) {
            drawToast("曲库为空：请导入 .pez / .zip 或谱面文件夹", ui::ToastKind::Info, 3.0);
        } else {
            drawToast("已重新扫描：共 " + std::to_string(entries_.size()) + " 首曲目 · " +
                          std::to_string(packs_.size()) + " 个资源包",
                ui::ToastKind::Success, 2.4);
        }
        if (!scanIssues_.empty()) {
            drawToast(std::to_string(scanIssues_.size()) + " 个谱面包无法读取，已跳过：" +
                          shortenUtf8(scanIssues_.front().error, 42),
                ui::ToastKind::Warning, 5.0);
        }
        if (!packNotice_.empty()) {
            drawToast(packNotice_, ui::ToastKind::Warning, 4.5);
            packNotice_.clear();
        }
    }
}

const LibraryEntry* App::selectedEntry() const {
    if (selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(entries_.size())) return nullptr;
    return &entries_[static_cast<std::size_t>(selectedIndex_)];
}

const LibraryEntry* App::findEntry(const std::string& id) const {
    for (const auto& entry : entries_) {
        if (entry.id == id) return &entry;
    }
    return nullptr;
}

void App::selectEntry(const std::string& id, bool animate) {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == id) {
            if (selectedIndex_ == static_cast<int>(i) && selectedId_ == id) return;
            selectedIndex_ = static_cast<int>(i);
            selectedId_ = id;
            selectionChangedAt_ = animate ? clock_ : -10.0;
            return;
        }
    }
}

Page App::pageFromCli() const {
    if (cli_.page == "manager") return Page::Manager;
    if (cli_.page == "connect") return Page::Connect;
    if (cli_.page == "friends") return Page::Friends;
    if (cli_.page == "library") return Page::Library;
    if (cli_.page == "settings") return Page::Settings;
    if (cli_.page == "about") return Page::About;
    if (cli_.page == "game") return Page::Play;
    return Page::SongSelect;  // "select" / "phigros" / default
}

void App::goToPage(Page page) {
    if (page_ == page) return;
    focusField(nullptr);
    if (page_ == Page::Friends) leaveRoom();
    if (page_ == Page::Connect) { qrUrl_.clear(); qrPixels_.clear(); qrSize_ = 0; }
    if (page == Page::Manager) focusField(&query_);
    if (page == Page::Friends) localIp_ = community::Room::localAddresses();
    // Leaving the settings page always persists pending edits.
    if (page_ == Page::Settings && settingsDirty_) saveSettingsNow();
    if (page_ == Page::SongSelect) { syncSelectFromScreen(); leaveSongSelect(); }
    page_ = page;
    pageChangedAt_ = screenshotMode_ ? -10.0 : clock_;
    if (page == Page::SongSelect) {
        selectFromPlay_ = false;
        enterSongSelect(false, clock_);
    }
}

Color App::entryAccent(const LibraryEntry& entry) const {
    const std::string id = lowerAscii(entry.id);
    if (id.find("neon") != std::string::npos) return Color::hex(0xFF5AD6);
    if (id.find("glass") != std::string::npos) return Color::hex(0x57F2D6);
    if (id.find("signal") != std::string::npos) return Color::hex(0xFF9A4D);
    static const std::uint32_t palette[] = {0x60CDFF, 0xFF8AD8, 0x7DE8C8, 0xFFC46B, 0xA78BFA, 0x9BE36B};
    std::uint32_t hash = 2166136261u;
    for (unsigned char ch : entry.id) {
        hash ^= ch;
        hash *= 16777619u;
    }
    return Color::hex(palette[hash % (sizeof(palette) / sizeof(palette[0]))]);
}

Texture* App::texture(const fs::path& path, bool blur) {
    if (path.empty()) return nullptr;
    const std::string key = pathToUtf8(path) + (blur ? "|b" : "|n");
    auto it = textures_.find(key);
    if (it != textures_.end()) return &it->second;
    Texture created;
    if (blur) {
        Texture base = renderer_.loadTexture(pathToUtf8(path));
        if (base.valid()) created = renderer_.blurTexture(base, 30.0f);
    } else {
        created = renderer_.loadTexture(pathToUtf8(path));
    }
    // Do not cache failed loads: the file may be fixed or appear later (for
    // example after dropping a pack in while the app is running).
    if (!created.valid()) return nullptr;
    auto result = textures_.emplace(key, std::move(created));
    return &result.first->second;
}

Texture* App::entryCover(const LibraryEntry& entry, bool blur) {
    if (entry.imagePath.empty()) return nullptr;
    return texture(entry.imagePath, blur);
}

// ===========================================================================
// Resource packs (optional community skins; built-in Fluent drawing always works)
// ===========================================================================

void App::refreshPacks(bool announce) {
    std::vector<respack::ResourcePack> scanned;
    std::vector<std::string> issues;
    try {
        // Curated local packs from <assets>/presets, then loose user packs from
        // <pref>/respacks (a user pack with the same id overrides the local one).
        // Missing directories are normal (no packs installed / restricted
        // profile) and must not be reported as parse problems.
        if (isDirectory(paths_.presetsDir)) {
            for (auto& pack : respack::scanPacks(paths_.presetsDir, &issues)) scanned.push_back(std::move(pack));
        } else {
            log("[respack] local presets dir not present: " + pathToUtf8(paths_.presetsDir));
        }
        const std::size_t presetCount = scanned.size();
        std::size_t userPackCount = 0;
        if (isDirectory(paths_.respacksDir)) {
            for (auto& pack : respack::scanPacks(paths_.respacksDir, &issues)) {
                ++userPackCount;
                bool replaced = false;
                for (auto& existing : scanned) {
                    if (existing.id == pack.id) {
                        existing = std::move(pack);
                        replaced = true;
                        break;
                    }
                }
                if (!replaced) scanned.push_back(std::move(pack));
            }
        } else {
            log("[respack] user respacks dir not available: " + pathToUtf8(paths_.respacksDir));
        }
        log("[respack] scanned: " + std::to_string(presetCount) + " from presets + " +
            std::to_string(userPackCount) + " user -> " + std::to_string(scanned.size()) + " packs");
    } catch (const std::exception& e) {
        log(std::string("[respack] scan failed: ") + e.what());
    }
    packs_ = std::move(scanned);
    // Packs may have been added/removed or their images replaced; drop cached
    // textures at the next frame boundary (never mid-frame while batches exist).
    texturesDirty_ = true;
    log("[respack] presets dir: " + pathToUtf8(paths_.presetsDir) + " | user dir: " + pathToUtf8(paths_.respacksDir));
    for (const auto& pack : packs_) {
        log("[respack]   " + pack.id + " | " + pack.name + " | " + pack.author + " | textures=" +
            std::to_string(pack.textures.size()) + " | issues=" + std::to_string(pack.issues.size()));
    }
    for (const auto& issue : issues) log("[respack] issue: " + issue);

    if (!activePackId_.empty() && activePack() == nullptr) {
        const std::string missing = activePackId_;
        log("[respack] active pack '" + missing + "' is no longer available; falling back to built-in drawing");
        packNotice_ = "未找到资源包「" + missing + "」，已回退内置绘制";
        activePackId_.clear();
        if (settings_.resourcePack == missing) {
            // The saved pack disappeared: drop it from the persisted settings so
            // the next launch falls back to built-in drawing without a notice loop.
            settings_.resourcePack.clear();
            markSettingsDirty(clock_);
        }
    }
    if (announce) {
        drawToast("资源包：" + std::to_string(packs_.size()) + " 个可用" +
                      (activePackId_.empty() ? std::string(" · 当前内置绘制") : " · 当前 " + packDisplayName()),
            ui::ToastKind::Success, 2.6);
        if (!packNotice_.empty()) {
            drawToast(packNotice_, ui::ToastKind::Warning, 4.5);
            packNotice_.clear();
        }
    }
}

const respack::ResourcePack* App::activePack() const {
    if (activePackId_.empty()) return nullptr;
    for (const auto& pack : packs_) {
        if (pack.id == activePackId_) return &pack;
    }
    return nullptr;
}

std::string App::packDisplayName() const {
    const respack::ResourcePack* pack = activePack();
    if (pack == nullptr) return "内置（Fluent 绘制）";
    return pack->name.empty() ? pack->id : pack->name;
}

Texture* App::packTexture(const respack::ResourcePack& pack, const char* key) {
    if (pack.texture(key) == nullptr) return nullptr;
    const fs::path path = pack.texturePath(key);
    if (path.empty()) return nullptr;
    Texture* tex = texture(path);
    if (tex == nullptr || !tex->valid()) {
        log("[respack] texture load failed, using built-in fallback: " + pathToUtf8(path));
        return nullptr;
    }
    return tex;
}

void App::selectPack(const std::string& id) {
    if (id == activePackId_) {
        // Clicking the already-active pack persists it even if it was only
        // activated through --pack for this run and differs from the saved
        // setting (an explicit user click is a save request, not the CLI override).
        if (settings_.resourcePack != id) {
            settings_.resourcePack = id;
            markSettingsDirty(clock_);
            saveSettingsNow();
        }
        return;
    }
    if (!id.empty()) {
        bool found = false;
        for (const auto& pack : packs_) {
            if (pack.id == id) {
                found = true;
                break;
            }
        }
        if (!found) {
            drawToast("未找到资源包「" + id + "」，已回退内置绘制", ui::ToastKind::Warning, 4.0);
            activePackId_.clear();
            settings_.resourcePack.clear();
            markSettingsDirty(clock_);
            saveSettingsNow();
            return;
        }
    }
    activePackId_ = id;
    settings_.resourcePack = id;
    log("[respack] active: " + (id.empty() ? std::string("<builtin>") : id));
    markSettingsDirty(clock_);
    saveSettingsNow();
    drawToast(id.empty() ? "已切换为内置绘制" : "已切换资源包：" + packDisplayName(), ui::ToastKind::Success, 2.2);
}

std::string App::unplayableReason(const LibraryEntry& entry) const {
    if (entry.chartPath.empty()) return "缺少谱面文件，无法开始游玩";
    if (entry.audioPath.empty()) return "缺少音频文件，无法开始游玩";
    if (!audioReady_) return "音频设备不可用：" + audioError_;
    return {};
}

void App::drawToast(const std::string& message, ui::ToastKind kind, double duration) {
    ui_.pushToast(message, kind, duration);
}

// ===========================================================================
// Settings persistence
// ===========================================================================

void App::saveSettingsNow() {
    if (!settingsDirty_ && savedAt_ >= 0.0) return;
    std::string error;
    if (saveSettings(paths_.settingsFile, settings_, &error)) {
        settingsDirty_ = false;
        savedAt_ = clock_;
        log("[settings] saved (" +
            std::to_string(settings_.audioOffsetMs) + "ms, vol " + std::to_string(settings_.volume) + ", " +
            settings_.theme + ")");
    } else {
        log("[settings] save failed: " + error);
        drawToast(error.empty() ? "保存设置失败" : error, ui::ToastKind::Error, 4.0);
        settingsDirty_ = false;
    }
}

void App::markSettingsDirty(double now) {
    settingsDirty_ = true;
    settingsSaveAt_ = now + 0.35;
}

void App::resetSettingsToDefaults() {
    auto club = std::move(settings_.club);
    settings_ = defaultSettings(false);
    settings_.club = std::move(club);
    applySettings(true);
    markSettingsDirty(clock_);
    saveSettingsNow();
    drawToast("已恢复默认设置", ui::ToastKind::Success, 2.2);
    log("[settings] reset to defaults");
}

// ===========================================================================
// Import
// ===========================================================================

std::string App::importPaths(const std::vector<std::string>& paths, bool announce) {
    if (paths.empty()) return {};
    if (!library_) {
        if (announce) drawToast("曲库未初始化，无法导入", ui::ToastKind::Error, 4.0);
        return {};
    }
    int imported = 0;
    int failed = 0;
    std::string lastImportedId;
    std::string lastImportedTitle;
    std::string firstError;
    for (const std::string& raw : paths) {
        const fs::path path = pathFromUtf8(raw);
        std::error_code ec;
        if (!fs::exists(path, ec) || ec) {
            ++failed;
            firstError = "路径不存在：" + raw;
            log("[import] " + firstError);
            if (announce) drawToast(shortenUtf8(firstError, 46), ui::ToastKind::Error, 5.0);
            continue;
        }
        ImportResult result;
        if (isDirectory(path)) {
            result = library_->importFolder(path);
        } else {
            std::string ext = lowerAscii(pathToUtf8(path.extension()));
            if (ext == ".pez" || ext == ".zip") {
                result = library_->importPackage(path);
            } else {
                ++failed;
                firstError = "不支持的文件类型：" + pathToUtf8(path.filename()) + "（请选择 .pez / .zip 或谱面文件夹）";
                log("[import] " + firstError);
                if (announce) drawToast(shortenUtf8(firstError, 46), ui::ToastKind::Error, 5.0);
                continue;
            }
        }
        if (result.ok && result.entry.has_value()) {
            ++imported;
            lastImportedId = result.entry->id;
            lastImportedTitle = result.entry->meta.title.empty() ? result.entry->id : result.entry->meta.title;
            log("[import] OK " + raw + " -> " + pathToUtf8(result.entry->directory) + " id=" + result.entry->id +
                " notes=" + std::to_string(result.entry->totalNotes) + (result.renamed ? " (renamed)" : "") +
                " msg=" + result.message);
            if (announce) {
                drawToast("已导入《" + shortenUtf8(lastImportedTitle, 22) + "》" +
                              (result.renamed ? "（重名，已另存）" : ""),
                    ui::ToastKind::Success, 2.8);
            }
        } else {
            ++failed;
            if (firstError.empty()) firstError = result.message;
            log("[import] FAILED " + raw + ": " + result.message);
            if (announce) drawToast(shortenUtf8(result.message.empty() ? "导入失败" : result.message, 46),
                ui::ToastKind::Error, 6.0);
        }
    }
    rescanLibrary(false);
    if (!lastImportedId.empty()) {
        // Auto-select only highlights and locates the imported entry in the
        // library; it never switches pages or starts play. Playing still
        // requires choosing the song on the song-select page.
        selectEntry(lastImportedId, true);
    }
    if (selectScreen_ && !cli_.song.empty()) {
        // A --song target may only exist after an --import at startup.
        if (selectScreen_->selectSongByQuery(cli_.song)) syncSelectFromScreen();
    }
    if (announce && imported > 1) {
        drawToast("已导入 " + std::to_string(imported) + " 首曲目" + (failed > 0 ? "，" + std::to_string(failed) + " 个失败" : ""),
            failed > 0 ? ui::ToastKind::Warning : ui::ToastKind::Success, 3.0);
    }
    if (announce && failed > 1) {
        drawToast(std::to_string(failed) + " 个路径导入失败" + (firstError.empty() ? "" : "：" + shortenUtf8(firstError, 34)),
            ui::ToastKind::Error, 3.2);
    }
    return lastImportedId;
}

void App::onDialogResult(const char* const* filelist, int /*filter*/) {
    std::lock_guard<std::mutex> lock(dialogMutex_);
    if (filelist != nullptr) {
        for (int i = 0; filelist[i] != nullptr; ++i) dialogPaths_.emplace_back(filelist[i]);
    }
    dialogDone_ = true;
}

void SDLCALL App::dialogCallback(void* userdata, const char* const* filelist, int filter) {
    auto* app = static_cast<App*>(userdata);
    if (app != nullptr) app->onDialogResult(filelist, filter);
}

void App::consumeDialogResults() {
    std::vector<std::string> paths;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        if (!dialogDone_) return;
        paths.swap(dialogPaths_);
        dialogDone_ = false;
    }
    if (paths.empty()) {
        log("[dialog] cancelled or failed");
        return;
    }
    importPaths(paths, true);
}

void App::openPackageDialog() {
    if (!window_.window) return;
    static const SDL_DialogFileFilter filters[] = {
        {"Phigros 谱面包 (*.pez, *.zip)", "pez;zip"},
        {"所有文件", "*"},
    };
    log("[dialog] opening .pez/.zip picker");
    SDL_ShowOpenFileDialog(&App::dialogCallback, this, window_.window, filters, 2, nullptr, false);
}

void App::openFolderDialog() {
    if (!window_.window) return;
    const std::string start = pathToUtf8(paths_.chartsDir);
    log("[dialog] opening folder picker");
    SDL_ShowOpenFolderDialog(&App::dialogCallback, this, window_.window, start.empty() ? nullptr : start.c_str(), false);
}

// ===========================================================================
// Play session control
// ===========================================================================

double App::chartTimeFromRaw(double raw) const { return raw - playOffsetSec_; }

Rect App::stageRect() const {
    const float w = winW_ > 1.0f ? winW_ : 1280.0f;
    const float h = winH_ > 1.0f ? winH_ : 800.0f;
    const float stageH = std::min(h, w * 9.0f / 16.0f);
    const float stageW = stageH * 16.0f / 9.0f;
    return {std::round((w - stageW) * 0.5f), std::round((h - stageH) * 0.5f), stageW, stageH};
}

Rect App::pauseButtonRect() const {
    const Rect stage = stageRect();
    return {stage.x + 16.0f, stage.y + 12.0f, 44.0f, 44.0f};
}

void App::releaseGameInputs(double chartTime) {
    if (!playSession_) {
        gameKeySent_.fill(false);
        playPointerActive_ = false;
        touchActive_.clear();
        return;
    }
    for (int slot = 0; slot < 5; ++slot) {
        if (!gameKeySent_[static_cast<std::size_t>(slot)]) continue;
        gameKeySent_[static_cast<std::size_t>(slot)] = false;
        InputEvent event;
        event.time = chartTime;
        event.slot = slot;
        event.down = false;
        event.pointer = false;
        event.xNorm = 0.5;
        event.yNorm = 0.5;
        playSession_->onInput(event);
    }
    if (playPointerActive_) {
        InputEvent event;
        event.time = chartTime;
        event.slot = 100;
        event.down = false;
        event.pointer = true;
        event.xNorm = 0.5;
        event.yNorm = 0.5;
        playSession_->onInput(event);
        playPointerActive_ = false;
    }
    for (const auto& [fingerId, info] : touchActive_) {
        (void)fingerId;
        InputEvent event;
        event.time = chartTime;
        event.slot = info.slot;
        event.down = false;
        event.pointer = true;
        event.xNorm = info.xNorm;
        event.yNorm = info.yNorm;
        playSession_->onInput(event);
    }
    touchActive_.clear();
}

void App::sendKeyInput(int slot, bool down) {
    if (!playSession_ || page_ != Page::Play || overlay_ != Overlay::None || playPaused_ || playResult_) return;
    InputEvent event;
    event.time = audio_.songTime() - playOffsetSec_;
    event.slot = slot;
    event.down = down;
    event.pointer = false;
    event.xNorm = 0.5;
    event.yNorm = 0.5;
    playSession_->onInput(event);
}

void App::sendPointerInput(int slot, bool down, double xNorm, double yNorm, bool pointer) {
    if (!playSession_ || page_ != Page::Play || overlay_ != Overlay::None || playPaused_ || playResult_) return;
    InputEvent event;
    event.time = audio_.songTime() - playOffsetSec_;
    event.slot = slot;
    event.down = down;
    event.pointer = pointer;
    // Stage coordinates are forwarded unclamped: clicks in the letterbox or
    // off the stage must not snap onto the nearest edge note. GameSession
    // rejects anything outside [0,1] / outside the note's own hit area.
    event.xNorm = xNorm;
    event.yNorm = yNorm;
    playSession_->onInput(event);
}

bool App::startPlay(const LibraryEntry& entry, bool forceAutoplay, bool forScreenshot, PlayReturn returnTo,
    int difficultyOverride) {
    if (!library_) return false;
    if (entry.chartPath.empty()) {
        drawToast("缺少谱面文件，无法开始游玩", ui::ToastKind::Warning, 3.0);
        return false;
    }
    if (!forScreenshot) {
        if (!audioReady_) {
            drawToast("音频设备不可用，无法开始游玩：" + shortenUtf8(audioError_, 34), ui::ToastKind::Error, 5.0);
            log("[play] refused: audio device unavailable: " + audioError_);
            return false;
        }
        if (entry.audioPath.empty()) {
            drawToast("缺少音频文件，无法开始游玩", ui::ToastKind::Warning, 3.0);
            log("[play] refused: no audio file for " + entry.id);
            return false;
        }
    }

    ChartLoadResult loaded = library_->loadChart(entry);
    if (!loaded.ok) {
        log("[play] chart load failed for " + entry.id + ": " + loaded.error);
        drawToast("谱面加载失败：" + shortenUtf8(loaded.error, 38), ui::ToastKind::Error, 5.0);
        return false;
    }
    Chart chart = std::move(loaded.chart);

    playEntryId_ = entry.id;
    playTitle_ = !entry.meta.title.empty() ? entry.meta.title : chart.meta.title;
    playArtist_ = !entry.meta.artist.empty() ? entry.meta.artist : chart.meta.artist;
    playIllustrator_ = !entry.meta.illustrator.empty() ? entry.meta.illustrator : chart.meta.illustrator;
    playCharter_ = !entry.meta.charter.empty() ? entry.meta.charter : chart.meta.charter;
    playLevel_ = !entry.meta.level.empty() ? entry.meta.level : chart.meta.level;
    playFormat_ = entry.formatLabel.empty() ? chart.formatLabel : entry.formatLabel;
    if (playTitle_.empty()) playTitle_ = entry.id;
    playCoverPath_ = entry.imagePath;
    playAccent_ = entryAccent(entry);
    playReturn_ = returnTo;
    playSelectDifficulty_ = (difficultyOverride >= 0 && difficultyOverride <= 3) ? difficultyOverride : -1;
    // Which difficulty key receives the result: the select-page difficulty when
    // launched there, otherwise the chart's own level prefix (IN Lv.11 -> IN);
    // unknown prefixes fall back to EZ.
    if (playSelectDifficulty_ >= 0) {
        playRecordDifficulty_ = playSelectDifficulty_;
    } else {
        playRecordDifficulty_ = 0;
        const std::string level = lowerAscii(playLevel_);
        if (level.rfind("hd", 0) == 0) playRecordDifficulty_ = 1;
        else if (level.rfind("in", 0) == 0) playRecordDifficulty_ = 2;
        else if (level.rfind("at", 0) == 0) playRecordDifficulty_ = 3;
    }
    playAutoplay_ = !preparing_ && (forceAutoplay || settings_.autoplay || cli_.autoplay);
    playOffsetSec_ = forScreenshot ? 0.0 : static_cast<double>(settings_.audioOffsetMs) / 1000.0;
    playUsingFallback_ = false;
    playContentEnd_ = chart.contentEnd;
    playAudioDuration_ = entry.duration > 0.0 ? entry.duration : chart.contentEnd;

    if (!forScreenshot) {
        audio_.setVolume(settings_.volume);
        const double fallbackDuration = std::max(1.0, chart.contentEnd + 1.0);
        if (!audio_.load(entry.audioPath, fallbackDuration)) {
            const std::string why = audio_.lastError();
            log("[play] audio load failed: " + why);
            drawToast("无法加载音频：" + shortenUtf8(why, 36), ui::ToastKind::Error, 5.0);
            return false;
        }
        playUsingFallback_ = audio_.usingFallback();
        if (playUsingFallback_) {
            log("[play] audio decode failed, silent fallback in use: " + audio_.lastError());
            drawToast("音频解码失败，已使用静音回退：" + shortenUtf8(audio_.lastError(), 30), ui::ToastKind::Warning, 5.0);
        }
        playAudioDuration_ = audio_.duration();
    }

    playChart_ = std::move(chart);
    playSession_ = std::make_unique<GameSession>(*playChart_, playAutoplay_);
    playResultAtRaw_ = std::max(playContentEnd_ + playOffsetSec_, playAudioDuration_) + 0.8;
    playPaused_ = false;
    playResult_ = false;
    overlay_ = Overlay::None;
    playPointerActive_ = false;
    playShieldPointer_ = mouseDown_;
    gameKeySent_.fill(false);
    touchActive_.clear();
    displayedScore_ = 0.0;
    displayedAccuracy_ = 0.0;
    lastComboShown_ = 0;
    comboPopAt_ = -10.0;
    finalResult_ = PlayResult{};
    playRawTime_ = 0.0;
    playVisualTime_ = -playOffsetSec_;
    playLastRaw_ = 0.0;
    playLastRawClock_ = clock_;

    if (preparing_) return true; // Start both preloaded sessions only after the room countdown.
    if (!forScreenshot) {
        if (!audio_.startAt(0.0)) {
            const std::string why = audio_.lastError();
            log("[play] startAt failed: " + why);
            drawToast("音频时钟启动失败：" + shortenUtf8(why, 36), ui::ToastKind::Error, 5.0);
            playSession_.reset();
            playChart_.reset();
            return false;
        }
    }

    // Keep the library selection on the chart being played (returning goes back to it).
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == entry.id) {
            selectedIndex_ = static_cast<int>(i);
            selectedId_ = entry.id;
            break;
        }
    }
    // If we came from the Phigros song-select page, leave it first (stops its
    // preview audio and finalises its transition state before the play page).
    if (page_ == Page::SongSelect) leaveSongSelect();
    page_ = Page::Play;
    pageChangedAt_ = screenshotMode_ ? -10.0 : clock_;
    log("[play] start: " + entry.id + " title=" + playTitle_ + " autoplay=" + (playAutoplay_ ? "1" : "0") +
        " contentEnd=" + std::to_string(playContentEnd_) + " audioDuration=" + std::to_string(playAudioDuration_) +
        " offset=" + std::to_string(playOffsetSec_) + " resultAtRaw=" + std::to_string(playResultAtRaw_) +
        " return=" + (playReturn_ == PlayReturn::SongSelect ? "select" : "library") +
        " difficulty=" + std::to_string(playRecordDifficulty_));
    return true;
}

void App::pausePlay() {
    if (duel_ && room_.active()) {
        room_.close();
        drawToast("已退出对战，继续或重开将按单人游玩", ui::ToastKind::Info);
        duel_ = false;
    }
    if (page_ != Page::Play || overlay_ != Overlay::None || playPaused_ || playResult_ || !playSession_) return;
    // Freeze the audio clock first, then read the frozen time so the session,
    // the visual time and the audio position all stop at the same instant.
    audio_.pause();
    const double chartTime = audio_.songTime() - playOffsetSec_;
    // Drop the physical input bindings WITHOUT synthesising key/pointer-up
    // events: pausing must not turn an in-progress Hold into a premature
    // release (which would cause a tail Miss).
    playSession_->dropInputBindings();
    if (local_.partner) local_.partner->dropInputBindings();
    gameKeySent_.fill(false);
    playPointerActive_ = false;
    touchActive_.clear();
    playPaused_ = true;
    overlay_ = Overlay::Pause;
    playVisualTime_ = chartTime;
    lastComboShown_ = playSession_->result().combo;
    comboPopAt_ = -10.0;
    log("[play] paused at raw=" + std::to_string(audio_.songTime()) + " chart=" + std::to_string(chartTime));
}

void App::resumePlay() {
    if (!playPaused_ || overlay_ != Overlay::Pause || !playSession_) return;
    audio_.resume();
    if (!audio_.isPlaying()) {
        const std::string why = audio_.lastError();
        log("[play] resume failed: " + why);
        drawToast("无法继续播放：" + shortenUtf8(why.empty() ? "音频设备未恢复" : why, 34), ui::ToastKind::Error, 4.0);
        return;
    }
    playPaused_ = false;
    overlay_ = Overlay::None;
    playLastRaw_ = audio_.songTime();
    playLastRawClock_ = clock_;
    playVisualTime_ = playLastRaw_ - playOffsetSec_;
    log("[play] resumed at chart=" + std::to_string(playVisualTime_));
}

void App::restartPlay() {
    if (duel_) { room_.close(); duel_ = false; drawToast("已切换到单人重玩", ui::ToastKind::Info); }
    if (!playSession_ || !playChart_) return;
    releaseGameInputs(audio_.songTime() - playOffsetSec_);
    playSession_->reset(playAutoplay_);
    if (local_.partner) local_.partner->reset(false);
    playPaused_ = false;
    playResult_ = false;
    overlay_ = Overlay::None;
    playPointerActive_ = false;
    playShieldPointer_ = mouseDown_;
    gameKeySent_.fill(false);
    touchActive_.clear();
    displayedScore_ = 0.0;
    displayedAccuracy_ = 0.0;
    lastComboShown_ = 0;
    comboPopAt_ = -10.0;
    finalResult_ = PlayResult{};
    playRawTime_ = 0.0;
    playVisualTime_ = -playOffsetSec_;
    playLastRaw_ = 0.0;
    playLastRawClock_ = clock_;
    if (local_.partner) { audio_.pause(); local_.startAt = -1; return; }
    if (!audio_.startAt(0.0)) {
        const std::string why = audio_.lastError();
        log("[play] restart audio failed: " + why);
        drawToast("重新开始失败：" + shortenUtf8(why.empty() ? "音频设备未恢复" : why, 34), ui::ToastKind::Error, 4.0);
        playPaused_ = true;
        overlay_ = Overlay::Pause;
        return;
    }
    log("[play] restarted at 0");
}

void App::finishPlay() {
    if (!playSession_ || !playChart_ || playResult_) return;
    playSession_->finish();
    if (local_.partner) local_.partner->finish();
    finalResult_ = playSession_->result();
    playResult_ = true;
    playPaused_ = false;
    overlay_ = Overlay::Result;
    audio_.pause();
    comboPopAt_ = -10.0;
    displayedScore_ = finalResult_.score;
    log("[play] result: score=" + std::to_string(finalResult_.score) + " acc=" + std::to_string(finalResult_.accuracy) +
        " P=" + std::to_string(finalResult_.perfect) + " G=" + std::to_string(finalResult_.good) +
        " B=" + std::to_string(finalResult_.bad) + " M=" + std::to_string(finalResult_.miss) +
        " maxCombo=" + std::to_string(finalResult_.maxCombo) + " AP=" + (finalResult_.allPerfect ? "1" : "0") +
        " FC=" + (finalResult_.fullCombo ? "1" : "0") + " cleared=" + (finalResult_.cleared ? "1" : "0"));
    // Only a real play writes a record: autoplay / demo playthroughs (including
    // the deterministic --screenshot result state) must never affect records.
    if (cli_.localDuoTest) return;
    if (playAutoplay_) {
        log("[play] autoplay result not recorded (demo mode)");
    } else {
        recordPlayResult();
    }
}

void App::exitPlay() {
    if (page_ != Page::Play) return;
    closeLocalDuo();
    room_.close(); duel_ = false;
    releaseGameInputs(audio_.songTime() - playOffsetSec_);
    audio_.stop();
    playSession_.reset();
    playChart_.reset();
    playPaused_ = false;
    playResult_ = false;
    overlay_ = Overlay::None;
    playPointerActive_ = false;
    gameKeySent_.fill(false);
    touchActive_.clear();
    const bool toSelect = (playReturn_ == PlayReturn::SongSelect && !entries_.empty());
    if (toSelect) {
        // Return to the Phigros song select: keep the played song / difficulty
        // selected and let the screen refresh its records (new score / NEW).
        if (!playEntryId_.empty()) {
            selectSongId_ = playEntryId_;
            if (playSelectDifficulty_ >= 0 && playSelectDifficulty_ <= 3) selectDifficulty_ = playSelectDifficulty_;
        }
        page_ = Page::SongSelect;
        pageChangedAt_ = screenshotMode_ ? -10.0 : clock_;
        selectFromPlay_ = true;
        enterSongSelect(true, clock_);
        log("[play] exit to song select; song=" + selectSongId_ + " difficulty=" + std::to_string(selectDifficulty_));
    } else {
        page_ = Page::Library;
        pageChangedAt_ = screenshotMode_ ? -10.0 : clock_;
        log("[play] exit to library; selected=" + selectedId_);
    }
}

void App::updatePlay(double now, double dt) {
    if (page_ != Page::Play || !playSession_ || !playChart_) return;
    if (local_.partner && local_.startAt != 0) {
        if (local_.startAt < 0) local_.startAt = now + 3;
        if (now < local_.startAt) return;
        local_.startAt = 0;
        if (!audio_.startAt(0.0)) {
            exitPlay(); drawToast("双打音频启动失败", ui::ToastKind::Error); return;
        }
        playLastRawClock_ = now;
    }
    const double raw = audio_.songTime();
    const double chartTime = raw - playOffsetSec_;
    playRawTime_ = raw;

    if (overlay_ == Overlay::None && !playPaused_ && !playResult_) {
        playSession_->advanceTo(chartTime);
        if (local_.partner) local_.partner->advanceTo(chartTime);

        // Display-only interpolation: the audio clock updates in device callback
        // chunks (~10-20 ms). Between chunks we extrapolate the *visual* time by
        // the real elapsed time (capped at 45 ms, resynced to the audio clock).
        // This value is used ONLY by drawStage()/drawHud(); judgement, the result
        // trigger and every GameSession call use the raw audio clock above.
        if (raw != playLastRaw_) {
            playLastRaw_ = raw;
            playLastRawClock_ = now;
        }
        double visual = chartTime;
        if (audio_.isPlaying()) {
            visual = chartTime + std::clamp(now - playLastRawClock_, 0.0, 0.045);
            if (visual - chartTime > 0.05) visual = chartTime;
        }
        playVisualTime_ = visual;

        if (raw >= playResultAtRaw_) finishPlay();
    } else {
        playVisualTime_ = chartTime;
    }

    // Score / combo animation state (visual only).
    const PlayResult current = playSession_->result();
    if (current.combo != lastComboShown_) {
        if (current.combo > lastComboShown_) comboPopAt_ = clock_;
        lastComboShown_ = current.combo;
    }
    const double targetScore = playResult_ ? static_cast<double>(finalResult_.score) : static_cast<double>(current.score);
    const double targetAccuracy = playResult_ ? finalResult_.accuracy : current.accuracy;
    if (playResult_) {
        displayedScore_ = targetScore;
        displayedAccuracy_ = targetAccuracy;
    } else {
        const double k = std::min(1.0, dt * 14.0);
        displayedScore_ += (targetScore - displayedScore_) * k;
        displayedAccuracy_ += (targetAccuracy - displayedAccuracy_) * k;
    }
}

// ===========================================================================
// Event handling
// ===========================================================================

void App::pumpEvents(double now) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) handleEvent(event, now);
    if (local_.partner && local_.focusLost) {
        auto* focus = SDL_GetKeyboardFocus();
        if (focus == window_.window || focus == local_.window) local_.focusLost = false;
        else if (local_.startAt == 0) { local_.focusLost = false; pausePlay(); }
    }
}

void App::handleEvent(const SDL_Event& event, double now) {
    if (local_.partner && localEvent(event)) return;
    if (local_.window && SDL_GetWindowFromEvent(&event) == local_.window) return;
    if (fieldEvent(event)) return;
    if (room_.active() && page_ == Page::Friends && event.type == SDL_EVENT_DROP_FILE) return;
    switch (event.type) {
        case SDL_EVENT_QUIT:
            running_ = false;
            break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            running_ = false;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (page_ == Page::Play && overlay_ == Overlay::None && !playPaused_ && !playResult_) pausePlay();
            break;
        case SDL_EVENT_DROP_FILE: {
            const char* data = event.drop.data;
            if (data == nullptr || *data == '\0') break;
            const std::string dropped(data);
            log("[drop] " + dropped);
            if (page_ == Page::Play) {
                drawToast("游玩中暂不支持导入，请返回谱面库后重试", ui::ToastKind::Info, 2.6);
            } else {
                importPaths({dropped}, true);
            }
            break;
        }
        case SDL_EVENT_KEY_DOWN: {
            if (event.key.repeat) break;
            const SDL_Keycode key = event.key.key;
            int slot = -1;
            if (key == SDLK_D) slot = 0;
            else if (key == SDLK_F) slot = 1;
            else if (key == SDLK_J) slot = 2;
            else if (key == SDLK_K) slot = 3;
            else if (key == SDLK_SPACE) slot = 4;
            if (slot >= 0) {
                if (page_ == Page::Play && overlay_ == Overlay::None && !playPaused_ && !playResult_ && playSession_) {
                    if (!gameKeySent_[static_cast<std::size_t>(slot)]) {
                        gameKeySent_[static_cast<std::size_t>(slot)] = true;
                        sendKeyInput(slot, true);
                    }
                }
            } else if (key == SDLK_ESCAPE) {
                if (page_ == Page::Play) {
                    if (overlay_ == Overlay::None && !playPaused_ && !playResult_) {
                        pausePlay();
                        // Consumed: the pause dialog must not see the same Escape and close immediately.
                    } else {
                        escapePressed_ = true;
                    }
                } else if (page_ == Page::SongSelect) {
                    // The select page's Back = Fluent library (same as its back
                    // arrow). Not forwarded as an Escape edge to page widgets.
                    goToPage(Page::Library);
                } else {
                    escapePressed_ = true;
                }
            } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
                if (page_ == Page::SongSelect) {
                    // Forward the Enter edge to the Phigros screen: it plays the
                    // 2 s curtain transition and emits the Play action itself.
                    enterPressed_ = true;
                } else if (page_ != Page::Library) {
                    // The library is browse/import only: Enter is a no-op there
                    // and playing starts solely from the song-select page.
                    enterPressed_ = true;
                }
            }
            break;
        }
        case SDL_EVENT_KEY_UP: {
            const SDL_Keycode key = event.key.key;
            int slot = -1;
            if (key == SDLK_D) slot = 0;
            else if (key == SDLK_F) slot = 1;
            else if (key == SDLK_J) slot = 2;
            else if (key == SDLK_K) slot = 3;
            else if (key == SDLK_SPACE) slot = 4;
            if (slot >= 0 && gameKeySent_[static_cast<std::size_t>(slot)]) {
                gameKeySent_[static_cast<std::size_t>(slot)] = false;
                if (page_ == Page::Play && overlay_ == Overlay::None && playSession_ && !playPaused_ && !playResult_) {
                    sendKeyInput(slot, false);
                }
            }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            mouseX_ = event.motion.x;
            mouseY_ = event.motion.y;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event.button.button != SDL_BUTTON_LEFT) break;
            mouseX_ = event.button.x;
            mouseY_ = event.button.y;
            mouseDown_ = true;
            mousePressed_ = true;
            if (page_ == Page::Play && overlay_ == Overlay::None && !playPaused_ && !playResult_ && playSession_) {
                if (now >= ignoreMouseUntil_ && !pauseButtonRect().contains(mouseX_, mouseY_)) {
                    if (playShieldPointer_) {
                        // The press that started the play session (or a press still held while
                        // the page switched) is never forwarded to the judge.
                    } else if (!playPointerActive_) {
                        const Rect stage = stageRect();
                        const double xNorm = static_cast<double>((mouseX_ - stage.x) / std::max(1.0f, stage.w));
                        const double yNorm = static_cast<double>((mouseY_ - stage.y) / std::max(1.0f, stage.h));
                        playPointerActive_ = true;
                        sendPointerInput(100, true, xNorm, yNorm, true);
                    }
                }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button != SDL_BUTTON_LEFT) break;
            mouseX_ = event.button.x;
            mouseY_ = event.button.y;
            mouseDown_ = false;
            mouseReleased_ = true;
            if (page_ == Page::Play && overlay_ == Overlay::None && playSession_ && !playPaused_ && !playResult_) {
                if (playShieldPointer_) {
                    playShieldPointer_ = false;
                } else if (playPointerActive_) {
                    const Rect stage = stageRect();
                    const double xNorm = static_cast<double>((mouseX_ - stage.x) / std::max(1.0f, stage.w));
                    const double yNorm = static_cast<double>((mouseY_ - stage.y) / std::max(1.0f, stage.h));
                    sendPointerInput(100, false, xNorm, yNorm, true);
                    playPointerActive_ = false;
                }
            } else {
                playShieldPointer_ = false;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            wheelY_ += event.wheel.y;
            break;
        case SDL_EVENT_FINGER_DOWN: {
            if (page_ != Page::Play || overlay_ != Overlay::None || playPaused_ || playResult_ || !playSession_) break;
            const Rect stage = stageRect();
            const float lx = event.tfinger.x * winW_;
            const float ly = event.tfinger.y * winH_;
            const double xNorm = static_cast<double>((lx - stage.x) / std::max(1.0f, stage.w));
            const double yNorm = static_cast<double>((ly - stage.y) / std::max(1.0f, stage.h));
            const int slot = 101 + static_cast<int>(event.tfinger.fingerID % 500);
            touchActive_[static_cast<int>(event.tfinger.fingerID)] = {slot, xNorm, yNorm};
            sendPointerInput(slot, true, xNorm, yNorm, true);
            touchIgnoreUntil_ = now + 0.6;
            break;
        }
        case SDL_EVENT_FINGER_UP: {
            const int fingerId = static_cast<int>(event.tfinger.fingerID);
            auto it = touchActive_.find(fingerId);
            if (it == touchActive_.end()) break;
            const int slot = it->second.slot;
            const double xNorm = it->second.xNorm;
            const double yNorm = it->second.yNorm;
            touchActive_.erase(it);
            if (page_ == Page::Play && overlay_ == Overlay::None && playSession_ && !playPaused_ && !playResult_) {
                sendPointerInput(slot, false, xNorm, yNorm, true);
            }
            break;
        }
        default:
            break;
    }
}

// ===========================================================================
// Frame
// ===========================================================================

void App::frame(double now) {
    // Drop stale GPU textures only at a frame boundary: no vertex batch can
    // still reference them here.
    if (texturesDirty_) {
        texturesDirty_ = false;
        textures_.clear();
    }
    // Build the per-frame UI input from the accumulated event edges. Play input
    // (keys / pointer / touch) is forwarded to GameSession directly in
    // handleEvent() with the audio clock at the moment of the event; UI widgets
    // only consume the edges below.
    uiInput_ = ui::UiInput{};
    uiInput_.mouseX = mouseX_;
    uiInput_.mouseY = mouseY_;
    uiInput_.mouseDown = mouseDown_;
    uiInput_.mousePressed = mousePressed_;
    uiInput_.mouseReleased = mouseReleased_;
    uiInput_.wheelY = wheelY_;
    uiInput_.escapePressed = escapePressed_;
    uiInput_.enterPressed = enterPressed_;
    uiInput_.time = clock_;
    uiInput_.dt = dt_;

    renderer_.beginFrame(theme_.background);
    winW_ = renderer_.logicalWidth();
    winH_ = renderer_.logicalHeight();

    // The play page and the Phigros song-select page always use the dark Fluent
    // palette (their backdrops are cover art / black); dialogs and toasts on top
    // of them stay light-on-dark even when the app theme is light.
    const bool darkPage = (page_ == Page::Play || page_ == Page::SongSelect);
    ui_.beginFrame(uiInput_, darkPage ? gameTheme_ : theme_);
    const bool modal = (page_ == Page::Play && overlay_ != Overlay::None);
    ui_.setModalActive(modal);

    // One-time startup notices / CLI imports run after the first beginFrame so
    // toast birth times are based on the UI clock (pushToast stamps I.now).
    if (!startupNoticesDone_) {
        startupNoticesDone_ = true;
        if (settingsLoadFailed_) drawToast(settingsLoadError_, ui::ToastKind::Warning, 5.0);
        if (!audioReady_) {
            drawToast("音频设备不可用，暂时无法开始游玩：" + shortenUtf8(audioError_, 32), ui::ToastKind::Error, 6.0);
        }
        if (!scanIssues_.empty()) {
            drawToast(std::to_string(scanIssues_.size()) + " 个谱面包无法读取，已跳过", ui::ToastKind::Warning, 4.5);
        }
        if (!packNotice_.empty()) {
            drawToast(packNotice_, ui::ToastKind::Warning, 4.5);
            packNotice_.clear();
        }
        if (!screenshotMode_ && !cli_.imports.empty()) importPaths(cli_.imports, true);
    }

    if (page_ == Page::Play) {
        drawPlay(now);
    } else if (page_ == Page::SongSelect) {
        // Full-window Phigros-style select screen: no Fluent sidebar, no page
        // transition wrapper (the screen owns its own intro / transitions).
        drawSongSelect(now);
    } else {
        drawSidebar(now);
        const Rect content{224.0f, 0.0f, std::max(1.0f, winW_ - 224.0f), winH_};
        float pp = 1.0f;
        if (!screenshotMode_) pp = easeOutCubic(static_cast<float>((now - pageChangedAt_) / 0.24));
        renderer_.pushOpacity(0.35f + 0.65f * pp);
        renderer_.pushTransform((1.0f - pp) * 10.0f, 0.0f, 1.0f);
        if (page_ == Page::Library) drawLibraryPage(now, content);
        else if (page_ == Page::Manager || page_ == Page::Connect || page_ == Page::Friends) drawCommunity();
        else if (page_ == Page::Settings) drawSettingsPage(now, content);
        else drawAboutPage(now, content);
        renderer_.popTransform();
        renderer_.popOpacity();
    }

    ui_.setModalActive(false);
    ui_.drawToasts();
    ui_.endFrame();

    renderer_.endFrame();
    if (screenshotMode_) {
        // Read the back buffer straight after endFrame(); presenting is not
        // needed for headless screenshots (and avoids an extra swap on the
        // software-GL path).
        if (!cli_.screenshotPath.empty()) {
            std::string error;
            if (!renderer_.saveScreenshot(cli_.screenshotPath, &error)) {
                log("[screenshot] save failed: " + error);
                screenshotFailed_ = true;
            }
        }
    } else {
        renderer_.present();
        if (local_.partner && !presentSecond()) {
            if (running_) { exitPlay(); drawToast("第二个窗口渲染失败", ui::ToastKind::Error); }
        }
    }
}

// ===========================================================================
// Run modes
// ===========================================================================

int App::runScreenshot() {
    screenshotMode_ = true;
    startupNoticesDone_ = true;  // CLI imports already ran; never show startup toasts in screenshots
    selectionChangedAt_ = -10.0;
    pageChangedAt_ = -10.0;
    const Page target = pageFromCli();

    if (target == Page::Play) {
        // Game screenshots: pick the chart via --chart (falling back to --song).
        const std::string needle = lowerAscii(!cli_.chart.empty() ? cli_.chart : cli_.song);
        int selectedIndex = -1;
        if (!needle.empty()) {
            for (std::size_t i = 0; i < entries_.size(); ++i) {
                const std::string title = lowerAscii(entries_[i].meta.title);
                const std::string id = lowerAscii(entries_[i].id);
                if (title.find(needle) != std::string::npos || id.find(needle) != std::string::npos) {
                    selectedIndex = static_cast<int>(i);
                    break;
                }
            }
            if (selectedIndex < 0) {
                log("[screenshot] chart not found: " + needle);
                return 1;
            }
        } else if (!entries_.empty()) {
            selectedIndex = 0;
        }
        if (selectedIndex >= 0) {
            selectedIndex_ = selectedIndex;
            selectedId_ = entries_[static_cast<std::size_t>(selectedIndex)].id;
        }
        if (selectedIndex < 0) {
            log("[screenshot] no chart available for --page game");
            return 1;
        }
        const LibraryEntry& entry = entries_[static_cast<std::size_t>(selectedIndex)];
        if (!startPlay(entry, true, true, PlayReturn::Library)) {
            log("[screenshot] startPlay failed");
            return 1;
        }
        // Deterministic state: load + start audio at `at` (if the device is
        // available), advance the deterministic session to `at`, then freeze.
        bool audioLoaded = false;
        if (audioReady_ && !entry.audioPath.empty()) {
            audio_.setVolume(0.0f);
            if (audio_.load(entry.audioPath, std::max(1.0, playChart_->contentEnd + 1.0))) {
                playAudioDuration_ = audio_.duration();
                playResultAtRaw_ = std::max(playContentEnd_, playAudioDuration_) + 0.8;
                if (audio_.usingFallback()) log("[screenshot] audio decode fallback: " + audio_.lastError());
                if (audio_.startAt(cli_.at)) audioLoaded = true;
            } else {
                log("[screenshot] audio load failed: " + audio_.lastError());
            }
        } else {
            log("[screenshot] audio device unavailable; deterministic frame still rendered from --at");
        }
        const double at = std::clamp(cli_.at, 0.0, std::max(0.0, playContentEnd_));
        if (cli_.overlay == "result") {
            playSession_->advanceTo(std::max(at, playContentEnd_));
            playSession_->finish();
            finalResult_ = playSession_->result();
            playResult_ = true;
            overlay_ = Overlay::Result;
            playPaused_ = false;
            displayedScore_ = finalResult_.score;
            displayedAccuracy_ = finalResult_.accuracy;
            lastComboShown_ = finalResult_.maxCombo;
            comboPopAt_ = -10.0;
            playRawTime_ = at;
            playVisualTime_ = std::max(playContentEnd_, playAudioDuration_);
            log("[screenshot] overlay=result score=" + std::to_string(finalResult_.score) + " AP=" +
                (finalResult_.allPerfect ? "1" : "0") + " maxCombo=" + std::to_string(finalResult_.maxCombo));
        } else {
            playSession_->advanceTo(at);
            finalResult_ = playSession_->result();
            lastComboShown_ = finalResult_.combo;
            displayedScore_ = finalResult_.score;
            displayedAccuracy_ = finalResult_.accuracy;
            comboPopAt_ = -10.0;
            playRawTime_ = at;
            playVisualTime_ = at;
            if (cli_.overlay == "pause") {
                overlay_ = Overlay::Pause;
                playPaused_ = true;
            } else {
                overlay_ = Overlay::None;
                playPaused_ = false;
            }
            log("[screenshot] game at=" + std::to_string(at) + " overlay=" + cli_.overlay +
                " notes=" + std::to_string(playChart_->totalNotes) + " judged=" +
                std::to_string(finalResult_.perfect + finalResult_.good + finalResult_.bad + finalResult_.miss) + "/" +
                std::to_string(playSession_->totalJudgements()));
        }
        if (audioLoaded) audio_.pause();
    } else if (target == Page::SongSelect) {
        page_ = Page::SongSelect;
        selectFromPlay_ = false;
        enterSongSelect(false, clock_);
        const LibraryEntry* sel = selectedSongEntry();
        log("[screenshot] select: song=" + (sel != nullptr ? sel->id : std::string("<none>")) + " difficulty=" +
            std::to_string(selectDifficulty_) + " sort=" + std::to_string(selectSort_) + " demoRecords=" +
            (selectDemoRecords_ ? "1" : "0"));
    } else {
        page_ = target;
    }

    ui_.clearToasts();
    std::error_code ec;
    const fs::path out = fs::absolute(pathFromUtf8(cli_.screenshotPath), ec);
    if (out.has_parent_path()) fs::create_directories(out.parent_path(), ec);
    cli_.screenshotPath = pathToUtf8(out);
    log("[screenshot] page=" + cli_.page + " theme=" + settings_.theme + " size=" + std::to_string(cli_.width) + "x" +
        std::to_string(cli_.height) + " -> " + cli_.screenshotPath);

    // Run a deterministic virtual-time sequence so dialogs / toasts / transitions
    // settle (dialog entrance 250 ms, scrim 83 ms; 0.9 s is comfortably enough).
    virtualClock_ = 1.0;
    int frames = 0;
    while (frames < 12 || virtualClock_ < 1.9) {
        clock_ = virtualClock_;
        dt_ = 1.0 / 60.0;
        mouseX_ = -100.0f;
        mouseY_ = -100.0f;
        mouseDown_ = false;
        mousePressed_ = false;
        mouseReleased_ = false;
        wheelY_ = 0.0f;
        escapePressed_ = false;
        enterPressed_ = false;
        frame(clock_);
        if (screenshotFailed_) break;
        virtualClock_ += 1.0 / 60.0;
        ++frames;
    }
    if (screenshotFailed_) {
        log("[screenshot] FAILED");
        return 1;
    }
    log("[screenshot] OK frames=" + std::to_string(frames) + " size=" + std::to_string(renderer_.pixelWidth()) + "x" +
        std::to_string(renderer_.pixelHeight()));
    return 0;
}

int App::runAutoplayRun() {
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        log(std::string("[autoplay-run] SDL_Init failed: ") + SDL_GetError());
        return 1;
    }
    paths_ = resolvePaths(exeDir_, sourceDir_, cli_.userDir.empty() ? fs::path{} : pathFromUtf8(cli_.userDir));
    bool existed = false;
    std::string settingsError;
    if (!loadSettings(paths_.settingsFile, settings_, existed, &settingsError)) {
        log("[autoplay-run] settings load failed, defaults used: " + settingsError);
    }
    log("[autoplay-run] user dir: " + pathToUtf8(paths_.chartsDir) + " bundled: " + pathToUtf8(paths_.bundledChartsDir));
    initAudio();
    if (!audioReady_) {
        log("[autoplay-run] FAILED: audio device unavailable: " + audioError_);
        audio_.shutdown();
        return 1;
    }
    if (!initLibrary() || entries_.empty()) {
        log("[autoplay-run] FAILED: no charts available");
        audio_.shutdown();
        return 1;
    }
    int index = -1;
    {
        const std::string requested = !cli_.chart.empty() ? cli_.chart : cli_.song;
        const std::string needle = lowerAscii(requested);
        if (!needle.empty()) {
            for (std::size_t i = 0; i < entries_.size(); ++i) {
                if (lowerAscii(entries_[i].meta.title).find(needle) != std::string::npos ||
                    lowerAscii(entries_[i].id).find(needle) != std::string::npos) {
                    index = static_cast<int>(i);
                    break;
                }
            }
            if (index < 0) {
                log("[autoplay-run] FAILED: chart not found: " + requested);
                audio_.shutdown();
                return 1;
            }
        } else {
            index = 0;
        }
    }
    const LibraryEntry& entry = entries_[static_cast<std::size_t>(index)];
    if (entry.audioPath.empty()) {
        log("[autoplay-run] FAILED: chart has no audio file: " + entry.id);
        audio_.shutdown();
        return 1;
    }
    const fs::path audioPath = entry.audioPath;
    const std::string title = entry.meta.title.empty() ? entry.id : entry.meta.title;
    const int entryNotes = entry.totalNotes;

    ChartLoadResult loaded = library_->loadChart(entry);
    if (!loaded.ok) {
        log("[autoplay-run] FAILED: chart load: " + loaded.error);
        audio_.shutdown();
        return 1;
    }
    Chart chart = std::move(loaded.chart);
    audio_.setVolume(settings_.volume);
    if (!audio_.load(audioPath, std::max(1.0, chart.contentEnd + 1.0))) {
        log("[autoplay-run] FAILED: audio load: " + audio_.lastError());
        audio_.shutdown();
        return 1;
    }
    const bool fallback = audio_.usingFallback();
    if (fallback) log("[autoplay-run] WARNING: audio decoded with silent fallback: " + audio_.lastError());
    const double audioDuration = audio_.duration();
    if (!audio_.startAt(0.0)) {
        log("[autoplay-run] FAILED: startAt: " + audio_.lastError());
        audio_.shutdown();
        return 1;
    }
    const double offset = static_cast<double>(settings_.audioOffsetMs) / 1000.0;
    const double resultAtRaw = std::max(chart.contentEnd + offset, audioDuration) + 0.8;
    GameSession session(chart, true);
    session.reset(true);
    log("[autoplay-run] playing \"" + title + "\" autoplay: notes=" + std::to_string(chart.totalNotes) +
        " judgements=" + std::to_string(chart.totalJudgements()) + " contentEnd=" + std::to_string(chart.contentEnd) +
        " audioDuration=" + std::to_string(audioDuration) + " resultAtRaw=" + std::to_string(resultAtRaw) +
        " fallback=" + (fallback ? "1" : "0"));
    PlayResult result;
    bool finished = false;
    const double startedAt = appTime();
    while (appTime() - startedAt < cli_.autoplayRunLimit) {
        const double raw = audio_.songTime();
        session.advanceTo(raw - offset);
        if (raw >= resultAtRaw) {
            session.finish();
            result = session.result();
            finished = true;
            break;
        }
        // Loop pacing only; gameplay time comes exclusively from audio.songTime().
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const double elapsed = appTime() - startedAt;
    const bool ok = finished && result.allPerfect && result.score == 1000000 && result.fullCombo && !fallback;
    log("[autoplay-run] " + std::string(finished ? "finished" : "TIMEOUT") + " in " + std::to_string(elapsed) +
        "s: score=" + std::to_string(result.score) + " acc=" + std::to_string(result.accuracy) +
        " P=" + std::to_string(result.perfect) + " G=" + std::to_string(result.good) + " B=" + std::to_string(result.bad) +
        " M=" + std::to_string(result.miss) + " maxCombo=" + std::to_string(result.maxCombo) + "/" +
        std::to_string(result.totalJudgements) + " AP=" + (result.allPerfect ? "1" : "0") +
        " FC=" + (result.fullCombo ? "1" : "0") + " fallback=" + (fallback ? "1" : "0"));
    log(std::string("[autoplay-run] ") + (ok ? "PASS" : "FAIL") + " (entry notes=" + std::to_string(entryNotes) + ")");
    audio_.stop();
    audio_.shutdown();
    return ok ? 0 : 1;
}

int App::runInteractive() {
    running_ = true;
    clock_ = kClockBase + appTime();
    lastClock_ = clock_;
    pageChangedAt_ = -10.0;

    // Startup notices and CLI imports are issued from frame() after the first
    // ui_.beginFrame() so their toast timers use the UI clock.
    // Initial page: default = Phigros song select; --page overrides.
    const Page initial = pageFromCli();
    if (initial == Page::Play) {
        const LibraryEntry* target = selectedEntry();
        const std::string needle = lowerAscii(!cli_.chart.empty() ? cli_.chart : cli_.song);
        if (!needle.empty()) {
            for (const auto& entry : entries_) {
                if (lowerAscii(entry.meta.title).find(needle) != std::string::npos ||
                    lowerAscii(entry.id).find(needle) != std::string::npos) {
                    target = &entry;
                    break;
                }
            }
        }
        if (target != nullptr) startPlay(*target, false, false, PlayReturn::Library);
    } else if (initial == Page::SongSelect) {
        page_ = Page::SongSelect;
        pageChangedAt_ = -10.0;
        selectFromPlay_ = false;
        enterSongSelect(false, clock_);
    } else {
        goToPage(initial);
    }

    while (running_) {
        const double now = kClockBase + appTime();
        dt_ = std::clamp(now - lastClock_, 0.0, 0.1);
        lastClock_ = now;
        clock_ = now;

        mousePressed_ = false;
        mouseReleased_ = false;
        wheelY_ = 0.0f;
        escapePressed_ = false;
        enterPressed_ = false;

        pumpEvents(now);
        if (!running_) break;
        if (!room_.active() && page_ != Page::Play) consumeDialogResults();
        if (room_.active()) updateRoom(now);
        if (page_ == Page::Play) updatePlay(now, dt_);
        else if (!room_.active() && page_ != Page::SongSelect) pollSearch();

        // --select-flow-test: drive the select -> play -> result -> records ->
        // return-to-select flow without UI input (the Play action's hotspot click
        // and 2 s transition are covered by phigros_select_smoke; here we drive
        // the App-side startPlay / return target / records hooks end to end).
        if (cli_.selectFlowTest) {
            if (selectFlowStage_ == 0 && page_ == Page::SongSelect) {
                if (selectFlowAt_ == 0.0) selectFlowAt_ = now;
                if (now - selectFlowAt_ >= 0.6 && selectScreen_) {
                    const phigros::SongItem* song = selectScreen_->selectedSong();
                    const LibraryEntry* entry = song != nullptr ? findEntry(song->libraryEntryId) : nullptr;
                    if (entry == nullptr) {
                        ++selectFlowFailures_;
                        log("[flow] FAIL: no selected song on the select page");
                        running_ = false;
                    } else {
                        selectFlowSong_ = song->id;
                        log("[flow] select ready: song=" + song->id + " difficulty=" +
                            std::to_string(static_cast<int>(selectScreen_->difficulty())) + " previewEnabled=" +
                            (selectScreen_->previewEnabled() ? "1" : "0") + " previewAudioReady=" +
                            (selectScreen_->previewAudioReady() ? "1" : "0") + " previewPlaying=" +
                            (selectScreen_->previewPlaying() ? "1" : "0") + " previewSong=" +
                            selectScreen_->previewSongId());
                        if (!selectScreen_->previewPlaying()) {
                            log("[flow] WARN: preview audio is not playing before start (device/preview unavailable)");
                        }
                        selectFlowStage_ = 1;
                        selectFlowAt_ = now;
                        startPlay(*entry, false, false, PlayReturn::SongSelect,
                            static_cast<int>(selectScreen_->difficulty()));
                    }
                }
            } else if (selectFlowStage_ == 1 && overlay_ == Overlay::Result && now - selectFlowAt_ > 0.4) {
                const bool autoplay = playAutoplay_;
                const bool previewStopped = selectScreen_ == nullptr || !selectScreen_->previewPlaying();
                const fs::path recFile = paths_.prefDir / "records.json";
                const std::string rec = readTextFile(recFile);
                const bool recHasSong = rec.find("\"" + selectFlowSong_ + "\"") != std::string::npos;
                log("[flow] result: autoplay=" + std::string(autoplay ? "1" : "0") + " score=" +
                    std::to_string(finalResult_.score) + " accuracy=" + std::to_string(finalResult_.accuracy) +
                    " miss=" + std::to_string(finalResult_.miss) + " previewStopped=" +
                    (previewStopped ? "1" : "0") + " records.json=" + (fs::exists(recFile) ? "present" : "absent") +
                    " hasSong=" + (recHasSong ? "1" : "0") + " content=[" + rec.substr(0, 220) + "]");
                if (autoplay && recHasSong) {
                    ++selectFlowFailures_;
                    log("[flow] FAIL: autoplay wrote a record");
                }
                if (!autoplay && !recHasSong) {
                    ++selectFlowFailures_;
                    log("[flow] FAIL: non-autoplay result was not recorded");
                }
                if (!previewStopped) {
                    ++selectFlowFailures_;
                    log("[flow] FAIL: preview audio still playing during play");
                }
                selectFlowStage_ = 2;
                selectFlowAt_ = now;
                exitPlay();
            } else if (selectFlowStage_ == 2 && page_ == Page::SongSelect && now - selectFlowAt_ > 1.2) {
                const phigros::SongItem* song = selectScreen_ ? selectScreen_->selectedSong() : nullptr;
                const std::string backSong = song != nullptr ? song->id : std::string("<none>");
                const int backDiff = selectScreen_ ? static_cast<int>(selectScreen_->difficulty()) : -1;
                const bool previewBack = selectScreen_ != nullptr && selectScreen_->previewPlaying();
                log("[flow] back on select: song=" + backSong + " difficulty=" + std::to_string(backDiff) +
                    " previewEnabled=" + (selectScreen_ && selectScreen_->previewEnabled() ? "1" : "0") +
                    " previewPlaying=" + (previewBack ? "1" : "0") + " previewSong=" +
                    (selectScreen_ ? selectScreen_->previewSongId() : std::string()));
                if (backSong != selectFlowSong_) {
                    ++selectFlowFailures_;
                    log("[flow] FAIL: selection was not preserved on return");
                }
                if (selectScreen_ && selectScreen_->previewEnabled() && !previewBack) {
                    log("[flow] WARN: preview audio not playing after returning to select");
                }
                selectFlowStage_ = 3;
                running_ = false;
            }
        }

        frame(now);

        if (settingsDirty_ && now >= settingsSaveAt_) saveSettingsNow();
    }

    if (settingsDirty_) saveSettingsNow();
    log("[app] interactive loop ended");
    if (cli_.selectFlowTest) {
        log(std::string("[flow] ") + (selectFlowFailures_ == 0 ? "PASS" : "FAIL") + " (" +
            std::to_string(selectFlowFailures_) + " failure(s))");
        return selectFlowFailures_ == 0 ? 0 : 1;
    }
    return 0;
}

int App::run() {
    openLog();
    int code = 0;
    if (cli_.autoplayRun) {
        code = runAutoplayRun();
    } else if (!initWindow()) {
        log("[app] initialization failed");
        code = 1;
    } else {
        if (cli_.localDuoTest) {
            code = testLocalDuo();
            closeLocalDuo();
        } else if (cli_.screenshot) {
            if (!cli_.imports.empty()) importPaths(cli_.imports, true);
            code = runScreenshot();
        } else {
            code = runInteractive();
        }
        if (!screenshotMode_ && page_ == Page::Play) {
            audio_.stop();
            playSession_.reset();
            playChart_.reset();
        }
    }
    shutdown();
    std::fflush(stdout);
    std::fflush(stderr);
    // Fast exit: see the note in shutdown() about Mesa llvmpipe + SDL_DestroyWindow.
    // Logs and settings are flushed above; the OS reclaims the window and process.
    std::_Exit(code);
    return code;
}

} // namespace rb::app
