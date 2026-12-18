#pragma once

// RasterBeat application: window + Fluent 3 UI pages (library / settings /
// about / play), the play session driven by the audio master clock, community
// chart import and the headless screenshot / autoplay-run verification modes.

#include "app/Settings.hpp"
#include "audio/AudioEngine.hpp"
#include "chart/Library.hpp"
#include "game/GameSession.hpp"
#include "platform/PlatformWin.hpp"
#include "render/Renderer.hpp"
#include "respack/ResourcePack.hpp"
#include "ui/Theme.hpp"
#include "ui/Ui.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace rb::app {

struct CliOptions {
    bool help = false;
    bool version = false;

    // Screenshot mode: render one deterministic frame sequence and exit.
    bool screenshot = false;
    std::string screenshotPath;

    std::string page = "library";  // library | settings | about | game
    std::string chart;             // substring to pick the chart (title or id)
    double at = 17.1;              // song time for game screenshots
    bool atGiven = false;
    std::string overlay = "none";  // none | pause | result
    std::string theme;             // dark | light (overrides settings, not saved)
    bool autoplay = false;
    bool autoplayGiven = false;
    int width = 1280;
    int height = 800;

    std::string logPath;
    std::vector<std::string> imports;  // --import <path> (repeatable)
    std::string userDir;               // --user-dir <dir> (test isolation)
    std::string pack;                  // --pack <id> (resource pack override for this run, not saved)
    bool autoplayRun = false;          // full autoplay playthrough, then exit
    double autoplayRunLimit = 90.0;    // safety timeout in seconds
};

struct AppOptions {
    CliOptions cli;
    std::filesystem::path exeDir;     // directory that contains rasterbeat.exe
    std::filesystem::path sourceDir;  // repository root, compiled-in fallback
};

enum class Page { Library, Settings, About, Play };
enum class Overlay { None, Pause, Result };

// Entry point: initializes SDL, runs the requested mode, tears everything down.
// Returns the process exit code (0 = success).
int runApp(const AppOptions& options);

// Human-readable usage text for --help.
std::string usageText();

class App {
public:
    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();

private:
    // ---- lifecycle / infrastructure ----------------------------------------
    bool openLog();
    void log(const std::string& line);
    bool initAudio();
    bool initWindow();
    bool initLibrary();
    void shutdown();
    void applySettings(bool rebuildTheme);
    void applyWindowChrome();
    void saveSettingsNow();
    void markSettingsDirty(double now);
    void resetSettingsToDefaults();

    // ---- modes -------------------------------------------------------------
    int runScreenshot();
    int runAutoplayRun();
    int runInteractive();
    void frame(double now);
    void pumpEvents(double now);
    void handleEvent(const SDL_Event& event, double now);
    void consumeDialogResults();
    static void SDLCALL dialogCallback(void* userdata, const char* const* filelist, int filter);
    void onDialogResult(const char* const* filelist, int filter);

    // ---- actions -----------------------------------------------------------
    void goToPage(Page page);
    void rescanLibrary(bool announce);
    void importPaths(const std::vector<std::string>& paths, bool announce = true);
    void openPackageDialog();
    void openFolderDialog();
    void selectEntry(const std::string& id, bool animate);
    void importDemoCheck();

    // ---- resource packs (optional community note/hit-fx skins) -------------
    void refreshPacks(bool announce);
    void selectPack(const std::string& id);
    const respack::ResourcePack* activePack() const;
    Texture* packTexture(const respack::ResourcePack& pack, const char* key);
    std::string packDisplayName() const;

    // ---- play session ------------------------------------------------------
    bool startPlay(const LibraryEntry& entry, bool forceAutoplay, bool forScreenshot);
    void pausePlay();
    void resumePlay();
    void restartPlay();
    void exitPlay();
    void finishPlay();
    void releaseGameInputs(double chartTime);
    void sendKeyInput(int slot, bool down);
    void sendPointerInput(int slot, bool down, double xNorm, bool pointer);
    void updatePlay(double now, double dt);
    double chartTimeFromRaw(double raw) const;
    Rect stageRect() const;
    Rect pauseButtonRect() const;

    // ---- queries -----------------------------------------------------------
    const LibraryEntry* selectedEntry() const;
    const LibraryEntry* findEntry(const std::string& id) const;
    std::string startDisabledReason(const LibraryEntry& entry) const;
    Color entryAccent(const LibraryEntry& entry) const;
    Texture* texture(const std::filesystem::path& path, bool blur = false);
    Texture* entryCover(const LibraryEntry& entry, bool blur = false);

    // ---- drawing -----------------------------------------------------------
    void drawSidebar(double now);
    void drawLibraryPage(double now, const Rect& content);
    void drawSettingsPage(double now, const Rect& content);
    void drawAboutPage(double now, const Rect& content);
    void drawPlay(double now);
    void drawStage(double now);
    void drawHud(double now);
    void drawPauseDialog(double now);
    void drawResultDialog(double now);
    void drawToast(const std::string& message, ui::ToastKind kind, double duration = 2.6);

    // ---- state: options / paths -------------------------------------------
    CliOptions cli_;
    std::filesystem::path exeDir_;
    std::filesystem::path sourceDir_;
    AppPaths paths_;
    std::ofstream log_;
    bool consoleLog_ = false;
    bool logOpen_ = false;

    // ---- state: window / renderer / ui ------------------------------------
    platform::AppWindow window_{};
    Renderer renderer_;
    ui::UiContext ui_{renderer_};
    ui::Theme theme_{};
    ui::Theme gameTheme_{};  // dark palette used on the play page regardless of the app theme
    ui::UiInput uiInput_{};
    double clock_ = 0.0;       // drives UI + app animations (real time, or virtual in screenshot mode)
    double lastClock_ = 0.0;
    double dt_ = 0.0;
    float winW_ = 1280.0f;
    float winH_ = 800.0f;
    bool running_ = true;
    bool screenshotMode_ = false;
    bool screenshotFailed_ = false;
    bool hiddenWindow_ = false;
    double virtualClock_ = 0.0;
    bool themeOverride_ = false;
    double pageChangedAt_ = -10.0;
    double selectionChangedAt_ = -10.0;
    double savedAt_ = -10.0;
    std::string savedMessage_;

    // ---- state: settings / audio / library ---------------------------------
    Settings settings_{};
    bool settingsDirty_ = false;
    double settingsSaveAt_ = 0.0;
    bool settingsLoadFailed_ = false;
    std::string settingsLoadError_;

    AudioEngine audio_{};
    bool audioReady_ = false;
    std::string audioError_;
    bool audioErrorAnnounced_ = false;
    bool startupNoticesDone_ = false;

    std::unique_ptr<ChartLibrary> library_;
    std::vector<LibraryEntry> entries_;
    std::vector<LibraryScanIssue> scanIssues_;
    std::string selectedId_;
    int selectedIndex_ = 0;
    std::string libraryMessage_;

    std::vector<respack::ResourcePack> packs_;  // scanned from assets/presets + <pref>/respacks
    std::string activePackId_;                  // "" = built-in Fluent drawing
    std::string packNotice_;                    // one-shot warning when a saved/CLI pack is missing

    // ---- state: input ------------------------------------------------------
    float mouseX_ = -100.0f;
    float mouseY_ = -100.0f;
    bool mouseDown_ = false;
    bool mousePressed_ = false;
    bool mouseReleased_ = false;
    float wheelY_ = 0.0f;
    bool escapePressed_ = false;
    bool enterPressed_ = false;
    bool keyRepeatGuard_ = false;

    std::mutex dialogMutex_;
    std::vector<std::string> dialogPaths_;
    bool dialogDone_ = false;
    bool dialogWasFolder_ = false;

    // ---- state: play -------------------------------------------------------
    Page page_ = Page::Library;
    Overlay overlay_ = Overlay::None;

    std::optional<Chart> playChart_;
    std::unique_ptr<GameSession> playSession_;
    std::string playEntryId_;
    std::string playTitle_;
    std::string playArtist_;
    std::string playIllustrator_;
    std::string playCharter_;
    std::string playLevel_;
    std::string playFormat_;
    std::filesystem::path playCoverPath_;
    std::filesystem::path playAudioPath_;
    Color playAccent_{0.38f, 0.80f, 1.0f, 1.0f};
    bool playAutoplay_ = false;
    bool playPaused_ = false;
    bool playResult_ = false;
    bool playUsingFallback_ = false;
    double playAudioDuration_ = 0.0;
    double playContentEnd_ = 0.0;
    double playOffsetSec_ = 0.0;
    double playRawTime_ = 0.0;      // last raw audio-clock time (chart-time conversion applied where noted)
    double playVisualTime_ = 0.0;   // display only: raw anchored + short QPC/steady interpolation
    double playLastRaw_ = 0.0;      // visual interpolation anchor (not used for judgement)
    double playLastRawClock_ = 0.0; // visual interpolation anchor (not used for judgement)
    double playResultAtRaw_ = 0.0;  // raw audio time at which the result overlay is triggered
    double playedStartClock_ = 0.0;
    bool playPointerActive_ = false;
    bool playShieldPointer_ = true;
    std::array<bool, 5> gameKeySent_{false, false, false, false, false};
    std::unordered_map<int, std::pair<int, double>> touchActive_; // fingerId -> (slot, xNorm)
    double ignoreMouseUntil_ = 0.0;
    double touchIgnoreUntil_ = 0.0;

    PlayResult finalResult_{};
    double comboPopAt_ = -10.0;
    int lastComboShown_ = 0;
    double displayedScore_ = 0.0;
    double displayedAccuracy_ = 0.0;
    bool scoreSnap_ = false;

    // ---- state: textures ---------------------------------------------------
    std::unordered_map<std::string, Texture> textures_;
    bool texturesDirty_ = false;  // clear the texture cache at the next frame boundary
    std::string lastAutoplaySummary_;
};

} // namespace rb::app
