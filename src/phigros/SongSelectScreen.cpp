#include "phigros/SongSelectScreen.hpp"

#include "phigros/Detail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rb::phigros {
namespace {

std::string utf8Path(const std::filesystem::path& path) {
    if (path.empty()) return {};
    const std::u8string u8 = path.u8string();
    return std::string(u8.begin(), u8.end());
}

std::string actionSongId(const SongItem* song) {
    return song ? song->id : std::string();
}

} // namespace

SongSelectScreen::SongSelectScreen() = default;

SongSelectScreen::~SongSelectScreen() {
    shutdown();
}

// ===========================================================================
// Setup / lifecycle
// ===========================================================================

bool SongSelectScreen::init(const std::filesystem::path& prefDir, const std::filesystem::path& avatarPng,
    const std::string& playerName) {
    prefDir_ = prefDir;
    avatarPath_ = avatarPng;
    playerName_ = playerName.empty() ? std::string("CookieTZH") : playerName;
    rks_ = "NULL";
    playerExpanded_ = true;
    playerT_ = 1.0f;
    playerNameW_ = 0.0f;

    recordsLoadError_.clear();
    if (!prefDir_.empty()) {
        records_ = Records::load(prefDir_, &recordsLoadError_);
    } else {
        records_ = Records();
    }

    // Keep the catalog selection consistent (init() may be called before or
    // after setEntries()).
    if (catalog_.empty()) {
        selected_ = -1;
        viewOrder_.clear();
    } else {
        recomputeOrder();
        if (selected_ < 0 || selected_ >= catalog_.size()) {
            selected_ = viewOrder_.empty() ? 0 : viewOrder_.front();
        }
    }
    initialized_ = true;
    return recordsLoadError_.empty();
}

void SongSelectScreen::shutdown() {
    stopPreview();
    audio_.shutdown();
    audioReady_ = false;
    audioInitAttempts_ = 0;
    entered_ = false;
    transitionActive_ = false;
    playEmitted_ = false;
    dragActive_ = false;
    covers_.clear();
    avatarTex_.reset();
    avatarTried_ = false;
    coverKey_.clear();
    bgKey_.clear();
    bgFromKey_.clear();
    bgFadeActive_ = false;
    renderer_ = nullptr;
}

void SongSelectScreen::setEntries(const std::vector<LibraryEntry>& entries) {
    const std::string previousId = (selected_ >= 0 && selected_ < catalog_.size()) ? catalog_.songs()[static_cast<std::size_t>(selected_)].id : std::string();

    catalog_.setEntries(entries);
    // Drop cached textures of songs that no longer exist so renamed/replaced
    // packages do not show stale art.
    {
        std::unordered_map<std::string, CoverSlot> kept;
        for (const SongItem& song : catalog_.songs()) {
            const std::string key = utf8Path(song.coverPath);
            if (key.empty()) continue;
            auto it = covers_.find(key);
            if (it != covers_.end()) kept.emplace(key, std::move(it->second));
        }
        covers_ = std::move(kept);
        const bool coverStillPresent = !coverKey_.empty() && covers_.count(coverKey_) != 0;
        if (!coverStillPresent) {
            coverKey_.clear();
            bgKey_.clear();
            bgFromKey_.clear();
            bgFadeActive_ = false;
        }
    }

    if (catalog_.empty()) {
        selected_ = -1;
        viewOrder_.clear();
        scroll_ = 0.0f;
        stopPreview();
        return;
    }

    recomputeOrder();
    int index = previousId.empty() ? -1 : catalog_.indexOfSong(previousId);
    if (index < 0) index = viewOrder_.empty() ? 0 : viewOrder_.front();
    selected_ = index;
    // A package ships one real difficulty: when the new selection does not
    // carry the current difficulty, follow the song's own real difficulty.
    if (const SongItem* song = selectedSong(); song != nullptr && !song->hasDifficulty(difficulty_)) {
        difficulty_ = song->defaultDifficulty();
        diffAnimActive_ = false;
        if (sortMode_ == SortMode::Difficulty) recomputeOrder();
    }
    clampScroll();

    visualDirty_ = true;
    if (renderer_ != nullptr) syncSelectionVisuals(false);
    if (entered_ && previewEnabled_) {
        beginPreview(true);
    }
}

void SongSelectScreen::reloadRecords() {
    if (prefDir_.empty()) return;
    const auto overlay = records_.demoOverlay();
    std::string error;
    Records loaded = Records::load(prefDir_, &error);
    records_ = std::move(loaded);
    records_.setDemoOverlay(overlay);
    recordsLoadError_ = error;
}

void SongSelectScreen::onEnter(double now) {
    lastNow_ = static_cast<float>(now);
    entered_ = true;
    pending_ = Action{};
    transitionActive_ = false;
    playEmitted_ = false;
    dragActive_ = false;
    dragMoved_ = false;
    pressedRow_ = -1;
    pressControl_ = 0;
    pressIndex_ = -1;
    hoverControl_ = 0;
    hoverIndex_ = -1;
    mouseDown_ = false;

    if (!introPlayed_) {
        introPlayed_ = true;
        introActive_ = true;
        introStart_ = time_;
    } else {
        introActive_ = false;
    }

    if (catalog_.empty()) {
        stopPreview();
        return;
    }
    recomputeOrder();
    if (selected_ < 0 || selected_ >= catalog_.size()) {
        selected_ = viewOrder_.empty() ? -1 : viewOrder_.front();
    }
    clampScroll();
    visualDirty_ = true;
    if (renderer_ != nullptr) syncSelectionVisuals(false);
    if (previewEnabled_) {
        beginPreview(true);
    } else {
        stopPreview();
    }
}

void SongSelectScreen::onLeave() {
    entered_ = false;
    transitionActive_ = false;
    playEmitted_ = false;
    pending_ = Action{};
    dragActive_ = false;
    dragMoved_ = false;
    pressedRow_ = -1;
    pressControl_ = 0;
    pressIndex_ = -1;
    hoverControl_ = 0;
    hoverIndex_ = -1;
    mouseDown_ = false;
    stopPreview();
}

// ===========================================================================
// Preview audio (15s loop, 1s fade in/out, masterVolume-scaled)
// ===========================================================================

bool SongSelectScreen::ensureAudio() {
    if (audio_.initialized()) {
        audioReady_ = true;
        return true;
    }
    if (audioInitAttempts_ >= 6) {
        audioReady_ = false;
        return false;
    }
    ++audioInitAttempts_;
    if (audio_.init()) {
        audioReady_ = true;
        return true;
    }
    audioReady_ = false;
    return false;
}

bool SongSelectScreen::beginPreview(bool reload) {
    if (!entered_ || !previewEnabled_) return false;
    const SongItem* song = selectedSong();
    if (!song) {
        stopPreview();
        return false;
    }
    if (song->audioPath.empty()) {
        stopPreview();
        return false;
    }
    if (reload && previewLoaded_ && previewSongId_ == song->id && audio_.isPlaying()) {
        return true;
    }
    if (!ensureAudio()) {
        previewActive_ = false;
        previewLoaded_ = false;
        return false;
    }
    const std::string audioPath = utf8Path(song->audioPath);
    if (audioPath.empty()) {
        stopPreview();
        return false;
    }

    audio_.stop();
    previewActive_ = false;
    previewLoaded_ = false;
    previewSongId_.clear();
    previewFade_ = 0.0f;
    previewVolume_ = 0.0f;

    if (!audio_.load(audioPath, 0.0)) return false;
    if (audio_.usingFallback()) { // missing / undecodable file: silent skip
        audio_.stop();
        return false;
    }
    const double duration = audio_.duration();
    if (!(duration > 0.15)) {
        audio_.stop();
        return false;
    }

    // Slice start clamped into the audio; loop length capped at 15s. If the
    // remaining audio (or the whole audio) is shorter than the 15s loop, the
    // loop length shrinks to the available duration; a start point that lands
    // inside the last ~1.5s restarts the preview from 0 instead. See
    // detail::computePreviewWindow().
    const detail::PreviewWindow window = detail::computePreviewWindow(duration, song->sliceAudioStart);
    if (!window.valid) {
        audio_.stop();
        return false;
    }

    previewLoopStart_ = window.start;
    previewLoopLength_ = window.loopLength;
    previewLoopBase_ = window.start;
    previewSongId_ = song->id;
    if (!audio_.startAt(window.start)) {
        audio_.stop();
        previewSongId_.clear();
        return false;
    }
    audio_.setVolume(0.0f);
    previewLoaded_ = true;
    previewActive_ = true;
    previewFade_ = 0.0f;
    return true;
}

void SongSelectScreen::stopPreview() {
    if (audio_.isPlaying()) audio_.stop();
    audio_.setVolume(0.0f);
    previewActive_ = false;
    previewLoaded_ = false;
    previewSongId_.clear();
    previewFade_ = 0.0f;
    previewVolume_ = 0.0f;
}

void SongSelectScreen::applyPreviewVolume() {
    previewVolume_ = detail::clamp01(masterVolume_ * detail::kPreviewGain * previewFade_);
    if (audio_.initialized()) audio_.setVolume(previewVolume_);
}

void SongSelectScreen::updatePreview() {
    if (!previewEnabled_ || !entered_ || !previewActive_ || !previewLoaded_) {
        if (audio_.isPlaying()) audio_.stop();
        previewVolume_ = 0.0f;
        return;
    }
    if (transitionActive_ || playEmitted_) {
        stopPreview();
        return;
    }
    if (!audio_.isPlaying()) {
        // The engine is not advancing (e.g. it stopped unexpectedly): restart
        // the loop from the slice start.
        if (!audio_.startAt(previewLoopStart_)) {
            previewActive_ = false;
            previewVolume_ = 0.0f;
            return;
        }
        previewLoopBase_ = previewLoopStart_;
    }

    const double now = audio_.songTime();
    double local = now - previewLoopBase_;
    if (local < 0.0) local = 0.0;
    if (local >= previewLoopLength_) {
        // Loop boundary: fade-out finished, jump back to the slice start and
        // fade in again (song time is the loop base, so local restarts at 0).
        if (!audio_.startAt(previewLoopStart_)) {
            previewActive_ = false;
            previewVolume_ = 0.0f;
            return;
        }
        previewLoopBase_ = previewLoopStart_;
        local = 0.0;
    }

    const float fadeIn = detail::clamp01(static_cast<float>(local / detail::kPreviewFadeSeconds));
    const float fadeOut = detail::clamp01(
        static_cast<float>((previewLoopLength_ - local) / detail::kPreviewFadeSeconds));
    previewFade_ = detail::smoothstep01(fadeIn) * detail::smoothstep01(fadeOut);
    applyPreviewVolume();
}

bool SongSelectScreen::previewPlaying() const noexcept {
    return previewActive_ && audio_.isPlaying();
}

double SongSelectScreen::previewPosition() const noexcept {
    if (!audio_.initialized() || !audio_.loaded()) return 0.0;
    return audio_.songTime();
}

// ===========================================================================
// Selection / sorting / difficulty
// ===========================================================================

void SongSelectScreen::recomputeOrder() {
    viewOrder_ = catalog_.order(sortMode_, difficulty_);
}

int SongSelectScreen::maxScrollPx() const {
    return static_cast<int>(std::lround(detail::maxScrollFor(catalog_.size(), viewportH_)));
}

void SongSelectScreen::clampScroll() {
    const float maxScroll = detail::maxScrollFor(catalog_.size(), viewportH_);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll);
}

void SongSelectScreen::scrollSelectedToTop() {
    const int view = selectedViewIndex();
    if (view < 0) {
        scroll_ = 0.0f;
        return;
    }
    scroll_ = std::clamp(static_cast<float>(view) * detail::kRowSpacing, 0.0f,
        detail::maxScrollFor(catalog_.size(), viewportH_));
}

int SongSelectScreen::selectedViewIndex() const noexcept {
    for (std::size_t i = 0; i < viewOrder_.size(); ++i) {
        if (viewOrder_[i] == selected_) return static_cast<int>(i);
    }
    return -1;
}

const SongItem* SongSelectScreen::selectedSong() const noexcept {
    if (selected_ < 0 || selected_ >= catalog_.size()) return nullptr;
    return &catalog_.songs()[static_cast<std::size_t>(selected_)];
}

void SongSelectScreen::selectSongInternal(int canonicalIndex, bool ensureVisible) {
    if (canonicalIndex < 0 || canonicalIndex >= catalog_.size()) return;
    if (canonicalIndex == selected_) {
        if (ensureVisible) scrollSelectedToTop();
        return;
    }
    selected_ = canonicalIndex;
    // Follow the newly selected song's real difficulty when the current one is
    // not available on it (e.g. selecting an AT-only song while IN was selected).
    if (const SongItem* song = selectedSong(); song != nullptr && !song->hasDifficulty(difficulty_)) {
        difficulty_ = song->defaultDifficulty();
        diffAnimActive_ = false;
        if (sortMode_ == SortMode::Difficulty) recomputeOrder();
    }
    if (ensureVisible) {
        scrollSelectedToTop();
    } else {
        clampScroll();
    }
    syncSelectionVisuals(true);
    if (entered_ && previewEnabled_) beginPreview(true);
    pressedRow_ = -1;
    dragActive_ = false;
    dragMoved_ = false;
}

bool SongSelectScreen::selectSongByQuery(const std::string& query) {
    const int index = catalog_.findByQuery(query);
    if (index < 0) return false;
    selectSongInternal(index, true);
    return true;
}

bool SongSelectScreen::selectSongById(const std::string& songId) {
    int index = catalog_.indexOfSong(songId);
    if (index < 0) {
        for (std::size_t i = 0; i < catalog_.songs().size(); ++i) {
            if (catalog_.songs()[i].libraryEntryId == songId) {
                index = static_cast<int>(i);
                break;
            }
        }
    }
    if (index < 0) return false;
    selectSongInternal(index, true);
    return true;
}

void SongSelectScreen::selectIndex(int canonicalIndex) {
    if (catalog_.empty()) return;
    selectSongInternal(std::clamp(canonicalIndex, 0, catalog_.size() - 1), true);
}

void SongSelectScreen::changeDifficulty(Difficulty difficulty, bool animate) {
    if (catalog_.empty()) {
        difficulty_ = difficulty;
        diffAnimActive_ = false;
        return;
    }
    // Only the selected song's real difficulty is selectable; any other target
    // falls back to that song's own real difficulty.
    if (const SongItem* song = selectedSong(); song != nullptr && !song->hasDifficulty(difficulty)) {
        difficulty = song->defaultDifficulty();
    }
    if (difficulty == difficulty_) return;
    const Difficulty old = difficulty_;
    difficulty_ = difficulty;
    if (sortMode_ == SortMode::Difficulty) {
        recomputeOrder();
        scrollSelectedToTop();
    }
    if (animate) {
        diffAnimActive_ = true;
        diffAnimFrom_ = old;
        diffAnimTo_ = difficulty;
        diffAnimStart_ = time_;
    } else {
        diffAnimActive_ = false;
    }
}

void SongSelectScreen::setDifficulty(int difficulty) {
    changeDifficulty(difficultyFromIndex(std::clamp(difficulty, 0, kDifficultyCount - 1)), false);
}

void SongSelectScreen::setDifficulty(Difficulty difficulty) {
    changeDifficulty(difficulty, false);
}

void SongSelectScreen::setSortMode(SortMode mode) {
    if (sortMode_ == mode) {
        scrollSelectedToTop();
        return;
    }
    sortMode_ = mode;
    recomputeOrder();
    scrollSelectedToTop(); // spec: after re-sorting, the selected row returns to the top
    dragActive_ = false;
    pressedRow_ = -1;
}

void SongSelectScreen::cycleSortMode() {
    setSortMode(nextSortMode(sortMode_));
}

void SongSelectScreen::setPreviewEnabled(bool enabled) {
    if (previewEnabled_ == enabled) return;
    previewEnabled_ = enabled;
    if (!enabled) {
        stopPreview();
        return;
    }
    if (entered_) beginPreview(true);
}

void SongSelectScreen::skipIntro() {
    introPlayed_ = true;
    introActive_ = false;
}

void SongSelectScreen::setPlayerName(const std::string& name) {
    const std::string next = name.empty() ? std::string("CookieTZH") : name;
    if (next == playerName_) return;
    playerName_ = next;
    playerNameW_ = 0.0f; // re-measured on the next draw
}

void SongSelectScreen::setRks(const std::string& rks) {
    rks_ = rks.empty() ? std::string("NULL") : rks;
}

void SongSelectScreen::setPlayerBarExpanded(bool expanded) {
    playerExpanded_ = expanded;
}

void SongSelectScreen::togglePlayerBar() {
    togglePlayerBarInternal();
}

void SongSelectScreen::togglePlayerBarInternal() {
    playerExpanded_ = !playerExpanded_;
}

void SongSelectScreen::setViewport(float w, float h) {
    viewportW_ = std::max(320.0f, w);
    viewportH_ = std::max(240.0f, h);
    clampScroll();
}

// ===========================================================================
// Records
// ===========================================================================

std::string SongSelectScreen::resolveSongId(const std::string& songIdOrQuery) const {
    if (catalog_.empty()) return songIdOrQuery;
    if (catalog_.indexOfSong(songIdOrQuery) >= 0) return songIdOrQuery;
    for (const SongItem& song : catalog_.songs()) {
        if (song.libraryEntryId == songIdOrQuery) return song.id;
    }
    const int index = catalog_.findByQuery(songIdOrQuery);
    if (index >= 0) return catalog_.songs()[static_cast<std::size_t>(index)].id;
    return songIdOrQuery;
}

bool SongSelectScreen::recordResult(const std::string& songIdOrQuery, Difficulty difficulty, int score,
    double accuracy) {
    const std::string songId = resolveSongId(songIdOrQuery);
    if (songId.empty()) return false;
    return records_.recordResult(songId, difficulty, score, accuracy);
}

bool SongSelectScreen::recordResult(const std::string& songIdOrQuery, int difficulty, int score, double accuracy) {
    return recordResult(songIdOrQuery, difficultyFromIndex(std::clamp(difficulty, 0, kDifficultyCount - 1)), score,
        accuracy);
}

bool SongSelectScreen::seedDemoRecords(bool persist) {
    return records_.seedDemo(&catalog_, persist);
}

// ===========================================================================
// Actions
// ===========================================================================

void SongSelectScreen::emitAction(Action::Kind kind) {
    pending_ = Action{};
    pending_.kind = kind;
}

void SongSelectScreen::startPlayPressed() {
    if (transitionActive_ || playEmitted_) return;
    const SongItem* song = selectedSong();
    if (!song || !song->playable) return;

    // Stop the preview immediately; the 2s curtain runs in silence.
    stopPreview();

    if (instantPlay_) {
        pending_ = Action{};
        pending_.kind = Action::Kind::Play;
        pending_.songId = song->id;
        pending_.libraryEntryId = song->libraryEntryId;
        pending_.libraryIndex = song->libraryIndex;
        pending_.difficulty = difficulty_;
        pending_.playable = song->playable;
        playEmitted_ = true;
        transitionActive_ = false;
        return;
    }
    transitionActive_ = true;
    playEmitted_ = false;
    transitionStart_ = time_;
}

Action SongSelectScreen::takeAction() {
    Action out = pending_;
    pending_ = Action{};
    return out;
}

double SongSelectScreen::startTransitionProgress() const noexcept {
    if (!transitionActive_) return 0.0;
    const double elapsed = static_cast<double>(time_ - transitionStart_);
    return std::clamp(elapsed / static_cast<double>(detail::kStartTransitionSeconds), 0.0, 1.0);
}

// ===========================================================================
// Layout / hotspots
// ===========================================================================

float SongSelectScreen::fallbackNameWidth() const {
    // Rough estimate used only before the first draw() measures the real text:
    // ASCII ~11.8px per char, CJK ~21px per char at 21px.
    float width = 0.0f;
    for (std::size_t i = 0; i < playerName_.size();) {
        const unsigned char ch = static_cast<unsigned char>(playerName_[i]);
        if (ch < 0x80) {
            width += 11.8f;
            ++i;
        } else if ((ch & 0xE0) == 0xC0) {
            width += 12.0f;
            i += 2;
        } else if ((ch & 0xF0) == 0xE0) {
            width += 21.0f;
            i += 3;
        } else {
            width += 21.0f;
            i += 4;
        }
    }
    return std::max(0.0f, width);
}

detail::Layout SongSelectScreen::buildLayoutFor(float w, float h) const {
    detail::LayoutInput input;
    input.w = w;
    input.h = h;
    input.songCount = static_cast<int>(viewOrder_.size());
    input.scroll = scroll_;
    input.selectedView = selectedViewIndex();
    input.playerT = detail::easeInOut(playerT_);
    input.nameWidth = playerNameW_ > 0.0f ? playerNameW_ : fallbackNameWidth();
    // Only the selected song's REAL difficulty is laid out (one cell / one icon
    // per package); with no songs the legacy four-slot layout is kept.
    input.available = {true, true, true, true};
    if (const SongItem* song = selectedSong(); song != nullptr) {
        input.available = song->available;
    }
    return detail::buildLayout(input);
}

Hotspots SongSelectScreen::hotspotsFor(float w, float h) const {
    const detail::Layout L = buildLayoutFor(w, h);
    Hotspots out;
    auto aabb = [](const Rect& box) {
        const float shift = detail::kSkewTan * box.h * 0.5f;
        return Rect{box.x - shift, box.y, box.w + 2.0f * shift, box.h};
    };
    out.back = aabb(L.backBox);
    out.sortItem = Rect{L.sortBarBox.x + 6.0f, 15.0f, 200.0f, 35.0f};
    out.settingsItem = Rect{L.sortBarBox.x + L.sortBarBox.w - 86.0f, 15.0f, 80.0f, 35.0f};
    out.playerBar = aabb(L.playerBar);
    out.circleAvatar = Rect{L.circleCenter.x - L.circleR, L.circleCenter.y - L.circleR, L.circleR * 2.0f,
        L.circleR * 2.0f};
    out.start = aabb(L.startBox);
    for (int i = 0; i < kDifficultyCount; ++i) {
        if (!L.available[static_cast<std::size_t>(i)]) continue; // real difficulty only: empty hotspot
        out.difficultyCells[static_cast<std::size_t>(i)] = aabb(L.diffCells[static_cast<std::size_t>(i)]);
        const Vec2& c = L.iconCenters[static_cast<std::size_t>(i)];
        const float half = L.iconSize * 0.5f + 8.0f;
        out.difficultyIcons[static_cast<std::size_t>(i)] = Rect{c.x - half, c.y - half, half * 2.0f, half * 2.0f};
    }
    out.rows.reserve(viewOrder_.size());
    for (int i = 0; i < static_cast<int>(viewOrder_.size()); ++i) {
        out.rows.push_back(detail::rowHotspot(L, i));
    }
    return out;
}

// ===========================================================================
// Textures / background selection
// ===========================================================================

SongSelectScreen::CoverSlot& SongSelectScreen::coverSlot(const SongItem& song) {
    return covers_[utf8Path(song.coverPath)];
}

void SongSelectScreen::ensureBlur(const std::string& key) {
    if (key.empty() || renderer_ == nullptr) return;
    auto it = covers_.find(key);
    if (it == covers_.end()) return;
    CoverSlot& slot = it->second;
    if (slot.blurTried) return;
    slot.blurTried = true;
    if (slot.cover.valid()) {
        slot.blur = renderer_->blurTexture(slot.cover, 26.0f);
    }
}

void SongSelectScreen::syncSelectionVisuals(bool animate) {
    if (renderer_ == nullptr) {
        visualDirty_ = true;
        return;
    }
    const SongItem* song = selectedSong();
    if (!song) return;
    const std::string want = utf8Path(song->coverPath);
    if (want.empty()) return; // no cover: keep the previous one (never blank)

    CoverSlot& slot = coverSlot(*song);
    if (!slot.coverTried) {
        slot.coverTried = true;
        slot.cover = renderer_->loadTexture(want);
        if (slot.cover.valid()) slot.blurTried = false;
    }
    if (!slot.cover.valid()) return; // load failed: keep the previous cover / bg

    const bool changed = want != coverKey_;
    coverKey_ = want;
    if (!changed && !bgKey_.empty()) {
        ensureBlur(want);
        return;
    }

    if (animate && !bgKey_.empty() && bgKey_ != want) {
        bgFromKey_ = bgKey_;
        bgKey_ = want;
        bgFadeActive_ = true;
        bgFadeStart_ = time_;
        ensureBlur(bgFromKey_);
        ensureBlur(bgKey_);
        if (!covers_[bgFromKey_].blur.valid() && !covers_[bgKey_].blur.valid()) bgFadeActive_ = false;
    } else {
        bgFromKey_.clear();
        bgKey_ = want;
        bgFadeActive_ = false;
        ensureBlur(want);
    }
}

void SongSelectScreen::ensureAvatar(Renderer& renderer) {
    if (avatarTried_) return;
    avatarTried_ = true;
    if (avatarPath_.empty()) return;
    const std::string path = utf8Path(avatarPath_);
    if (path.empty()) return;
    avatarTex_ = renderer.loadTexture(path);
}

// ===========================================================================
// Update: time, animation, input
// ===========================================================================

void SongSelectScreen::update(double now, double dt, const Input& input, float masterVolume) {
    lastNow_ = static_cast<float>(now);
    const float step = std::clamp(static_cast<float>(dt), 0.0f, 0.1f);
    time_ += step;
    masterVolume_ = detail::clamp01(masterVolume);

    // ---- timeline-based transitions ---------------------------------------
    if (introActive_ && time_ - introStart_ >= detail::kIntroSeconds) introActive_ = false;
    if (diffAnimActive_ && time_ - diffAnimStart_ >= 2.0f * detail::kDiffAnimSeconds) diffAnimActive_ = false;

    // Player bar expand/collapse: linear progress, eased when laid out/drawn.
    {
        const float target = playerExpanded_ ? 1.0f : 0.0f;
        const float rate = step / detail::kPlayerAnimSeconds;
        if (playerT_ < target) {
            playerT_ = std::min(target, playerT_ + rate);
        } else if (playerT_ > target) {
            playerT_ = std::max(target, playerT_ - rate);
        }
    }

    // Start transition: emit Play when the 2s curtain has fully covered.
    if (transitionActive_ && !playEmitted_) {
        const double elapsed = static_cast<double>(time_ - transitionStart_);
        if (elapsed >= static_cast<double>(detail::kStartTransitionSeconds)) {
            const SongItem* song = selectedSong();
            if (song) {
                pending_ = Action{};
                pending_.kind = Action::Kind::Play;
                pending_.songId = song->id;
                pending_.libraryEntryId = song->libraryEntryId;
                pending_.libraryIndex = song->libraryIndex;
                pending_.difficulty = difficulty_;
                pending_.playable = song->playable;
            }
            playEmitted_ = true;
            stopPreview();
        }
    }

    // ---- preview audio ------------------------------------------------------
    updatePreview();

    // ---- input --------------------------------------------------------------
    mouseX_ = input.mouseX;
    mouseY_ = input.mouseY;

    if (!entered_) {
        mouseDown_ = input.mouseDown;
        hoverControl_ = 0;
        hoverIndex_ = -1;
        if (input.mouseReleased) {
            dragActive_ = false;
            dragMoved_ = false;
            pressedRow_ = -1;
            pressControl_ = 0;
            pressIndex_ = -1;
        }
        return;
    }

    const detail::Layout L = buildLayoutFor(viewportW_, viewportH_);
    const bool introBlocking = introActive_ && (time_ - introStart_) < detail::kIntroBlockSeconds;
    const bool blocking = introBlocking || transitionActive_ || playEmitted_;
    const int maxScroll = static_cast<int>(std::lround(detail::maxScrollFor(catalog_.size(), viewportH_)));

    // Hover state.
    if (!blocking && !catalog_.empty()) {
        const detail::Hit hit = detail::hitTest(L, mouseX_, mouseY_);
        hoverControl_ = static_cast<int>(hit.control);
        hoverIndex_ = hit.index;
    } else {
        hoverControl_ = 0;
        hoverIndex_ = -1;
    }

    // Wheel scrolling (toward later songs = positive wheelY).
    if (!blocking && input.wheelY != 0.0f) {
        scroll_ = std::clamp(scroll_ + input.wheelY * detail::kWheelScrollPerUnit, 0.0f, static_cast<float>(maxScroll));
    }

    // Press.
    if (!blocking && input.mousePressed) {
        const detail::Hit hit = detail::hitTest(L, mouseX_, mouseY_);
        pressControl_ = static_cast<int>(hit.control);
        pressIndex_ = hit.index;
        dragActive_ = false;
        dragMoved_ = false;
        pressedRow_ = -1;

        switch (hit.control) {
            case detail::Control::Back:
                emitAction(Action::Kind::Back);
                stopPreview();
                break;
            case detail::Control::Settings:
                emitAction(Action::Kind::Settings);
                stopPreview();
                break;
            case detail::Control::Sort:
                cycleSortMode();
                break;
            case detail::Control::Player:
            case detail::Control::Avatar:
                togglePlayerBarInternal();
                break;
            case detail::Control::Start:
                startPlayPressed();
                break;
            case detail::Control::DiffCell:
            case detail::Control::DiffIcon:
                if (hit.index >= 0 && hit.index < kDifficultyCount) {
                    changeDifficulty(difficultyFromIndex(hit.index), true);
                }
                break;
            case detail::Control::Row:
            case detail::Control::None: {
                // Start a list drag; a row click is committed on release if the
                // pointer did not move (so drag-scrolling never selects).
                const bool inList = mouseY_ >= L.listTop && mouseY_ <= L.listBottom;
                if (inList || hit.control == detail::Control::Row) {
                    dragActive_ = true;
                    dragMoved_ = false;
                    dragStartX_ = mouseX_;
                    dragStartY_ = mouseY_;
                    dragStartScroll_ = scroll_;
                    pressedRow_ = (hit.control == detail::Control::Row) ? hit.index : -1;
                }
                break;
            }
        }
    }

    // Drag scrolling.
    if (dragActive_ && input.mouseDown) {
        const float dy = mouseY_ - dragStartY_;
        if (!dragMoved_ && std::fabs(dy) > 6.0f) dragMoved_ = true;
        if (dragMoved_) {
            scroll_ = std::clamp(dragStartScroll_ - dy, 0.0f, static_cast<float>(maxScroll));
        }
    }

    // Release.
    if (input.mouseReleased) {
        if (dragActive_) {
            dragActive_ = false;
            if (!dragMoved_ && !blocking && pressedRow_ >= 0 && pressedRow_ < static_cast<int>(viewOrder_.size())) {
                selectSongInternal(viewOrder_[static_cast<std::size_t>(pressedRow_)], false);
            }
            pressedRow_ = -1;
        }
        pressControl_ = 0;
        pressIndex_ = -1;
    }

    // Keyboard shortcuts.
    if (!blocking) {
        if (input.escapePressed) {
            emitAction(Action::Kind::Back);
            stopPreview();
        } else if (input.enterPressed) {
            startPlayPressed();
        }
    }

    mouseDown_ = input.mouseDown;
}

} // namespace rb::phigros
