// PhiUnits.hpp — Phira 坐标系、单位换算、文本度量、缓动与输入事件。
//
// 这是整个 rb::phi 层的基础：所有界面代码只在「Phira 单位」下工作
// （屏幕中心为原点，x ∈ [-1, 1]，1 单位 = 半屏宽），只有 ICanvas 内部
// 才把它换算成 rb::Renderer 的逻辑像素（左上原点）。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §1.1 / §1.2 / §1.6 / §1.7。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "render/Types.hpp"

namespace rb::phi {

// ---------------------------------------------------------------------------
// 矩形（Phira 单位）
// ---------------------------------------------------------------------------

/// 矩形，四边由 (x, y, w, h) 描述，y 向下。语义与 prpr 的 Rect 一致。
struct URect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    [[nodiscard]] constexpr float right() const noexcept { return x + w; }
    [[nodiscard]] constexpr float bottom() const noexcept { return y + h; }
    [[nodiscard]] constexpr Vec2 center() const noexcept { return {x + w * 0.5f, y + h * 0.5f}; }
    [[nodiscard]] constexpr bool empty() const noexcept { return w <= 0.0f || h <= 0.0f; }

    [[nodiscard]] constexpr bool contains(float px, float py) const noexcept {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    [[nodiscard]] constexpr bool contains(Vec2 p) const noexcept { return contains(p.x, p.y); }

    /// 四边各外扩 d（负数为内缩）。
    [[nodiscard]] constexpr URect feather(float d) const noexcept { return {x - d, y - d, w + 2.0f * d, h + 2.0f * d}; }
    /// 横向外扩 dx、纵向外扩 dy。
    [[nodiscard]] constexpr URect feather(float dx, float dy) const noexcept {
        return {x - dx, y - dy, w + 2.0f * dx, h + 2.0f * dy};
    }
    [[nodiscard]] constexpr URect translated(float dx, float dy) const noexcept { return {x + dx, y + dy, w, h}; }

    [[nodiscard]] static constexpr URect fromLTRB(float l, float t, float r, float b) noexcept {
        return {l, t, r - l, b - t};
    }
};

// ---------------------------------------------------------------------------
// 视口（Phira 单位 ↔ 逻辑像素）
// ---------------------------------------------------------------------------

/// 铺满窗口的 UI 视口。
///
///   top  = 高 / 宽                  屏幕纵向半高（单位）
///   unit = 宽 / 2                   1 单位对应的逻辑像素
///   px = (x + 1) * unit            py = (y + top) * unit
struct View {
    float width = 1920.0f;   ///< 逻辑像素宽
    float height = 1080.0f;  ///< 逻辑像素高

    [[nodiscard]] float top() const noexcept { return height / width; }
    [[nodiscard]] float unit() const noexcept { return width * 0.5f; }

    /// 全屏矩形 (-1, -top, 2, 2·top)。
    [[nodiscard]] URect screenRect() const noexcept {
        const float t = top();
        return {-1.0f, -t, 2.0f, 2.0f * t};
    }

    /// 单位坐标 → 逻辑像素。
    [[nodiscard]] Vec2 toPx(float x, float y) const noexcept {
        const float u = unit();
        return {(x + 1.0f) * u, (y + top()) * u};
    }
    [[nodiscard]] Vec2 toPx(Vec2 unitPos) const noexcept { return toPx(unitPos.x, unitPos.y); }
    [[nodiscard]] Rect toPx(const URect& r) const noexcept {
        const Vec2 p = toPx(r.x, r.y);
        const float u = unit();
        return {p.x, p.y, r.w * u, r.h * u};
    }

    /// 逻辑像素 → 单位坐标。
    [[nodiscard]] Vec2 toUnit(float px, float py) const noexcept {
        const float u = unit();
        return {px / u - 1.0f, py / u - top()};
    }

    /// 把「逻辑像素长度」换算成单位长度。
    [[nodiscard]] float lengthToUnit(float px) const noexcept { return px / unit(); }
    /// 把「单位长度」换算成逻辑像素长度。
    [[nodiscard]] float lengthToPx(float units) const noexcept { return units * unit(); }
};

/// 玩法舞台：按谱面宽高比 letterbox 居中。
///
/// 规则（prpr/src/core/resource.rs:597-619）：
///   aspect = forceAspect ? chartAspect : min(chartAspect, 窗口宽高比)
///   舞台内 top = 1 / aspect，x ∈ [-1, 1]
struct Stage {
    View view;        ///< 舞台自身的视口（width/height 为舞台的逻辑像素尺寸）
    float aspect = 16.0f / 9.0f;
    Rect rectPx;      ///< 舞台在窗口中的逻辑像素矩形

    /// 舞台内的纵向半高（单位）。
    [[nodiscard]] float top() const noexcept { return 1.0f / aspect; }

    /// 把「半屏高」为单位的纵坐标换成舞台单位（prpr 的 object y 除以 aspect）。
    [[nodiscard]] float yFromHalfHeights(float halfHeights) const noexcept { return halfHeights / aspect; }
};

/// 按规则计算舞台。
/// @param windowW/windowH 窗口逻辑像素
/// @param chartAspect     谱面宽高比（默认 16:9）
/// @param forceAspect     为真时固定使用谱面宽高比，否则取较小者
[[nodiscard]] inline Stage makeStage(float windowW, float windowH, float chartAspect = 16.0f / 9.0f,
    bool forceAspect = false) noexcept {
    const float windowAspect = windowW / std::max(windowH, 1.0f);
    Stage s;
    s.aspect = forceAspect ? chartAspect : std::min(chartAspect, windowAspect);
    float w = windowW;
    float h = w / s.aspect;
    if (h > windowH) {
        h = windowH;
        w = h * s.aspect;
    }
    s.rectPx = {(windowW - w) * 0.5f, (windowH - h) * 0.5f, w, h};
    s.view.width = w;
    s.view.height = h;
    return s;
}

// ---------------------------------------------------------------------------
// 文本度量
// ---------------------------------------------------------------------------

/// Phira 字号 s → 逻辑像素字号：px = 0.04 · s · 视口宽（prpr/src/ui/text.rs）。
/// 例：1920 宽时 size 1.0 = 76.8px，size 0.5 = 38.4px。
[[nodiscard]] inline constexpr float textPx(float size, float viewWidthPx) noexcept { return 0.04f * size * viewWidthPx; }

/// 文本锚点（Phira 约定）：(0,0)=左上，(1,1)=右下，(0.5,0.5)=中心。
struct Anchor {
    float x = 0.0f;
    float y = 0.0f;
};
inline constexpr Anchor kAnchorLeftTop{0.0f, 0.0f};
inline constexpr Anchor kAnchorCenter{0.5f, 0.5f};
inline constexpr Anchor kAnchorRightTop{1.0f, 0.0f};
inline constexpr Anchor kAnchorLeftBottom{0.0f, 1.0f};
inline constexpr Anchor kAnchorRightBottom{1.0f, 1.0f};

/// 文本字体槽。Renderer 目前的 TextStyle 只有字重，这里需要扩展出字体槽。
enum class FontId : std::uint8_t {
    Default,   ///< font.ttf：所有普通文字（带中文 fallback 链）
    Bold,      ///< 粗体：页面标题、强调
    PgrDigits, ///< phigros.ttf：7 位定宽数字，用于分数 / 连击 / 结算 / 倒计时
};

// ---------------------------------------------------------------------------
// 缓动
// ---------------------------------------------------------------------------

[[nodiscard]] inline constexpr float clamp01(float p) noexcept { return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }
[[nodiscard]] inline constexpr float lerp(float a, float b, float p) noexcept { return a + (b - a) * p; }

/// 线性进度 → [a, b] 区间内的进度：clamp((t - a) / (b - a))。
[[nodiscard]] inline float ran(float t, float a, float b) noexcept {
    if (b <= a) return t >= b ? 1.0f : 0.0f;
    return clamp01((t - a) / (b - a));
}

/// 全站默认缓动：ease-out cubic，1 - (1-p)^3。
[[nodiscard]] inline float easeOutCubic(float p) noexcept {
    p = clamp01(p);
    const float q = 1.0f - p;
    return 1.0f - q * q * q;
}
/// ease-in cubic，p^3（加载卡片滑出）。
[[nodiscard]] inline float easeInCubic(float p) noexcept {
    p = clamp01(p);
    return p * p * p;
}
/// ease-out quart，1 - (1-p)^4（歌曲卡片放大转场）。
[[nodiscard]] inline float easeOutQuart(float p) noexcept {
    p = clamp01(p);
    const float q = 1.0f - p;
    return 1.0f - q * q * q * q;
}
/// ease-in-out sine。
[[nodiscard]] inline float easeInOutSine(float p) noexcept {
    p = clamp01(p);
    return 0.5f * (1.0f - std::cos(3.14159265358979323846f * p));
}
/// ease-in-out cubic。
[[nodiscard]] inline float easeInOutCubic(float p) noexcept {
    p = clamp01(p);
    return p < 0.5f ? 4.0f * p * p * p : 1.0f - std::pow(-2.0f * p + 2.0f, 3.0f) * 0.5f;
}

// ---------------------------------------------------------------------------
// 颜色工具
// ---------------------------------------------------------------------------

[[nodiscard]] inline constexpr Color semiBlack(float a) noexcept { return Color::black(a); }
[[nodiscard]] inline constexpr Color semiWhite(float a) noexcept { return Color::white(a); }

/// 从插画提取的主题色（主色 / 副色）。实现可取插画主色，
/// 并按亮度决定文字用深色还是白色（prpr/scene/loading.rs 的 main_sub_colors）。
struct MainSubColors {
    Color main;  ///< 主文字色
    Color sub;   ///< 副文字色
};

// ---------------------------------------------------------------------------
// 输入事件
// ---------------------------------------------------------------------------

enum class TouchPhase : std::uint8_t { Started, Moved, Stationary, Ended, Cancelled };

/// 指针事件。坐标为 Phira 单位（由 View::toUnit 从逻辑像素换算）。
struct Touch {
    std::int32_t id = 0;      ///< 指针 id（鼠标恒为 0，多点触控递增）
    TouchPhase phase = TouchPhase::Started;
    float x = 0.0f;           ///< 单位坐标
    float y = 0.0f;
    double time = 0.0;        ///< 事件发生的场景时间（秒）
};

/// 命中规则（prpr/src/ui.rs RectButton）：
///   Started 落在矩形内 → 捕获；Moved 移出矩形 → 取消；Ended 仍在矩形内 → 触发。
/// 返回值：本次事件是否被消费。
[[nodiscard]] bool hitTest(const URect& rect, const Touch& touch, bool& captured) noexcept;

} // namespace rb::phi
