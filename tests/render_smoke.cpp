// RasterBeat render + Fluent UI smoke test / reference usage example (T3).
//
// This is a standalone SDL3 + OpenGL 3.3 program (NOT linked into the app). It
// exercises every renderer primitive T4 needs (rounded rects, gradients,
// strokes, soft shadows, rings/arcs, rotated lines, hold bodies, textures,
// blur, clipping, scrolling, text with fallback fonts/wrapping/ellipsis,
// Segoe MDL2 icons, screenshot) and every Fluent control in src/ui.
//
// Usage (run from the workspace root):
//   build_t3/run/render_smoke.exe                  interactive demo
//   build_t3/run/render_smoke.exe --screenshots    render the four PNGs and exit
//   build_t3/run/render_smoke.exe --selftest       25 synthetic-input interaction checks
//   build_t3/run/render_smoke.exe --skew-demo --out build_tools/render_skew
//                                                  skew/parallelogram/polygon pixel self-check
//   build_t3/run/render_smoke.exe --out build_t3   output directory for screenshots
//
// Interactive keys: F1 dark theme, F2 light theme, F3 toggle About dialog,
// F4 toggle gameplay/HUD showcase, Esc close dialog / leave gameplay / quit.
//
// Screenshots written by --screenshots:
//   <out>/ui-smoke-dark.png      library page, dark theme, two toasts
//   <out>/ui-smoke-light.png     library page, light theme, two toasts
//   <out>/ui-smoke-dialog.png    About modal dialog + scrim + toast
//   <out>/ui-smoke-gameplay.png  gameplay/HUD renderer showcase (blurred cover,
//                                judgement line, taps/hold/drag/flick, hit rings,
//                                arc, text shadows)

#include "platform/PlatformWin.hpp"
#include "render/Renderer.hpp"
#include "ui/Theme.hpp"
#include "ui/Ui.hpp"

#include "stb_image.h"
#include "stb_image_write.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using rb::Color;
using rb::FontWeight;
using rb::Icon;
using rb::ImageFit;
using rb::Rect;
using rb::Renderer;
using rb::TextAlign;
using rb::TextStyle;
using rb::TextVAlign;
using rb::Texture;
using rb::Vec2;

using rb::ui::ButtonOptions;
using rb::ui::ButtonVariant;
using rb::ui::Theme;
using rb::ui::ToastKind;
using rb::ui::UiContext;
using rb::ui::UiInput;

namespace {

constexpr float kWindowW = 1100.0f;
constexpr float kWindowH = 760.0f;

struct Song {
    const char* title;
    const char* artist;
    int bpm;
    int difficulty;
    const char* length;
    bool hasCover;
};

const Song kSongs[] = {
    {"RasterBeat Demo", "RasterBeat 原创演示曲目", 128, 6, "01:42", true},
    {"Neon Pulse", "原创演示曲目 · 合成器浪潮", 150, 9, "02:08", false},
    {"Starlight Drift", "原创演示曲目 · 氛围电子", 132, 7, "02:26", false},
    {"Glass Horizon", "原创演示曲目 · 未来贝斯", 174, 11, "01:58", false},
    {"Afterglow", "原创演示曲目 · 轻快流行", 118, 5, "02:14", false},
    {"Midnight Signal", "原创演示曲目 · 鼓打贝斯", 176, 12, "02:31", false},
    {"Paper Planes", "原创演示曲目 · 钢琴电子", 104, 4, "02:02", false},
    {"Crystal Echo", "原创演示曲目 · 旋律回响", 140, 8, "02:19", false},
};
constexpr int kSongCount = static_cast<int>(sizeof(kSongs) / sizeof(kSongs[0]));

struct PendingToast {
    std::string text;
    ToastKind kind = ToastKind::Info;
    double duration = 2.6;
};

struct AppState {
    SDL_Window* window = nullptr;
    Theme theme = Theme::darkTheme();
    int themeSel = 0; // 0 dark, 1 light
    bool themeDirty = false;
    bool systemReduced = false;
    bool reduceMotion = false;
    bool autoDemo = false;
    float volume = 0.72f;
    int navSelected = 1; // 0 home, 1 library, 2 settings
    int filterSel = 0;
    int selectedSong = 0;
    bool dialogOpen = false;
    bool gameplay = false;
    std::vector<PendingToast> pendingToasts;
    Texture cover;     // doc/img/icon.png
    Texture coverBlur; // pre-blurred ambient copy
};

TextStyle textStyle(float size, Color color, FontWeight weight = FontWeight::Regular) {
    TextStyle ts;
    ts.size = size;
    ts.weight = weight;
    ts.color = color;
    return ts;
}

void queueToast(AppState& st, std::string text, ToastKind kind = ToastKind::Info, double duration = 2.6) {
    st.pendingToasts.push_back(PendingToast{std::move(text), kind, duration});
}

void applyTheme(AppState& st) {
    st.theme = Theme::make(st.themeSel == 0);
    st.theme.reduceMotion = st.reduceMotion || st.systemReduced;
    if (st.window) rb::platform::setDarkTitleBar(st.window, st.theme.isDark);
}

// A small rounded "chip" (BPM / difficulty / metadata). Returns its width.
float drawChip(Renderer& r, const Theme& th, float x, float y, const std::string& label) {
    TextStyle ts = textStyle(10.5f, th.textSecondary);
    ts.valign = TextVAlign::Middle;
    const float w = r.measureText(label, ts).width + 16.0f;
    const float h = 22.0f;
    r.fillRoundRect({x, y, w, h}, 6.0f, th.track);
    r.drawText(label, x + 8.0f, y + h * 0.5f, ts);
    return w;
}

// Soft Fluent ambient background: vertical gradient + two low-alpha accent glows.
void drawAmbient(Renderer& r, const Theme& th) {
    const Color top = th.isDark ? Color::hex(0x252525) : Color::hex(0xFBFBFB);
    const Color bottom = th.background;
    r.fillRoundRect({0.0f, 0.0f, kWindowW, kWindowH}, 0.0f, top, bottom);
    {
        rb::ShadowStyle g;
        g.color = rb::withAlpha(th.accent, th.isDark ? 0.10f : 0.07f);
        g.blur = 240.0f;
        g.offsetX = 0.0f;
        g.offsetY = 0.0f;
        r.drawShadow({880.0f, -60.0f, 80.0f, 80.0f}, 40.0f, g);
    }
    {
        rb::ShadowStyle g;
        g.color = rb::withAlpha(th.isDark ? Color::hex(0x8B5CF6) : Color::hex(0x7C6CF0), th.isDark ? 0.09f : 0.05f);
        g.blur = 260.0f;
        g.offsetX = 0.0f;
        g.offsetY = 0.0f;
        r.drawShadow({-40.0f, 580.0f, 80.0f, 80.0f}, 40.0f, g);
    }
}

// ---------------------------------------------------------------------------
// Sidebar (brand, nav, theme switch, toggles, volume slider, library path)
// ---------------------------------------------------------------------------
void drawSidebar(AppState& st, Renderer& r, UiContext& ui, const Theme& th) {
    const Rect sb{16.0f, 16.0f, 212.0f, 728.0f};
    {
        rb::RoundRectStyle s;
        s.fill = th.isDark ? Color::mix(th.layer, Color::white(), 0.02f) : th.layer;
        s.fillBottom = th.layer;
        s.radius = 16.0f;
        s.stroke = th.stroke;
        s.strokeWidth = 1.0f;
        s.shadow.enabled = true;
        s.shadow.color = th.shadow;
        s.shadow.blur = 24.0f;
        s.shadow.offsetY = 8.0f;
        r.drawRoundRect(sb, s);
    }

    // Brand
    r.drawImage(st.cover, {28.0f, 30.0f, 44.0f, 44.0f}, {.radius = 12.0f, .fit = ImageFit::Cover});
    r.drawText("RasterBeat", 84.0f, 42.0f,
        {.size = 19.0f, .weight = FontWeight::Bold, .color = th.textPrimary, .valign = TextVAlign::Middle});
    r.drawText("节奏读谱器", 84.0f, 64.0f,
        {.size = 11.0f, .color = th.textTertiary, .valign = TextVAlign::Middle});

    // Navigation
    TextStyle cap = textStyle(10.5f, th.textTertiary);
    cap.letterSpacing = 0.8f;
    r.drawText("导航", 32.0f, 102.0f, cap);

    struct NavDef {
        Icon icon;
        const char* label;
    };
    const NavDef navs[4] = {
        {Icon::Home, "首页"},
        {Icon::Library, "曲库"},
        {Icon::Settings, "设置"},
        {Icon::Info, "关于"},
    };
    for (int i = 0; i < 4; ++i) {
        const Rect nr{28.0f, 122.0f + static_cast<float>(i) * 44.0f, 188.0f, 40.0f};
        const bool selected = st.navSelected == i;
        if (ui.navItem(i == 3 ? "nav.about" : (i == 0 ? "nav.home" : (i == 1 ? "nav.library" : "nav.settings")), nr,
                navs[i].icon, navs[i].label, selected)) {
            if (i == 3) {
                st.dialogOpen = true;
            } else {
                st.navSelected = i;
            }
        }
    }

    r.fillRect({28.0f, 304.0f, 188.0f, 1.0f}, th.divider);

    // Appearance
    r.drawText("外观", 32.0f, 318.0f, cap);
    {
        int sel = st.themeSel;
        if (ui.segmented("side.theme", {28.0f, 338.0f, 188.0f, 36.0f}, {"深色", "浅色"}, sel)) {
            st.themeSel = sel;
            st.themeDirty = true;
        }
    }

    if (ui.toggleSwitch("side.reduceMotion", {28.0f, 388.0f, 188.0f, 32.0f}, st.reduceMotion, "减少动效")) {
        st.theme.reduceMotion = st.reduceMotion || st.systemReduced;
    }
    if (ui.toggleSwitch("side.autoDemo", {28.0f, 426.0f, 188.0f, 32.0f}, st.autoDemo, "自动演示")) {
        queueToast(st, st.autoDemo ? "已开启自动演示" : "已关闭自动演示", ToastKind::Info);
    }

    r.fillRect({28.0f, 474.0f, 188.0f, 1.0f}, th.divider);

    // Volume
    r.drawText("音量", 32.0f, 488.0f, cap);
    {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(st.volume * 100.0f)));
        TextStyle vs = textStyle(11.0f, th.textSecondary);
        vs.align = TextAlign::Right;
        r.drawText(buf, 208.0f, 491.0f, vs);
    }
    ui.slider("side.volume", {28.0f, 512.0f, 188.0f, 30.0f}, st.volume, 0.0f, 1.0f, 0.0f);

    r.fillRect({28.0f, 558.0f, 188.0f, 1.0f}, th.divider);

    // Library path (ellipsis demo)
    r.drawText("曲库位置", 32.0f, 572.0f, cap);
    r.drawText("D:/RasterBeat/library/community-charts/2026-12", 32.0f, 594.0f,
        {.size = 11.5f, .color = th.textSecondary, .maxWidth = 180.0f, .ellipsis = true});

    // Status + version
    r.fillCircle({36.0f, 676.0f}, 3.2f, th.success);
    r.drawText("本地曲库已连接", 46.0f, 676.0f,
        {.size = 11.0f, .color = th.textSecondary, .valign = TextVAlign::Middle});
    r.drawText("v0.1.0-dev · 非官方个人项目", 32.0f, 706.0f,
        {.size = 10.5f, .color = th.textTertiary, .valign = TextVAlign::Middle});
}

// ---------------------------------------------------------------------------
// Library page (header, filter, scrollable song list, detail card, quick actions)
// ---------------------------------------------------------------------------
void drawLibraryPage(AppState& st, Renderer& r, UiContext& ui, const Theme& th) {
    // Header
    r.drawText("曲库", 272.0f, 50.0f,
        {.size = 28.0f, .weight = FontWeight::Bold, .color = th.textPrimary, .valign = TextVAlign::Middle});
    r.drawText("共 8 首曲目 · 本地曲库", 272.0f, 82.0f,
        {.size = 12.5f, .color = th.textSecondary, .valign = TextVAlign::Middle});

    const Rect syncBtn{814.0f, 42.0f, 36.0f, 36.0f};
    const Rect refreshBtn{856.0f, 42.0f, 36.0f, 36.0f};
    const Rect folderBtn{898.0f, 42.0f, 36.0f, 36.0f};
    const Rect importBtn{940.0f, 42.0f, 120.0f, 36.0f};
    ui.button("lib.sync", syncBtn, "", {.variant = ButtonVariant::IconOnly, .icon = Icon::Sync, .disabled = true});
    if (ui.button("lib.refresh", refreshBtn, "", {.variant = ButtonVariant::IconOnly, .icon = Icon::Refresh})) {
        queueToast(st, "已刷新本地曲库", ToastKind::Info);
    }
    if (ui.button("lib.folder", folderBtn, "", {.variant = ButtonVariant::IconOnly, .icon = Icon::FolderOpen})) {
        queueToast(st, "已在资源管理器中打开曲库目录", ToastKind::Info);
    }
    if (ui.button("lib.import", importBtn, "导入曲目", {.variant = ButtonVariant::Primary, .icon = Icon::Add})) {
        queueToast(st, "已导入 3 首曲目", ToastKind::Success);
    }
    ui.tooltip("tip.sync", syncBtn, "同步中…");
    ui.tooltip("tip.refresh", refreshBtn, "刷新曲库");
    ui.tooltip("tip.folder", folderBtn, "打开曲库文件夹");
    ui.tooltip("tip.import", importBtn, "从文件夹导入谱面（.pez / .json）");

    // Filter row
    {
        int sel = st.filterSel;
        if (ui.segmented("lib.filter", {272.0f, 112.0f, 300.0f, 36.0f}, {"全部", "已收藏", "最近添加"}, sel)) {
            st.filterSel = sel;
        }
    }
    {
        TextStyle ts = textStyle(12.0f, th.textTertiary);
        ts.align = TextAlign::Right;
        ts.valign = TextVAlign::Middle;
        r.drawText("共 8 首曲目", 1060.0f, 130.0f, ts);
    }

    // ---- song list card + scroll area ----
    ui.card({272.0f, 164.0f, 492.0f, 460.0f}, 16.0f, true);
    const Rect listRect{284.0f, 176.0f, 468.0f, 436.0f};
    const float rowH = 68.0f;
    const float rowGap = 8.0f;
    const float contentH = static_cast<float>(kSongCount) * (rowH + rowGap) - rowGap;
    ui.scrollArea("lib.list", listRect, contentH, [&](float scrollY) {
        for (int i = 0; i < kSongCount; ++i) {
            const float y = listRect.y + static_cast<float>(i) * (rowH + rowGap) - scrollY;
            if (y + rowH < listRect.y - 8.0f || y > listRect.bottom() + 8.0f) continue; // cheap cull
            const Rect row{listRect.x, y, 448.0f, rowH};
            const Song& song = kSongs[i];
            const bool selected = st.selectedSong == i;
            if (ui.cardButton("song.row." + std::to_string(i), row, selected, false, 12.0f)) {
                st.selectedSong = i;
            }
            // Cover (valid texture for the demo track, gradient placeholder otherwise)
            const Rect coverRect{row.x + 8.0f, row.y + 8.0f, 52.0f, 52.0f};
            if (song.hasCover) {
                r.drawImage(st.cover, coverRect, {.radius = 10.0f, .fit = ImageFit::Cover});
            } else {
                const Texture missing;
                r.drawImage(missing, coverRect,
                    {.radius = 10.0f, .fit = ImageFit::Cover, .placeholderLight = !th.isDark});
            }
            // Texts
            r.drawText(song.title, row.x + 72.0f, row.y + 25.0f,
                {.size = 15.0f, .weight = FontWeight::SemiBold, .color = th.textPrimary, .valign = TextVAlign::Middle,
                    .maxWidth = 210.0f, .ellipsis = true});
            const std::string sub = std::string(song.artist) + " · BPM " + std::to_string(song.bpm) + " · Lv." +
                                    std::to_string(song.difficulty);
            r.drawText(sub, row.x + 72.0f, row.y + 46.0f,
                {.size = 11.5f, .color = th.textSecondary, .valign = TextVAlign::Middle, .maxWidth = 210.0f,
                    .ellipsis = true});
            // Play button on the row
            const Rect playRect{row.x + 448.0f - 8.0f - 74.0f, row.y + 19.0f, 74.0f, 30.0f};
            ButtonOptions po;
            po.variant = selected ? ButtonVariant::Primary : ButtonVariant::Secondary;
            po.icon = Icon::Play;
            po.iconSize = 12.0f;
            po.fontSize = 12.5f;
            po.radius = 8.0f;
            if (ui.button("song.play." + std::to_string(i), playRect, "游玩", po)) {
                st.selectedSong = i;
                queueToast(st, std::string("开始游玩：") + song.title, ToastKind::Info);
            }
        }
    });

    // ---- detail card ----
    ui.card({780.0f, 164.0f, 280.0f, 460.0f}, 16.0f, true);
    {
        const Song& song = kSongs[st.selectedSong];
        const Rect coverRect{820.0f, 184.0f, 200.0f, 200.0f};
        {
            rb::ShadowStyle is;
            is.color = rb::withAlpha(th.shadow, th.isDark ? 0.55f : 0.20f);
            is.blur = 18.0f;
            is.offsetY = 7.0f;
            r.drawShadow(coverRect, 20.0f, is);
        }
        if (song.hasCover) {
            r.drawImage(st.cover, coverRect, {.radius = 20.0f, .fit = ImageFit::Cover});
        } else {
            const Texture missing;
            r.drawImage(missing, coverRect,
                {.radius = 20.0f, .fit = ImageFit::Cover, .placeholderLight = !th.isDark});
        }
        r.drawText(song.title, 800.0f, 414.0f,
            {.size = 20.0f, .weight = FontWeight::Bold, .color = th.textPrimary, .valign = TextVAlign::Middle,
                .maxWidth = 240.0f, .ellipsis = true});
        r.drawText(song.artist, 800.0f, 440.0f,
            {.size = 12.0f, .color = th.textSecondary, .valign = TextVAlign::Middle, .maxWidth = 240.0f,
                .ellipsis = true});
        float cx = 800.0f;
        cx += drawChip(r, th, cx, 458.0f, "BPM " + std::to_string(song.bpm)) + 6.0f;
        cx += drawChip(r, th, cx, 458.0f, "Lv." + std::to_string(song.difficulty)) + 6.0f;
        cx += drawChip(r, th, cx, 458.0f, song.length) + 6.0f;

        if (ui.button("detail.play", {800.0f, 504.0f, 240.0f, 40.0f}, "开始游玩",
                {.variant = ButtonVariant::Primary, .icon = Icon::Play, .radius = 10.0f, .iconSize = 17.0f})) {
            queueToast(st, std::string("开始游玩：") + song.title + "（AUTO）", ToastKind::Info);
        }
        if (ui.button("detail.fav", {800.0f, 556.0f, 116.0f, 36.0f}, "收藏",
                {.variant = ButtonVariant::Secondary, .icon = Icon::Star, .iconSize = 15.0f})) {
            queueToast(st, std::string("已收藏：") + song.title, ToastKind::Success);
        }
        if (ui.button("detail.info", {924.0f, 556.0f, 116.0f, 36.0f}, "详情",
                {.variant = ButtonVariant::Secondary, .icon = Icon::Info, .iconSize = 15.0f})) {
            st.dialogOpen = true;
        }
    }

    // ---- quick action card (button variants) ----
    ui.card({272.0f, 640.0f, 508.0f, 104.0f}, 16.0f, true);
    r.drawText("快速操作", 296.0f, 662.0f,
        {.size = 10.5f, .color = th.textTertiary, .valign = TextVAlign::Middle, .letterSpacing = 0.8f});
    if (ui.button("quick.play", {296.0f, 686.0f, 106.0f, 36.0f}, "开始游玩",
            {.variant = ButtonVariant::Primary, .icon = Icon::Play, .iconSize = 14.0f})) {
        queueToast(st, "开始游玩：RasterBeat Demo（AUTO）", ToastKind::Info);
    }
    if (ui.button("quick.folder", {410.0f, 686.0f, 124.0f, 36.0f}, "打开文件夹",
            {.variant = ButtonVariant::Secondary, .icon = Icon::FolderOpen, .iconSize = 14.0f})) {
        queueToast(st, "已在资源管理器中打开曲库目录", ToastKind::Info);
    }
    if (ui.button("quick.refresh", {542.0f, 686.0f, 86.0f, 36.0f}, "刷新",
            {.variant = ButtonVariant::Subtle, .icon = Icon::Refresh, .iconSize = 14.0f})) {
        queueToast(st, "已刷新本地曲库", ToastKind::Info);
    }
    if (ui.button("quick.settings", {636.0f, 686.0f, 36.0f, 36.0f}, "",
            {.variant = ButtonVariant::IconOnly, .icon = Icon::Settings})) {
        st.navSelected = 2;
    }
    if (ui.button("quick.volume", {678.0f, 686.0f, 36.0f, 36.0f}, "",
            {.variant = ButtonVariant::IconOnly, .icon = Icon::Volume})) {
        queueToast(st, "音量 72%", ToastKind::Info);
    }
    if (ui.button("quick.more", {720.0f, 686.0f, 36.0f, 36.0f}, "",
            {.variant = ButtonVariant::IconOnly, .icon = Icon::More})) {
        queueToast(st, "更多操作（示例）", ToastKind::Info);
    }
}

void drawPlaceholderPage(AppState& st, Renderer& r, UiContext& ui, const Theme& th) {
    const bool home = st.navSelected == 0;
    r.drawText(home ? "首页" : "设置", 272.0f, 50.0f,
        {.size = 28.0f, .weight = FontWeight::Bold, .color = th.textPrimary, .valign = TextVAlign::Middle});
    r.drawText(home ? "欢迎回到 RasterBeat" : "偏好设置", 272.0f, 82.0f,
        {.size = 12.5f, .color = th.textSecondary, .valign = TextVAlign::Middle});
    ui.card({272.0f, 164.0f, 788.0f, 460.0f}, 16.0f, true);
    const float cx = 666.0f;
    r.fillCircle({cx, 300.0f}, 46.0f, th.accentSubtle);
    r.drawIcon(home ? Icon::Home : Icon::Settings, cx, 300.0f, 38.0f, th.accent);
    r.drawText(home ? "首页由 T4 App 实现" : "设置页由 T4 App 实现", cx, 382.0f,
        {.size = 20.0f, .weight = FontWeight::SemiBold, .color = th.textPrimary, .align = TextAlign::Center,
            .valign = TextVAlign::Middle});
    r.drawText("T3 冒烟程序只组合演示渲染器与 Fluent 控件；导航、曲库、设置、关于与游玩页面由集成层提供。", cx,
        420.0f,
        {.size = 13.0f, .color = th.textSecondary, .align = TextAlign::Center, .valign = TextVAlign::Top,
            .maxWidth = 480.0f, .wrap = true});
    if (ui.button("placeholder.back", {cx - 58.0f, 510.0f, 116.0f, 36.0f}, "返回曲库",
            {.variant = ButtonVariant::Primary, .icon = Icon::Library, .iconSize = 15.0f})) {
        st.navSelected = 1;
    }
}

// ---------------------------------------------------------------------------
// About dialog (scrim + card + content; demonstrates Danger/Secondary/Primary)
// ---------------------------------------------------------------------------
void drawAboutDialog(AppState& st, Renderer& r, UiContext& ui, const Theme& th) {
    const Rect dlg{330.0f, 232.0f, 440.0f, 300.0f};
    const bool closeReq = ui.dialog("about.dialog", dlg, [&]() {
        r.drawImage(st.cover, {362.0f, 264.0f, 48.0f, 48.0f}, {.radius = 12.0f, .fit = ImageFit::Cover});
        r.drawText("RasterBeat", 422.0f, 278.0f,
            {.size = 22.0f, .weight = FontWeight::Bold, .color = th.textPrimary, .valign = TextVAlign::Middle});
        r.drawText("v0.1.0-dev · 非官方个人项目", 422.0f, 302.0f,
            {.size = 11.5f, .color = th.textSecondary, .valign = TextVAlign::Middle});
        if (ui.button("dlg.close", {706.0f, 248.0f, 32.0f, 32.0f}, "",
                {.variant = ButtonVariant::IconOnly, .icon = Icon::Close})) {
            st.dialogOpen = false;
        }
        r.drawText("面向节奏游戏创作者的节点式玩法引擎。个人、非官方、非商业项目，与 Phigros 官方无关；"
                   "不包含任何官方图片、音频、字体或 Logo。",
            362.0f, 330.0f,
            {.size = 13.0f, .color = th.textSecondary, .maxWidth = 376.0f, .wrap = true});
        float cx = 362.0f;
        cx += drawChip(r, th, cx, 398.0f, "SDL3 3.4.22") + 6.0f;
        cx += drawChip(r, th, cx, 398.0f, "OpenGL 3.3") + 6.0f;
        cx += drawChip(r, th, cx, 398.0f, "Fluent 3") + 6.0f;
        r.fillRect({362.0f, 440.0f, 376.0f, 1.0f}, th.divider);
        if (ui.button("dlg.reset", {362.0f, 470.0f, 128.0f, 36.0f}, "重置设置",
                {.variant = ButtonVariant::Danger, .icon = Icon::Delete, .iconSize = 15.0f})) {
            queueToast(st, "已重置本地设置", ToastKind::Warning);
        }
        if (ui.button("dlg.home", {526.0f, 470.0f, 108.0f, 36.0f}, "访问主页",
                {.variant = ButtonVariant::Secondary, .icon = Icon::Link, .iconSize = 14.0f})) {
            queueToast(st, "示例：未打开外部链接", ToastKind::Info);
        }
        if (ui.button("dlg.ok", {642.0f, 470.0f, 96.0f, 36.0f}, "知道了",
                {.variant = ButtonVariant::Primary, .icon = Icon::CheckMark, .iconSize = 14.0f})) {
            st.dialogOpen = false;
        }
    });
    if (closeReq) st.dialogOpen = false;
}

// ---------------------------------------------------------------------------
// Gameplay / HUD renderer showcase (dark, over the blurred cover)
// ---------------------------------------------------------------------------
void drawNoteBar(Renderer& r, const Rect& rect, Color base, Color glow) {
    rb::RoundRectStyle st;
    st.fill = rb::lighten(base, 0.24f);
    st.fillBottom = base;
    st.radius = rect.h * 0.5f;
    st.stroke = Color::white(0.55f);
    st.strokeWidth = 1.2f;
    st.shadow.enabled = true;
    st.shadow.color = glow;
    st.shadow.blur = 14.0f;
    st.shadow.offsetY = 0.0f;
    r.drawRoundRect(rect, st);
    // top inner highlight
    r.fillRoundRect({rect.x + rect.h * 0.45f, rect.y + 2.0f, rect.w - rect.h * 0.9f, 2.0f}, 1.0f,
        Color::white(0.35f));
}

void drawGameplay(AppState& st, Renderer& r, const Theme& th, float time) {
    (void)th;
    const float W = r.logicalWidth();
    const float H = r.logicalHeight();
    // ---- ambient background: blurred cover + dark gradient + glows ----
    r.fillRect({0.0f, 0.0f, W, H}, Color::hex(0x0C1117));
    if (st.coverBlur.valid()) {
        r.drawImage(st.coverBlur, {0.0f, 0.0f, W, H}, {.tint = Color::white(0.92f), .fit = ImageFit::Cover});
    } else if (st.cover.valid()) {
        r.drawImage(st.cover, {0.0f, 0.0f, W, H}, {.tint = Color::white(0.55f), .fit = ImageFit::Cover});
    }
    r.fillRoundRect({0.0f, 0.0f, W, H}, 0.0f, Color::hex(0x0B1016, 0.62f), Color::hex(0x0B1016, 0.88f));
    {
        rb::ShadowStyle g;
        g.color = rb::withAlpha(Color::hex(0x60CDFF), 0.13f);
        g.blur = 260.0f;
        g.offsetX = 0.0f;
        g.offsetY = 0.0f;
        r.drawShadow({70.0f, 80.0f, 120.0f, 120.0f}, 60.0f, g);
    }
    {
        rb::ShadowStyle g;
        g.color = rb::withAlpha(Color::hex(0xFF7CC8), 0.09f);
        g.blur = 240.0f;
        g.offsetX = 0.0f;
        g.offsetY = 0.0f;
        r.drawShadow({900.0f, 520.0f, 120.0f, 120.0f}, 60.0f, g);
    }

    const Color white = Color::white();
    const Color accent = Color::hex(0x60CDFF);
    const Color pink = Color::hex(0xFF8AD8);
    const Color amber = Color::hex(0xFCE100);

    // ---- top HUD ----
    // progress bar
    const float barX = 104.0f;
    const float barW = 916.0f;
    const float progress = 0.38f;
    r.fillRoundRect({barX, 32.0f, barW, 5.0f}, 2.5f, white.withAlpha(0.20f));
    r.fillRoundRect({barX, 32.0f, barW * progress, 5.0f}, 2.5f, rb::lighten(accent, 0.15f), accent);
    r.fillCircle({barX + barW * progress, 34.5f}, 9.0f, accent.withAlpha(0.22f));
    r.fillCircle({barX + barW * progress, 34.5f}, 5.0f, white);

    // pause button + circular progress arc (arc demo)
    {
        const Vec2 c{62.0f, 66.0f};
        r.fillCircle(c, 22.0f, Color::black(0.48f));
        r.drawRing(c, 22.0f, 1.6f, white.withAlpha(0.28f));
        r.drawIcon(Icon::Pause, c.x, c.y, 18.0f, white.withAlpha(0.95f));
        r.drawRing(c, 29.0f, 2.5f, white.withAlpha(0.14f));
        r.drawRing(c, 29.0f, 2.5f, accent, -rb::kPi * 0.5f, progress * rb::kTwoPi);
    }

    // times + track label
    r.drawText("00:39", 104.0f, 49.0f, {.size = 10.5f, .color = white.withAlpha(0.68f), .valign = TextVAlign::Middle});
    {
        TextStyle ts = textStyle(10.5f, white.withAlpha(0.68f));
        ts.align = TextAlign::Right;
        ts.valign = TextVAlign::Middle;
        r.drawText("01:42", 1020.0f, 49.0f, ts);
    }
    {
        TextStyle ts = textStyle(11.0f, white.withAlpha(0.72f), FontWeight::SemiBold);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 1.4f;
        r.drawText("RasterBeat Demo · IN Lv.6", 562.0f, 49.0f, ts);
    }

    // combo
    {
        TextStyle ts = textStyle(48.0f, white, FontWeight::Bold);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        ts.shadow = true;
        ts.shadowColor = Color::black(0.55f);
        ts.shadowOffsetY = 3.0f;
        r.drawText("128", 550.0f, 104.0f, ts);
    }
    {
        TextStyle ts = textStyle(10.5f, white.withAlpha(0.66f), FontWeight::SemiBold);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 3.6f;
        r.drawText("COMBO", 550.0f, 140.0f, ts);
    }

    // score
    {
        TextStyle ts = textStyle(28.0f, white, FontWeight::Bold);
        ts.align = TextAlign::Right;
        ts.valign = TextVAlign::Middle;
        ts.shadow = true;
        ts.shadowColor = Color::black(0.55f);
        ts.shadowOffsetY = 2.5f;
        r.drawText("0,987,654", 1060.0f, 96.0f, ts);
    }
    {
        TextStyle ts = textStyle(10.5f, white.withAlpha(0.60f), FontWeight::SemiBold);
        ts.align = TextAlign::Right;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 2.4f;
        r.drawText("SCORE", 1060.0f, 124.0f, ts);
    }

    // ---- judgement line (rotated bar + glow) ----
    const float lineAng = 0.055f;
    const Vec2 lineC{550.0f, 590.0f};
    const float halfLen = 360.0f;
    auto lineY = [&](float x) { return lineC.y + (x - lineC.x) * std::tan(lineAng); };
    {
        const Vec2 a{lineC.x - halfLen * std::cos(lineAng), lineC.y - halfLen * std::sin(lineAng)};
        const Vec2 b{lineC.x + halfLen * std::cos(lineAng), lineC.y + halfLen * std::sin(lineAng)};
        r.drawLine(a, b, 22.0f, accent.withAlpha(0.12f), true);
        r.drawLine(a, b, 11.0f, accent.withAlpha(0.22f), true);
        r.drawLine(a, b, 4.5f, white.withAlpha(0.95f), true);
        r.fillCircle(a, 3.4f, accent);
        r.fillCircle(b, 3.4f, accent);
    }

    // ---- notes ----
    // Tap 1 + ring
    drawNoteBar(r, {250.0f, 440.0f, 100.0f, 16.0f}, accent, accent.withAlpha(0.42f));
    // Tap 2 + ring
    drawNoteBar(r, {430.0f, 510.0f, 100.0f, 16.0f}, accent, accent.withAlpha(0.36f));
    // Drag note (amber, thinner)
    drawNoteBar(r, {610.0f, 470.0f, 80.0f, 11.0f}, amber, amber.withAlpha(0.30f));
    // Flick note: pink bar + chevron built from rotated line segments + dots
    {
        drawNoteBar(r, {140.0f, 540.0f, 88.0f, 14.0f}, pink, pink.withAlpha(0.40f));
        r.drawLine({180.0f, 514.0f}, {193.0f, 527.0f}, 3.6f, pink.withAlpha(0.92f), true);
        r.drawLine({193.0f, 527.0f}, {180.0f, 540.0f}, 3.6f, pink.withAlpha(0.92f), true);
        r.fillCircle({206.0f, 530.0f}, 7.0f, pink.withAlpha(0.22f));
        r.fillCircle({206.0f, 530.0f}, 3.6f, white);
    }
    // Hold note: translucent body + bright core + head + tail
    {
        const float hx = 790.0f;
        const float hw = 80.0f;
        const float top = 478.0f;
        const float bottom = lineY(hx + hw * 0.5f) - 6.0f;
        rb::ShadowStyle glow;
        glow.color = accent.withAlpha(0.34f);
        glow.blur = 20.0f;
        glow.offsetX = 0.0f;
        glow.offsetY = 0.0f;
        r.drawShadow({hx, top, hw, bottom - top}, 8.0f, glow);
        rb::RoundRectStyle body;
        body.fill = accent.withAlpha(0.52f);
        body.fillBottom = accent.withAlpha(0.20f);
        body.radius = 8.0f;
        body.stroke = white.withAlpha(0.30f);
        body.strokeWidth = 1.0f;
        r.drawRoundRect({hx, top, hw, bottom - top}, body);
        r.fillRoundRect({hx + hw * 0.5f - 3.0f, top + 4.0f, 6.0f, bottom - top - 8.0f}, 3.0f, accent.withAlpha(0.9f));
        r.fillRoundRect({hx + 8.0f, top + 10.0f, 3.0f, bottom - top - 20.0f}, 1.5f, white.withAlpha(0.45f));
        drawNoteBar(r, {hx, 462.0f, hw, 16.0f}, accent, accent.withAlpha(0.45f));
        r.fillRoundRect({hx, bottom - 3.0f, hw, 7.0f}, 3.5f, accent.withAlpha(0.95f), accent.withAlpha(0.75f));
    }

    // ---- hit effects: rings / arcs / particles ----
    auto hitRing = [&](float x, float r1, float r2, float alpha) {
        const Vec2 c{x, lineY(x)};
        r.drawRing(c, r1, 3.0f, accent.withAlpha(alpha));
        r.drawRing(c, r2, 1.8f, accent.withAlpha(alpha * 0.42f));
        r.fillCircle(c, 5.2f, white.withAlpha(0.95f));
        r.fillCircle(c, 11.0f, accent.withAlpha(0.20f));
    };
    hitRing(300.0f, 27.0f, 42.0f, 0.92f);
    hitRing(480.0f, 19.0f, 30.0f, 0.66f);
    hitRing(830.0f, 24.0f, 38.0f, 0.72f);
    // particles
    r.fillCircle({262.0f, 556.0f}, 2.2f, white.withAlpha(0.65f));
    r.fillCircle({338.0f, 548.0f}, 1.8f, accent.withAlpha(0.60f));
    r.fillCircle({318.0f, 606.0f}, 1.6f, accent.withAlpha(0.45f));
    r.fillCircle({500.0f, 568.0f}, 2.0f, white.withAlpha(0.55f));
    r.fillCircle({810.0f, 574.0f}, 2.0f, accent.withAlpha(0.55f));
    r.fillCircle({862.0f, 630.0f}, 1.8f, white.withAlpha(0.45f));

    // ---- judgement feedback ----
    {
        TextStyle ts = textStyle(21.0f, rb::lighten(accent, 0.25f), FontWeight::Bold);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 4.0f;
        ts.shadow = true;
        ts.shadowColor = Color::black(0.55f);
        ts.shadowOffsetY = 2.5f;
        r.drawText("PERFECT", 550.0f, 668.0f, ts);
    }
    {
        TextStyle ts = textStyle(10.5f, white.withAlpha(0.62f), FontWeight::SemiBold);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 2.0f;
        r.drawText("100%  ·  EARLY 0.012s", 550.0f, 696.0f, ts);
    }

    // ---- bottom hint ----
    {
        const Rect pill{482.0f, 716.0f, 136.0f, 26.0f};
        r.fillRoundRect(pill, 13.0f, Color::black(0.38f));
        r.strokeRoundRect(pill, 13.0f, white.withAlpha(0.16f), 1.0f);
        r.fillCircle({500.0f, 729.0f}, 3.0f, accent);
        TextStyle ts = textStyle(10.5f, white.withAlpha(0.78f), FontWeight::SemiBold);
        ts.align = TextAlign::Left;
        ts.valign = TextVAlign::Middle;
        ts.letterSpacing = 1.2f;
        r.drawText("AUTO PLAY · 自动演示", 510.0f, 729.0f, ts);
    }
    (void)time;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
void renderFrame(AppState& st, Renderer& r, UiContext& ui, const UiInput& in) {
    r.beginFrame(st.theme.background);
    ui.beginFrame(in, st.theme);
    for (const auto& pt : st.pendingToasts) {
        rb::ui::ToastOptions o;
        o.kind = pt.kind;
        o.duration = pt.duration;
        ui.pushToast(pt.text, o);
    }
    st.pendingToasts.clear();

    if (st.gameplay) {
        drawGameplay(st, r, st.theme, static_cast<float>(in.time));
    } else {
        ui.setModalActive(st.dialogOpen);
        drawAmbient(r, st.theme);
        drawSidebar(st, r, ui, st.theme);
        if (st.navSelected == 1) {
            drawLibraryPage(st, r, ui, st.theme);
        } else {
            drawPlaceholderPage(st, r, ui, st.theme);
        }
        if (st.dialogOpen) drawAboutDialog(st, r, ui, st.theme);
        ui.drawToasts(930.0f, 736.0f);
    }
    ui.endFrame();
    r.endFrame();
}

// ---------------------------------------------------------------------------
// Screenshot mode
// ---------------------------------------------------------------------------
struct ScreenDef {
    const char* file;
    bool dark;
    bool dialog;
    bool gameplay;
};

int runScreenshots(Renderer& r, UiContext& ui, AppState& st, const std::string& outDir) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(outDir), ec);
    const ScreenDef screens[] = {
        {"ui-smoke-dark.png", true, false, false},
        {"ui-smoke-light.png", false, false, false},
        {"ui-smoke-dialog.png", true, true, false},
        {"ui-smoke-gameplay.png", true, false, true},
    };
    int failures = 0;
    for (const ScreenDef& s : screens) {
        st.dialogOpen = s.dialog;
        st.gameplay = s.gameplay;
        st.navSelected = 1;
        st.filterSel = 0;
        st.selectedSong = 0;
        st.themeSel = s.dark ? 0 : 1;
        st.reduceMotion = false;
        st.autoDemo = true; // show the "on" toggle state
        st.volume = 0.72f;
        st.pendingToasts.clear();
        ui.resetStates();
        ui.clearToasts();
        if (s.dialog) {
            queueToast(st, "已连接本地曲库", ToastKind::Info, 10.0);
        } else if (!s.gameplay) {
            queueToast(st, "已导入 3 首曲目", ToastKind::Success, 10.0);
            queueToast(st, "已连接本地曲库", ToastKind::Info, 10.0);
        }
        applyTheme(st);

        // Advance simulated time over ~0.83 s so every entrance animation
        // (dialog 250 ms, toasts 250 ms, hover/selection 167 ms, tooltip 450 ms
        // delay + 167 ms) reaches its steady state. In the dark screen the cursor
        // rests on the refresh icon button so hover + tooltip are visible.
        UiInput in;
        in.mouseX = s.dark ? 874.0f : kWindowW - 12.0f;
        in.mouseY = s.dark ? 60.0f : kWindowH - 12.0f;
        const double dt = 1.0 / 60.0;
        const int frames = 50;
        for (int f = 0; f < frames; ++f) {
            in.time = 10.0 + static_cast<double>(f) * dt;
            in.dt = dt;
            renderFrame(st, r, ui, in);
        }
        r.endFrame();
        const std::string path = outDir + "/" + s.file;
        std::string err;
        if (!r.saveScreenshot(path, &err)) {
            std::printf("[FAIL] %s: %s\n", path.c_str(), err.c_str());
            ++failures;
        } else {
            std::printf("[ok]   %s (%dx%d)\n", path.c_str(), r.pixelWidth(), r.pixelHeight());
        }
        r.present();
        SDL_Delay(30);
    }
    return failures;
}

// ---------------------------------------------------------------------------
// Interactive mode
// ---------------------------------------------------------------------------
int runInteractive(Renderer& r, UiContext& ui, AppState& st) {
    bool running = true;
    bool mouseDown = false;
    bool mousePressed = false;
    bool mouseReleased = false;
    float mouseX = kWindowW * 0.5f;
    float mouseY = kWindowH * 0.5f;
    float wheelY = 0.0f;
    bool escPressed = false;
    double lastTime = static_cast<double>(SDL_GetTicks()) / 1000.0;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    mouseX = e.motion.x;
                    mouseY = e.motion.y;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (e.button.button == SDL_BUTTON_LEFT) {
                        mouseDown = true;
                        mousePressed = true;
                        mouseX = e.button.x;
                        mouseY = e.button.y;
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (e.button.button == SDL_BUTTON_LEFT) {
                        mouseDown = false;
                        mouseReleased = true;
                        mouseX = e.button.x;
                        mouseY = e.button.y;
                    }
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    wheelY += e.wheel.y;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if (e.key.repeat) break;
                    switch (e.key.key) {
                        case SDLK_ESCAPE:
                            escPressed = true;
                            break;
                        case SDLK_F1:
                            st.themeSel = 0;
                            st.themeDirty = true;
                            break;
                        case SDLK_F2:
                            st.themeSel = 1;
                            st.themeDirty = true;
                            break;
                        case SDLK_F3:
                            st.dialogOpen = !st.dialogOpen;
                            break;
                        case SDLK_F4:
                            st.gameplay = !st.gameplay;
                            break;
                        default:
                            break;
                    }
                    break;
                default:
                    break;
            }
        }

        if (st.themeDirty) {
            applyTheme(st);
            st.themeDirty = false;
        } else {
            st.theme.reduceMotion = st.reduceMotion || st.systemReduced;
        }

        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
        double dt = now - lastTime;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.1) dt = 0.1;
        lastTime = now;

        UiInput in;
        in.mouseX = mouseX;
        in.mouseY = mouseY;
        in.mouseDown = mouseDown;
        in.mousePressed = mousePressed;
        in.mouseReleased = mouseReleased;
        in.wheelY = wheelY;
        in.escapePressed = escPressed;
        in.time = now;
        in.dt = dt;

        if (escPressed) {
            if (st.gameplay) {
                st.gameplay = false;
                in.escapePressed = false;
            } else if (!st.dialogOpen) {
                running = false;
            }
        }

        renderFrame(st, r, ui, in);
        r.present();

        mousePressed = false;
        mouseReleased = false;
        wheelY = 0.0f;
        escPressed = false;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Deterministic interaction self-test (--selftest)
//
// Drives a small test scene with synthetic UiInput frames (no OS events) to
// verify the control semantics T4 relies on: click-on-release, drag-out cancel,
// slider tracking outside, segmented selection, clip-aware scroll hit testing,
// modal blocking, scrim / Escape dismissal and dialog body interactivity.
// ---------------------------------------------------------------------------
struct TestState {
    int btnClicks = 0;
    bool toggle = false;
    float slider = 0.5f;
    int seg = 0;
    bool cardClicked = false;
    int lastRow = -1;
    bool pageBehind = false;
    bool dlgBody = false;
    bool modal = false;
    int dlgCloseReq = 0;
};

int runSelfTest(Renderer& r, AppState& app, UiContext& ui) {
    (void)app;
    Theme th = Theme::darkTheme();
    ui.resetStates();
    ui.clearToasts();
    TestState ts;
    double now = 100.0;
    const double dt = 1.0 / 60.0;
    int failures = 0;

    auto step = [&](float mx, float my, bool down, bool pressed, bool released, float wheel = 0.0f,
                    bool esc = false) {
        UiInput in;
        in.mouseX = mx;
        in.mouseY = my;
        in.mouseDown = down;
        in.mousePressed = pressed;
        in.mouseReleased = released;
        in.wheelY = wheel;
        in.escapePressed = esc;
        in.time = now;
        in.dt = dt;
        now += dt;

        r.beginFrame(th.background);
        ui.beginFrame(in, th);
        ui.setModalActive(ts.modal);

        if (ui.button("t.btn", {40.0f, 40.0f, 120.0f, 40.0f}, "Button")) ++ts.btnClicks;
        ui.toggleSwitch("t.tog", {40.0f, 100.0f, 160.0f, 32.0f}, ts.toggle, "Toggle");
        ui.slider("t.slider", {40.0f, 150.0f, 200.0f, 32.0f}, ts.slider, 0.0f, 1.0f, 0.0f);
        ui.segmented("t.seg", {40.0f, 200.0f, 200.0f, 36.0f}, {"A", "B", "C"}, ts.seg);
        if (ui.cardButton("t.card", {40.0f, 260.0f, 120.0f, 50.0f})) ts.cardClicked = true;
        if (ui.button("t.behind", {40.0f, 320.0f, 140.0f, 36.0f}, "Behind")) ts.pageBehind = true;
        ui.scrollArea("t.scroll", {40.0f, 380.0f, 240.0f, 100.0f}, 360.0f, [&](float sy) {
            for (int i = 0; i < 6; ++i) {
                const Rect rr{44.0f, 380.0f + static_cast<float>(i) * 60.0f - sy, 180.0f, 40.0f};
                if (ui.button("t.row." + std::to_string(i), rr, "Row")) ts.lastRow = i;
            }
        });
        if (ui.button("t.open", {40.0f, 500.0f, 140.0f, 36.0f}, "Open")) ts.modal = true;

        if (ts.modal) {
            const bool close = ui.dialog("t.dlg", {300.0f, 180.0f, 320.0f, 220.0f}, [&]() {
                if (ui.button("t.dlgBody", {330.0f, 300.0f, 120.0f, 36.0f}, "Body")) ts.dlgBody = true;
            });
            if (close) {
                ++ts.dlgCloseReq;
                ts.modal = false;
            }
        }
        ui.endFrame();
        r.endFrame();
    };

    auto idle = [&](int n = 1, float mx = 700.0f, float my = 700.0f) {
        for (int i = 0; i < n; ++i) step(mx, my, false, false, false);
    };
    auto click = [&](float x, float y) {
        step(x, y, true, true, false);
        step(x, y, false, false, true);
        step(x, y, false, false, false);
    };
    auto check = [&](const char* name, bool ok) {
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok) ++failures;
    };

    // 1) Button: fires on release inside; pressing inside then dragging out and
    //    releasing outside must NOT fire.
    click(100.0f, 60.0f);
    check("button: click inside fires on release", ts.btnClicks == 1);
    step(100.0f, 60.0f, true, true, false);
    step(10.0f, 700.0f, true, false, false);
    step(10.0f, 700.0f, false, false, true);
    step(10.0f, 700.0f, false, false, false);
    check("button: press inside, drag out, release -> no click", ts.btnClicks == 1);
    step(100.0f, 60.0f, true, true, false);
    step(10.0f, 700.0f, true, false, false);
    step(100.0f, 60.0f, true, false, false); // drag back in
    step(100.0f, 60.0f, false, false, true); // release inside
    step(100.0f, 60.0f, false, false, false);
    check("button: drag back in and release inside fires", ts.btnClicks == 2);

    // 2) Toggle: release toggles.
    click(100.0f, 116.0f);
    check("toggle: click turns on", ts.toggle);
    click(100.0f, 116.0f);
    check("toggle: click turns off", !ts.toggle);

    // 3) Slider: press at 75% (track x=50..230, mouse x=185), drag beyond both ends
    //    while held, release outside; final value is kept.
    step(185.0f, 166.0f, true, true, false);
    step(185.0f, 166.0f, true, false, false);
    const float v75 = ts.slider;
    step(500.0f, 166.0f, true, false, false);
    const float vMax = ts.slider;
    step(5.0f, 166.0f, true, false, false);
    const float vMin = ts.slider;
    step(5.0f, 166.0f, false, false, true);
    step(5.0f, 166.0f, false, false, false);
    check("slider: press position maps to value (~0.75)", std::fabs(v75 - 0.75f) < 0.02f);
    check("slider: keeps tracking outside (clamps to 1.0)", std::fabs(vMax - 1.0f) < 0.001f);
    check("slider: keeps tracking outside (clamps to 0.0)", std::fabs(vMin) < 0.001f);
    check("slider: release outside keeps final value", std::fabs(ts.slider) < 0.001f);
    click(140.0f, 166.0f);
    check("slider: click on track sets value (~0.5)", std::fabs(ts.slider - 0.5f) < 0.02f);

    // 4) Segmented control: click B, then C.
    click(140.0f, 218.0f); // inner x=43..237, 3 segments ~64.67 wide
    check("segmented: selects B", ts.seg == 1);
    click(205.0f, 218.0f);
    check("segmented: selects C", ts.seg == 2);

    // 5) Card button.
    click(100.0f, 285.0f);
    check("cardButton: click fires", ts.cardClicked);

    // 6) Scroll: wheel moves content; hit testing respects the scroll clip.
    ts.lastRow = -1;
    click(100.0f, 460.0f); // row 1 at scroll 0 (440..480)
    check("scroll: row 1 hit before scrolling", ts.lastRow == 1);
    ts.lastRow = -1;
    step(100.0f, 430.0f, false, false, false, -2.0f); // wheel down 2 * 56 = 112
    idle(30, 100.0f, 430.0f);
    click(100.0f, 460.0f); // row 3 at scroll 112 (448..488)
    check("scroll: wheel moves content (row 3 under cursor)", ts.lastRow == 3);
    ts.lastRow = -1;
    click(100.0f, 485.0f); // inside row 3's rect, below the scroll clip (480)
    check("scroll: clipped bottom part is not clickable", ts.lastRow == -1);
    ts.lastRow = -1;
    click(200.0f, 280.0f); // inside row 0's rect (268..308), above the scroll clip (380)
    check("scroll: clipped top part is not clickable", ts.lastRow == -1);

    // 7) Modal dialog: page is inert; scrim click closes; body buttons work; Escape closes.
    ts.modal = false;
    ts.pageBehind = false;
    ts.dlgBody = false;
    ts.dlgCloseReq = 0;
    click(110.0f, 518.0f); // "Open"
    check("dialog: opens", ts.modal);
    idle(30, 700.0f, 700.0f); // settle the 250 ms entrance (hit testing unlocks at ~85%)
    click(110.0f, 338.0f); // where the page's "Behind" button sits
    check("dialog: page behind the scrim is inert", !ts.pageBehind);
    check("dialog: scrim click requests close", ts.dlgCloseReq == 1 && !ts.modal);
    idle(2);
    click(110.0f, 518.0f); // reopen
    check("dialog: reopens", ts.modal);
    idle(30, 700.0f, 700.0f);
    click(390.0f, 318.0f); // body button
    check("dialog: body button is interactive, dialog stays open", ts.dlgBody && ts.modal);
    step(700.0f, 700.0f, false, false, false, 0.0f, true); // Escape
    idle(2);
    check("dialog: Escape requests close", ts.dlgCloseReq == 2 && !ts.modal);

    // 8) Dialog body button: drag-out does not fire; scrim does not close on release.
    idle(2);
    click(110.0f, 518.0f);
    idle(30, 700.0f, 700.0f);
    ts.dlgBody = false;
    step(390.0f, 318.0f, true, true, false);
    step(20.0f, 700.0f, true, false, false);
    step(20.0f, 700.0f, false, false, true);
    step(20.0f, 700.0f, false, false, false);
    check("dialog: drag-out release does not fire body button", !ts.dlgBody && ts.modal);
    step(700.0f, 700.0f, false, false, false, 0.0f, true);
    idle(2);
    check("dialog: closed by Escape after drag test", !ts.modal);

    std::printf("interaction self-test: %d failure(s)\n", failures);
    return failures;
}

// ---------------------------------------------------------------------------
// Skew / parallelogram / convex-polygon self-check (--skew-demo, T6/task-7)
//
// Renders a deterministic test sheet to <out>/render_skew_test.png, reads the
// PNG back and asserts exact pixel colors at chosen points. The points prove:
//   * solid parallelogram edges follow CSS skewX(-15deg): top edge shifted RIGHT,
//     bottom edge shifted LEFT; the AABB corners outside the slanted shape stay
//     background;
//   * skewBounds() anchors the shape by its visible AABB;
//   * an upright image clipped to a slanted shape: image quadrant boundaries
//     stay vertical/horizontal (content upright) while the shape's own edges are
//     slanted (top-left / bottom-right / right-bottom cut off);
//   * tint, alpha (over a known background), source sub-rect + Cover, and the
//     CSS-box drawSkewedImage() convenience;
//   * AA triangle gradient (alpha 1 -> 0), alpha convex quad, and the skewed
//     placeholder fallback for an invalid texture.
// ---------------------------------------------------------------------------
int runSkewDemo(Renderer& r, const std::string& outDir) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(outDir), ec);
    int failures = 0;
    auto check = [&](const char* name, bool ok) {
        std::printf("[%s] skew: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok) ++failures;
    };
    auto near = [](int actual, int expected, int tol) { return std::abs(actual - expected) <= tol; };

    // ---- geometry helpers: CSS skewX(-15deg) == top right / bottom left ----
    {
        const auto p = rb::skewBox({4.0f, 5.0f, 100.0f, 50.0f}, -15.0f);
        check("skewBox: bottomShift = -h*tan(15deg) (top right, bottom left)",
            std::fabs(p.bottomShift - (-50.0f * 0.267949f)) < 0.01f);
        check("skewBox: top edge shifted right by 0.5*h*tan15",
            std::fabs(p.x - (4.0f + 0.5f * 50.0f * 0.267949f)) < 0.01f);
        const auto b = p.bounds();
        check("skewBox: AABB is wider than the CSS box by |h*tan15|",
            std::fabs(b.x - (4.0f - 0.5f * 50.0f * 0.267949f)) < 0.01f &&
                std::fabs(b.w - (100.0f + 50.0f * 0.267949f)) < 0.01f);
        const auto q = rb::skewBounds({640.0f, 77.0f, 780.0f, 480.0f}, -15.0f);
        const auto qb = q.bounds();
        check("skewBounds: tight AABB equals the input bounds",
            std::fabs(qb.x - 640.0f) < 0.01f && std::fabs(qb.y - 77.0f) < 0.01f &&
                std::fabs(qb.w - 780.0f) < 0.01f && std::fabs(qb.h - 480.0f) < 0.01f);
        check("skewBounds: top edge width reduced by |h*tan15| and shifted right",
            std::fabs(q.x - (640.0f + 480.0f * 0.267949f)) < 0.01f &&
                std::fabs(q.w - (780.0f - 480.0f * 0.267949f)) < 0.01f);
    }

    // ---- 120x120 test image: TL red, TR green, BL blue, BR yellow ----
    const int sw = 120;
    const int sh = 120;
    std::vector<unsigned char> src(static_cast<size_t>(sw) * static_cast<size_t>(sh) * 4u, 255u);
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
            unsigned char* p = &src[(static_cast<size_t>(y) * static_cast<size_t>(sw) + static_cast<size_t>(x)) * 4u];
            p[3] = 255;
            if (x < sw / 2) {
                p[0] = 255;
                p[1] = 0;
                p[2] = 0; // red
            } else {
                p[0] = 0;
                p[1] = 255;
                p[2] = 0; // green
            }
            if (y >= sh / 2) {
                if (x < sw / 2) {
                    p[0] = 0;
                    p[1] = 0;
                    p[2] = 255; // blue
                } else {
                    p[0] = 255;
                    p[1] = 255;
                    p[2] = 0; // yellow
                }
            }
        }
    }
    const std::string srcPath = outDir + "/skew_test_src.png";
    if (!stbi_write_png(srcPath.c_str(), sw, sh, 4, src.data(), sw * 4)) {
        std::printf("[FAIL] skew: cannot write %s\n", srcPath.c_str());
        return 1;
    }
    const Texture tex = r.loadTexture(srcPath);
    check("test texture loaded", tex.valid());
    const Texture missing;

    // ---- draw the test sheet (window 1100x760, art in the top-left 900x620) ----
    const Color bg = Color::hex(0x101010); // env = (16, 16, 16)
    r.beginFrame(bg);
    r.drawText("T6 skew primitives self-check", 60.0f, 34.0f,
        {.size = 18.0f, .weight = FontWeight::SemiBold, .color = Color::hex(0xD0D0D0), .valign = TextVAlign::Middle});

    // A: solid parallelogram from a CSS layout box, fillSkewedRect(box, -15deg).
    //    box {60,90,220,80}: top edge x=70.72..290.72, bottom x=49.28..269.28.
    r.fillSkewedRect({60.0f, 90.0f, 220.0f, 80.0f}, -15.0f, Color::hex(0x00C8FF));

    // B: solid parallelogram anchored by its visible AABB: {60,210,240,70}.
    //    top edge x=78.76..300, bottom x=60..281.24.
    r.fillParallelogram(rb::skewBounds({60.0f, 210.0f, 240.0f, 70.0f}, -15.0f), Color::hex(0xFF7800));

    // C: upright cover image clipped to a slanted shape, AABB {380,90,240,150}.
    //    top edge x=420.19..620, bottom x=380..579.81. Image content (upright,
    //    cover): red|green split at x=500, red/blue split at y=165.
    r.drawParallelogramImage(tex, rb::skewBounds({380.0f, 90.0f, 240.0f, 150.0f}, -15.0f), {.fit = ImageFit::Cover});

    // D: tint + source sub-rect (right half: green top / yellow bottom) + Cover,
    //    AABB {660,90,200,150}; content split at y=165; tint (0.5, 1, 1, 1).
    {
        rb::SkewImageOptions o;
        o.fit = ImageFit::Cover;
        o.source = {0.5f, 0.0f, 0.5f, 1.0f};
        o.tint = {0.5f, 1.0f, 1.0f, 1.0f};
        r.drawParallelogramImage(tex, rb::skewBounds({660.0f, 90.0f, 200.0f, 150.0f}, -15.0f), o);
    }

    // E: alpha test: green top-right quadrant, tint alpha 0.5, AABB {660,300,200,120}.
    {
        rb::SkewImageOptions o;
        o.fit = ImageFit::Cover;
        o.source = {0.5f, 0.0f, 0.5f, 0.5f};
        o.tint = {1.0f, 1.0f, 1.0f, 0.5f};
        r.drawParallelogramImage(tex, rb::skewBounds({660.0f, 300.0f, 200.0f, 120.0f}, -15.0f), o);
    }

    // I: CSS-box convenience drawSkewedImage(box, -15deg) + Stretch + source red
    //    quadrant. box {60,300,220,70}: top x=69.38..289.38, bottom x=50.62..270.62.
    {
        rb::SkewImageOptions o;
        o.fit = ImageFit::Stretch;
        o.source = {0.0f, 0.0f, 0.5f, 0.5f};
        r.drawSkewedImage(tex, {60.0f, 300.0f, 220.0f, 70.0f}, -15.0f, o);
    }

    // F: AA triangle with alpha gradient (cyan 1.0 at x=380 -> 0.0 at x=620, y=530).
    r.fillTriangleGradient({380.0f, 480.0f}, {620.0f, 480.0f}, {380.0f, 580.0f}, {380.0f, 530.0f},
        {620.0f, 530.0f}, Color::hex(0x00FFFF, 1.0f), Color::hex(0x00FFFF, 0.0f));

    // G: alpha convex quad (trapezoid) white 0.5 over the dark background.
    {
        const Vec2 pts[4] = {{480.0f, 330.0f}, {620.0f, 330.0f}, {640.0f, 400.0f}, {500.0f, 400.0f}};
        r.fillConvexPolygon(pts, Color::white(0.5f));
    }

    // H: missing-image placeholder clipped to a slanted shape, AABB {60,470,220,110}.
    r.drawParallelogramImage(missing, rb::skewBounds({60.0f, 470.0f, 220.0f, 110.0f}, -15.0f));

    r.endFrame();

    const std::string outPath = outDir + "/render_skew_test.png";
    std::string err;
    if (!r.saveScreenshot(outPath, &err)) {
        std::printf("[FAIL] skew: saveScreenshot: %s\n", err.c_str());
        return 1;
    }
    std::printf("[ok]   %s\n", outPath.c_str());

    // ---- read the PNG back and assert pixel colors ----
    int iw = 0;
    int ih = 0;
    int ic = 0;
    unsigned char* img = stbi_load(outPath.c_str(), &iw, &ih, &ic, 4);
    if (!img || iw < 900 || ih < 620) {
        std::printf("[FAIL] skew: cannot read back %s (%dx%d)\n", outPath.c_str(), iw, ih);
        if (img) stbi_image_free(img);
        return 1;
    }
    auto px = [&](int x, int y, int c) { return static_cast<int>(img[(static_cast<size_t>(y) * static_cast<size_t>(iw) + static_cast<size_t>(x)) * 4u + static_cast<size_t>(c)]); };
    auto checkPx = [&](const char* name, int x, int y, int er, int eg, int eb, int tol) {
        const int ar = px(x, y, 0);
        const int ag = px(x, y, 1);
        const int ab = px(x, y, 2);
        const bool ok = near(ar, er, tol) && near(ag, eg, tol) && near(ab, eb, tol);
        std::printf("[%s] skew: %s @(%d,%d) = (%d,%d,%d), expected ~(%d,%d,%d) +-%d\n", ok ? "PASS" : "FAIL", name, x, y,
            ar, ag, ab, er, eg, eb, tol);
        if (!ok) ++failures;
    };
    const int E = 16; // background

    // A: fillSkewedRect({60,90,220,80}, -15deg), #00C8FF = (0,200,255)
    checkPx("A solid: outside top-left of the slant (top edge shifted right)", 66, 95, E, E, E, 2);
    checkPx("A solid: inside near the top", 80, 100, 0, 200, 255, 2);
    checkPx("A solid: outside bottom-left (bottom edge shifted left)", 48, 165, E, E, E, 2);
    checkPx("A solid: inside near the bottom-left", 58, 165, 0, 200, 255, 2);
    checkPx("A solid: outside bottom-right of the slant", 289, 165, E, E, E, 2);
    checkPx("A solid: inside near the top-right", 285, 95, 0, 200, 255, 2);

    // B: skewBounds({60,210,240,70}, -15deg), #FF7800 = (255,120,0)
    checkPx("B AABB-anchored: AABB top-left corner is outside the shape", 62, 215, E, E, E, 2);
    checkPx("B AABB-anchored: inside at top", 100, 215, 255, 120, 0, 2);
    checkPx("B AABB-anchored: inside at top-right near x=300", 294, 215, 255, 120, 0, 2);
    checkPx("B AABB-anchored: AABB bottom-right corner is outside the shape", 290, 275, E, E, E, 2);
    checkPx("B AABB-anchored: inside at bottom-left", 70, 275, 255, 120, 0, 2);

    // C: upright image clipped, AABB {380,90,240,150}; upright quadrants:
    //    red|green split at x=500, red/blue (green/yellow) split at y=165.
    checkPx("C image: upright content left-top = red", 450, 110, 255, 0, 0, 2);
    checkPx("C image: upright content right-top = green (split stays vertical at x=500)", 550, 110, 0, 255, 0, 2);
    checkPx("C image: upright content left-bottom = blue", 430, 220, 0, 0, 255, 2);
    checkPx("C image: upright content right-bottom = yellow", 550, 220, 255, 255, 0, 2);
    checkPx("C image: upright split x<500 near the boundary = red", 495, 130, 255, 0, 0, 2);
    checkPx("C image: upright split x>500 near the boundary = green", 505, 130, 0, 255, 0, 2);
    checkPx("C image: upright split x<500 bottom near the boundary = blue", 495, 200, 0, 0, 255, 2);
    checkPx("C image: upright split x>500 bottom near the boundary = yellow", 505, 200, 255, 255, 0, 2);
    checkPx("C image: clipped by the slanted top-left edge (outside shape)", 410, 100, E, E, E, 2);
    checkPx("C image: clipped by the slanted right/bottom edge (outside shape)", 600, 225, E, E, E, 2);

    // D: tint (0.5,1,1) + source right half + Cover, AABB {660,90,200,150};
    //    green top (0,255,0); yellow bottom * tint = (127..128,255,0); split y=165.
    checkPx("D tint/source: top = green * (0.5,1,1)", 760, 120, 0, 255, 0, 2);
    checkPx("D tint/source: bottom = yellow * (0.5,1,1)", 760, 210, 127, 255, 0, 3);
    checkPx("D tint/source: bottom region above the split is still green", 760, 156, 0, 255, 0, 2);

    // E: alpha 0.5 green over env 16 -> (8, 135..136, 8)
    checkPx("E alpha: green tint alpha 0.5 over (16,16,16)", 760, 360, 8, 136, 8, 4);

    // I: drawSkewedImage CSS box {60,300,220,70}, red quadrant Stretch.
    checkPx("I drawSkewedImage: inside = red", 100, 320, 255, 0, 0, 2);
    checkPx("I drawSkewedImage: outside the slanted top-left edge", 56, 310, E, E, E, 2);

    // F: gradient triangle: alpha 1 at x=380 -> 0 at x=620 (y=530), cyan.
    //    (420,530): alpha 0.833 -> (3,215,215); (470,530): 0.625 -> (6,165,165);
    //    (560,500): alpha 0.25 -> (12,76,76).
    checkPx("F triangle gradient: near the bright end", 420, 530, 3, 215, 215, 6);
    checkPx("F triangle gradient: middle", 470, 530, 6, 165, 165, 6);
    checkPx("F triangle gradient: near the transparent end", 560, 500, 12, 76, 76, 8);

    // G: alpha convex quad (white 0.5 over 16 -> 135..136).
    checkPx("G convex polygon: inside white alpha 0.5", 570, 370, 136, 136, 136, 3);
    checkPx("G convex polygon: outside the left slanted edge", 485, 370, E, E, E, 2);

    // H: placeholder gradient (dark palette top (61,78,96) -> bottom (37,49,61)),
    //    clipped to the slanted shape; (100,490) is at v~20.5/110.
    checkPx("H placeholder: gradient fill inside the slanted shape", 100, 490, 57, 73, 90, 7);
    checkPx("H placeholder: outside the slanted top-left edge", 70, 478, E, E, E, 3);

    stbi_image_free(img);
    std::printf("skew self-check: %d failure(s)\n", failures);
    return failures;
}

} // namespace

int main(int argc, char** argv) {
    bool screenshotMode = false;
    bool selfTestMode = false;
    bool skewDemoMode = false;
    std::string outDir = "build_t3";
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--screenshots") == 0) {
            screenshotMode = true;
        } else if (std::strcmp(argv[i], "--selftest") == 0) {
            selfTestMode = true;
        } else if (std::strcmp(argv[i], "--skew-demo") == 0) {
            skewDemoMode = true;
        } else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            outDir = argv[++i];
        }
    }

    // If the Mesa llvmpipe runtime (opengl32.dll) is bundled next to the exe, make
    // sure it uses the tested llvmpipe driver instead of the flaky D3D12/WARP one.
    const bool softwareGL = rb::platform::configureMesaSoftGL();
    std::printf("GL runtime  : %s\n", softwareGL ? "Mesa llvmpipe runtime next to exe (GALLIUM_DRIVER=llvmpipe)"
                                                 : "system OpenGL driver");

    std::string err;
    rb::platform::WindowOptions opts;
    opts.width = static_cast<int>(kWindowW);
    opts.height = static_cast<int>(kWindowH);
    opts.minWidth = 900;
    opts.minHeight = 640;
    opts.title = "RasterBeat — Render & UI Smoke";
    opts.resizable = true;
    opts.highDpi = true;
    opts.vsync = true;

    rb::platform::AppWindow app;
    if (!rb::platform::createAppWindow(opts, app, &err)) {
        std::fprintf(stderr, "[fatal] createAppWindow: %s\n", err.c_str());
        return 1;
    }
    const bool iconOk = rb::platform::setWindowIconFromPng(app.window, "doc/img/icon.png");
    const bool dwmDark = rb::platform::setDarkTitleBar(app.window, true);
    const bool dwmRound = rb::platform::setRoundedCorners(app.window, true);
    const bool micaOk = rb::platform::tryEnableMica(app.window, true);
    std::printf("platform    : icon=%s darkTitleBar=%s roundedCorners=%s mica=%s (unsupported = ignored, no crash)\n",
        iconOk ? "ok" : "FAILED", dwmDark ? "ok" : "unsupported", dwmRound ? "ok" : "unsupported",
        micaOk ? "enabled" : "unsupported/ignored");
    std::printf("system      : prefersDark=%d prefersReducedMotion=%d contentScale=%.2f\n",
        rb::platform::systemPrefersDarkMode() ? 1 : 0, rb::platform::systemPrefersReducedMotion() ? 1 : 0,
        rb::platform::windowContentScale(app.window));

    Renderer r;
    if (!r.init(app.window, &err)) {
        std::fprintf(stderr, "[fatal] Renderer::init: %s\n", err.c_str());
        rb::platform::destroyAppWindow(app);
        return 2;
    }
    std::printf("fonts       : %s\n", r.fontReport().c_str());
    std::printf("icons       : %s, win %dx%d (pixels %dx%d, scale %.2f)\n", r.iconsAvailable() ? "available" : "MISSING",
        static_cast<int>(r.logicalWidth()), static_cast<int>(r.logicalHeight()), r.pixelWidth(), r.pixelHeight(),
        r.contentScale());

    AppState st;
    st.window = app.window;
    st.systemReduced = rb::platform::systemPrefersReducedMotion();
    st.themeSel = rb::platform::systemPrefersDarkMode() ? 0 : 1;
    applyTheme(st);
    st.cover = r.loadTexture("doc/img/icon.png");
    if (st.cover.valid()) {
        st.coverBlur = r.blurTexture(st.cover, 30.0f);
        std::printf("cover       : doc/img/icon.png loaded (%dx%d), blurred copy %s (%dx%d)\n", st.cover.width(),
            st.cover.height(), st.coverBlur.valid() ? "ok" : "FAILED", st.coverBlur.width(), st.coverBlur.height());
    } else {
        std::printf("cover       : doc/img/icon.png NOT loaded (%s) - placeholder will be used\n", r.lastError().c_str());
    }

    UiContext ui(r);
    int rc = 0;
    if (skewDemoMode) {
        rc += runSkewDemo(r, outDir);
        std::printf("skew-demo   : %s\n", rc == 0 ? "all passed" : "FAILURES");
    }
    if (selfTestMode) {
        rc += runSelfTest(r, st, ui);
        std::printf("selftest    : %s\n", rc == 0 ? "all passed" : "FAILURES");
        ui.resetStates();
        ui.clearToasts();
    }
    if (screenshotMode) {
        const int shotFailures = runScreenshots(r, ui, st, outDir);
        rc += shotFailures;
        std::printf("screenshots : %s\n", shotFailures == 0 ? "all saved" : "FAILED");
    }
    if (!selfTestMode && !screenshotMode && !skewDemoMode) {
        rc = runInteractive(r, ui, st);
    }

    st.coverBlur.reset();
    st.cover.reset();
    r.shutdown();

    // Mesa llvmpipe (software OpenGL on this VM) hangs/corrupts inside
    // SDL_DestroyWindow; SDL_GL_DestroyContext and GL teardown are fine. Since the
    // OS reclaims everything on process exit, this smoke program skips
    // destroyAppWindow()/SDL_Quit and exits directly. On a machine with a real
    // OpenGL driver the normal path (destroyAppWindow + SDL_Quit) works; T4's app
    // can detect llvmpipe (or simply always _Exit after flushing) - see the report.
    std::fflush(stdout);
    std::fflush(stderr);
    std::_Exit(rc);
}
