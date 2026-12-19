#include "app/App.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace rb::app {
using community::Phase;
void App::leaveRoom() {
    room_.close();
    if (page_ == Page::Friends && playSession_) {
        audio_.stop(); playSession_.reset(); playChart_.reset();
    }
    duel_ = false;
}

void App::updateRoom(double now) {
    community::Progress p;
    if (duel_ && playSession_) {
        const auto& result = playResult_ ? finalResult_ : playSession_->result();
        p.score = result.score; p.combo = result.combo; p.finished = playResult_;
        p.permille = playResult_ ? 1000 : int(std::clamp(playRawTime_/std::max(0.01,playResultAtRaw_),0.,1.)*1000);
    }
    room_.tick(now,p);
    if (room_.phase() == Phase::Closed) {
        if (!duel_) { audio_.stop(); playSession_.reset(); playChart_.reset(); }
        drawToast(room_.message(),ui::ToastKind::Warning);
    } else if (!duel_ && room_.phase() == Phase::Live) {
        if (!playSession_ || !audio_.startAt(std::clamp(now-room_.startAt(),0.,.25))) {
            leaveRoom(); drawToast("对战音频启动失败",ui::ToastKind::Error); return;
        }
        duel_=true; page_=Page::Play; pageChangedAt_=playLastRawClock_=now;
        playShieldPointer_=mouseDown_;
    }
}

void App::drawDuelStatus() {
    const auto& other = room_.peer();
    std::string status = "多人对战  ·  ";
    if (!room_.active() && !other.finished) status += "对方已离开，继续单人游玩";
    else {
        status += "对方  " + std::to_string(other.score) + " 分    " + std::to_string(other.combo) + " 连击    " +
            std::to_string(other.permille/10) + "%";
        if (playResult_ && other.finished) status += finalResult_.score == other.score ? "    平局" : finalResult_.score > other.score ? "    胜出" : "    落后";
    }
    renderer_.fillRoundRect({84,34,386,39},10,Color::black(.72f));
    renderer_.drawText(status,96,43,TextStyle{.size=13,.color=Color::white(),.maxWidth=364});
    if (other.permille) renderer_.fillRect({96,66,362*other.permille/1000.f,2},Color::hex(0x62D9FF));
}

void App::drawFriends() {
    constexpr float x=256;
    float right=winW_-32, w=right-x;
    auto text = [&](const std::string& str, float left, float top, float size, Color color, float width=0) {
        renderer_.drawText(str,left,top,TextStyle{.size=size,.color=color,.maxWidth=width});
    };
    const auto* entry=selectedSongEntry();
    ui_.card({x,112,w,90});
    text("当前谱面",x+20,128,12,theme_.textSecondary);
    text(entry ? entry->meta.title+"   "+entry->meta.level : "请先导入谱面", x+20,153,19,theme_.textPrimary,w-320);
    if (room_.active()) {
        ui_.card({x,222,w,234});
        text(room_.phase()==Phase::Countdown ? "即将开始  ·  "+std::to_string(int(std::ceil(room_.startAt()-clock_))) : room_.message(),x+24,246,22,theme_.textPrimary);
        text("房间码   "+std::to_string(room_.pin()),x+24,295,22,theme_.accent);
        text("本机地址   "+(localIp_.empty()?"未找到局域网地址":localIp_),x+24,342,14,theme_.textSecondary,w-48);
        if (ui_.button("room.cancel",{x+24,390,124,38},"退出房间") || escapePressed_) leaveRoom();
        return;
    }
    if (ui_.button("room.select",{right-264,138,110,38},"更换曲目")) { goToPage(Page::SongSelect); return; }
    if (ui_.button("room.solo",{right-142,138,120,38},"单人游玩",{.disabled=!entry}) && entry) {
        focusField(nullptr); room_.close();
        startPlay(*entry,false,false,PlayReturn::SongSelect,selectDifficulty_); return;
    }
    ui_.card({x,220,w,170});
    const bool enabled=settings_.multiplayer && (!lowSpec_ || settings_.lowSpecAccepted);
    if (!enabled) {
        text("多人对战已关闭",x+22,241,18,theme_.textPrimary);
        text(lowSpec_ ? "本机低于建议配置。请在设置中确认「已了解后果」，再开启多人对战。" : "在设置中开启多人对战后即可创建和加入房间。",x+22,282,13,theme_.textSecondary);
        if (ui_.button("room.setting",{x+20,326,128,40},"前往设置",{.variant=ui::ButtonVariant::Primary})) { goToPage(Page::Settings); return; }
    } else {
        text("局域网联机",x+20,238,18,theme_.textPrimary);
        text("联机时暂停或切出将离开对战。",x+136,242,13,theme_.textSecondary);
        if (ui_.button("duo.local",{right-244,230,224,40},"同机双打  ·  打开第二窗口",{.variant=ui::ButtonVariant::Primary,.disabled=!entry}) && entry) {
            focusField(nullptr);
            startLocalDuo(*entry);
            return;
        }
        editField(address_,{x+20,281,196,40},"房主局域网 IPv4");
        editField(pinText_,{x+228,281,142,40},"六位房间码");
        bool join=ui_.button("room.join",{x+382,281,116,40},"加入房间",{.disabled=!entry});
        bool host=ui_.button("room.host",{right-164,281,144,40},"创建房间",{.variant=ui::ButtonVariant::Primary,.disabled=!entry});
        text(room_.phase()==Phase::Closed?room_.message():"本机地址   "+(localIp_.empty()?"未找到局域网地址":localIp_),x+20,344,13,theme_.textSecondary,w-40);
        if (entry && (join || host)) {
            int pin=0; auto parsed=std::from_chars(pinText_.data(),pinText_.data()+pinText_.size(),pin);
            if (join && (!community::Room::validAddress(address_) || pinText_.size()!=6 || parsed.ec!=std::errc{} || pin<100000)) {
                drawToast("请填写局域网地址和六位房间码",ui::ToastKind::Warning); return;
            }
            focusField(nullptr); leaveRoom();
            preparing_=true;
            bool ready=startPlay(*entry,false,false,PlayReturn::SongSelect,selectDifficulty_);
            preparing_=false;
            if (!ready) return;
            if (playUsingFallback_) { leaveRoom(); drawToast("对战需要可正常播放的音频",ui::ToastKind::Warning); return; }
            auto id=community::matchId(entry->chartPath,entry->audioPath,selectDifficulty_);
            double now=clock_;
            if (!(host ? room_.host(id,now) : room_.join(id,address_,pin,now))) {
                audio_.stop(); playSession_.reset(); playChart_.reset(); drawToast(room_.message(),ui::ToastKind::Warning);
            }
            return;
        }
    }
    text("我的社团  ·  本机好友列表",x,414,17,theme_.textPrimary);
    editField(friendName_,{x,454,180,38},"好友备注");
    if (!enabled) editField(address_,{x+196,454,195,38},"好友局域网 IPv4");
    else text("使用上方房主地址",x+196,464,13,theme_.textSecondary);
    if (ui_.button("club.add",{x+408,454,128,38},"保存好友",{.disabled=settings_.club.size()>=32})) {
        if (friendName_.empty() || !community::Room::validAddress(address_)) drawToast("请填写好友备注和有效局域网地址",ui::ToastKind::Warning);
        else {
            auto it=std::find_if(settings_.club.begin(),settings_.club.end(),[&](const auto& f){return f.second==address_;});
            if (it==settings_.club.end()) settings_.club.emplace_back(friendName_,address_); else it->first=friendName_;
            friendName_.clear(); markSettingsDirty(clock_); saveSettingsNow();
        }
    }
    if (settings_.club.empty()) text("保存好友地址后，可在这里一键填入房主地址。",x,524,13,theme_.textSecondary);
    float offset=ui_.beginScroll("club.list",{x,512,w,winH_-540},settings_.club.size()*56.f);
    for (size_t i=0;i<settings_.club.size();++i) {
        float y=512+56*i-offset; auto& f=settings_.club[i]; auto key=std::to_string(i);
        ui_.card({x,y,w-14,50},8,false);
        text(f.first,x+16,y+14,14,theme_.textPrimary,w-464);
        text(f.second,right-442,y+14,14,theme_.textSecondary);
        if (ui_.button("club.pick"+key,{right-250,y+7,116,36},"填入地址")) { address_=f.second; pinText_.clear(); if (enabled) focusField(&pinText_); }
        if (ui_.button("club.remove"+key,{right-122,y+7,88,36},"移除",{.variant=ui::ButtonVariant::Subtle})) {
            settings_.club.erase(settings_.club.begin()+i); markSettingsDirty(clock_); saveSettingsNow(); break;
        }
    }
    ui_.endScroll();
}
} // namespace rb::app
