// PhiStyle.hpp — 全站样式常量（颜色 / 圆角 / 阴影 / 时长 / 通用布局）。
//
// 所有数值都来自 phira 源码，逐条标注来源；实现时直接引用本文件，
// 不要在界面代码里另写魔法数字。单位：长度为 Phira 单位，时长为秒。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §1.3–§1.9、§2。
#pragma once

#include "PhiUnits.hpp"

namespace rb::phi::style {

// ---------------------------------------------------------------------------
// 颜色
// ---------------------------------------------------------------------------

inline constexpr Color kWhite = Color::white();
inline constexpr Color kBlack = Color::black();

/// 主题底色（对话框 / 弹窗 / 通用按钮的填充）：#2a323c（prpr/src/ui.rs:985）。
inline constexpr Color kThemeBackground = Color::hex(0x2A323C);
/// 强调色（开关、选中态）：#2196f3（prpr/src/ui.rs:982）。
inline constexpr Color kThemeAccent = Color::hex(0x2196F3);

/// 半透明黑：卡片底部遮罩、弹窗背景、未选中按钮底色。
[[nodiscard]] inline constexpr Color semiBlack(float alpha) noexcept { return Color::black(alpha); }
/// 半透明白：提示文字、分割线、加载指示。
[[nodiscard]] inline constexpr Color semiWhite(float alpha) noexcept { return Color::white(alpha); }

/// 按钮文字（选中态）：prpr/src/ui.rs:359 —— Color(0.3, 0.3, 0.3)。
inline constexpr Color kButtonTextChosen = Color{0.3f, 0.3f, 0.3f, 1.0f};
/// 按钮底色（未选中态）：semi_black(0.4)，prpr/src/ui.rs:352。
[[nodiscard]] inline constexpr Color buttonFillUnchosen() noexcept { return semiBlack(0.4f); }

/// 曲库 / 歌曲卡片选中高亮：rgb(30, 136, 229)（§3.4）。
inline constexpr Color kSelectedBlue = Color::hex(0x1E88E5);

/// 章节卡片难度色（§3.10）：EZ / HD / IN。
inline constexpr Color kDifficultyEasy = Color::hex(0x16A34A);
inline constexpr Color kDifficultyHard = Color::hex(0xF97316);
inline constexpr Color kDifficultyIn = Color::hex(0xDC2626);

/// 结算按钮（§4.11）。
inline constexpr Color kEndingContinue = Color::hex(0x3F51B5);
inline constexpr Color kEndingRetry = Color::hex(0x78909C);

/// 消息条四色（prpr/src/ui/billboard.rs:25-32）。
inline constexpr Color kMessageInfo = Color{0.16f, 0.71f, 0.96f, 1.0f};
inline constexpr Color kMessageWarn = Color{1.0f, 0.66f, 0.15f, 1.0f};
inline constexpr Color kMessageOk = Color{0.40f, 0.73f, 0.42f, 1.0f};
inline constexpr Color kMessageError = Color{0.96f, 0.26f, 0.21f, 1.0f};

/// 对话框 / 弹窗的遮罩：全屏黑 60%（prpr/src/ui/dialog.rs:218）。
inline constexpr Color kDialogDim = Color::black(0.6f);

/// 卡片底部「由浅到深」遮罩：顶部透明 → 底部黑 60%（§3.4）。
inline constexpr Color kCardScrimTop = Color::black(0.0f);
inline constexpr Color kCardScrimBottom = Color::black(0.6f);

// ---------------------------------------------------------------------------
// 圆角 / 阴影
// ---------------------------------------------------------------------------

/// DRectButton 默认阴影（prpr/src/ui/shadow.rs:52-60）。
struct ShadowConfig {
    float elevation = 0.005f;  ///< 模糊半径（单位）；按下时乘以 progress 缩小
    float radius = 0.005f;     ///< 圆角
    float base = 0.7f;         ///< 阴影不透明度
};

inline constexpr ShadowConfig kShadow{};

/// 常用圆角。
inline constexpr float kRadiusButton = 0.01f;   ///< 对话框窗口、按钮（dialog.rs:245）
inline constexpr float kRadiusCard = 0.02f;     ///< 歌曲卡片、加载卡片
inline constexpr float kRadiusPill = 0.05f;     ///< 胶囊 / 头像

// ---------------------------------------------------------------------------
// 按钮
// ---------------------------------------------------------------------------

/// DRectButton 按下 / 松开动画时长（prpr/src/ui.rs:296）。
inline constexpr float kButtonTime = 0.2f;
/// 按下时整体缩放 = 1 - (1 - progress) × 0.04 → 最小 0.96（ui.rs:320）。
inline constexpr float kButtonPressShrink = 0.04f;
/// 松手后阴影 / 下沉量恢复的下移量：(1 - progress) × 0.004（ui.rs:340）。
inline constexpr float kButtonPressDy = 0.004f;
/// 长按判定：按住 0.5 秒且移动不超过 0.02 单位（ui.rs:245-248）。
inline constexpr float kLongTouchTime = 0.5f;
inline constexpr float kLongTouchSlop = 0.02f;
/// 输入框为空时提示文字的透明度（ui.rs:401）。
inline constexpr float kHintAlpha = 0.7f;

// ---------------------------------------------------------------------------
// 滚动（prpr/src/ui/scroll.rs）
// ---------------------------------------------------------------------------

inline constexpr float kScrollThreshold = 0.03f;  ///< 判定为「拖动」的最小位移
inline constexpr float kScrollFrictionBase = 0.5f;  ///< 每 0.4 秒速度减半：v *= 0.5^(dt/0.4)
inline constexpr float kScrollFrictionTime = 0.4f;
inline constexpr float kScrollBounceK = 4.0f;     ///< 回弹系数：v += (target - pos) * K * dt
/// 不绘制滚动条；内容超出范围时两端回弹。

// ---------------------------------------------------------------------------
// 对话框（prpr/src/ui/dialog.rs）
// ---------------------------------------------------------------------------

inline constexpr float kDialogWidth = 1.0f;        ///< 2 × WIDTH_RADIO（0.5）
inline constexpr float kDialogMaxHeightRatio = 0.7f;  ///< 窗口高 ≤ 2·top × 0.7
inline constexpr float kDialogRadius = 0.01f;
inline constexpr float kDialogPadding = 0.02f;
inline constexpr float kDialogButtonHeight = 0.09f;
inline constexpr float kDialogTitleSize = 0.95f;   ///< 粗体
inline constexpr float kDialogMessageSize = 0.5f;
inline constexpr float kDialogLinkRowHeight = 0.08f;
/// 对话框结果：按钮下标；-1 = 点击窗口外；-2 = 点击正文。
inline constexpr int kDialogOutside = -1;
inline constexpr int kDialogBody = -2;

// ---------------------------------------------------------------------------
// 弹出菜单 Popup（phira/src/popup.rs:27-43、105-152）
// ---------------------------------------------------------------------------

inline constexpr float kPopupRowHeight = 0.1f;
inline constexpr float kPopupTextSize = 0.6f;
inline constexpr float kPopupLeftPad = 0.024f;    ///< 文字左内边距
inline constexpr float kPopupInTime = 0.4f;       ///< 展开 / 收起动画时长
inline constexpr float kPopupDistance = 0.04f;    ///< 展开时的滑动距离
inline constexpr float kPopupRadius = 0.01f;
inline constexpr float kPopupElevation = 0.01f;   ///< 阴影模糊比按钮大一倍
inline constexpr float kPopupDividerAlpha = 0.7f; ///< 行间分割线：semi_white(0.7)，高 0.002
inline constexpr float kPopupChosenFeather = 0.007f;  ///< 选中行底色内缩
/// 宽度由调用方给出；高度 = 行数 × 0.1。

// ---------------------------------------------------------------------------
// 消息条 Billboard（prpr/src/ui/billboard.rs）
// ---------------------------------------------------------------------------

inline constexpr float kMessageOutTime = 0.8f;
inline constexpr float kMessagePadding = 0.02f;   ///< 距屏幕右 / 上边缘
inline constexpr float kMessageHeight = 0.1f;
inline constexpr float kMessageRowStep = 0.12f;    ///< h + 0.02
inline constexpr float kMessageTextPad = 0.014f;
inline constexpr float kMessageTextSize = 0.64f;
inline constexpr float kMessageMaxWidth = 0.8f;
inline constexpr float kMessageProgressHeight = 0.01f;  ///< 底部剩余时间条，白 30%
inline constexpr float kMessageIconBlockAlpha = 0.4f;   ///< 图标底块，白 40%
inline constexpr float kMessageSmoothingTime = 0.1f;    ///< 行位置平滑：0.5^(dt/0.1)

// ---------------------------------------------------------------------------
// 标签页 Tabs（phira/src/tabs.rs，§1.8）
// ---------------------------------------------------------------------------

/// 左侧竖排标签的起始矩形：(-0.92, -top + 0.18, 0.2, 0.11)。
[[nodiscard]] inline URect tabsItemRect(float top, int index) noexcept {
    return {-0.92f, -top + 0.18f + 0.125f * static_cast<float>(index), 0.2f, 0.11f};
}
inline constexpr float kTabsStep = 0.125f;
/// 标签内容区：(-0.7, -top + 0.15, 1.67, 2·top - 0.18)。
[[nodiscard]] inline URect tabsContentRect(float top) noexcept { return {-0.7f, -top + 0.15f, 1.67f, 2.0f * top - 0.18f}; }

// ---------------------------------------------------------------------------
// 转场
// ---------------------------------------------------------------------------

/// Fader：页栈内切换——旧页上滑淡出，新页自下而上滑入并淡入（phira/src/page.rs:238-300）。
inline constexpr float kFaderTime = 0.7f;
inline constexpr float kFaderOffset = 0.2f;   ///< 滑动距离（单位）
inline constexpr float kFaderStagger = 0.04f;  ///< 错峰
/// SFader：场景切换的黑场（page.rs:380-420）。
inline constexpr float kSFaderTime = 0.35f;

/// 3D 倾斜（phira/src/threed.rs）：绕 Y 轴 ±0.08 rad，透视距离 2.5。
inline constexpr float kTiltAngle = 0.08f;
inline constexpr float kTiltPerspective = 2.5f;

/// 减少动态效果（PREFER_REDUCED_MOTION）：为真时按钮不缩放、转场改为淡入淡出。
inline constexpr bool kPreferReducedMotionDefault = false;

} // namespace rb::phi::style
