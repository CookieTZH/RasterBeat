// PhiWidgets.hpp — 画布抽象（ICanvas）与全部 UI 控件的接口契约。
//
// 约定：
//   * 所有控件只在 Phira 单位下工作；ICanvas 内部转调 rb::Renderer（逻辑像素）。
//   * 控件方法体由实现者提供；这里的声明就是 DeepSeek 的实现清单。
//   * 数值常量集中在 style::（PhiStyle.hpp），控件自身不再写魔法数字。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §1、§2。
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "PhiScene.hpp"
#include "PhiStyle.hpp"
#include "PhiUnits.hpp"
#include "render/Texture.hpp"

namespace rb {
class Renderer;
}

namespace rb::phi {

// ---------------------------------------------------------------------------
// 文本参数
// ---------------------------------------------------------------------------

/// 文本绘制参数（对应 prpr 的 DrawText）。
struct TextParams {
    Vec2 pos{};                          ///< 单位坐标（配合 anchor 定位）
    Anchor anchor{0.0f, 0.0f};           ///< (0,0)=左上，(1,1)=右下，(0.5,0.5)=中心
    float size = 0.5f;                   ///< Phira 字号；像素字号 = 0.04 · size · 视口宽
    Color color = Color::white();
    FontId font = FontId::Default;       ///< 默认 / 粗体 / PGR 数字体
    float maxWidth = 0.0f;               ///< >0 时单行压缩到该宽度（单位）
    bool multiline = false;              ///< true 时在 maxWidth 处换行
    bool noBaseline = true;              ///< true：y 为行框顶；false：y 为基线
    float letterSpacing = 0.0f;          ///< 额外字距（单位）
};

/// 文本度量结果（单位）。
struct TextLayout {
    URect rect{};      ///< 文本实际占用的矩形（已按 anchor 定位）
    float width = 0.0f;
    float height = 0.0f;
};

// ---------------------------------------------------------------------------
// 画布
// ---------------------------------------------------------------------------

/// 在 Phira 单位下绘制的画布。实现类内部持有 rb::Renderer 并做单位换算。
class ICanvas {
public:
    virtual ~ICanvas() = default;

    [[nodiscard]] virtual const View& view() const = 0;
    [[nodiscard]] virtual rb::Renderer& renderer() = 0;
    /// 当前累计透明度（阴影 base 需要乘以它）。
    [[nodiscard]] virtual float alpha() const = 0;

    // --- 作用域（Phira 的 ui.scope / ui.dx / ui.dy / ui.alpha / ui.scissor）---
    /// 平移（单位）。可嵌套。
    virtual void pushOffset(float dx, float dy) = 0;
    /// 以 center 为中心缩放（等比）。用于按钮按下 0.96、卡片放大转场。
    virtual void pushScale(Vec2 center, float scale) = 0;
    /// 叠加透明度（与外层相乘）。
    virtual void pushAlpha(float alpha) = 0;
    /// 裁剪矩形（radius > 0 时为圆角裁剪）。
    virtual void pushClip(const URect& rect, float radius = 0.0f) = 0;
    /// 弹出最近一次 push*（三类栈按 push 顺序统一弹出）。
    virtual void popScope() = 0;

    // --- 形状 ---
    virtual void fillRect(const URect& rect, Color color) = 0;
    /// 圆角矩形；fillBottom 与 fill 不同时为纵向渐变。
    virtual void fillRoundRect(const URect& rect, float radius, Color fill, Color fillBottom) = 0;
    virtual void strokeRoundRect(const URect& rect, float radius, Color color, float width) = 0;
    /// 圆角矩形阴影（Phira 的 rounded_rect_shadow）：elevation=模糊，base=不透明度。
    virtual void drawShadow(const URect& rect, float radius, float elevation, float base) = 0;
    virtual void fillCircle(Vec2 center, float radius, Color color) = 0;
    virtual void strokeCircle(Vec2 center, float radius, float width, Color color) = 0;
    /// 圆弧描边（加载指示器）。角度为弧度，0 = 正上方，顺时针。
    virtual void drawArc(Vec2 center, float radius, float startAngle, float sweep, float width, Color color) = 0;
    virtual void drawLine(Vec2 a, Vec2 b, float width, Color color) = 0;
    /// 任意凸多边形填充（平行四边形、扇形三角形带）。需要 Renderer 扩展，见 §5.4。
    virtual void fillPolygon(const Vec2* points, int count, Color color) = 0;

    // --- 图片 ---
    /// 目标矩形 + 圆角 + 染色 + 适配方式 + 源矩形（0..1）。
    virtual void drawImage(const rb::Texture& texture, const URect& dst, float radius, Color tint, ImageFit fit,
        const Rect& source = {}) = 0;
    /// 精灵帧绘制（音符、打击特效）：src 为归一化源矩形，rotation 为弧度（绕 dst 中心）。
    virtual void drawSprite(const rb::Texture& texture, const URect& dst, const Rect& src, Color tint,
        float rotation = 0.0f) = 0;

    // --- 文本 ---
    [[nodiscard]] virtual TextLayout measureText(std::string_view utf8, const TextParams& params) = 0;
    virtual void drawText(std::string_view utf8, const TextParams& params) = 0;

    // --- 便利方法（建议在基类里用上面的原语实现）---
    /// 以「主色 / 副色」绘制标题 + 副标题（Phira 的 main_sub_colors：副色 alpha = 主色 × 0.64）。
    virtual void drawTitleSub(const std::string& title, const std::string& sub, Vec2 pos, Anchor anchor, float size,
        bool useBlack) = 0;
};

// ---------------------------------------------------------------------------
// RectButton：命中状态机（prpr/src/ui.rs:160-233）
// ---------------------------------------------------------------------------

/// 规则：Started 落在矩形内 → 捕获；Moved 移出 → 取消；Ended 仍在矩形内 → 返回 true。
class RectButton {
public:
    /// 每帧渲染时登记本帧的命中矩形（单位）。
    virtual void set(const URect& rect) = 0;
    [[nodiscard]] virtual bool contains(Vec2 pos) const = 0;
    [[nodiscard]] virtual bool touching() const = 0;
    virtual void cancel() = 0;
    /// 返回 true 表示「点击成立」。
    virtual bool touch(const Touch& touch) = 0;

    /// 长按：按住 0.5s 且位移 ≤ 0.02（ui.rs:235-266）。state 跨帧保存。
    struct LongTouchState {
        bool active = false;
        Vec2 startPos{};
        float startTime = 0.0f;
    };
    virtual bool longTouch(const Touch& touch, float t, LongTouchState& state) = 0;
    virtual bool updateLongTouch(float t, LongTouchState& state) = 0;
};

// ---------------------------------------------------------------------------
// DRectButton：立体按钮（prpr/src/ui.rs:282-491）
// ---------------------------------------------------------------------------

/// 行为：
///   * 按下 / 松开各用 0.2s 过渡，progress 从 0（按下）到 1（松开）；
///   * 整体绕中心缩放 1 - (1 - progress) × 0.04；
///   * 阴影 elevation × progress，并整体下移 (1 - progress) × 0.004；
///   * 触发时播放 button 音效（noSound() 关闭）；
///   * 减少动态效果开启时不缩放。
class DRectButton {
public:
    virtual ~DRectButton() = default;

    [[nodiscard]] virtual float progress(float t, bool preferReducedMotion = false) = 0;
    /// 命中测试（内部含 RectButton）。返回 true 表示点击成立。
    virtual bool touch(const Touch& touch, float t) = 0;
    virtual bool longTouch(const Touch& touch, float t, RectButton::LongTouchState& state) = 0;
    /// 下一帧重新登记命中矩形。
    virtual void invalidate() = 0;

    // --- 渲染变体 ---
    /// 绘制阴影 + 自定义内容。content 收到「已缩放后的圆角矩形」。
    using Content = std::function<void(ICanvas&, const URect&)>;
    virtual void renderShadow(ICanvas& canvas, const URect& rect, float t, const Content& content) = 0;
    /// 居中文本按钮：选中 = 白底 + 深灰字；未选中 = semi_black(0.4) + 白字。
    virtual void renderText(ICanvas& canvas, const URect& rect, float t, const std::string& text, float size, bool chosen) = 0;
    /// 同上，但文字颜色可指定。
    virtual void renderTextColor(ICanvas& canvas, const URect& rect, float t, const std::string& text, float size,
        bool chosen, Color color) = 0;
    /// 左对齐文本（左侧留 0.02），带透明度。
    virtual void renderTextLeft(ICanvas& canvas, const URect& rect, float t, float alpha, const std::string& text,
        float size, bool chosen) = 0;
    /// 输入框外观：为空时用 0.7 透明度显示 hint。
    virtual void renderInput(ICanvas& canvas, const URect& rect, float t, const std::string& text,
        const std::string& hint, float size) = 0;

    // --- 配置 ---
    virtual void setRadius(float radius) = 0;
    virtual void setElevation(float elevation) = 0;
    virtual void setBase(float base) = 0;
    virtual void setPlaySound(bool play) = 0;
};

// ---------------------------------------------------------------------------
// Scroll：惯性滚动（prpr/src/ui/scroll.rs）
// ---------------------------------------------------------------------------

/// 无滚动条；超过 0.03 位移才算拖动；摩擦 v *= 0.5^(dt/0.4)；越界回弹 K = 4。
class Scroll {
public:
    virtual ~Scroll() = default;
    /// 视口尺寸（单位）。
    virtual void setSize(Vec2 size) = 0;
    /// 外部坐标系换算（用于把全局触摸换到本地），可选。
    virtual void setMatrix(bool hasMatrix, Vec2 offset) = 0;
    virtual bool touch(const Touch& touch, float t) = 0;
    virtual void update(float t) = 0;
    /// 绘制内容：content 内部自行按当前偏移绘制，返回内容总尺寸。
    using Content = std::function<Vec2(ICanvas&)>;
    virtual void render(ICanvas& canvas, float t, const Content& content) = 0;
    [[nodiscard]] virtual float offset() const = 0;
};

// ---------------------------------------------------------------------------
// Dialog：模态对话框（prpr/src/ui/dialog.rs）
// ---------------------------------------------------------------------------

class Dialog {
public:
    virtual ~Dialog() = default;
    /// listener 返回 false → 关闭；true → 保持打开。index：按钮下标 / -1 窗口外 / -2 正文。
    using Listener = std::function<bool(int index)>;
    using LinkListener = std::function<void(std::size_t index)>;

    virtual void setTitle(std::string title) = 0;
    virtual void setMessage(std::string message) = 0;
    virtual void setButtons(std::vector<std::string> buttons) = 0;
    virtual void setListener(Listener listener) = 0;
    /// 正文下方的链接行（每行高 0.08）。
    virtual void setLinks(std::vector<std::pair<std::string, std::string>> links, LinkListener onLink) = 0;
    /// 倒计时（秒）：>0 时除第一个按钮外全部禁用并显示剩余秒数。
    virtual void setCountdown(int seconds) = 0;

    /// 返回 false 表示对话框应关闭。
    virtual bool touch(const Touch& touch, float t) = 0;
    virtual void update(float t) = 0;
    virtual void render(ICanvas& canvas, float t) = 0;

    /// 便捷构造：只有「确定」的错误框。
    [[nodiscard]] static std::shared_ptr<Dialog> error(const std::string& message);
};

// ---------------------------------------------------------------------------
// Popup：下拉菜单（phira/src/popup.rs）
// ---------------------------------------------------------------------------

class Popup {
public:
    virtual ~Popup() = default;
    virtual void setOptions(std::vector<std::string> options) = 0;
    virtual void setSelected(std::size_t index) = 0;
    [[nodiscard]] virtual std::size_t selected() const = 0;
    /// 点击选项后是否自动收起。
    virtual void setAutoDismiss(bool autoDismiss) = 0;
    /// 自动把弹出矩形限制在给定区域内。
    virtual void setAutoAdjust(const URect& area) = 0;
    /// 从锚点矩形展开（向上或向下）。
    virtual void show(ICanvas& canvas, float t, const URect& anchor, bool bottom = true) = 0;
    virtual void dismiss(float t) = 0;
    virtual void render(ICanvas& canvas, float t, float alpha) = 0;
    virtual void update(float t) = 0;
    virtual bool touch(const Touch& touch, float t) = 0;
};

// ---------------------------------------------------------------------------
// Billboard：右上角消息条（prpr/src/ui/billboard.rs）
// ---------------------------------------------------------------------------

class Billboard {
public:
    virtual ~Billboard() = default;
    /// 默认显示 2 秒；返回的句柄析构时立即收起。
    using Handle = std::shared_ptr<void>;
    virtual Handle add(const std::string& content, MessageKind kind, float t, float duration) = 0;
    virtual void render(ICanvas& canvas, float t) = 0;
};

// ---------------------------------------------------------------------------
// Tabs：左侧竖排标签 + 右侧内容面板（phira/src/tabs.rs）
// ---------------------------------------------------------------------------

class Tabs {
public:
    static constexpr float kLeft = -0.94f;
    static constexpr float kWidth = 0.2f;
    static constexpr float kTopOffset = 0.16f;   ///< 首行 y = -top + 0.16
    static constexpr float kStep = 0.125f;      ///< 行高 / 行距
    static constexpr float kTextSize = 0.5f;
    static constexpr float kUpperDuration = 0.24f;  ///< 选中条上沿动画（向下切换时）
    static constexpr float kLowerDuration = 0.35f;  ///< 选中条下沿动画
    static constexpr float kContentDy = 0.06f;      ///< 内容切换时的滑动距离
    static constexpr float kContentDuration = 0.4f;

    virtual ~Tabs() = default;
    [[nodiscard]] virtual std::size_t count() const = 0;
    [[nodiscard]] virtual std::size_t selected() const = 0;
    virtual void gotoTab(std::size_t index, float t) = 0;
    /// 读取并清空「标签已改变」标志。
    virtual bool changed() = 0;
    virtual bool touch(const Touch& touch, float t) = 0;
    /// 渲染：先画左侧全部标签（白字 + semi_black(0.4) 底），再画选中条
    /// （白底圆角 0.008、阴影 base 0.5、横向外扩 0.007 纵向内缩 0.012，条内黑字），
    /// 再画内容面板（cr.rounded(0.005)、semi_black(0.4)、裁剪到 cr，旧内容淡出 / 新内容淡入并错位滑动）。
    using Content = std::function<void(ICanvas&, std::size_t index)>;
    virtual void render(ICanvas& canvas, float t, const URect& contentRect, const Content& content) = 0;
};

// ---------------------------------------------------------------------------
// 表单控件（prpr/src/ui.rs:989-1130）
// ---------------------------------------------------------------------------

/// 通用按钮：圆角 0.01、填充 #2a323c（按下时 alpha 0.5）、白字 size 0.42。
[[nodiscard]] bool drawButton(ICanvas& canvas, const std::string& id, const URect& rect, const std::string& text);

/// 复选框：方块 0.05（圆角 0.01），开 = 白、关 = #2a323c，文字 size 0.47 位于方块右侧。
/// 返回值表示本帧是否被切换。
[[nodiscard]] bool drawCheckbox(ICanvas& canvas, const std::string& label, bool& value);

/// 滑块：标签「text: value」size 0.4；轨道粗 0.004（白）、长 0.3（可配）；
/// 滑块圆点半径 0.015（强调色 #2196f3）；右侧「-」「+」方块 0.05（圆角 0.008）。
[[nodiscard]] bool drawSlider(ICanvas& canvas, const std::string& label, float min, float max, float step, float& value,
    float length = 0.3f);

/// 输入框：标签右对齐 size 0.47，输入框从 x=0.02 起、宽 length。
[[nodiscard]] bool drawInput(ICanvas& canvas, const std::string& label, std::string& value, float length, bool password = false);

// ---------------------------------------------------------------------------
// 头像 / 加载指示 / 全屏 Loading
// ---------------------------------------------------------------------------

/// 头像（ui.rs:1150-1184）：圆形阴影（radius = r）+ 圆形贴图 + 白色描边（宽 0.004）。
/// 无贴图时显示加载圈（半径 r×0.6、线宽 0.008）；失败时显示 semi_black(0.2) 圆 + 图标。
enum class AvatarState : std::uint8_t { Ready, Loading, Failed };
void drawAvatar(ICanvas& canvas, Vec2 center, float radius, float t, const rb::Texture* avatar, AvatarState state);

/// 加载指示器（ui.rs:1186-1232）：
///   不确定进度：ct = t × 3.5；round = floor(ct / 2π)；相位 = round × 0.74 + (…)，弧长 = (-cos(ct) × 0.37 + 0.5) × 2π，
///   整体再以 t × 4.1 旋转；给定 progress 时弧长 = progress × 2π、只做旋转。
struct LoadingParams {
    float radius = 0.05f;
    float width = 0.012f;
    bool hasProgress = false;
    float progress = 0.0f;
};
void drawLoading(ICanvas& canvas, Vec2 center, float t, Color color, const LoadingParams& params = {});

/// 全屏 Loading（ui.rs:1253-1262）：全屏 semi_black(0.6) + 中心加载圈（带文字时圈在 y=-0.03，文字在 y=0.05、size 0.6）。
void drawFullLoading(ICanvas& canvas, float t, const std::string& text);

/// 主色 / 副色（ui.rs:1264-1270）：useBlack ? (semi_black(a), semi_black(a×0.64)) : (semi_white(a), semi_white(a×0.64))。
[[nodiscard]] inline Color mainColor(bool useBlack, float alpha) noexcept {
    return useBlack ? Color::black(alpha) : Color::white(alpha);
}
[[nodiscard]] inline Color subColor(bool useBlack, float alpha) noexcept {
    return useBlack ? Color::black(alpha * 0.64f) : Color::white(alpha * 0.64f);
}

// ---------------------------------------------------------------------------
// 3D 倾斜（phira/src/threed.rs）
// ---------------------------------------------------------------------------

/// 绕 Y 轴倾斜 angle（默认 0.08 rad）、透视距离 2.5 的卡片效果。
/// Renderer 目前没有离屏渲染目标与透视变换：可先退化为「按下缩放 + 阴影」（§5.4）。
class ThreeDTilt {
public:
    virtual ~ThreeDTilt() = default;
    virtual void push(ICanvas& canvas, const URect& rect, float angle = style::kTiltAngle) = 0;
    virtual void pop(ICanvas& canvas) = 0;
};

} // namespace rb::phi
