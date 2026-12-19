#include "app/App.hpp"
#include "app/PathUtil.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rb::app {

bool App::startLocalDuo(const LibraryEntry& entry) {
    if (room_.active() || local_.partner || !settings_.multiplayer || (lowSpec_ && !settings_.lowSpecAccepted)) return false;
    SDL_Window* first = window_.window;
    SDL_Rect area{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(first), &area)) area = {0,0,1280,720};
    const int w = std::max(400, area.w/2 - 24);
    const int h = std::max(300, std::min(area.h-88, w*9/16+100));
    if (!local_.window) {
        local_.window = SDL_CreateWindow("RasterBeat  /  P2    J K L ;", w, h,
            SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
        if (local_.window) {
            SDL_SetWindowMinimumSize(local_.window,400,300);
            platform::applyWindowChrome(local_.window,true);
        }
    }
    // Finish queued GPU work before moving the same context to a different drawable.
    renderer_.flush();
    if (!local_.window || !renderer_.bindWindow(local_.window,window_.glContext)) {
        log(std::string("[duo] second window: ")+SDL_GetError());
        drawToast("显卡驱动未能打开第二个窗口",ui::ToastKind::Error);
        return false;
    }
    if (!renderer_.bindWindow(first,window_.glContext)) { running_=false; log("[duo] lost primary GL context"); return false; }
    preparing_=true;
    const bool loaded=startPlay(entry,false,false,PlayReturn::SongSelect,selectDifficulty_);
    preparing_=false;
    if (!loaded) return false;
    if (playUsingFallback_) { leaveRoom(); drawToast("双打需要可播放的音频",ui::ToastKind::Warning); return false; }
    local_.partner=std::make_unique<GameSession>(*playChart_,false);
    local_.maximized=(SDL_GetWindowFlags(first)&SDL_WINDOW_MAXIMIZED)!=0;
    if (local_.maximized) { SDL_RestoreWindow(first); SDL_SyncWindow(first); }
    auto& original=local_.original;
    SDL_GetWindowPosition(first,&original.x,&original.y);
    SDL_GetWindowSize(first,&original.w,&original.h);
    SDL_SetWindowMinimumSize(first,400,300);
    SDL_SetWindowTitle(first,"RasterBeat  /  P1    A S D F");
    SDL_RestoreWindow(local_.window);
    SDL_SetWindowSize(first,w,h);
    SDL_SetWindowSize(local_.window,w,h);
    const int y=area.y+(area.h-h)/2+12;
    SDL_SetWindowPosition(first,area.x+12,y);
    SDL_SetWindowPosition(local_.window,area.x+area.w/2+12,y);
    if (!cli_.localDuoTest) { SDL_ShowWindow(local_.window); SDL_RaiseWindow(first); }
    page_=Page::Play;
    local_.focusLost=false;
    local_.startAt=-1; // begin the countdown after both windows are laid out
    log("[duo] ready: "+entry.id+" windows="+std::to_string(SDL_GetWindowID(first))+","+std::to_string(SDL_GetWindowID(local_.window)));
    return true;
}

void App::closeLocalDuo() {
    if (!local_.partner) return;
    local_.partner.reset();
    local_.startAt=0;
    local_.focusLost=false;
    SDL_HideWindow(local_.window); // Keep one reusable drawable. Mesa can hang in SDL_DestroyWindow.
    auto* first=window_.window;
    SDL_RestoreWindow(first);
    SDL_SetWindowTitle(first,"RasterBeat");
    SDL_SetWindowMinimumSize(first,1120,700);
    const auto& old=local_.original;
    SDL_SetWindowSize(first,old.w,old.h);
    SDL_SetWindowPosition(first,old.x,old.y);
    if (local_.maximized) SDL_MaximizeWindow(first);
    if (!cli_.localDuoTest) SDL_RaiseWindow(first);
    mouseDown_=mousePressed_=mouseReleased_=false;
}

bool App::localEvent(const SDL_Event& e) {
    if (e.type==SDL_EVENT_QUIT) return false;
    if (e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) { exitPlay(); return true; }
    if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST) local_.focusLost=true;
    // Both windows route physical keyboard positions to the same dispatcher.
    if ((e.type!=SDL_EVENT_KEY_DOWN && e.type!=SDL_EVENT_KEY_UP) || e.key.repeat) return true;
    const bool down=e.type==SDL_EVENT_KEY_DOWN;
    const auto key=e.key.scancode;
    if (down && key==SDL_SCANCODE_ESCAPE) {
        if (playResult_ || local_.startAt!=0) exitPlay();
        else if (playPaused_) resumePlay();
        else pausePlay();
        return true;
    }
    if (playPaused_ || playResult_) {
        if (down && key==SDL_SCANCODE_R) restartPlay();
        if (down && key==SDL_SCANCODE_Q) exitPlay();
        return true;
    }
    if (local_.startAt!=0) return true;
    constexpr std::array keys{SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D,SDL_SCANCODE_F,
                              SDL_SCANCODE_J,SDL_SCANCODE_K,SDL_SCANCODE_L,SDL_SCANCODE_SEMICOLON};
    const auto it=std::find(keys.begin(),keys.end(),key);
    if (it!=keys.end()) {
        const int index=int(it-keys.begin());
        auto& session=index<4 ? playSession_ : local_.partner;
        session->onInput(InputEvent{audio_.songTime()-playOffsetSec_,index%4,down});
    }
    return true;
}

void App::drawLocalPlayer(bool second) {
    const auto& self=second ? local_.partner : playSession_;
    const auto me=self->result();
    const auto other=(second ? playSession_ : local_.partner)->result();
    drawStage(clock_,*self);
    const float w=winW_, h=winH_;
    const auto accent=Color::hex(second ? 0xFFB778 : 0x66E0FF);
    auto text=[&](const std::string& s,float x,float y,float size,Color color,TextAlign align=TextAlign::Left) {
        renderer_.drawText(s,x,y,TextStyle{.size=size,.weight=FontWeight::SemiBold,.color=color,.align=align});
    };
    renderer_.fillRect({0,0,w,48},Color::black(.72f));
    text(second ? "P2   J K L ;" : "P1   A S D F",14,12,15,accent);
    text(std::to_string(me.combo)+"  COMBO",w*.5f,12,15,Color::white(),TextAlign::Center);
    text(std::to_string(me.score),w-14,7,22,accent,TextAlign::Right);
    const float progress=playResult_ ? 1.f : float(std::clamp(playRawTime_/std::max(.01,playResultAtRaw_),0.,1.));
    renderer_.fillRect({0,46,w*progress,2},accent);
    renderer_.fillRect({0,h-39,w,39},Color::black(.72f));
    text("对方  "+std::to_string(other.score)+" 分    "+std::to_string(other.combo)+" 连击",14,h-30,13,Color::white());
    if (local_.startAt==0 && !playPaused_ && !playResult_) text("Esc  暂停",w-14,h-30,13,accent,TextAlign::Right);
    if (playPaused_ || playResult_ || local_.startAt!=0) {
        renderer_.fillRoundRect({w*.5f-184,h*.5f-80,368,160},16,Color::hex(0x0D1624,.94f));
        const std::string title=playResult_ ? (me.score==other.score ? "平局" : me.score>other.score ? "胜出" : "落后") :
            playPaused_ ? "双打暂停" : "准备  "+std::to_string(local_.startAt<0 ? 3 : std::clamp(int(std::ceil(local_.startAt-clock_)),1,3));
        text(title,w*.5f,h*.5f-63,26,accent,TextAlign::Center);
        char detail[128];
        std::snprintf(detail,sizeof detail,"%.2f%%    P %d    G %d    B %d    M %d",me.accuracy*100,me.perfect,me.good,me.bad,me.miss);
        text(local_.startAt!=0 ? "同机双打   /   共用键盘" : detail,w*.5f,h*.5f-9,14,Color::white(),TextAlign::Center);
        text(playPaused_ ? "Esc  继续     R  重开     Q  退出" : playResult_ ? "R  再来一次     Esc  返回选歌" : "Esc  取消",
            w*.5f,h*.5f+35,14,accent,TextAlign::Center);
    }
}

bool App::presentSecond() {
    if (!renderer_.bindWindow(local_.window,window_.glContext)) return false;
    renderer_.beginFrame(Color::black());
    winW_=renderer_.logicalWidth(); winH_=renderer_.logicalHeight();
    drawLocalPlayer(true);
    renderer_.endFrame();
    bool ok=true;
    if (cli_.localDuoTest) ok=renderer_.saveScreenshot(pathToUtf8(paths_.prefDir/"p2.png"));
    renderer_.present();
    if (!renderer_.bindWindow(window_.window,window_.glContext)) { running_=false; return false; }
    winW_=renderer_.logicalWidth(); winH_=renderer_.logicalHeight();
    return ok;
}

int App::testLocalDuo() {
    // No settings or score writes. Simulate both players through the actual event dispatcher.
    goToPage(Page::Friends);
    const auto* entry=selectedSongEntry();
    if (!entry) return 1;
    settings_.multiplayer=true;
    lowSpec_=true;
    settings_.lowSpecAccepted=false;
    if (startLocalDuo(*entry)) return 1;
    settings_.lowSpecAccepted=true;
    settings_.autoplay=true;
    if (!startLocalDuo(*entry) || playAutoplay_ || local_.window==window_.window) return 1;
    auto note=std::find_if(playChart_->notes.begin(),playChart_->notes.end(),[](const Note& n){return !n.fake && n.type!=NoteType::Drag && n.time>.25;});
    if (note==playChart_->notes.end()) return 1;
    updatePlay(clock_,0);
    updatePlay(clock_+3.1,.01);
    if (local_.startAt!=0 || !audio_.isPlaying()) return 1;
    auto key=[&](SDL_Scancode code) {
        SDL_Event e{}; e.type=SDL_EVENT_KEY_DOWN; e.key.scancode=code;
        e.key.windowID=SDL_GetWindowID(local_.window); handleEvent(e,clock_);
        e.type=SDL_EVENT_KEY_UP; handleEvent(e,clock_);
    };
    for (auto code : {SDL_SCANCODE_A,SDL_SCANCODE_SEMICOLON}) {
        if (!audio_.startAt(note->time+playOffsetSec_)) return 1;
        audio_.pause();
        updatePlay(clock_,0);
        key(code);
        const bool first=code==SDL_SCANCODE_A;
        const auto a=playSession_->result(), b=local_.partner->result();
        log("[duo] key="+std::to_string(code)+" P1="+std::to_string(a.score)+" P2="+std::to_string(b.score));
        if (first ? a.score<=b.score : b.score<=a.score) return 1;
        renderer_.beginFrame(Color::black()); winW_=renderer_.logicalWidth(); winH_=renderer_.logicalHeight();
        drawLocalPlayer(false); renderer_.endFrame();
        if (!renderer_.saveScreenshot(pathToUtf8(paths_.prefDir/"p1.png")) || !presentSecond()) return 1;
        key(SDL_SCANCODE_ESCAPE);
        if (!playPaused_) return 1;
        key(SDL_SCANCODE_ESCAPE);
        if (playPaused_) return 1;
        finishPlay();
        if (!playResult_ || local_.partner->result().totalJudgements!=finalResult_.totalJudgements) return 1;
        key(SDL_SCANCODE_R);
        if (playResult_ || local_.startAt==0 || !local_.partner->records().empty() || !playSession_->records().empty()) return 1;
        updatePlay(clock_,0); updatePlay(clock_+3.1,.01);
    }
    SDL_Event close{}; close.type=SDL_EVENT_WINDOW_CLOSE_REQUESTED; close.window.windowID=SDL_GetWindowID(local_.window);
    handleEvent(close,clock_);
    if (local_.partner || page_!=Page::SongSelect || renderer_.window()!=window_.window) return 1;
    log("[duo] PASS: separate windows, independent inputs, shared audio, pause/resume, results, retry and return");
    return 0;
}
} // namespace rb::app
