// Fluent 3 pages: sidebar, chart library, settings and about.
//
// Play page drawing (stage / HUD / notes / overlays) lives in PlayPage.cpp.
// Layout targets 1280x800 and stays intact down to the 1120x700 minimum: the
// library grid drops from 3 to 2 columns, the detail cover shrinks, and the
// settings/about content scrolls when it does not fit.

#include "app/App.hpp"
#include "app/PathUtil.hpp"
#include "core/Motion.hpp"
#include "core/Version.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rb::app {
namespace {

using ui::ButtonOptions;
using ui::ButtonVariant;

namespace fs = std::filesystem;

constexpr float kSidebarW = 224.0f;
constexpr float kContentX = 256.0f;   // 224 + 32
constexpr float kRightMargin = 32.0f;
constexpr float kTopBody = 112.0f;    // first content row below the page header
constexpr float kBottomMargin = 24.0f;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

float easeOutCubic(float t) {
    t = clamp01(t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

std::string shorten(const std::string& text, std::size_t maxCodepoints) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0u) != 0x80u) {
            if (count == maxCodepoints) return text.substr(0, i) + "…";
            ++count;
        }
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

TextStyle bodyStyle(const ui::Theme& theme, Color color) {
    TextStyle style;
    style.size = theme.fontBody;
    style.color = color;
    return style;
}

// Draws a cover (or the Fluent placeholder when the texture is missing).
void drawCover(Renderer& renderer, Texture* texture, const Rect& rect, float radius, bool darkTheme,
    Color tint = Color::white()) {
    if (texture != nullptr && texture->valid()) {
        ImageOptions options;
        options.radius = radius;
        options.fit = ImageFit::Cover;
        options.tint = tint;
        renderer.drawImage(*texture, rect, options);
    } else {
        ImageOptions options;
        options.radius = radius;
        options.fit = ImageFit::Cover;
        options.tint = tint;
        options.placeholderLight = !darkTheme;
        renderer.drawImagePlaceholder(rect, radius, !darkTheme, &options);
    }
}

} // namespace

// ===========================================================================
// Sidebar
// ===========================================================================

void App::drawSidebar(double now) {
    (void)now;
    const float H = winH_;
    renderer_.fillRect({0.0f, 0.0f, kSidebarW, H}, theme_.layer);
    renderer_.fillRect({kSidebarW - 1.0f, 0.0f, 1.0f, H}, theme_.divider);

    // Brand block: project icon (from doc/img/icon.png, never redrawn) + name.
    const float padX = 24.0f;
    const Rect iconRect{padX, 26.0f, 40.0f, 40.0f};
    Texture* icon = texture(paths_.iconPng);
    drawCover(renderer_, icon, iconRect, 10.0f, theme_.isDark);
    renderer_.drawText("RasterBeat", padX + 50.0f, 29.0f,
        TextStyle{.size = 20.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary});
    renderer_.drawText("Phigros 读谱与游玩", padX + 50.0f, 56.0f,
        TextStyle{.size = 11.0f, .color = theme_.textSecondary, .letterSpacing = 0.3f});

    // Navigation.
    const float navX = 14.0f;
    const float navW = kSidebarW - 28.0f;
    const float navH = 42.0f;
    float y = 112.0f;
    struct NavEntry {
        Page page;
        const char* id;
        Icon icon;
        const char* label;
    };
    const NavEntry navs[] = {
        {Page::SongSelect, "nav.select", Icon::MusicNote, "选歌"},
        {Page::Library, "nav.library", Icon::Library, "谱面库"},
        {Page::Manager, "nav.manager", Icon::Search, "Manager · 搜谱"},
        {Page::Connect, "nav.connect", Icon::Home, "连接 · RKS"},
        {Page::Friends, "nav.friends", Icon::Game, "好友与社团"},
        {Page::Settings, "nav.settings", Icon::Settings, "设置"},
        {Page::About, "nav.about", Icon::Info, "关于"},
    };
    for (const NavEntry& entry : navs) {
        if (ui_.navItem(entry.id, {navX, y, navW, navH}, entry.icon, entry.label, page_ == entry.page)) {
            goToPage(entry.page);
        }
        y += navH + 6.0f;
    }

    // Footer: live clock status dot, version, non-official notice.
    const float bottom = H - 64.0f;
    renderer_.fillRect({padX, bottom - 14.0f, kSidebarW - padX * 2.0f, 1.0f}, theme_.divider);
    const Color statusColor = audioReady_ ? Color::hex(0x4ADE80) : theme_.warning;
    renderer_.fillCircle({padX + 4.0f, bottom + 9.0f}, 3.5f, statusColor);
    renderer_.drawText("音频时钟 · 确定性判定", padX + 14.0f, bottom + 2.0f,
        TextStyle{.size = 11.0f, .color = theme_.textSecondary});
    renderer_.drawText(std::string("v") + rb::kVersionString, padX, bottom + 24.0f,
        TextStyle{.size = 11.0f, .color = theme_.textTertiary});
    renderer_.drawText("非官方 · 非商业", kSidebarW - padX, bottom + 24.0f,
        TextStyle{.size = 11.0f, .color = theme_.textTertiary, .align = TextAlign::Right});
}

// ===========================================================================
// Library page
// ===========================================================================

void App::drawLibraryPage(double now, const Rect& content) {
    (void)content;
    const float right = winW_ - kRightMargin;
    const float bottom = winH_ - kBottomMargin;
    const LibraryEntry* selected = selectedEntry();

    // Ambient cover wash: the selected chart's blurred cover glows softly behind
    // the header so each song tints the page with its own palette.
    if (selected != nullptr) {
        if (Texture* wash = entryCover(*selected, true); wash != nullptr && wash->valid()) {
            ImageOptions options;
            options.radius = 300.0f;
            options.fit = ImageFit::Cover;
            options.tint = Color::white(theme_.isDark ? 0.17f : 0.10f);
            renderer_.drawImage(*wash, {winW_ - 460.0f, -230.0f, 620.0f, 620.0f}, options);
        }
    }

    // Header.
    renderer_.drawText("谱面库", kContentX, 34.0f,
        TextStyle{.size = 28.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary});
    renderer_.drawText("浏览本地曲库中的谱面，或导入社区谱面包；开始游玩请前往选歌页。", kContentX, 78.0f,
        TextStyle{.size = 13.0f, .color = theme_.textSecondary});
    {
        const float btnH = 38.0f;
        const float zipW = 140.0f;
        const float folderW = 152.0f;
        const Rect folderBtn{right - folderW, 42.0f, folderW, btnH};
        const Rect zipBtn{folderBtn.x - 10.0f - zipW, 42.0f, zipW, btnH};
        if (ui_.button("library.importZip", zipBtn, "导入 .pez",
                ButtonOptions{.variant = ButtonVariant::Primary, .icon = Icon::OpenFile})) {
            openPackageDialog();
        }
        if (ui_.button("library.importFolder", folderBtn, "导入文件夹",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::FolderOpen})) {
            openFolderDialog();
        }
    }

    // Body geometry.
    float bodyTop = kTopBody;
    if (!scanIssues_.empty()) {
        const Rect banner{kContentX, 106.0f, right - kContentX, 34.0f};
        renderer_.fillRoundRect(banner, 9.0f, withAlpha(theme_.warning, theme_.isDark ? 0.13f : 0.15f));
        renderer_.strokeRoundRect(banner, 9.0f, withAlpha(theme_.warning, 0.34f), 1.0f);
        renderer_.drawIcon(Icon::Warning, banner.x + 18.0f, banner.centerY(), 15.0f, theme_.warning);
        renderer_.drawText(std::to_string(scanIssues_.size()) + " 个谱面包无法读取，已跳过", banner.x + 34.0f,
            banner.centerY(), TextStyle{.size = 12.0f, .color = theme_.textPrimary, .valign = TextVAlign::Middle});
        renderer_.drawText(shorten(scanIssues_.front().error, 42), banner.right() - 14.0f, banner.centerY(),
            TextStyle{.size = 11.0f, .color = theme_.textSecondary, .align = TextAlign::Right,
                .valign = TextVAlign::Middle, .maxWidth = banner.w * 0.52f});
        bodyTop = 150.0f;
    }

    const float detailW = 308.0f;
    const Rect detail{right - detailW, bodyTop, detailW, bottom - bodyTop};
    const Rect grid{kContentX, bodyTop, detail.x - 20.0f - kContentX, bottom - bodyTop};
    const std::size_t count = entries_.size();

    if (count == 0) {
        // Empty library guidance.
        const float cx = grid.centerX();
        const float cy = grid.y + std::min(grid.h * 0.42f, 210.0f);
        renderer_.fillCircle({cx, cy}, 46.0f, withAlpha(theme_.accent, 0.12f));
        renderer_.drawIcon(Icon::Library, cx, cy, 36.0f, theme_.accent);
        renderer_.drawText("曲库还是空的", cx, cy + 66.0f,
            TextStyle{.size = 19.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary,
                .align = TextAlign::Center});
        renderer_.drawText("导入 .pez / .zip 谱面包或谱面文件夹，也可以把文件直接拖进窗口。", cx, cy + 100.0f,
            TextStyle{.size = 13.0f, .color = theme_.textSecondary, .align = TextAlign::Center,
                .maxWidth = grid.w - 60.0f});
        const float bw = 148.0f;
        const float by = cy + 134.0f;
        const Rect zipBtn{cx - bw - 6.0f, by, bw, 40.0f};
        const Rect folderBtn{cx + 6.0f, by, bw, 40.0f};
        if (ui_.button("library.empty.zip", zipBtn, "导入 .pez",
                ButtonOptions{.variant = ButtonVariant::Primary, .icon = Icon::OpenFile})) {
            openPackageDialog();
        }
        if (ui_.button("library.empty.folder", folderBtn, "导入文件夹",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::FolderOpen})) {
            openFolderDialog();
        }
    } else {
        // Responsive card grid: 3 columns on wide windows, 2 on the 1120 minimum.
        const float gap = 14.0f;
        const float gutter = 12.0f;  // space for the scrollbar
        const int cols = grid.w >= 620.0f ? 3 : 2;
        const float cardW = std::floor((grid.w - gutter - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
        const float coverSize = cardW - 16.0f;
        const float cardH = coverSize + 94.0f;
        const int items = static_cast<int>(count) + 1;  // + "import more" card
        const int rows = (items + cols - 1) / cols;
        const float contentH = static_cast<float>(rows) * cardH + static_cast<float>(rows - 1) * gap + 6.0f;

        auto drawCard = [&](std::size_t index, const Rect& card) {
            const LibraryEntry& entry = entries_[index];
            const bool isSelected = static_cast<int>(index) == selectedIndex_;
            const std::string id = "library.card." + entry.id;
            if (ui_.cardButton(id, card, isSelected, true, 14.0f)) selectEntry(entry.id, true);

            const Rect coverRect{card.x + 8.0f, card.y + 8.0f, coverSize, coverSize};
            drawCover(renderer_, entryCover(entry, false), coverRect, 10.0f, theme_.isDark);

            // Level badge on the cover.
            const std::string level = !entry.meta.level.empty()
                                          ? entry.meta.level
                                          : (entry.meta.hasDifficulty
                                                    ? "Lv." + std::to_string(static_cast<int>(std::lround(entry.meta.difficulty)))
                                                    : std::string());
            if (!level.empty()) {
                const std::string badgeText = shorten(level, 12);
                const float tw = renderer_.measureText(badgeText,
                    TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold}).width;
                const float pillW = tw + 16.0f;
                const float pillH = 22.0f;
                const Rect pill{coverRect.x + 8.0f, coverRect.y + 8.0f, pillW, pillH};
                renderer_.fillRoundRect(pill, pillH * 0.5f, Color::hex(0x080A10, 0.72f));
                renderer_.drawText(badgeText, pill.x + pillW * 0.5f, pill.y + pillH * 0.5f,
                    TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = Color::white(0.96f),
                        .align = TextAlign::Center, .valign = TextVAlign::Middle});
            }

            const float tx = card.x + 12.0f;
            const float tw = card.w - 24.0f;
            const std::string title = entry.meta.title.empty() ? entry.id : entry.meta.title;
            renderer_.drawText(title, tx, coverRect.bottom() + 10.0f,
                TextStyle{.size = 15.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary,
                    .maxWidth = tw});
            const std::string artist = entry.meta.artist.empty() ? "未知曲师" : entry.meta.artist;
            renderer_.drawText(artist, tx, coverRect.bottom() + 34.0f,
                TextStyle{.size = 12.0f, .color = theme_.textSecondary, .maxWidth = tw});

            const float metaY = card.bottom() - 24.0f;
            renderer_.drawText(std::to_string(entry.totalNotes) + " 音符", tx, metaY,
                TextStyle{.size = 11.0f, .color = theme_.textTertiary});
            renderer_.drawText(shorten(entry.formatLabel.empty() ? "谱面" : entry.formatLabel, 14), card.right() - 12.0f,
                metaY, TextStyle{.size = 11.0f, .color = theme_.textTertiary, .align = TextAlign::Right});

            // Selected ring in the song's own accent colour.
            if (isSelected) {
                renderer_.strokeRoundRect(card, 14.0f, withAlpha(entryAccent(entry), 0.85f), 1.6f);
            }
        };

        auto drawImportMore = [&](const Rect& card) {
            if (ui_.cardButton("library.importMore", card, false, true, 14.0f)) openPackageDialog();
            renderer_.strokeRoundRect(card.inset(8.0f), 10.0f, withAlpha(theme_.strokeStrong, 0.55f), 1.1f);
            const float cx = card.centerX();
            const float cy = card.y + 8.0f + coverSize * 0.5f;
            renderer_.fillCircle({cx, cy}, 28.0f, withAlpha(theme_.accent, 0.14f));
            renderer_.drawIcon(Icon::Add, cx, cy, 24.0f, theme_.accent);
            renderer_.drawText("导入更多谱面", cx, cy + 46.0f,
                TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary,
                    .align = TextAlign::Center});
            renderer_.drawText("支持 .pez / .zip / 谱面文件夹", cx, cy + 70.0f,
                TextStyle{.size = 11.0f, .color = theme_.textSecondary, .align = TextAlign::Center,
                    .maxWidth = card.w - 28.0f});
            renderer_.drawText("也可以直接拖入窗口", cx, cy + 90.0f,
                TextStyle{.size = 11.0f, .color = theme_.textTertiary, .align = TextAlign::Center});
        };

        const float scrollY = ui_.beginScroll("library.grid", grid, contentH, 56.0f);
        for (int i = 0; i < items; ++i) {
            const int row = i / cols;
            const int col = i % cols;
            const Rect card{grid.x + static_cast<float>(col) * (cardW + gap),
                grid.y - scrollY + static_cast<float>(row) * (cardH + gap), cardW, cardH};
            if (i < static_cast<int>(count)) {
                drawCard(static_cast<std::size_t>(i), card);
            } else {
                drawImportMore(card);
            }
        }
        ui_.endScroll();
    }

    // ---- detail panel ------------------------------------------------------
    const float selP = screenshotMode_ ? 1.0f : easeOutCubic(clamp01(static_cast<float>((now - selectionChangedAt_) / 0.22)));
    renderer_.pushOpacity(0.35f + 0.65f * selP);
    renderer_.pushTransform(0.0f, (1.0f - selP) * 8.0f, 1.0f);
    ui_.card(detail, 16.0f, true);

    if (selected == nullptr) {
        renderer_.drawIcon(Icon::Library, detail.centerX(), detail.centerY() - 18.0f, 32.0f, theme_.textTertiary);
        renderer_.drawText("尚未选择谱面", detail.centerX(), detail.centerY() + 22.0f,
            TextStyle{.size = 14.0f, .color = theme_.textSecondary, .align = TextAlign::Center});
        renderer_.drawText("从左侧选择一张谱面，或先导入谱面包。", detail.centerX(), detail.centerY() + 46.0f,
            TextStyle{.size = 12.0f, .color = theme_.textTertiary, .align = TextAlign::Center,
                .maxWidth = detail.w - 40.0f});
    } else {
        const LibraryEntry& entry = *selected;
        const float innerX = detail.x + 18.0f;
        const float innerW = detail.w - 36.0f;
        const std::string reason = unplayableReason(entry);
        const float errorH = reason.empty() ? 0.0f : 28.0f;
        const float fixedBelow = 14.0f + 30.0f + 20.0f + 10.0f + 1.0f + 10.0f + 7.0f * 25.0f + 8.0f + 44.0f + 18.0f;
        const float coverSize = std::clamp(detail.h - 18.0f - fixedBelow - errorH, 120.0f, 272.0f);
        const Rect coverRect{detail.x + (detail.w - coverSize) * 0.5f, detail.y + 18.0f, coverSize, coverSize};
        drawCover(renderer_, entryCover(entry, false), coverRect, 12.0f, theme_.isDark);

        const float titleY = coverRect.bottom() + 14.0f;
        const std::string title = entry.meta.title.empty() ? entry.id : entry.meta.title;
        renderer_.drawText(title, innerX, titleY,
            TextStyle{.size = 21.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary, .maxWidth = innerW});
        const float artistY = titleY + 32.0f;
        renderer_.drawIcon(Icon::MusicNote, innerX + 7.0f, artistY + 9.0f, 13.0f, theme_.textSecondary);
        renderer_.drawText(entry.meta.artist.empty() ? "未知曲师" : entry.meta.artist, innerX + 22.0f, artistY,
            TextStyle{.size = 13.0f, .color = theme_.textSecondary, .maxWidth = innerW - 22.0f});

        const float dividerY = artistY + 22.0f;
        renderer_.fillRect({innerX, dividerY, innerW, 1.0f}, theme_.divider);

        const float rowsY = dividerY + 10.0f;
        const float labelW = 52.0f;
        auto row = [&](int index, const char* label, const std::string& value) {
            const float y = rowsY + static_cast<float>(index) * 25.0f;
            renderer_.drawText(label, innerX, y, TextStyle{.size = 12.0f, .color = theme_.textTertiary});
            renderer_.drawText(value, innerX + labelW, y + 0.0f,
                TextStyle{.size = 13.0f, .color = theme_.textPrimary, .maxWidth = innerW - labelW});
        };
        const std::string formatLabel = entry.formatLabel.empty() ? "谱面" : entry.formatLabel;
        // Show the format's level tag from the metadata string when it differs
        // from the raw level (keeps "IN Lv.11" as the badge, "Phigros v3" as format).
        row(0, "谱师", entry.meta.charter.empty() ? "—" : entry.meta.charter);
        row(1, "画师", entry.meta.illustrator.empty() ? "—" : entry.meta.illustrator);
        row(2, "等级", entry.meta.level.empty() ? "—" : entry.meta.level);
        row(3, "物量", std::to_string(entry.totalNotes) + " 音符 · " + std::to_string(entry.totalJudgements) + " 判定点");
        row(4, "时长", formatDuration(entry.duration) + (entry.audioDurationKnown ? "" : "（谱面长度）"));
        row(5, "格式", formatLabel);
        row(6, "来源", entry.readOnly ? "内置演示曲目" : "用户曲库");

        if (!reason.empty()) {
            const Rect errRect{innerX, rowsY + 7.0f * 25.0f + 4.0f, innerW, 26.0f};
            renderer_.fillRoundRect(errRect, 8.0f, withAlpha(theme_.danger, theme_.isDark ? 0.15f : 0.12f));
            renderer_.strokeRoundRect(errRect, 8.0f, withAlpha(theme_.danger, 0.35f), 1.0f);
            renderer_.drawIcon(Icon::Warning, errRect.x + 16.0f, errRect.centerY(), 13.0f, theme_.danger);
            renderer_.drawText(reason, errRect.x + 30.0f, errRect.centerY(),
                TextStyle{.size = 12.0f, .color = theme_.textPrimary, .valign = TextVAlign::Middle,
                    .maxWidth = errRect.w - 40.0f});
        }

        // The library is browse/import only: playing starts from the song-select
        // page, so this panel shows a passive hint instead of a start button.
        const float hintY = detail.bottom() - 18.0f - 24.0f;
        renderer_.drawIcon(Icon::MusicNote, innerX + 7.0f, hintY + 9.0f, 13.0f, theme_.textTertiary);
        renderer_.drawText("开始游玩请前往「选歌」页", innerX + 22.0f, hintY,
            TextStyle{.size = 12.0f, .color = theme_.textTertiary});
    }

    renderer_.popTransform();
    renderer_.popOpacity();
}

// ===========================================================================
// Settings page
// ===========================================================================

void App::drawSettingsPage(double now, const Rect& content) {
    (void)content;
    const float right = winW_ - kRightMargin;
    const float bottom = winH_ - kBottomMargin;

    renderer_.drawText("设置", kContentX, 34.0f,
        TextStyle{.size = 28.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary});
    renderer_.drawText("调整游玩手感、音频与外观；修改会自动保存。", kContentX, 78.0f,
        TextStyle{.size = 13.0f, .color = theme_.textSecondary});

    const float resetW = 132.0f;
    const Rect resetBtn{right - resetW, 42.0f, resetW, 38.0f};
    if (ui_.button("settings.reset", resetBtn, "重置默认",
            ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::Refresh})) {
        resetSettingsToDefaults();
    }
    // "Saved" confirmation that fades out after a save.
    const float savedAge = static_cast<float>(now - savedAt_);
    if (savedAt_ > 0.0 && savedAge < 1.8f) {
        const float alpha = std::clamp((1.8f - savedAge) / 0.4f, 0.0f, 1.0f);
        const float tw = renderer_.measureText("已保存", TextStyle{.size = 12.0f}).width;
        renderer_.drawIcon(Icon::CheckMark, resetBtn.x - 14.0f - tw - 10.0f, resetBtn.centerY(), 13.0f,
            withAlpha(theme_.success, alpha));
        renderer_.drawText("已保存", resetBtn.x - 14.0f, resetBtn.centerY(),
            TextStyle{.size = 12.0f, .color = withAlpha(theme_.success, alpha), .align = TextAlign::Right,
                .valign = TextVAlign::Middle});
    }

    const float availW = right - kContentX;
    const float colGap = 20.0f;
    const float colW = std::floor((availW - colGap) * 0.5f);
    const float leftX = kContentX;
    const float rightX = kContentX + colW + colGap;
    const float scrollTop = 108.0f;
    const float scrollH = bottom - scrollTop;

    // ---- card heights -------------------------------------------------------
    const float cardPlayers = lowSpec_ ? 260.0f : 190.0f;
    const float cardAudio = 244.0f;
    const float cardAppearance = 178.0f;
    const float cardLibrary = 204.0f;
    // Resource pack card: builtin + scanned packs in a two-column chip grid.
    const int packRows = (1 + static_cast<int>(packs_.size()) + 1) / 2;
    const float packChipsH = static_cast<float>(packRows) * 42.0f + static_cast<float>(std::max(0, packRows - 1)) * 8.0f;
    const float cardPacks = 90.0f + packChipsH;
    const float leftColumnBottom = cardPlayers + 16.0f + cardAudio;
    const float rightColumnBottom = cardAppearance + 16.0f + cardLibrary + 16.0f + cardPacks;
    const float contentH = std::max(leftColumnBottom, rightColumnBottom) + 10.0f;

    const float scrollY = ui_.beginScroll("settings.scroll", {kContentX, scrollTop, availW, scrollH}, contentH, 56.0f);

    // ---- drawing helpers ----------------------------------------------------
    auto groupTitle = [&](const Rect& card, Icon icon, const char* title) {
        renderer_.drawIcon(icon, card.x + 29.0f, card.y + 32.0f, 18.0f, theme_.accent);
        renderer_.drawText(title, card.x + 48.0f, card.y + 21.0f,
            TextStyle{.size = 16.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
    };
    auto sliderRow = [&](const Rect& card, float y, const char* id, const char* label, const char* valueText,
                         const char* desc, float& value, float minValue, float maxValue, float step) {
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        renderer_.drawText(label, x, y, TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
        renderer_.drawText(valueText, x + w, y + 1.0f,
            TextStyle{.size = 13.0f, .weight = FontWeight::SemiBold, .color = theme_.accent, .align = TextAlign::Right});
        renderer_.drawText(desc, x, y + 24.0f,
            TextStyle{.size = 11.0f, .color = theme_.textSecondary, .maxWidth = w});
        return ui_.slider(id, {x, y + 44.0f, w, 28.0f}, value, minValue, maxValue, step);
    };
    auto toggleRow = [&](const Rect& card, float y, const char* id, const char* label, const char* desc, bool& value) {
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        renderer_.drawText(label, x, y, TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
        renderer_.drawText(desc, x, y + 24.0f,
            TextStyle{.size = 11.0f, .color = theme_.textSecondary, .maxWidth = w - 56.0f});
        const Rect sw{x + w - 40.0f, y - 1.0f, 46.0f, 28.0f};
        return ui_.toggleSwitch(id, sw, value);
    };

    // ---- left: 游玩 ---------------------------------------------------------
    {
        const Rect card{leftX, scrollTop - scrollY, colW, cardPlayers};
        ui_.card(card, 16.0f, true);
        groupTitle(card, Icon::Game, "游玩");
        const float rowY = card.y + 60.0f;
        if (toggleRow(card, rowY, "settings.autoplay", "自动演示",
                "仅单人模式生效，不计成绩和本地 RKS。", settings_.autoplay)) markSettingsDirty(now);
        if (lowSpec_ && toggleRow(card, rowY + 64, "settings.confirm", "已了解后果",
                "低于建议配置（8 GB / 4 线程），对战可能卡顿或掉帧。", settings_.lowSpecAccepted)) {
            if (!settings_.lowSpecAccepted) settings_.multiplayer = false;
            markSettingsDirty(now);
        }
        if (toggleRow(card, rowY + (lowSpec_ ? 130 : 64), "settings.duel", "多人对战",
                "选歌后可选同机双打、局域网联机或单人。", settings_.multiplayer)) {
            if (lowSpec_ && !settings_.lowSpecAccepted) {
                settings_.multiplayer = false;
                drawToast("请先确认「已了解后果」", ui::ToastKind::Warning);
            }
            markSettingsDirty(now);
        }
    }

    // ---- left: 音频 ---------------------------------------------------------
    {
        const Rect card{leftX, scrollTop - scrollY + cardPlayers + 16.0f, colW, cardAudio};
        ui_.card(card, 16.0f, true);
        groupTitle(card, Icon::Volume, "音频");
        const float rowY = card.y + 60.0f;

        char offsetText[32];
        std::snprintf(offsetText, sizeof(offsetText), "%+d ms", static_cast<int>(std::lround(settings_.audioOffsetMs)));
        if (sliderRow(card, rowY, "settings.audioOffset", "音频偏移", offsetText,
                "正值让谱面相对音频延后，负值提前；判定与视觉同步平移。", settings_.audioOffsetMs,
                kAudioOffsetMinMs, kAudioOffsetMaxMs, 5.0f)) {
            markSettingsDirty(now);
        }
        char volumeText[32];
        std::snprintf(volumeText, sizeof(volumeText), "%d%%", static_cast<int>(std::lround(settings_.volume * 100.0f)));
        if (sliderRow(card, rowY + 92.0f, "settings.volume", "音乐音量", volumeText,
                "使用音频设备实时生效，并写入设置。", settings_.volume, 0.0f, 1.0f, 0.01f)) {
            if (audioReady_) audio_.setVolume(settings_.volume);
            markSettingsDirty(now);
        }
    }

    // ---- right: 外观 --------------------------------------------------------
    {
        const Rect card{rightX, scrollTop - scrollY, colW, cardAppearance};
        ui_.card(card, 16.0f, true);
        groupTitle(card, Icon::Settings, "外观");
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;

        // Theme segmented control.
        const float y1 = card.y + 60.0f;
        renderer_.drawText("主题", x, y1, TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
        renderer_.drawText("深色为默认；切换后标题栏与界面即时同步。", x, y1 + 24.0f,
            TextStyle{.size = 11.0f, .color = theme_.textSecondary, .maxWidth = w - 160.0f});
        int themeSel = settings_.theme == "light" ? 1 : 0;
        const Rect segRect{x + w - 152.0f, y1 - 6.0f, 152.0f, 34.0f};
        if (ui_.segmented("settings.theme", segRect, {"深色", "浅色"}, themeSel)) {
            settings_.theme = themeSel == 0 ? "dark" : "light";
            applySettings(true);
            markSettingsDirty(now);
        }

        // Reduced motion toggle.
        if (toggleRow(card, y1 + 66.0f, "settings.reduceMotion", "减少动效",
                "关闭界面过渡与动效，状态变化立即生效。", settings_.reduceMotion)) {
            applySettings(false);
            markSettingsDirty(now);
        }
    }

    // ---- right: 谱面库 ------------------------------------------------------
    {
        const Rect card{rightX, scrollTop - scrollY + cardAppearance + 16.0f, colW, cardLibrary};
        ui_.card(card, 16.0f, true);
        groupTitle(card, Icon::Library, "谱面库");
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        const float y = card.y + 60.0f;
        const std::string pathText = pathToUtf8(paths_.chartsDir);

        renderer_.drawText("曲库路径", x, y, TextStyle{.size = 14.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
        renderer_.drawText(pathText, x, y + 24.0f,
            TextStyle{.size = 12.0f, .color = theme_.textSecondary, .maxWidth = w});
        ui_.tooltip("settings.path.tip", {x, y + 20.0f, w, 20.0f}, pathText);

        int userCount = 0;
        int bundledCount = 0;
        for (const auto& entry : entries_) {
            if (entry.readOnly) ++bundledCount;
            else ++userCount;
        }
        const std::string countText = "共 " + std::to_string(entries_.size()) + " 首 · 内置演示 " +
                                      std::to_string(bundledCount) + " 首 · 用户导入 " + std::to_string(userCount) + " 首";
        renderer_.drawText(countText, x, y + 52.0f,
            TextStyle{.size = 12.0f, .color = theme_.textSecondary, .maxWidth = w});

        const float btnY = y + 82.0f;
        if (ui_.button("settings.openFolder", {x, btnY, 150.0f, 38.0f}, "打开文件夹",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::FolderOpen})) {
            if (!platform::openFolder(pathToUtf8(paths_.chartsDir))) {
                drawToast("无法打开曲库文件夹", ui::ToastKind::Error, 3.0f);
            }
        }
        if (ui_.button("settings.rescan", {x + 160.0f, btnY, 128.0f, 38.0f}, "重新扫描",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::Refresh})) {
            rescanLibrary(true);
        }
    }

    // ---- right: 资源包 (optional community note / hit-fx skins) --------------
    {
        const Rect card{rightX, scrollTop - scrollY + cardAppearance + 16.0f + cardLibrary + 16.0f, colW, cardPacks};
        ui_.card(card, 16.0f, true);
        groupTitle(card, Icon::Picture, "资源包");
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        const std::string desc = packs_.empty()
                                     ? "未发现资源包：将 Phira 格式包放入用户数据目录的 respacks 文件夹（或 assets/presets）后重新扫描。"
                                     : "当前：" + packDisplayName() + " · 缺少贴图时回退内置绘制；不会改动判定与时间轴。";
        renderer_.drawText(desc, x, card.y + 48.0f,
            TextStyle{.size = 11.0f, .color = theme_.textSecondary, .maxWidth = w});

        const float gap = 10.0f;
        const float chipW = std::floor((w - gap) * 0.5f);
        const float chipH = 42.0f;
        const float rowGap = 8.0f;
        const float chipsY = card.y + 74.0f;
        auto drawChip = [&](int slot, const std::string& id, const std::string& name, const std::string& author,
                            Texture* preview, Icon fallbackIcon) {
            const int col = slot % 2;
            const int row = slot / 2;
            const Rect chip{x + static_cast<float>(col) * (chipW + gap), chipsY + static_cast<float>(row) * (chipH + rowGap),
                chipW, chipH};
            const bool selected = (activePackId_ == id);
            const std::string chipId = "settings.pack." + (id.empty() ? std::string("builtin") : id);
            if (ui_.cardButton(chipId, chip, selected, false, 10.0f)) selectPack(id);
            const Rect thumb{chip.x + 6.0f, chip.y + 6.0f, 30.0f, 30.0f};
            if (preview != nullptr && preview->valid()) {
                ImageOptions io;
                io.radius = 7.0f;
                io.fit = ImageFit::Cover;
                renderer_.drawImage(*preview, thumb, io);
            } else {
                renderer_.fillRoundRect(thumb, 7.0f, withAlpha(theme_.accent, 0.14f));
                renderer_.drawIcon(fallbackIcon, thumb.centerX(), thumb.centerY(), 15.0f, theme_.accent);
            }
            const float textX = chip.x + 44.0f;
            const float textW = chip.w - 44.0f - (selected ? 26.0f : 10.0f);
            renderer_.drawText(name, textX, chip.y + 6.0f,
                TextStyle{.size = 12.5f, .weight = FontWeight::SemiBold,
                    .color = selected ? theme_.textPrimary : theme_.textPrimary, .maxWidth = textW});
            renderer_.drawText(author, textX, chip.y + 24.0f,
                TextStyle{.size = 10.0f, .color = theme_.textTertiary, .maxWidth = textW});
            if (selected) {
                renderer_.drawIcon(Icon::CheckMark, chip.right() - 15.0f, chip.centerY(), 12.0f, theme_.accent);
            }
        };

        drawChip(0, "", "内置（Fluent 绘制）", "不加载社区贴图", nullptr, Icon::Star);
        int slot = 1;
        for (const respack::ResourcePack& pack : packs_) {
            Texture* preview = nullptr;
            if (!pack.previewFile.empty()) {
                const fs::path previewPath = pack.root / pathFromUtf8(pack.previewFile);
                if (fs::exists(previewPath)) preview = texture(previewPath);
            }
            drawChip(slot, pack.id, pack.name.empty() ? pack.id : pack.name,
                pack.author.empty() ? "未署名作者" : pack.author, preview, Icon::MusicNote);
            ++slot;
        }
    }

    ui_.endScroll();
}

// ===========================================================================
// About page
// ===========================================================================

void App::drawAboutPage(double now, const Rect& content) {
    (void)now;
    (void)content;
    const float right = winW_ - kRightMargin;
    const float bottom = winH_ - kBottomMargin;
    const float availW = right - kContentX;

    renderer_.drawText("关于", kContentX, 34.0f,
        TextStyle{.size = 28.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary});
    renderer_.drawText("RasterBeat 的定位、声明与当前里程碑。", kContentX, 78.0f,
        TextStyle{.size = 13.0f, .color = theme_.textSecondary});

    const float scrollTop = 108.0f;
    const float scrollH = bottom - scrollTop;
    const float base = availW - 32.0f;
    const float leftW = std::floor(base * 0.38f);
    const float midW = std::floor(base * 0.33f);
    const float rightW = base - leftW - midW;
    const float gap = 16.0f;
    const float brandH = 140.0f;
    const float cardsH = 484.0f;
    const float contentH = brandH + gap + cardsH + 8.0f;

    const float scrollY = ui_.beginScroll("about.scroll", {kContentX, scrollTop, availW, scrollH}, contentH, 56.0f);
    const float y0 = scrollTop - scrollY;

    // ---- brand card ---------------------------------------------------------
    {
        const Rect card{kContentX, y0, availW, brandH};
        ui_.card(card, 16.0f, true);
        const Rect iconRect{card.x + 26.0f, card.y + 30.0f, 80.0f, 80.0f};
        drawCover(renderer_, texture(paths_.iconPng), iconRect, 18.0f, theme_.isDark);

        renderer_.drawText("RasterBeat", card.x + 126.0f, card.y + 26.0f,
            TextStyle{.size = 30.0f, .weight = FontWeight::Bold, .color = theme_.textPrimary});
        const float titleW = renderer_.measureText("RasterBeat",
            TextStyle{.size = 30.0f, .weight = FontWeight::Bold}).width;
        const Rect verPill{card.x + 126.0f + titleW + 14.0f, card.y + 34.0f, 66.0f, 24.0f};
        renderer_.fillRoundRect(verPill, 12.0f, theme_.accentSubtle);
        renderer_.strokeRoundRect(verPill, 12.0f, withAlpha(theme_.accent, 0.35f), 1.0f);
        renderer_.drawText(std::string("v") + rb::kVersionString, verPill.centerX(), verPill.centerY(),
            TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = theme_.accent,
                .align = TextAlign::Center, .valign = TextVAlign::Middle});
        renderer_.drawText("个人 · 非官方 · 非商业的 Windows 原生 Phigros 读谱器", card.x + 126.0f, card.y + 68.0f,
            TextStyle{.size = 13.0f, .color = theme_.textSecondary, .maxWidth = card.w - 126.0f - 340.0f});
        renderer_.drawText("读谱 / 游玩 / 自动演示 / 社区谱面导入 · Fluent 3 界面", card.x + 126.0f, card.y + 92.0f,
            TextStyle{.size = 12.0f, .color = theme_.textTertiary, .maxWidth = card.w - 126.0f - 340.0f});

        const float btnH = 42.0f;
        const float ghW = 170.0f;
        const float backW = 132.0f;
        const Rect ghBtn{card.right() - 26.0f - ghW, card.y + 48.0f, ghW, btnH};
        const Rect backBtn{ghBtn.x - 10.0f - backW, card.y + 48.0f, backW, btnH};
        if (ui_.button("about.github", ghBtn, "GitHub 仓库",
                ButtonOptions{.variant = ButtonVariant::Primary, .icon = Icon::Link, .radius = 10.0f})) {
            if (!platform::openUrl("https://github.com/CookieTZH/RasterBeat")) {
                drawToast("无法打开浏览器，请手动访问 github.com/CookieTZH/RasterBeat", ui::ToastKind::Warning, 4.0f);
            }
        }
        if (ui_.button("about.back", backBtn, "返回曲库",
                ButtonOptions{.variant = ButtonVariant::Secondary, .icon = Icon::Back, .radius = 10.0f})) {
            goToPage(Page::Library);
        }
    }

    // ---- three information cards -------------------------------------------
    const float cardY = y0 + brandH + gap;
    auto bulletList = [&](float x, float& y, float w, const char* const* items, int count, Color bulletColor,
                          Color textColor, float size = 12.5f) {
        for (int i = 0; i < count; ++i) {
            renderer_.fillCircle({x + 4.0f, y + 9.0f}, 2.4f, bulletColor);
            const TextStyle style{.size = size, .color = textColor, .maxWidth = w - 18.0f, .wrap = true};
            const TextMetrics metrics = renderer_.drawText(items[i], x + 16.0f, y, style);
            y += metrics.height + 7.0f;
        }
    };
    auto sectionTitle = [&](float x, float& y, const char* text) {
        renderer_.drawText(text, x, y, TextStyle{.size = 15.0f, .weight = FontWeight::SemiBold, .color = theme_.textPrimary});
        y += 26.0f;
    };

    // Card 1: 简介 + 声明
    {
        const Rect card{kContentX, cardY, leftW, cardsH};
        ui_.card(card, 16.0f, true);
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        float y = card.y + 20.0f;
        sectionTitle(x, y, "简介");
        {
            const char* intro =
                "RasterBeat 是个人、非官方、非商业的 Windows 原生 Phigros 读谱器，面向想在自己的电脑上读谱、游玩与导入社区谱面的玩家。"
                "当前构建聚焦首个可运行里程碑：可游玩的读谱 / 游玩 + Fluent 3 界面 + 社区谱面导入。";
            const TextStyle style{.size = 12.5f, .color = theme_.textSecondary, .maxWidth = w, .wrap = true, .lineHeight = 20.0f};
            const TextMetrics m = renderer_.drawText(intro, x, y, style);
            y += m.height + 16.0f;
        }
        sectionTitle(x, y, "声明");
        static const char* const statements[] = {
            "个人、非官方、非商业项目，与 Phigros 官方及其开发团队无关。",
            "不包含任何官方 Phigros 图片、音频、字体、Logo 或谱面素材；演示曲目、封面与谱面均为原创合成 / 绘制。",
            "社区谱面版权归原作者所有；导入仅用于本机个人读谱与游玩。",
            "品牌图标为项目方提供（doc/img/icon.png 与 rasterbeat.ico），本项目未重绘。",
        };
        bulletList(x, y, w, statements, 4, theme_.accent, theme_.textSecondary);
    }

    // Card 2: 技术栈 + 核心设计
    {
        const Rect card{kContentX + leftW + gap, cardY, midW, cardsH};
        ui_.card(card, 16.0f, true);
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        float y = card.y + 20.0f;
        sectionTitle(x, y, "技术栈");
        {
            static const char* const chips[] = {"C++20", "SDL3 3.4.22", "OpenGL 3.3", "miniaudio", "miniz", "stb", "nlohmann/json"};
            float cx = x;
            float cy = y;
            for (const char* chip : chips) {
                const float tw = renderer_.measureText(chip, TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold}).width;
                const float pillW = tw + 20.0f;
                if (cx + pillW > x + w) {
                    cx = x;
                    cy += 30.0f;
                }
                const Rect pill{cx, cy, pillW, 24.0f};
                renderer_.fillRoundRect(pill, 8.0f, withAlpha(theme_.accent, theme_.isDark ? 0.13f : 0.11f));
                renderer_.strokeRoundRect(pill, 8.0f, withAlpha(theme_.accent, 0.28f), 1.0f);
                renderer_.drawText(chip, pill.centerX(), pill.centerY(),
                    TextStyle{.size = 11.0f, .weight = FontWeight::SemiBold, .color = theme_.accent,
                        .align = TextAlign::Center, .valign = TextVAlign::Middle});
                cx += pillW + 8.0f;
            }
            y = cy + 24.0f + 16.0f;
        }
        sectionTitle(x, y, "核心设计");
        static const char* const designs[] = {
            "音频时钟是唯一主时钟：判定与输入时间戳来自 AudioEngine::songTime()，由音频帧消费推导；QPC 仅用于画面插值。",
            "确定性判定：同一输入序列与时间戳得到同一结果，与帧率无关；GameSession 不读墙上时钟。",
            "Fluent 3 界面与 Windows 11 官方动效：Direct Entrance / Existing Elements / Gentle Exit 与 167 / 250 / 333 ms。",
            "原创演示内容：3 首合成曲目、3 张程序化封面与 3 张官方 v3 谱面，无官方素材。",
            "社区谱面：官方 v3 / v1 JSON、RPE / .pez / .zip 与谱面文件夹，导入后保存到用户曲库。",
        };
        bulletList(x, y, w, designs, 5, theme_.accent, theme_.textSecondary, 12.0f);
    }

    // Card 3: 当前里程碑 + 路线图
    {
        const Rect card{kContentX + leftW + gap + midW + gap, cardY, rightW, cardsH};
        ui_.card(card, 16.0f, true);
        const float x = card.x + 20.0f;
        const float w = card.w - 40.0f;
        float y = card.y + 20.0f;
        sectionTitle(x, y, "当前构建已实现");
        static const char* const current[] = {
            "谱面库 / 设置 / 关于 / 游玩四个页面",
            "原创演示曲目、封面与谱面（内置只读）",
            "官方 v3 / v1、RPE、.pez / .zip、文件夹导入",
            "DFJK / Space / 鼠标 / 触摸 / 自动演示",
            "暂停、重开、结算、设置持久化",
            "音频时钟驱动判定与输入时间戳",
        };
        bulletList(x, y, w, current, 6, theme_.success, theme_.textSecondary, 12.0f);
        y += 10.0f;
        sectionTitle(x, y, "规划中（尚未实现）");
        static const char* const roadmap[] = {
            "节点式玩法编辑器",
            "Lua 谱面扩展",
            "谱面编辑器与作品打包",
            "在线曲库 / 排行 / 分享",
        };
        bulletList(x, y, w, roadmap, 4, theme_.textTertiary, theme_.textTertiary, 12.0f);
        y += 6.0f;
        renderer_.drawText("文档入口：doc/README.md", x, y, TextStyle{.size = 11.0f, .color = theme_.textTertiary});
    }

    ui_.endScroll();
}

} // namespace rb::app
