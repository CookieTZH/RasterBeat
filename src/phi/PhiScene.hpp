// PhiScene.hpp — 场景栈、页面（Page）接口、转场 Fader / SFader、全局叠加层。
//
// 语义完全对齐 prpr/src/scene.rs 的 Main 与 phira/src/page.rs：
//   * 场景栈里【只有栈顶场景】会被 update / render / 接收触摸；
//   * Overlay（压栈）时保存当前场景时间，出栈后恢复到该时间并对下层场景
//     重新调用 enter()（因此场景的 enter() 必须可重入）；
//   * 有对话框打开时，所有触摸交给对话框；全屏 Loading 期间忽略所有触摸；
//   * Billboard（消息条）/ Dialog（对话框）/ FullLoading 画在栈顶场景之上。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §2.1–§2.4。
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "PhiStyle.hpp"
#include "PhiUnits.hpp"

namespace rb::phi {

class ICanvas;      // PhiWidgets.hpp
class SceneHost;
class IAssetProvider;  // PhiAssets.hpp

// ---------------------------------------------------------------------------
// 场景切换请求（prpr/src/scene.rs:37-47）
// ---------------------------------------------------------------------------

enum class SceneAction : std::uint8_t {
    None,          ///< 不切换
    Pop,           ///< 出栈一层
    PopN,          ///< 出栈 count 层
    PopWithResult, ///< 出栈并把 result 交给下层场景的 onResult()
    Exit,          ///< 退出应用
    Overlay,       ///< 压栈新场景（保留当前场景）
    Replace,       ///< 替换栈顶场景
};

/// 场景切换请求。scene / result 仅在对应 action 下有效。
struct SceneRequest {
    SceneAction action = SceneAction::None;
    int count = 1;                        ///< PopN / PopNWithResult 的层数
    std::shared_ptr<class IScene> scene;  ///< Overlay / Replace
    std::shared_ptr<void> result;         ///< PopWithResult 的载荷（类型擦除）

    [[nodiscard]] static SceneRequest none() { return {}; }
    [[nodiscard]] static SceneRequest pop() { return {SceneAction::Pop, 1, nullptr, nullptr}; }
    [[nodiscard]] static SceneRequest popN(int n) { return {SceneAction::PopN, n, nullptr, nullptr}; }
    [[nodiscard]] static SceneRequest overlay(std::shared_ptr<IScene> s) { return {SceneAction::Overlay, 1, std::move(s), nullptr}; }
    [[nodiscard]] static SceneRequest replace(std::shared_ptr<IScene> s) { return {SceneAction::Replace, 1, std::move(s), nullptr}; }
    [[nodiscard]] static SceneRequest exitApp() { return {SceneAction::Exit, 1, nullptr, nullptr}; }
};

// ---------------------------------------------------------------------------
// 场景
// ---------------------------------------------------------------------------

/// 场景接口（prpr/src/scene.rs:338-359）。方法体由实现者提供。
class IScene {
public:
    virtual ~IScene() = default;

    /// 入栈 / 出栈后重新成为栈顶时调用。必须可重入（每次 Pop 回到本场景都会再调一次）。
    virtual void enter(SceneHost& host) {}
    /// 被压栈覆盖时调用（暂停音乐等）。
    virtual void pause() {}
    virtual void resume() {}
    /// 下层场景出栈并带回结果时调用。
    virtual void onResult(const std::shared_ptr<void>& result) { (void)result; }

    virtual void update(SceneHost& host, double t, double dt) = 0;
    virtual void render(ICanvas& canvas, double t) = 0;

    /// 处理触摸。返回 true 表示已消费（事件不再下传）。
    virtual bool touch(SceneHost& host, const Touch& touch, double t) { (void)touch; (void)t; return false; }

    /// 本场景请求的下一个场景（每帧在 update 之前查询）。
    virtual SceneRequest nextScene(SceneHost& host) { (void)host; return SceneRequest::none(); }

    /// 返回键 / ESC。返回 true 表示已处理；返回 false 由宿主决定（通常是 Pop）。
    virtual bool onBack(SceneHost& host, double t) { (void)host; (void)t; return false; }
};

// ---------------------------------------------------------------------------
// 页面（主场景内的页栈）
// ---------------------------------------------------------------------------

enum class PageAction : std::uint8_t { None, Overlay, Pop };

/// 页面接口（phira/src/page.rs:516-552）。主场景 MainScene 持有页栈，
/// 页面切换由 Fader 做「上滑 + 淡入」转场。
class IPage {
public:
    virtual ~IPage() = default;

    /// 标题（粗体 size 1.2，逐字绘制在返回键右侧，见 §2.3）。
    [[nodiscard]] virtual std::string label() const = 0;
    /// 该页是否允许播放 BGM。
    [[nodiscard]] virtual bool canPlayBgm() const { return true; }

    virtual void enter(SceneHost& host) {}
    virtual void pause() {}
    virtual void resume() {}
    virtual void onResult(const std::shared_ptr<void>& result) { (void)result; }

    virtual void update(SceneHost& host, double t, double dt) = 0;
    virtual void render(ICanvas& canvas, double t) = 0;
    /// 画在标题与返回键之上（悬浮元素、拖拽中的卡片等）。
    virtual void renderTop(ICanvas& canvas, double t) { (void)canvas; (void)t; }

    virtual bool touch(SceneHost& host, const Touch& touch, double t) = 0;
    virtual PageAction nextPage(SceneHost& host) { (void)host; return PageAction::None; }
    virtual SceneRequest nextScene(SceneHost& host) { (void)host; return SceneRequest::none(); }
    /// 返回键被按下时先询问页面；返回 true 表示页面已自行处理。
    virtual bool onBackPressed(SceneHost& host) { (void)host; return false; }
};

/// 主场景持有的页面状态（phira/src/page.rs:440-447）。
struct SharedState {
    float t = 0.0f;    ///< 页面时间（秒）
    float rt = 0.0f;   ///< 真实时间（秒）
    float top = 0.5625f;  ///< 当前视口的 top（高/宽）
};

// ---------------------------------------------------------------------------
// Fader：页栈转场（phira/src/page.rs:238-347）
// ---------------------------------------------------------------------------

/// 进度 p 的含义（progress_scaled）：
///   q = clamp((t - start) / time * scale)
///   p = (1 - q)^3
///   back ? p : (1 - p)
///   sub  ? (1 - p) : (-p)
/// 即：
///   * 正向（sub）：旧页 p: 0 → -1（上移并淡出），新页 p: 1 → 0（自下而上滑入并淡入）；
///   * 反向（back）：旧页 p: -1 → 0（自上而下回到原位并淡入），被弹出的页 p: 0 → 1（下移并淡出）。
/// 绘制时 dy = p * distance，alpha = 1 - |p|。
class Fader {
public:
    static constexpr float kDelta = 0.04f;  ///< 同一次转场中每次 render 调用错开 0.04s

    float distance = style::kFaderOffset;   ///< 0.2
    float time = style::kFaderTime;         ///< 0.7

    /// 开始一次正向转场（进入子页）。
    void sub(float t) noexcept;
    /// 开始一次反向转场（返回上一页）。
    void back(float t) noexcept;
    /// 重置错峰计数（每帧渲染前调用）。
    void reset() noexcept { index_ = 0; }
    void rollBack() noexcept { if (index_ > 0) --index_; }

    [[nodiscard]] bool transiting() const noexcept { return !started_; }
    /// 渲染一个参与转场的元素前调用；内部把 index 加一并返回该元素的 (dy, alpha)。
    void nextOffset(float t, float& dy, float& alpha) noexcept;

    /// 缩放版进度（标题使用 scale = 1.6）。减少动态效果开启时恒为 1。
    [[nodiscard]] float progressScaled(float t, float scale, bool preferReducedMotion = false) const noexcept;
    [[nodiscard]] float progress(float t, bool preferReducedMotion = false) const noexcept {
        return progressScaled(t, 1.0f, preferReducedMotion);
    }

    /// 转场是否结束；结束时返回 true 表示「刚完成的是 back（返回）」。
    [[nodiscard]] bool done(float t, bool preferReducedMotion = false) noexcept;

    /// 「sub」标记：本次 render 调用属于新页（true）还是旧页（false）。
    bool subFlag = false;

private:
    bool started_ = false;
    bool back_ = false;
    float startTime_ = 0.0f;
    int index_ = 0;
};

// ---------------------------------------------------------------------------
// SFader：场景切换黑场（phira/src/page.rs:382-438）
// ---------------------------------------------------------------------------

/// 0.35 秒黑场：先压黑到 1，再切换场景，再从 1 淡出到 0。
class SFader {
public:
    static constexpr float kTime = style::kSFaderTime;  ///< 0.35

    [[nodiscard]] bool transiting() const noexcept { return active_; }

    /// 请求切到某个场景（先淡出黑场，到点后由宿主执行切换）。
    void next(float t, SceneRequest request) noexcept;
    /// 新场景入场时调用（开始从黑淡出）。
    void enter(float t) noexcept;

    /// 黑场不透明度：有待切换的场景时为 p（0→1），否则为 1 - p（1→0）。
    [[nodiscard]] float darkness(float t, bool preferReducedMotion = false) const noexcept;

    /// 到点后取出待执行的切换请求。
    [[nodiscard]] bool takeNext(float t, SceneRequest& out) noexcept;

private:
    bool active_ = false;
    float startTime_ = 0.0f;
    SceneRequest pending_{};
};

// ---------------------------------------------------------------------------
// 场景宿主
// ---------------------------------------------------------------------------

enum class MessageKind : std::uint8_t { Info, Warn, Ok, Error };

/// 宿主：场景栈 + 全局叠加层 + 数据访问。实现者提供具体类。
class SceneHost {
public:
    virtual ~SceneHost() = default;

    // --- 场景栈 ---
    [[nodiscard]] virtual std::size_t depth() const = 0;
    [[nodiscard]] virtual IScene& top() = 0;
    /// 提交一次场景切换（通常由宿主在每帧处理 nextScene() 的返回值）。
    virtual void request(SceneRequest request) = 0;
    /// 当前场景时间（秒）。出栈后恢复到压栈时保存的时间。
    [[nodiscard]] virtual double now() const = 0;

    // --- 全局叠加层 ---
    /// 右上角消息条，默认显示 2 秒。
    virtual void showMessage(const std::string& content, MessageKind kind = MessageKind::Info, float duration = 2.0f) = 0;
    /// 弹出对话框。listener 返回 false 表示关闭对话框，true 表示保持打开。
    /// index：按钮下标；-1 = 点击窗口外；-2 = 点击正文。
    using DialogListener = std::function<bool(int index)>;
    virtual void showDialog(const std::string& title, const std::string& message, std::vector<std::string> buttons,
        DialogListener listener, int countdownSeconds = 0) = 0;
    virtual void closeDialog() = 0;
    /// 全屏 Loading（导入、批量导入等）。返回的令牌析构时结束 Loading。
    using LoadingToken = std::shared_ptr<void>;
    virtual LoadingToken beginFullLoading(const std::string& text = {}) = 0;

    // --- 资源与数据 ---
    [[nodiscard]] virtual IAssetProvider& assets() = 0;
    [[nodiscard]] virtual const View& view() const = 0;
    [[nodiscard]] virtual bool preferReducedMotion() const = 0;
};

// ---------------------------------------------------------------------------
// 通用布局
// ---------------------------------------------------------------------------

/// 返回键矩形：(-0.97, -top + 0.04, 0.08, 0.08)（prpr/src/ui.rs:1235）。
[[nodiscard]] inline URect backRect(float top) noexcept { return {-0.97f, -top + 0.04f, 0.08f, 0.08f}; }

/// 页面标题绘制契约（phira/src/page.rs:349-379）：
///   * 字体：粗体，size 1.2，白色；逐字绘制，字间距 +0.012；
///   * 起点 x = -0.87（标题为 "PHIRA" 时再减去 backRect().w，给版本号留位）；
///   * 垂直居中于 backRect 的中心，裁剪矩形 (-1, centerY - h/2, 2, h)；
///   * h = 粗体 size 1.2 的 "L" 的行高；
///   * 纵向偏移 = h * progressScaled(t, 1.6) - h/2（随转场从下方滑入）。
struct TitleLayout {
    float startX = -0.87f;
    float centerY = 0.0f;
    float height = 0.0f;
    float advance = 0.012f;
    float size = 1.2f;
};

} // namespace rb::phi
