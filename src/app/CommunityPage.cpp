#include "app/App.hpp"
#include "app/PathUtil.hpp"
#include "qrcodegen.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace rb::app {
namespace {
using namespace community;
using Variant = ui::ButtonVariant;
constexpr float x = 256;
std::string number(double v) {
    char buf[48]; std::snprintf(buf, sizeof buf, "%.2f", v); return buf;
}
void label(Renderer& r, const std::string& s, float left, float y, float size, Color color, float width = 0) {
    r.drawText(s, left, y, TextStyle{.size=size, .weight=size>=16 ? FontWeight::SemiBold : FontWeight::Regular,
        .color=color, .maxWidth=width});
}
}

void App::focusField(std::string* value) {
    if (field_ == value) return;
    field_ = value;
    if (value) SDL_StartTextInput(window_.window);
    else SDL_StopTextInput(window_.window);
}
void App::editField(std::string& value, Rect rect, const char* hint) {
    if (mousePressed_ && ui_.hovered(rect)) focusField(&value);
    bool selected = field_ == &value;
    renderer_.fillRoundRect(rect, 8, theme_.layer);
    renderer_.strokeRoundRect(rect, 8, selected ? theme_.accent : theme_.divider, selected ? 1.5f : 1.f);
    if (selected) {
        SDL_Rect bounds{int(rect.x),int(rect.y),int(rect.w),int(rect.h)};
        SDL_SetTextInputArea(window_.window,&bounds,10);
    }
    label(renderer_, value.empty() ? hint : value + (selected ? "│" : ""), rect.x+12, rect.centerY()-9, 14,
        value.empty() ? theme_.textTertiary : theme_.textPrimary, rect.w-22);
}
bool App::fieldEvent(const SDL_Event& e) {
    if (!field_) return false;
    auto append = [&](const char* raw) {
        if (!raw) return;
        std::string s(raw);
        size_t cap = field_ == &query_ ? 192 : field_ == &friendName_ ? 64 : field_ == &pinText_ ? 6 : 15;
        if (field_->size() + s.size() > cap || s.find_first_of("\r\n\t") != s.npos) return;
        if (field_ != &query_ && field_ != &friendName_ &&
            s.find_first_not_of(field_ == &pinText_ ? "0123456789" : "0123456789.") != s.npos) return;
        *field_ += s;
    };
    if (e.type == SDL_EVENT_TEXT_INPUT) { append(e.text.text); return true; }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    if (e.key.key == SDLK_ESCAPE) { focusField(nullptr); return true; }
    if (e.key.key == SDLK_BACKSPACE && !field_->empty() && !(e.key.mod & SDL_KMOD_CTRL)) {
        size_t i = field_->size()-1;
        while (i && (static_cast<unsigned char>((*field_)[i]) & 0xc0) == 0x80) --i;
        field_->resize(i); return true;
    }
    if ((e.key.mod & SDL_KMOD_CTRL) && e.key.key == SDLK_V) {
        char* text = SDL_GetClipboardText(); append(text); SDL_free(text); return true;
    }
    if ((e.key.mod & SDL_KMOD_CTRL) && e.key.key == SDLK_BACKSPACE) { field_->clear(); return true; }
    return false;
}

void App::drawCommunity() {
    bool search = page_ == Page::Manager, connect = page_ == Page::Connect;
    label(renderer_,search ? "Searching" : connect ? "连接与本地 RKS" : "好友与社团",x,32,28,theme_.textPrimary);
    label(renderer_,search ? "按曲名搜索社区谱面。获取后直接导入谱面库，不自动开局。" :
        connect ? "TapTap 授权与本地成绩分开管理。RasterBeat 不上传成绩，也不改写游戏存档。" :
        "同机双打使用 A S D F 和 J K L 分号键。局域网联机需要双方选择相同谱面和音频。两种模式均关闭自动演示。",x,77,13,theme_.textSecondary);
    if (search) drawManager();
    else if (connect) drawConnection();
    else drawFriends();
}

void App::pollSearch() {
    using namespace std::chrono_literals;
    try {
        if (searchJob_.valid() && searchJob_.wait_for(0s) == std::future_status::ready) {
            auto result = searchJob_.get();
            searchItems_ = std::move(result.items);
            searchStatus_ = !result.error.empty() ? result.error : searchItems_.empty() ? "没有匹配的谱面，试试其他曲名" :
                "找到 " + std::to_string(searchItems_.size()) + " 条结果";
        }
        if (downloadJob_.valid() && downloadJob_.wait_for(0s) == std::future_status::ready) {
            searchStatus_ = downloadJob_.get();
            if (searchStatus_.empty()) {
                downloadedId_ = importPaths({pathToUtf8(downloadPath_)});
                std::error_code ec; std::filesystem::remove(downloadPath_,ec);
                searchStatus_ = !downloadedId_.empty() ? "已加入谱面库，可前往选歌" : "谱包未能导入，请检查格式";
            } else drawToast(searchStatus_, ui::ToastKind::Error);
        }
    } catch (const std::exception&) { searchStatus_ = "请求失败，请稍后重试"; }
}
void App::drawManager() {
    float right = winW_-32, w = right-x;
    bool busy = searchJob_.valid() || downloadJob_.valid();
    ui_.card({x,112,w,86});
    if (ui_.segmented("search.source",{x+20,135,204,40},{"Phira","Phigros"},source_,busy)) {
        searchItems_.clear(); searchStatus_.clear(); downloadedId_.clear();
    }
    editField(query_,{x+240,135,w-384,40},"曲名或关键词");
    if ((ui_.button("search.go",{right-128,135,108,40},"搜索",{.variant=Variant::Primary,.icon=Icon::Search,.disabled=busy}) || enterPressed_) && !busy) {
        searchStatus_ = "正在搜索…"; searchItems_.clear(); downloadedId_.clear();
        searchJob_ = std::async(std::launch::async,searchCharts,query_,source_==1);
    }
    label(renderer_,searchStatus_.empty() ? "从本地曲目出发，搜索相关谱面" : searchStatus_,x,218,14,theme_.textSecondary,w);
    bool local = searchItems_.empty() && !busy;
    int count = int(local ? entries_.size() : searchItems_.size());
    if (!busy && !downloadedId_.empty() && ui_.button("search.locate",{right-154,204,154,38},"定位到选歌页")) {
        if (selectScreen_ && selectScreen_->selectSongById(downloadedId_)) goToPage(Page::SongSelect);
        else { downloadedId_.clear(); drawToast("谱面已移除",ui::ToastKind::Warning); }
        return;
    }
    const Rect list{x,250,w,winH_-274};
    float scroll = ui_.beginScroll("manager.results",list,count*76.f);
    for (int i=0; i<count; ++i) {
        float y = list.y + i*76 - scroll;
        if (y+68<list.y || y>list.bottom()) continue;
        ui_.card({x,y,w-14,68},10,false);
        const auto& title = local ? entries_[i].meta.title : searchItems_[i].title;
        const auto& desc = local ? entries_[i].meta.artist : searchItems_[i].detail;
        label(renderer_,title,x+20,y+10,16,theme_.textPrimary,w-290);
        label(renderer_,desc,x+20,y+38,12,theme_.textSecondary,w-290);
        auto id = std::to_string(i);
        if (local) {
            if (ui_.button("related"+id,{right-150,y+16,116,36},"搜相关谱面")) {
                query_ = title; searchStatus_ = "正在搜索…";
                searchJob_ = std::async(std::launch::async,searchCharts,query_,source_==1); break;
            }
        } else {
            const auto& item = searchItems_[i];
            if (ui_.button("details"+id,{right-235,y+16,86,36},"详情",{.variant=Variant::Subtle})) SDL_OpenURL(item.url.c_str());
            if (!item.downloadUrl.empty() && ui_.button("get"+id,{right-142,y+16,108,36},"获取并导入",{.variant=Variant::Primary,.disabled=busy})) {
                downloadPath_ = paths_.prefDir / "downloads" / (std::to_string(GetCurrentProcessId())+"-"+std::to_string(SDL_GetTicksNS())+".pez");
                downloadJob_ = std::async(std::launch::async,downloadChart,item,downloadPath_);
                searchStatus_ = "正在下载：" + title; break;
            }
        }
    }
    ui_.endScroll();
}

void App::refreshRating() {
    if (selectScreen_) selectScreen_->setRks(number(profile_.rating()));
}
void App::drawConnection() {
    float w = winW_-32-x, left = x+24, middle=x+w*.5f+10;
    ui_.card({x,112,w*.5f-10,470}); ui_.card({middle,112,w*.5f-10,470});
    label(renderer_,"TapTap", left,136,20,theme_.textPrimary);
    auto t = profile_.tapStatus();
    label(renderer_,t.message,left,178,12,theme_.textSecondary,w*.5f-58);
    bool connected = t.state != TapState::Offline && t.state != TapState::Failed;
    if (ui_.button("tap.connect",{left,212,150,40},connected ? "断开连接" : "连接 TapTap",{.variant=Variant::Primary})) {
        if (connected) profile_.disconnectTapTap(); else profile_.connectTapTap();
        t = profile_.tapStatus();
    }
    if (qrUrl_ != t.qrUrl) {
        qrUrl_=t.qrUrl; qrPixels_.clear(); qrSize_=0;
        if (!qrUrl_.empty()) {
            try {
                auto qr = qrcodegen::QrCode::encodeText(qrUrl_.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
                qrSize_ = qr.getSize();
                for(int j=0;j<qrSize_;++j) for(int i=0;i<qrSize_;++i) qrPixels_.push_back(qr.getModule(i,j));
            } catch (const std::exception&) { profile_.disconnectTapTap(); drawToast("二维码生成失败",ui::ToastKind::Warning); }
        }
    }
    if (qrSize_) {
        float scale = std::floor(280.f/(qrSize_+8)), side = scale*(qrSize_+8);
        renderer_.fillRect({left,276,side,side},Color::white());
        for(int j=0;j<qrSize_;++j) for(int i=0;i<qrSize_;++i) if(qrPixels_[j*qrSize_+i])
            renderer_.fillRect({left+(i+4)*scale,276+(j+4)*scale,scale,scale},Color::black());
    } else {
        label(renderer_,"扫码只确认本次登录，不保存授权凭证。",left,288,13,theme_.textSecondary);
        label(renderer_,"TapTap 登录不提供跨游戏读取 RKS 的权限。",left,316,13,theme_.textSecondary);
    }
    left=middle+24;
    label(renderer_,"本地 RKS",left,136,20,theme_.textPrimary);
    label(renderer_,number(profile_.rating()),left,184,44,theme_.accent);
    label(renderer_,"起始值  "+number(profile_.base())+"     本地提升  +"+number(profile_.rating()-profile_.base()),left,256,14,theme_.textSecondary);
    label(renderer_,"手动填入 Phigros 的 RKS 作为起始值",left,315,14,theme_.textPrimary);
    editField(baseline_,{left,348,155,40},"例如 12.35");
    if (ui_.button("rks.save",{left+170,348,116,40},"保存起始值") || (field_==&baseline_ && enterPressed_)) {
        double value{}; auto end=baseline_.data()+baseline_.size();
        auto parsed=std::from_chars(baseline_.data(),end,value);
        if(parsed.ec!=std::errc{} || parsed.ptr!=end || !std::isfinite(value) || value<0 || value>100) {
            drawToast("请输入 0 到 100 之间的数字",ui::ToastKind::Warning);
        } else {
            profile_.setBase(value); refreshRating();
            if (profile_.save(paths_.prefDir/"local-rks.json")) drawToast("已保存本地起始值",ui::ToastKind::Success);
            else drawToast("本地保存失败",ui::ToastKind::Error);
        }
    }
    label(renderer_,"手打成绩达到 70% 准确率后参与估算。",left,435,13,theme_.textSecondary);
    label(renderer_,"取 27 个最佳成绩和 3 个满分成绩。",left,464,13,theme_.textSecondary);
    label(renderer_,"只计超过起始值的部分，自动演示不计入。",left,493,13,theme_.textSecondary);
}
} // namespace rb::app
