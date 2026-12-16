// PhiScreens.hpp — 各界面（场景 / 页面）的接口与布局常量。
//
// 每个界面都给出「布局矩形 + 动画时长 + 绘制顺序」，实现者照着画即可，
// 不需要再回头读 Phira 源码。数值单位：Phira 单位 / 秒。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §3、§4.11。
#pragma once

#include <string>
#include <vector>

#include "PhiAssets.hpp"
#include "PhiData.hpp"
#include "PhiScene.hpp"
#include "PhiStyle.hpp"
#include "PhiUnits.hpp"
#include "PhiWidgets.hpp"

namespace rb::phi {

// ===========================================================================
// 根场景 MainScene（phira/src/scene/main.rs）
// ===========================================================================

/// 根场景：背景插画 + 条纹着色器 + 页栈 + 标题 + 返回键 + 全局叠加层。
class IMainScene : public IScene {
public:
    /// 条纹着色器参数（main.rs:861-911）：斜向条纹缓慢流动，整体提亮 7%。
    struct Stripes {
        float angle = 0.66f;      ///< 条纹方向（弧度）
        float period = 0.02f;     ///< 条纹周期
        float bandWidth = 0.012f; ///< 亮带宽度
        float brighten = 0.07f;   ///< 叠加的白色比例
        float speed = 0.025f;     ///< 时间流速（time × 0.025 取模 2π）
    };

    /// 渲染顺序（main.rs:759-840）：
    ///   1. 背景插画铺满全屏（Cover）+ 条纹着色器；
    ///   2. 页栈：转场中先画旧页（distance × -0.6，反向滑出），再画新页（fader.sub = true）；
    ///   3. 标题（旧页标题随转场淡出，新页标题自下而上滑入）；
    ///   4. 返回键（页栈深度 ≥ 2 时显示，矩形见 backRect()，随转场从上方滑入）；
    ///   5. 当前页的 renderTop()；
    ///   6. 导入 / 批量导入的 full_loading。
    /// 返回键被点击 → 弹出当前页（fader.back）；页栈为空时返回键 = 退出确认。

    [[nodiscard]] virtual std::size_t pageCount() const = 0;
    [[nodiscard]] virtual IPage& currentPage() = 0;
    virtual void pushPage(std::shared_ptr<IPage> page, float t) = 0;
    virtual void popPage(float t) = 0;
};

// ===========================================================================
// 主菜单 HomePage（phira/src/page/home.rs）
// ===========================================================================

class IHomePage : public IPage {
public:
    struct Layout {
        /// 开始游戏大按钮：(0, -0.33, 0.83, 0.45)，DRectButton + 阴影。
        static constexpr URect kStartButton{0.0f, -0.33f, 0.83f, 0.45f};
        /// 第二行按钮（设置 / 曲库 / 章节 等），位于大按钮下方。
        static constexpr float kSecondRowY = -0.33f + 0.45f + 0.03f;
        static constexpr float kSecondRowHeight = 0.12f;
        /// 头像：圆心 (0.92, -top + 0.08)，半径 0.05。
        static constexpr float kAvatarX = 0.92f;
        static constexpr float kAvatarTopOffset = 0.08f;
        static constexpr float kAvatarRadius = 0.05f;
        /// 插画轮播：每张 4 秒，擦除切换 1.2 秒。
        static constexpr float kCarouselInterval = 4.0f;
        static constexpr float kCarouselWipe = 1.2f;
    };

    /// 渲染顺序：背景插画轮播（擦除式切换）→ 角色面板 → 第二行按钮 → 开始按钮 → 头像。
    /// 点击开始按钮 → 进入曲库页；点击头像 → ProfileScene。
    virtual void setIllustrations(std::vector<rb::Texture> illustrations) = 0;
};

// ===========================================================================
// 曲库 LibraryPage + 歌曲卡片网格 ChartsView（phira/src/page/library.rs、charts_view.rs）
// ===========================================================================

/// 歌曲卡片网格。
class IChartsView {
public:
    struct Layout {
        static constexpr int kColumns = 4;
        static constexpr float kRowHeight = 0.3f;      ///< 行高（含间距）
        static constexpr float kPadding = 0.013f;      ///< 卡片内边距 / 卡片间距
        static constexpr float kZoomTime = 0.4f;       ///< 选中卡片放大转场时长（ease-out quart）
        static constexpr float kLabelSize = 0.32f;     ///< 曲名 / 曲师字号
        static constexpr float kLevelSize = 0.32f;     ///< 难度标签字号
    };

    virtual ~IChartsView() = default;
    virtual void setItems(std::vector<ChartItem> items) = 0;
    /// 卡片内容（§3.4）：
    ///   * 圆角 0.02 的插画（Cover 适配）；
    ///   * 底部由浅到深的遮罩（顶部透明 → 底部黑 60%）；
    ///   * 左下：曲名（白色，单行压缩）+ 曲师（半透明白）；
    ///   * 右上：难度标签（如 "IN Lv.15"，白底深色字的小胶囊）；
    ///   * 选中态：蓝色描边 rgb(30,136,229)；
    ///   * 按下缩放，点击后以 0.4s ease-out quart 放大铺满全屏并进入歌曲详情。
    virtual void render(ICanvas& canvas, float t, const URect& area, float scrollOffset) = 0;
    virtual bool touch(const Touch& touch, float t) = 0;
    [[nodiscard]] virtual int selectedIndex() const = 0;
};

class ILibraryPage : public IPage {
public:
    struct Layout {
        static constexpr float kSearchWidth = 0.53f;   ///< 搜索框宽度
        static constexpr float kToolIcon = 0.08f;      ///< 右侧工具按钮边长
        static constexpr float kToolSpacing = 0.03f;   ///< 工具按钮间距
        static constexpr float kPageSize = 0.32f;      ///< 分页按钮字号
    };

    /// 渲染顺序：标题 → 搜索框（DRectButton + 输入）→ 右侧工具按钮列（排序 / 筛选 / 导入 / 导出 / 刷新）
    /// → 卡片网格（ChartsView，可滚动）→ 分页指示。
    [[nodiscard]] virtual IChartsView& chartsView() = 0;
    virtual void setFilter(const ChartFilter& filter) = 0;
    virtual void setOrder(ChartOrder order) = 0;
};

// ===========================================================================
// 歌曲详情 SongScene（phira/src/scene/song.rs）
// ===========================================================================

/// 侧栏类型与宽度（song.rs:274-282）。
enum class SidePanelKind : std::uint8_t { Edit, Leaderboard, Info, Mods };
[[nodiscard]] inline constexpr float sidePanelWidth(SidePanelKind kind) noexcept {
    switch (kind) {
    case SidePanelKind::Edit: return 0.9f;
    case SidePanelKind::Leaderboard: return 0.94f;
    case SidePanelKind::Info: return 0.75f;
    case SidePanelKind::Mods: return 0.8f;
    }
    return 0.75f;
}

class ISongScene : public IScene {
public:
    struct Layout {
        // 标题区
        static constexpr float kTitleSize = 1.2f;          ///< 曲名（粗体）
        static constexpr float kTitleMaxWidth = 0.57f;     ///< 曲名最大宽度（减去返回键右边界）
        static constexpr float kTitleGap = 0.02f;          ///< 曲名距返回键右边缘
        static constexpr float kArtistSize = 0.5f;         ///< 曲师
        static constexpr float kArtistAlpha = 0.8f;
        static constexpr float kArtistGap = 0.03f;         ///< 曲师距返回键下边缘
        // 左下：评级 + 分数
        static constexpr URect kRankIcon{-0.94f, 0.0f, 0.25f, 0.25f};  ///< 实际 y = top - 0.25 - 0.06
        static constexpr float kRankIconBottomPad = 0.06f;
        static constexpr float kScoreSize = 1.2f;          ///< 7 位分数（PGR 数字体）
        static constexpr float kScoreGap = 0.01f;
        static constexpr float kAccSize = 0.7f;            ///< 准确率 "xx.xx%"
        static constexpr float kAccAlpha = 0.7f;
        // 右下：开始按钮
        static constexpr float kPlaySize = 0.26f;
        static constexpr float kPlayPad = 0.08f;           ///< 距右 / 下边缘
        static constexpr float kPlayIconInset = 0.04f;     ///< 图标内缩
        static constexpr float kPlayFillAlpha = 0.3f;      ///< 按钮底色 semi_white(0.3)
        // 右上：工具条
        static constexpr float kToolIcon = 0.08f;
        static constexpr float kToolSpacing = 0.03f;
        static constexpr float kToolEdgePad = 0.03f;
        // 侧栏
        static constexpr float kSideSlideTime = 0.32f;     ///< 侧栏滑入时长
        static constexpr float kCurtainIn = 0.2f;          ///< 进入玩法前的幕布
        static constexpr float kCurtainOut = 0.4f;
    };

    /// 评级图标矩形（y 依赖 top）：(-0.94, top - 0.31, 0.25, 0.25)。
    [[nodiscard]] static URect rankIconRect(float top) noexcept {
        return {-0.94f, top - Layout::kRankIconBottomPad - Layout::kRankIcon.w, Layout::kRankIcon.w, Layout::kRankIcon.h};
    }
    /// 开始按钮矩形：(1 - 0.34, top - 0.34, 0.26, 0.26)。
    [[nodiscard]] static URect playButtonRect(float top) noexcept {
        return {1.0f - Layout::kPlayPad - Layout::kPlaySize, top - Layout::kPlayPad - Layout::kPlaySize,
            Layout::kPlaySize, Layout::kPlaySize};
    }

    /// 渲染顺序（song.rs:2700-2810）：
    ///   1. 插画背景（全屏 Cover）+ 压暗；
    ///   2. 返回键 + 曲名（size 1.2）+ 曲师（size 0.5，semi_white(0.8)）；
    ///   3. 左下：评级图标（Fit）→ 7 位分数（size 1.2，锚点 (0,1) 位于图标右缘 + 0.01、图标中心高度）
    ///      → 准确率（size 0.7，锚点 (0,0)，semi_white(0.7)）；
    ///   4. 右下：开始按钮（DRectButton 阴影 + semi_white(0.3) 圆角底 + 内缩 0.04 的 play/download 图标）；
    ///   5. 右上工具条（从右向左：菜单 / 信息 / 收藏 / …，图标 0.08，间距 0.03）；
    ///   6. 侧栏（按 SidePanelKind 的宽度从右侧滑入，0.32s）。
    /// 点击开始按钮 → 幕布（0.2s 压黑 + 0.4s 揭开）→ LoadingScene。
    virtual void setChart(const ChartItem& item, const Record* record) = 0;
    virtual void openSidePanel(SidePanelKind kind, float t) = 0;
    virtual void closeSidePanel(float t) = 0;
};

// ===========================================================================
// 加载 LoadingScene（prpr/src/scene/loading.rs）
// ===========================================================================

class ILoadingScene : public IScene {
public:
    struct Layout {
        /// 居中卡片：(-0.65, -0.7·top, 1.3, 1.4·top)。
        [[nodiscard]] static URect card(float top) noexcept { return {-0.65f, -0.7f * top, 1.3f, 1.4f * top}; }
        static constexpr float kFadeIn = 0.6f;      ///< 卡片淡入
        static constexpr float kMinDuration = 1.0f; ///< 最短显示时间
        static constexpr float kSlideOut = 1.4f;    ///< 卡片滑出
        static constexpr float kWait = 0.4f;        ///< 滑出后的等待
    };

    /// 卡片内容：上部插画（圆角）+ 下部信息条（曲名 / 难度 / 加载圈）+ 右下转圈 + 底部提示语。
    /// 时序：0.6s 淡入 → 资源就绪且至少满 1.0s → 1.4s 滑出 → 0.4s 后进入玩法场景。
    virtual void setChart(const ChartItem& item) = 0;
    /// 资源是否已就绪（音频、插画、谱面）。
    [[nodiscard]] virtual bool ready() const = 0;
};

// ===========================================================================
// 结算 EndingScene（prpr/src/scene/ending.rs）
// ===========================================================================

class IEndingScene : public IScene {
public:
    struct Layout {
        /// 开场扇形擦除：圆心 (-0.55, 1.2)，张角 1.8 rad。
        static constexpr Vec2 kSectorCenter{-0.55f, 1.2f};
        static constexpr float kSectorAngle = 1.8f;
        /// 整体倾斜布局：主区斜率 0.4、副区斜率 1.9。
        static constexpr float kSkewMain = 0.4f;
        static constexpr float kSkewSub = 1.9f;
        /// 分数：7 位逐位滚动，size 1.5（PGR 数字体）。
        static constexpr float kScoreSize = 1.5f;
        static constexpr int kScoreDigits = 7;
        /// 判定统计 / 最大连击用平行四边形，斜率 4.75。
        static constexpr float kParallelogramSlope = 4.75f;
        /// 按钮 0.25 × 0.1。
        static constexpr float kButtonW = 0.25f;
        static constexpr float kButtonH = 0.1f;
        static constexpr float kExitTime = 0.5f;  ///< 退出动画
    };

    /// 渲染顺序（ending.rs:246-698）：
    ///   1. 扇形擦入（以 kSectorCenter 为圆心、张角 1.8 rad 的扇形裁剪展开）；
    ///   2. 插画背景 + 压暗；
    ///   3. 倾斜布局：左「分数 + 评级图标」，右「PERFECT / GOOD / BAD / MISS 四行 + 最大连击平行四边形」；
    ///   4. RKS 变化、状态徽标（FC / AP / 新纪录）与 Mod 徽标；
    ///   5. 玩家徽章（头像 + 名字）；
    ///   6. 按钮：继续（#3F51B5）、重试（#78909C），尺寸 0.25 × 0.1；
    ///   7. 退出时 0.5s 淡出 / 擦除，回到歌曲详情。
    virtual void setResult(const Record& record, const Record* previousBest, bool isNewBest) = 0;
    /// 继续（返回歌曲详情）。
    virtual void onContinue() = 0;
    /// 重试（重新进入玩法）。
    virtual void onRetry() = 0;
};

// ===========================================================================
// 设置 SettingsPage（phira/src/page/settings.rs）
// ===========================================================================

class ISettingsPage : public IPage {
public:
    struct Layout {
        static constexpr float kRowHeight = 0.15f;      ///< 每行高度
        static constexpr float kControlW = 0.26f;       ///< 右侧控件宽
        static constexpr float kControlH = 0.1f;        ///< 右侧控件高
        static constexpr float kLabelSize = 0.5f;
        static constexpr float kDescSize = 0.36f;
        static constexpr float kOnOffSize = 0.5f;       ///< ON / OFF 文本按钮字号
    };

    /// 渲染顺序：标题 → 分组标题 → 每行（左侧标签 + 说明，右侧控件）：
    ///   * Toggle：ON / OFF 文本按钮（选中 = 白底深字）；
    ///   * Slider：轨道 + 圆点 + 数值；
    ///   * Choice：DRectButton，点击弹出 Popup。
    virtual void setItems(std::vector<SettingItem> items) = 0;
    [[nodiscard]] virtual std::vector<SettingItem>& items() = 0;
};

// ===========================================================================
// 资源包 RespackPage（phira/src/page/respack.rs）
// ===========================================================================

class IRespackPage : public IPage {
public:
    struct Layout {
        /// 左侧列表：(-0.92, contentRect.y, 0.47, contentRect.h)。
        [[nodiscard]] static URect list(const URect& contentRect) noexcept {
            return {-0.92f, contentRect.y, 0.47f, contentRect.h};
        }
        static constexpr float kRowHeight = 0.12f;
        static constexpr float kPreviewInset = 0.03f;   ///< 右侧预览区内缩
    };

    /// 渲染顺序：标题 → 左侧资源包列表（选中项高亮）→ 右侧预览（音符 / 打击特效样例 + 演示判定线）
    /// → 底部按钮（导入 / 删除）。
    virtual void setItems(std::vector<ResPackItem> items) = 0;
};

// ===========================================================================
// 个人资料 ProfileScene / 章节 ChapterScene / 解锁 UnlockScene
// ===========================================================================

class IProfileScene : public IScene {
public:
    struct Layout {
        static constexpr float kAvatarRadius = 0.09f;
        static constexpr float kNameSize = 0.8f;
        static constexpr float kStatSize = 0.5f;
        static constexpr float kStatRowHeight = 0.12f;
    };
    /// 渲染顺序：背景插画 → 头像 + 名字 + RKS → 统计行（通关 / FC / AP）→ 简介 → 返回键。
    virtual void setPlayer(const PlayerInfo& player) = 0;
};

class IChapterScene : public IScene {
public:
    struct Layout {
        static constexpr float kCardW = 0.5f;
        static constexpr float kCardH = 0.3f;
        static constexpr float kCardGap = 0.04f;
        static constexpr float kTitleSize = 0.6f;
    };
    /// 卡片：0.5 × 0.3，插画 + 标题 + 难度色条（EZ #16A34A / HD #F97316 / IN #DC2626）。
    virtual void setChapters(std::vector<ChartItem> charts) = 0;
};

class IUnlockScene : public IScene {
public:
    /// 章节解锁视频：全屏播放 + 跳过按钮，播放结束后进入章节页。
    virtual void setVideo(const std::filesystem::path& file) = 0;
    virtual void skip() = 0;
};

} // namespace rb::phi
