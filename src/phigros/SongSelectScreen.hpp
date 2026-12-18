#pragma once

// RasterBeat Phigros-style song-select screen (independent module `rb::phigros`).
//
// Full-screen, no sidebar: blurred current-cover background, -15deg skewed
// containers with upright text, left translucent band + song list, right cover
// parallelogram + four linear difficulty icons + credits, top return/sort/
// settings bar and player bar, bottom detail bar (four difficulty cells, score
// / accuracy / NEW) and the start button. Uses only Renderer primitives and
// system fonts; all icons / the light cone are self-drawn. No original-game
// assets are referenced: covers come from the library entries, the avatar is
// passed to init() (use doc/img/icon.png), text uses system Segoe UI / YaHei.
//
// ---------------------------------------------------------------------------
// Integration quick start
// ---------------------------------------------------------------------------
//   #include "phigros/SongSelectScreen.hpp"
//   rb::phigros::SongSelectScreen screen;
//   screen.init(prefDir, "doc/img/icon.png", "CookieTZH"); // prefDir holds records.json
//   screen.setEntries(library.entries());                  // std::vector<rb::LibraryEntry>
//   screen.onEnter(now);                                   // first entry: 1.5s intro + preview
//   // every frame:
//   rb::phigros::Input in;
//   in.mouseX = mouseX; in.mouseY = mouseY;
//   in.mouseDown = mouseDown; in.mousePressed = pressed; in.mouseReleased = released;
//   in.wheelY = -wheelY;        // SDL wheel.y is positive when scrolling up; pass -wheel.y
//   in.escapePressed = escPressed; in.enterPressed = enterPressed;
//   screen.update(now, dt, in, masterVolume);
//   screen.draw(renderer, now, renderer.logicalWidth(), renderer.logicalHeight());
//   if (auto action = screen.takeAction(); action.kind != rb::phigros::Action::Kind::None) { ... }
//   screen.onLeave();              // when leaving the page (stops preview audio)
//
// Actions (poll takeAction() once per frame; returned and cleared):
//   * Back      : return button / Escape. Integrator: switch to the Fluent chart library.
//   * Settings  : settings group in the sort bar. Integrator: switch to Settings.
//   * Play      : emitted ONLY when the 2s skewed black curtain transition has
//                 finished (or immediately when setInstantPlay(true)). Carries
//                 songId / libraryEntryId / libraryIndex / difficulty. Preview
//                 audio is stopped the moment the start button is pressed.
//                 Integrator: look up libraryEntryId (or libraryIndex) in the
//                 library and start play with `difficulty`.
//   Preview audio is also stopped when Settings / Back are triggered and on
//   onLeave().
//
// Selection / difficulty / sorting:
//   * Catalog = all LibraryEntry items in order. Default selection = first song
//     of the catalog; default difficulty = EZ. Changing difficulty / sort never
//     changes the selected song.
//   * setDifficulty(int) / setDifficulty(Difficulty) snap immediately (no fade;
//     use for CLI / automation). Clicking a difficulty cell or icon animates the
//     bottom-bar highlight (0.3s fade-out, then 0.3s fade-in) while list numbers,
//     the selected row's block, the icon row and the score refresh immediately.
//   * setSortMode / cycleSortMode: Default -> Difficulty -> Name; resets the
//     list scroll so the selected row is at the top. Difficulty sorting uses the
//     current difficulty's raw ranking (descending), Name sorts titles ascending.
//   * selectSongByQuery(q): lenient (case-insensitive) exact / prefix / substring
//     match on title, song id, library entry id and artist; returns false when
//     nothing matches. selectSongById(id) matches the song id or library entry id.
//
// Records:
//   * `<prefDir>/records.json` (format in phigros/Records.hpp). Loaded in
//     init(); `reloadRecords()` re-reads it (e.g. after returning from play).
//   * recordResult(songId, difficulty, score, accuracy) writes + saves a real
//     result. `songId` may be SongItem::id (Action::songId), the LibraryEntry id
//     or a title query; it is resolved to the catalog's song id when possible.
//   * seedDemoRecords() installs the demo scores in an in-memory overlay (see
//     Records.hpp); by default it does NOT write records.json, so it never
//     overwrites real user records. Pass persist=true to also persist.
//
// Intro / transition / automation:
//   * onEnter(): the first entry (per screen instance) plays a 1.5s black intro
//     + entrance animation. Later onEnter() calls (returning from play/settings)
//     keep the current selection/difficulty and skip the intro. Preview audio
//     (re)starts on every onEnter().
//   * skipIntro(): jump the intro to its steady state (also before onEnter()).
//     It does NOT skip the 2s start -> Play transition.
//   * setInstantPlay(true): pressing start emits Play immediately (no 2s
//     transition, no curtain) — for automated tests only. Default false.
//   * setPreviewEnabled(false): stop and disable preview audio entirely (no
//     audio device is opened). For screenshots / headless runs. Default true.
//   * The screen owns its own rb::AudioEngine instance for the 15s preview loop
//     (1s fade-in/out at loop boundaries and on first entry). Audio init failure
//     is silent: the UI keeps working without sound. The caller's SDL audio
//     subsystem must be initialised before onEnter() (AudioEngine never calls
//     SDL_Init); if it is not, preview simply stays silent.
//   * Input is ignored while the intro is still covering the screen (first
//     0.9s) and while the start transition runs.
//
// Timing: animations advance from dt accumulated in update() (clamped to
// [0, 0.1]); `now` is accepted for API symmetry and recorded, but the internal
// timeline is independent of it, so virtual clocks are fine.
//
// Threading: all methods are main-thread only.

#include "audio/AudioEngine.hpp"
#include "chart/Library.hpp"
#include "phigros/Catalog.hpp"
#include "phigros/Records.hpp"
#include "render/Renderer.hpp"
#include "render/Texture.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace rb::phigros {

namespace detail {
struct Layout;
}

// Per-frame input snapshot, in logical window pixels (same units as draw()).
struct Input {
    float mouseX = -10000.0f;
    float mouseY = -10000.0f;
    bool mouseDown = false;    // left button currently held
    bool mousePressed = false; // left button went down this frame
    bool mouseReleased = false;// left button went up this frame
    // Wheel delta. POSITIVE scrolls toward later songs (list content moves up).
    // SDL_MOUSEWHEEL::y is positive when scrolling up, so forward `-wheel.y`.
    float wheelY = 0.0f;
    bool escapePressed = false; // same as clicking the back button
    bool enterPressed = false;  // same as clicking start (ignored while a transition runs)
};

// Action emitted by the screen (takeAction() returns and clears it).
struct Action {
    enum class Kind {
        None = 0,
        Back = 1,
        Settings = 2,
        Play = 3,
    };

    Kind kind = Kind::None;
    // Play only:
    std::string songId;         // SongItem::id (the records.json key)
    std::string libraryEntryId; // LibraryEntry::id — look the entry up with this
    int libraryIndex = -1;      // index into entries passed to setEntries()
    Difficulty difficulty = Difficulty::EZ;
    bool playable = true;

    [[nodiscard]] bool valid() const noexcept { return kind != Kind::None; }
};
using SelectAction = Action;

// Interactive regions for the current state, in logical screen coordinates.
// Filled for tests / automation (click the rect centre); the real hit testing
// uses the same layout and slanted shapes, so the centre always works.
struct Hotspots {
    Rect back;
    Rect sortItem;
    Rect settingsItem;
    Rect playerBar;
    Rect circleAvatar;
    Rect start;
    std::array<Rect, kDifficultyCount> difficultyCells{};
    std::array<Rect, kDifficultyCount> difficultyIcons{};
    std::vector<Rect> rows; // one per view row (view order), includes clipped rows
};

class SongSelectScreen {
public:
    SongSelectScreen();
    ~SongSelectScreen();
    SongSelectScreen(const SongSelectScreen&) = delete;
    SongSelectScreen& operator=(const SongSelectScreen&) = delete;

    // ------------------------------------------------------------------ setup
    // prefDir     : directory for records.json (created on save; may be empty to
    //               disable persistence — records stay in memory).
    // avatarPng   : avatar image path, e.g. "doc/img/icon.png"; empty / missing
    //               falls back to a dark disc with the player's initial.
    // playerName  : player bar name; default "CookieTZH".
    // Loads records and the avatar if a Renderer/GL context is available — the
    // avatar is actually loaded lazily on first draw, so init() is safe before
    // the first frame. Never throws; returns false only when prefDir is
    // non-empty and records.json exists but is corrupt (the screen still works
    // with empty records).
    bool init(const std::filesystem::path& prefDir, const std::filesystem::path& avatarPng = {},
        const std::string& playerName = "CookieTZH");

    // Releases preview audio + textures. Safe to call multiple times; called by
    // the destructor. Does not touch records.json.
    void shutdown();

    // Replaces the song catalog (e.g. after a library rescan / import). Keeps
    // the current song selected when its id still exists, otherwise selects the
    // first song. Re-loads cover textures as needed and refreshes the preview.
    void setEntries(const std::vector<LibraryEntry>& entries);

    // Re-reads `<prefDir>/records.json` (the demo overlay, if any, is kept).
    void reloadRecords();

    // ------------------------------------------------------------- lifecycle
    // Enter the page at internal time `now` (or the current timeline): starts
    // the first-entry intro, starts preview audio. Resets pending actions and
    // any in-flight start transition.
    void onEnter(double now = 0.0);
    // Leave the page: stops preview audio immediately, cancels an in-flight
    // transition / pending action. Selection, difficulty, sort and scroll are
    // kept for the next onEnter().
    void onLeave();

    // Advance the screen by dt seconds and process input. masterVolume (0..1)
    // multiplies the preview audio volume. `now` is recorded for diagnostics;
    // animation uses the internal dt-driven timeline.
    void update(double now, double dt, const Input& input, float masterVolume = 1.0f);

    // Draw the whole screen in logical coordinates w x h (call between
    // beginFrame() and endFrame()). Also stores w/h as the viewport used by
    // update()/hit testing.
    void draw(Renderer& renderer, double now, float w, float h);

    // Returns and clears the pending action.
    Action takeAction();

    // --------------------------------------------------------- programmatic API
    // Select a song by lenient query (title / id / library id / artist; exact,
    // prefix, then substring; case-insensitive ASCII). Scrolls the row into
    // view. Returns false and changes nothing when there is no match.
    bool selectSongByQuery(const std::string& query);
    // Select by exact SongItem::id or LibraryEntry::id. Returns false if absent.
    bool selectSongById(const std::string& songId);
    // Select by canonical (catalog) index, 0-based; clamps out-of-range.
    void selectIndex(int canonicalIndex);

    // Difficulty 0..3 (EZ/HD/IN/AT), clamped. Snaps the highlight (no fade) so
    // CLI / screenshot setup is deterministic; user clicks animate.
    void setDifficulty(int difficulty);
    void setDifficulty(Difficulty difficulty);

    void setSortMode(SortMode mode);
    void cycleSortMode();
    SortMode sortMode() const noexcept { return sortMode_; }
    void setPreviewEnabled(bool enabled);
    bool previewEnabled() const noexcept { return previewEnabled_; }
    // Jump the intro to steady state. Does not affect the start transition.
    void skipIntro();
    // Automation: emit Play immediately on start instead of the 2s transition.
    void setInstantPlay(bool instant) noexcept { instantPlay_ = instant; }
    bool instantPlay() const noexcept { return instantPlay_; }

    void setPlayerName(const std::string& name);
    const std::string& playerName() const noexcept { return playerName_; }
    // rks tag text; empty => "NULL" (the default).
    void setRks(const std::string& rks);
    const std::string& rks() const noexcept { return rks_; }
    void setPlayerBarExpanded(bool expanded);
    void togglePlayerBar();
    bool playerBarExpanded() const noexcept { return playerExpanded_; }

    // Records: writes + saves a real result. `songIdOrQuery` may be
    // SongItem::id, a LibraryEntry id or a title query (resolved to the catalog
    // id when possible). Returns the save result (in-memory is always updated).
    bool recordResult(const std::string& songIdOrQuery, Difficulty difficulty, int score, double accuracy);
    bool recordResult(const std::string& songIdOrQuery, int difficulty, int score, double accuracy);
    // Demo scores in the in-memory overlay. persist=false (default) never
    // touches records.json. Returns true (or save()'s result when persist).
    bool seedDemoRecords(bool persist = false);

    // ---------------------------------------------------------------- queries
    const Catalog& catalog() const noexcept { return catalog_; }
    const Records& records() const noexcept { return records_; }
    Records& records() noexcept { return records_; }
    Difficulty difficulty() const noexcept { return difficulty_; }
    int selectedIndex() const noexcept { return selected_; } // canonical index, -1 when empty
    int selectedViewIndex() const noexcept;                  // index in the current view order
    const SongItem* selectedSong() const noexcept;
    int songCount() const noexcept { return catalog_.size(); }
    bool introActive() const noexcept { return introActive_; }
    bool startTransitionActive() const noexcept { return transitionActive_; }
    // 0..1 while the start transition runs; 1 while the play curtain holds.
    double startTransitionProgress() const noexcept;
    // Preview audio: ready = device initialised; playing = actually playing.
    bool previewAudioReady() const noexcept { return audioReady_; }
    bool previewPlaying() const noexcept;
    double previewPosition() const noexcept;    // current audio clock (seconds)
    double previewLoopLength() const noexcept { return previewLoopLength_; }
    double previewLoopStart() const noexcept { return previewLoopStart_; }
    // Last preview fade gain actually applied (0..1 before masterVolume/gain).
    float previewFadeGain() const noexcept { return previewFade_; }
    // Last audio volume written to the engine (masterVolume * gain * fade).
    float previewVolume() const noexcept { return previewVolume_; }
    const std::string& previewSongId() const noexcept { return previewSongId_; }
    // Viewport used for hit testing (updated by draw() / setViewport()).
    void setViewport(float w, float h);
    // Current interactive regions for the current state / viewport.
    Hotspots hotspotsFor(float w, float h) const;

private:
    // ---- layout / view helpers ---------------------------------------------
    detail::Layout buildLayoutFor(float w, float h) const;
    void recomputeOrder();
    void clampScroll();
    void scrollSelectedToTop();
    int maxScrollPx() const;
    float fallbackNameWidth() const;
    void selectSongInternal(int canonicalIndex, bool ensureVisible);

    // ---- difficulty / play --------------------------------------------------
    void changeDifficulty(Difficulty difficulty, bool animate);
    void startPlayPressed();
    void togglePlayerBarInternal();
    void emitAction(Action::Kind kind);
    [[nodiscard]] std::string resolveSongId(const std::string& songIdOrQuery) const;

    // ---- preview audio ------------------------------------------------------
    bool ensureAudio();
    bool beginPreview(bool reload);
    void stopPreview();
    void updatePreview();
    void applyPreviewVolume();

    // ---- textures / background ---------------------------------------------
    struct CoverSlot {
        Texture cover;
        Texture blur;
        bool coverTried = false;
        bool blurTried = false;
    };
    CoverSlot& coverSlot(const SongItem& song);
    void syncSelectionVisuals(bool animate);
    void ensureAvatar(Renderer& renderer);
    void ensureBlur(const std::string& key);

    // ---- state: config ------------------------------------------------------
    bool initialized_ = false;
    std::filesystem::path prefDir_;
    std::filesystem::path avatarPath_;
    std::string playerName_ = "CookieTZH";
    std::string rks_ = "NULL";
    std::string recordsLoadError_;

    // ---- state: catalog / selection ----------------------------------------
    Catalog catalog_;
    Records records_;
    int selected_ = -1; // canonical index, -1 until the catalog has songs
    Difficulty difficulty_ = Difficulty::EZ;
    SortMode sortMode_ = SortMode::Default;
    std::vector<int> viewOrder_;
    float scroll_ = 0.0f;

    // ---- state: player bar / difficulty highlight animation ----------------
    bool playerExpanded_ = true;
    float playerT_ = 1.0f;
    float playerNameW_ = 0.0f; // measured in draw(); fallback estimate before that
    bool diffAnimActive_ = false;
    float diffAnimStart_ = 0.0f;
    Difficulty diffAnimFrom_ = Difficulty::EZ;
    Difficulty diffAnimTo_ = Difficulty::EZ;

    // ---- state: timeline / page --------------------------------------------
    float time_ = 0.0f;
    float lastNow_ = 0.0f;
    bool entered_ = false;
    bool introPlayed_ = false;
    bool introActive_ = false;
    float introStart_ = 0.0f;
    bool previewEnabled_ = true;
    bool instantPlay_ = false;
    float viewportW_ = 1440.0f;
    float viewportH_ = 780.0f;
    float masterVolume_ = 1.0f;

    // ---- state: start transition / actions ---------------------------------
    bool transitionActive_ = false;
    bool playEmitted_ = false;
    float transitionStart_ = 0.0f;
    Action pending_;

    // ---- state: preview audio ----------------------------------------------
    AudioEngine audio_;
    int audioInitAttempts_ = 0;
    bool audioReady_ = false;
    bool previewActive_ = false;
    bool previewLoaded_ = false;
    std::string previewSongId_;
    double previewLoopStart_ = 0.0;
    double previewLoopLength_ = 0.0;
    double previewLoopBase_ = 0.0;
    float previewFade_ = 0.0f;
    float previewVolume_ = 0.0f;

    // ---- state: textures / background --------------------------------------
    Renderer* renderer_ = nullptr; // last renderer seen by draw(); needed for lazy texture loads
    bool visualDirty_ = true;      // selection changed before a renderer was available
    std::unordered_map<std::string, CoverSlot> covers_;
    Texture avatarTex_;
    bool avatarTried_ = false;
    std::string coverKey_;   // currently displayed cover (valid texture key) or empty
    std::string bgKey_;      // current background key or empty
    std::string bgFromKey_;  // outgoing background key during a crossfade
    bool bgFadeActive_ = false;
    float bgFadeStart_ = 0.0f;

    // ---- state: input -------------------------------------------------------
    float mouseX_ = -10000.0f;
    float mouseY_ = -10000.0f;
    bool mouseDown_ = false;
    int hoverControl_ = 0; // detail::Control as int (0 = None)
    int hoverIndex_ = -1;
    int pressControl_ = 0; // control pressed (visual feedback / row click)
    int pressIndex_ = -1;
    bool dragActive_ = false;
    bool dragMoved_ = false;
    float dragStartX_ = 0.0f;
    float dragStartY_ = 0.0f;
    float dragStartScroll_ = 0.0f;
    int pressedRow_ = -1; // view row under the initial press (for click selection)
};

} // namespace rb::phigros
