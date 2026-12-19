// Phigros-style song select page: App-side integration of
// rb::phigros::SongSelectScreen (src/phigros/**).
//
// App owns the page/navigation/CLI/play-return state; the screen module owns
// everything visual (skewed layout, blurred cover, list, difficulty icons,
// detail bar, start button, 1.5 s intro, 2 s start transition) plus the
// selection, sorting, preview audio (its own rb::AudioEngine) and the
// records.json store.
//
// Wiring summary:
//   * initSelectScreen():   create/init the screen (prefDir for records.json,
//                           avatar = assets/icon.png), set entries, apply
//                           --song / --difficulty / --sort / --demo-records,
//                           disable preview in --screenshot mode.
//   * enterSongSelect():    onEnter(now) (+ reloadRecords on the return from
//                           play, + skipIntro in screenshot mode). Preview audio
//                           starts here (interactive only).
//   * drawSongSelect():     update(now, dt, Input, volume) -> draw() -> poll
//                           takeAction(): Back -> Fluent library, Settings ->
//                           Settings, Play -> startPlay(..., PlayReturn::SongSelect,
//                           difficulty) (the screen emits Play only after its
//                           2 s curtain transition).
//   * leaveSongSelect():    onLeave() (stops preview audio).
//   * recordPlayResult():   non-autoplay results -> screen.recordResult(); the
//                           screen is told to reloadRecords() when the play page
//                           returns so the new score / NEW state is shown.

#include "app/App.hpp"
#include "app/PathUtil.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace rb::app {
namespace {

namespace fs = std::filesystem;

std::string lowerAsciiText(std::string text) {
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return text;
}

} // namespace

// ===========================================================================
// Selection helpers / CLI state
// ===========================================================================

const LibraryEntry* App::findEntryBySubstring(const std::string& needle) const {
    if (needle.empty()) return nullptr;
    const std::string lowered = lowerAsciiText(needle);
    for (const auto& entry : entries_) {
        if (lowerAsciiText(entry.meta.title).find(lowered) != std::string::npos ||
            lowerAsciiText(entry.id).find(lowered) != std::string::npos) {
            return &entry;
        }
    }
    return nullptr;
}

const LibraryEntry* App::selectedSongEntry() const {
    if (const LibraryEntry* entry = findEntry(selectSongId_); entry != nullptr) return entry;
    return entries_.empty() ? nullptr : &entries_[0];
}

void App::applySelectCliOptions() {
    if (selectCliApplied_) return;
    selectCliApplied_ = true;
    selectDifficulty_ = std::clamp(cli_.difficulty, 0, 3);
    selectSort_ = std::clamp(cli_.sort, 0, 2);
    selectDemoRecords_ = cli_.demoRecords;

    // The screen resolves --song with its own lenient matcher; this App-side
    // pass only mirrors the initial selection (library selection + logging).
    const LibraryEntry* chosen = nullptr;
    if (!cli_.song.empty()) {
        chosen = findEntryBySubstring(cli_.song);
        if (chosen == nullptr) {
            log("[select] --song not matched by title/id yet: \"" + cli_.song + "\" (the screen also matches artist)");
        }
    }
    if (chosen == nullptr && !entries_.empty()) chosen = &entries_[0];
    if (chosen != nullptr) {
        selectSongId_ = chosen->id;
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].id == chosen->id) {
                selectedId_ = chosen->id;
                selectedIndex_ = static_cast<int>(i);
                break;
            }
        }
    } else {
        selectSongId_.clear();
    }
    log("[select] cli: song=\"" + cli_.song + "\" -> " + (selectSongId_.empty() ? std::string("<none>") : selectSongId_) +
        " difficulty=" + std::to_string(selectDifficulty_) + " sort=" + std::to_string(selectSort_) +
        " demoRecords=" + (selectDemoRecords_ ? "1" : "0"));
}

// ===========================================================================
// Screen lifecycle
// ===========================================================================

void App::initSelectScreen() {
    if (selectScreen_) return;
    selectScreen_ = std::make_unique<phigros::SongSelectScreen>();

    // records.json lives in the user data root (same folder as settings.json);
    // the avatar is the project's own icon (doc/img/icon.png copied to assets/).
    fs::path avatar = !paths_.iconPng.empty() ? paths_.iconPng : (sourceDir_ / "doc" / "img" / "icon.png");
    selectScreenReady_ = selectScreen_->init(paths_.prefDir, avatar, "CookieTZH");
    selectScreen_->setPreviewEnabled(!screenshotMode_);
    selectScreen_->setInstantPlay(false);  // the real UI always uses the 2 s curtain transition
    selectScreen_->setEntries(entries_);
    refreshRating();
    // --demo-records: in-memory overlay only (never writes records.json).
    if (selectDemoRecords_) selectScreen_->seedDemoRecords(false);
    selectScreen_->setDifficulty(selectDifficulty_);
    selectScreen_->setSortMode(static_cast<phigros::SortMode>(std::clamp(selectSort_, 0, 2)));
    if (!cli_.song.empty()) {
        if (!selectScreen_->selectSongByQuery(cli_.song)) {
            log("[select] --song not found by the screen: \"" + cli_.song + "\" (keeping the first song)");
            selectScreen_->selectIndex(0);
        }
    } else if (!entries_.empty()) {
        selectScreen_->selectIndex(0);
    }
    syncSelectFromScreen();
    const phigros::SongItem* song = selectScreen_->selectedSong();
    log("[select] screen init: ready=" + std::string(selectScreenReady_ ? "1" : "0") +
        " songs=" + std::to_string(selectScreen_->songCount()) +
        " selected=" + (song != nullptr ? song->id + " \"" + song->title + "\"" : std::string("<none>")) +
        " difficulty=" + std::to_string(static_cast<int>(selectScreen_->difficulty())) +
        " sort=" + std::to_string(static_cast<int>(selectScreen_->sortMode())) +
        " demoRecords=" + (selectDemoRecords_ ? "1" : "0") +
        " previewEnabled=" + (selectScreen_->previewEnabled() ? "1" : "0") +
        " instantPlay=" + (selectScreen_->instantPlay() ? "1" : "0"));
}

void App::syncSelectFromScreen() {
    if (!selectScreen_) return;
    const phigros::SongItem* song = selectScreen_->selectedSong();
    if (song == nullptr) {
        selectSongId_.clear();
        return;
    }
    // The app mirrors the LibraryEntry id (the song item id is the same id with
    // the "bundled:"/"user:" prefix stripped).
    selectSongId_ = !song->libraryEntryId.empty() ? song->libraryEntryId : song->id;
    selectDifficulty_ = std::clamp(static_cast<int>(selectScreen_->difficulty()), 0, 3);
    selectSort_ = std::clamp(static_cast<int>(selectScreen_->sortMode()), 0, 2);
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == selectSongId_) {
            selectedId_ = selectSongId_;
            selectedIndex_ = static_cast<int>(i);
            break;
        }
    }
}

void App::enterSongSelect(bool fromPlay, double now) {
    selectFromPlay_ = fromPlay;
    if (selectScreen_) {
        if (fromPlay) {
            // Pick up the result written on finishPlay() so the score / NEW
            // state reflects the round that just ended.
            selectScreen_->reloadRecords();
        }
        selectScreen_->setPreviewEnabled(!screenshotMode_);
        selectScreen_->setInstantPlay(false);
        if (screenshotMode_) selectScreen_->skipIntro();  // steady state for screenshots (no intro curtain)
        selectScreen_->onEnter(now);                      // preview audio (interactive only) + intro on first entry
        syncSelectFromScreen();
    }
    log(std::string("[select] enter song=") + (selectSongId_.empty() ? "<none>" : selectSongId_) +
        " difficulty=" + std::to_string(selectDifficulty_) + " sort=" + std::to_string(selectSort_) +
        (fromPlay ? " (return from play)" : "") + (screenshotMode_ ? " [screenshot]" : ""));
}

void App::leaveSongSelect() {
    if (selectScreen_) selectScreen_->onLeave();  // stops preview audio, cancels pending transitions
}

void App::recordPlayResult() {
    if (!selectScreen_) {
        log("[records] no select screen available; result not persisted (song=" + playEntryId_ + " score=" +
            std::to_string(finalResult_.score) + ")");
        return;
    }
    // Non-autoplay results only: finishPlay() filters autoplay/demo play before
    // calling this hook. recordResult resolves the LibraryEntry id to the
    // catalog song id and persists <pref>/records.json (+ updates memory).
    // NOTE: PlayResult::accuracy is a 0..1 fraction while the Phigros records
    // store uses 0..100 percent (records.json "accuracy": 98.76), so convert.
    const double accuracyPercent = finalResult_.accuracy * 100.0;
    if (const auto* song = selectScreen_->selectedSong(); song && song->libraryEntryId == playEntryId_ &&
        playRecordDifficulty_ >= 0 && playRecordDifficulty_ < 4 && song->available[playRecordDifficulty_]) {
        profile_.record(song->id + ":" + std::to_string(playRecordDifficulty_),
            song->ranking[playRecordDifficulty_], finalResult_.accuracy);
        refreshRating();
        if (!profile_.save(paths_.prefDir / "local-rks.json")) drawToast("本地 RKS 保存失败", ui::ToastKind::Warning);
    }
    const bool saved = selectScreen_->recordResult(playEntryId_, playRecordDifficulty_, finalResult_.score,
        accuracyPercent);
    log("[records] recordResult song=" + playEntryId_ + " difficulty=" + std::to_string(playRecordDifficulty_) +
        " score=" + std::to_string(finalResult_.score) + " accuracy=" + std::to_string(accuracyPercent) + "% -> " +
        (saved ? "saved" : "in-memory only (records.json save failed)"));
}

// ===========================================================================
// Per-frame update + draw + action handling
// ===========================================================================

void App::drawSongSelect(double now) {
    if (!selectScreen_) {
        // Defensive fallback (screen allocation failed): keep navigation usable.
        renderer_.fillRect({0.0f, 0.0f, winW_, winH_}, Color::hex(0x08080A));
        renderer_.drawText("选歌界面不可用", 48.0f, 80.0f,
            TextStyle{.size = 26.0f, .weight = FontWeight::Bold, .color = Color::white(0.95f)});
        renderer_.drawText("SongSelectScreen 未初始化；请返回谱面库或查看日志。", 48.0f, 124.0f,
            TextStyle{.size = 13.0f, .color = Color::white(0.6f)});
        if (ui_.button("select.fallback.back", {48.0f, 168.0f, 150.0f, 42.0f}, "返回谱面库",
                ui::ButtonOptions{.variant = ui::ButtonVariant::Secondary, .icon = Icon::Back, .radius = 10.0f})) {
            goToPage(Page::Library);
        }
        return;
    }

    phigros::Input input;
    input.mouseX = mouseX_;
    input.mouseY = mouseY_;
    input.mouseDown = mouseDown_;
    input.mousePressed = mousePressed_;
    input.mouseReleased = mouseReleased_;
    input.wheelY = -wheelY_;  // SDL wheel.y > 0 = scroll up; the screen wants + = later songs
    input.escapePressed = escapePressed_;
    input.enterPressed = enterPressed_;

    selectScreen_->update(now, std::clamp(dt_, 0.0, 0.1), input, std::clamp(settings_.volume, 0.0f, 1.0f));
    selectScreen_->draw(renderer_, now, winW_, winH_);

    if (settings_.multiplayer) {
        renderer_.fillRoundRect({winW_ * .5f - 115, 12, 230, 30}, 15, Color::hex(0x101826, .92f));
        renderer_.drawText("多人对战已开启  ·  同机双打 / 联机", winW_ * .5f, 19,
            TextStyle{.size=12, .color=Color::hex(0x79DEFF), .align=TextAlign::Center});
    }
    const phigros::Action action = selectScreen_->takeAction();
    if (!action.valid()) return;
    switch (action.kind) {
        case phigros::Action::Kind::Back:
            log("[select] action Back");
            goToPage(Page::Library);  // goToPage -> leaveSongSelect -> screen.onLeave (stops preview)
            break;
        case phigros::Action::Kind::Settings:
            log("[select] action Settings");
            goToPage(Page::Settings);
            break;
        case phigros::Action::Kind::Play: {
            // Emitted when the 2 s skewed curtain transition has finished; the
            // screen has already stopped the preview audio.
            const LibraryEntry* entry = nullptr;
            if (!action.libraryEntryId.empty()) entry = findEntry(action.libraryEntryId);
            if (entry == nullptr && action.libraryIndex >= 0 &&
                action.libraryIndex < static_cast<int>(entries_.size())) {
                entry = &entries_[static_cast<std::size_t>(action.libraryIndex)];
            }
            if (entry == nullptr) {
                log("[select] action Play: entry not found (song=" + action.songId + " entry=" +
                    action.libraryEntryId + " index=" + std::to_string(action.libraryIndex) + ")");
                drawToast("找不到所选曲目，已刷新曲库，请重试", ui::ToastKind::Warning, 3.0);
                if (selectScreen_) {
                    if (screenshotMode_) selectScreen_->skipIntro();
                    selectScreen_->onEnter(clock_);
                }
                break;
            }
            const int difficulty = std::clamp(static_cast<int>(action.difficulty), 0, 3);
            selectSongId_ = entry->id;
            selectDifficulty_ = difficulty;
            log("[select] action Play song=" + action.songId + " entry=" + action.libraryEntryId +
                " difficulty=" + std::to_string(difficulty));
            if (settings_.multiplayer && !cli_.selectFlowTest) {
                goToPage(Page::Friends);
                break;
            }
            if (!startPlay(*entry, false, false, PlayReturn::SongSelect, difficulty)) {
                log("[select] startPlay failed; returning to the select page");
                // startPlay() left the page untouched on failure; re-enter so the
                // screen leaves its finished transition state.
                if (selectScreen_) {
                    if (screenshotMode_) selectScreen_->skipIntro();
                    selectScreen_->onEnter(clock_);
                }
            }
            break;
        }
        default:
            break;
    }
}

} // namespace rb::app
