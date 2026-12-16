// Fluent 3 immediate-mode controls. See Ui.hpp for the public contract and the
// per-frame protocol. All animation durations / curves come from
// src/core/Motion.hpp (Windows 11 reference values); Theme::reduceMotion and
// the platform query systemPrefersReducedMotion() collapse them to 0 ms.

#include "ui/Ui.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rb::ui {

namespace {

constexpr float kHoverDur = motion::DurFast; // 167 ms, Existing Elements curve
constexpr float kPressDur = motion::DurFaster; // 83 ms
constexpr float kAppearDur = motion::DurNormal; // 250 ms, Direct Entrance
constexpr float kExitDur = motion::DurFast; // 167 ms, Gentle Exit
constexpr float kFadeDur = motion::DurFaster; // 83 ms, linear

std::uint64_t hashId(std::string_view s) {
    std::uint64_t h = 1469598103934665603ull;
    for (const unsigned char c : s) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ull;
    }
    return h == 0 ? 1ull : h;
}

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

Color fade(Color c, float alpha) {
    c.a *= clampf(alpha, 0.0f, 1.0f);
    return c;
}

TextStyle makeStyle(float size, Color color, FontWeight weight = FontWeight::Regular) {
    TextStyle ts;
    ts.size = size;
    ts.weight = weight;
    ts.color = color;
    return ts;
}

struct Anim {
    motion::Tween hover;
    motion::Tween press;
    motion::Tween value;
    motion::Tween appear;
    motion::Tween sel;
    double hoverStart = -1.0;
    int lastSeg = -1;
    float segFromX = 0.0f;
    float segFromW = 0.0f;
    float segToX = 0.0f;
    float segToW = 0.0f;
};

struct ScrollState {
    motion::Tween value;
    motion::Tween hoverTween;
    float target = 0.0f;
    float content = 0.0f;
    bool drag = false;
    float dragOffset = 0.0f;
    bool initialized = false;
};

struct DialogState {
    motion::Tween appear;
    motion::Tween scrim;
    long long lastFrame = -1;
};

struct ToastItem {
    std::string text;
    ToastKind kind = ToastKind::Info;
    double duration = 2.6;
    double born = 0.0;
    motion::Tween appear;
    motion::Tween exit;
    bool dying = false;
    double dieStart = 0.0;
};

struct ScrollFrame {
    std::uint64_t key = 0;
    Rect rect{};
    float content = 0.0f;
    float maxScroll = 0.0f;
    float scrollY = 0.0f;
};

} // namespace

// ===========================================================================
// Impl
// ===========================================================================
struct UiContext::Impl {
    explicit Impl(Renderer& r) : renderer(r), epoch(std::chrono::steady_clock::now()) {}

    Renderer& renderer;
    const Theme* theme = nullptr;
    UiInput input;
    double now = 0.0;
    long long frame = 0;
    bool modalActive = false;
    bool allowInput = true;
    bool suppressPress = false;
    std::uint64_t activeId = 0;
    std::chrono::steady_clock::time_point epoch;
    std::unordered_map<std::uint64_t, Anim> anims;
    std::unordered_map<std::uint64_t, ScrollState> scrolls;
    std::vector<ScrollFrame> scrollFrames;
    // Active UI clip rects (scroll areas). Hit testing respects these so a row
    // clipped by the scroll viewport cannot be clicked through its hidden part.
    std::vector<Rect> clipRects;
    std::unordered_map<std::uint64_t, DialogState> dialogs;
    std::vector<ToastItem> toasts;

    [[nodiscard]] double dur(double d) const {
        return (theme && theme->reduceMotion) ? 0.0 : d;
    }

    [[nodiscard]] bool inClip(float x, float y) const {
        for (const Rect& c : clipRects) {
            if (!c.contains(x, y)) return false;
        }
        return true;
    }

    [[nodiscard]] bool over(const Rect& r) const {
        return allowInput && inClip(input.mouseX, input.mouseY) && r.contains(input.mouseX, input.mouseY);
    }

    [[nodiscard]] bool pressEdge() const {
        return allowInput && input.mousePressed && !suppressPress;
    }

    [[nodiscard]] float hoverTween(Anim& a, bool hovered) {
        return static_cast<float>(a.hover.update(now, hovered ? 1.0 : 0.0, dur(kHoverDur), motion::PointToPoint));
    }

    [[nodiscard]] float pressTween(Anim& a, bool pressed) {
        return static_cast<float>(a.press.update(now, pressed ? 1.0 : 0.0, dur(kPressDur), motion::PointToPoint));
    }

    // Shared click state machine: press inside -> release inside = click.
    // Returns true on the release frame when the click completes.
    bool runPress(std::uint64_t key, const Rect& r, bool enabled, bool& activeNow) {
        const bool hit = inClip(input.mouseX, input.mouseY) && r.contains(input.mouseX, input.mouseY);
        if (pressEdge() && enabled && hit) activeId = key;
        activeNow = enabled && activeId == key;
        bool clicked = false;
        if (activeNow && input.mouseReleased) {
            if (hit) clicked = true;
            activeId = 0;
            activeNow = false;
        }
        if (activeNow && !input.mouseDown) {
            activeId = 0;
            activeNow = false;
        }
        return clicked;
    }
};

// ===========================================================================
// UiContext lifecycle
// ===========================================================================
UiContext::UiContext(Renderer& renderer) : impl_(std::make_unique<Impl>(renderer)) {}

UiContext::~UiContext() = default;

void UiContext::beginFrame(const UiInput& input, const Theme& theme) {
    Impl& I = *impl_;
    I.input = input;
    I.theme = &theme;
    ++I.frame;
    if (input.time > 0.0) {
        I.now = input.time;
    } else {
        const auto tp = std::chrono::steady_clock::now();
        I.now = std::chrono::duration<double>(tp - I.epoch).count();
    }
    I.modalActive = false;
    I.allowInput = true;
    I.suppressPress = false;
    I.clipRects.clear();
    // Clear a stale capture if the release event was lost entirely.
    if (I.activeId != 0 && !input.mouseDown && !input.mousePressed && !input.mouseReleased) I.activeId = 0;
    I.scrollFrames.clear();
}

void UiContext::endFrame() {
    // Nothing to flush: the renderer batch is flushed by Renderer::endFrame().
}

void UiContext::setModalActive(bool active) {
    Impl& I = *impl_;
    I.modalActive = active;
    I.allowInput = !active;
    if (active) {
        // Do NOT clear activeId here: dialog() runs after this call and its body
        // widgets need to keep their press capture across frames. Page widgets are
        // inert via allowInput, so a stale page capture is harmless and is dropped
        // as soon as the mouse is released (see beginFrame()).
        I.suppressPress = true;
    } else {
        I.suppressPress = false;
    }
}

bool UiContext::modalActive() const {
    return impl_->modalActive;
}

bool UiContext::inputEnabled() const {
    return impl_->allowInput;
}

Renderer& UiContext::renderer() {
    return impl_->renderer;
}

const Theme& UiContext::theme() const {
    static const Theme fallback = Theme::darkTheme();
    return impl_->theme ? *impl_->theme : fallback;
}

const UiInput& UiContext::input() const {
    return impl_->input;
}

bool UiContext::hovered(const Rect& rect) const {
    return impl_->over(rect);
}

void UiContext::resetStates() {
    Impl& I = *impl_;
    I.anims.clear();
    I.scrolls.clear();
    I.scrollFrames.clear();
    I.clipRects.clear();
    I.dialogs.clear();
    I.activeId = 0;
}

// ===========================================================================
// Button
// ===========================================================================
bool UiContext::button(std::string_view id, const Rect& rect, std::string_view label, const ButtonOptions& opt) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    const bool enabled = I.allowInput && !opt.disabled;
    bool activeNow = false;
    const bool clicked = I.runPress(key, rect, enabled, activeNow);
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over);
    const float p = I.pressTween(a, activeNow);
    const float da = opt.disabled ? 0.38f : 1.0f;
    const float rad = opt.radius >= 0.0f ? opt.radius : th.radiusMedium;

    Color fillTop;
    Color fillBottom;
    Color stroke = Color::black(0.0f);
    float strokeWidth = 0.0f;
    Color textColor = th.textPrimary;
    ShadowStyle shadow{};
    bool useShadow = false;

    switch (opt.variant) {
        case ButtonVariant::Primary: {
            Color base = Color::mix(th.accent, th.accentHover, h);
            base = Color::mix(base, th.accentPressed, p);
            fillTop = lighten(base, 0.08f);
            fillBottom = base;
            stroke = Color::white(0.20f + 0.10f * h);
            strokeWidth = 1.0f;
            textColor = th.textOnAccent;
            useShadow = true;
            shadow.color = fade(th.accent, 0.18f + 0.10f * h - 0.06f * p);
            shadow.blur = 12.0f;
            shadow.offsetY = 4.0f;
            break;
        }
        case ButtonVariant::Secondary: {
            Color base = Color::mix(th.card, th.cardHover, h);
            base = Color::mix(base, th.cardPressed, p);
            fillTop = lighten(base, 0.02f);
            fillBottom = base;
            stroke = Color::mix(th.stroke, th.strokeStrong, 0.35f + 0.65f * h);
            strokeWidth = 1.0f;
            textColor = th.textPrimary;
            break;
        }
        case ButtonVariant::Subtle:
        case ButtonVariant::IconOnly: {
            Color bg = Color::mix(Color::white(0.0f), th.subtleHover, h);
            bg = Color::mix(bg, th.subtlePressed, p);
            fillTop = bg;
            fillBottom = bg;
            textColor = opt.variant == ButtonVariant::IconOnly ? Color::mix(th.textSecondary, th.textPrimary, h)
                                                               : th.textPrimary;
            break;
        }
        case ButtonVariant::Danger: {
            Color bg = Color::mix(Color::white(0.0f), th.dangerSubtle, std::max(h, p * 0.85f));
            fillTop = bg;
            fillBottom = bg;
            stroke = fade(th.danger, 0.34f + 0.38f * h);
            strokeWidth = 1.0f;
            textColor = th.danger;
            break;
        }
    }

    RoundRectStyle st;
    st.fill = fade(fillTop, da);
    st.fillBottom = fade(fillBottom, da);
    st.radius = rad;
    st.stroke = fade(stroke, da);
    st.strokeWidth = strokeWidth;
    if (useShadow) {
        st.shadow.enabled = true;
        st.shadow = shadow;
        st.shadow.color = fade(shadow.color, da);
    }
    r.drawRoundRect(rect, st);

    const Color content = fade(textColor, da);
    const float fontSize = opt.fontSize > 0.0f ? opt.fontSize : th.fontBody;
    const bool iconOnly = opt.variant == ButtonVariant::IconOnly || (label.empty() && opt.icon != Icon::None);
    const float iconSize = opt.iconSize > 0.0f ? opt.iconSize : (iconOnly ? 18.0f : 16.0f);

    if (iconOnly) {
        if (opt.icon != Icon::None) r.drawIcon(opt.icon, rect.centerX(), rect.centerY(), iconSize, content);
    } else if (!label.empty() || opt.icon != Icon::None) {
        TextStyle ts = makeStyle(fontSize, content, FontWeight::SemiBold);
        ts.align = TextAlign::Left;
        ts.valign = TextVAlign::Middle;
        const TextMetrics tm = r.measureText(label, ts);
        const float iconW = opt.icon != Icon::None ? iconSize : 0.0f;
        const float gap = (opt.icon != Icon::None && !label.empty()) ? 8.0f : 0.0f;
        const float textW = label.empty() ? 0.0f : tm.width;
        const float total = iconW + gap + textW;
        float x = rect.centerX() - total * 0.5f;
        if (opt.icon != Icon::None) {
            r.drawIcon(opt.icon, x + iconW * 0.5f, rect.centerY(), iconSize, content);
            x += iconW + gap;
        }
        if (!label.empty()) r.drawText(label, x, rect.centerY(), ts);
    }
    return clicked;
}

// ===========================================================================
// ToggleSwitch
// ===========================================================================
bool UiContext::toggleSwitch(std::string_view id, const Rect& rect, bool& value, std::string_view label, bool disabled) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    const bool enabled = I.allowInput && !disabled;
    bool activeNow = false;
    const bool clicked = I.runPress(key, rect, enabled, activeNow);
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    bool changed = false;
    if (clicked) {
        value = !value;
        changed = true;
    }

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over);
    const float p = I.pressTween(a, activeNow);
    const float v = static_cast<float>(a.value.update(I.now, value ? 1.0 : 0.0, I.dur(kHoverDur), motion::PointToPoint));
    const float da = disabled ? 0.38f : 1.0f;

    const float trackW = 40.0f;
    const float trackH = 20.0f;
    const float tx = rect.x;
    const float ty = rect.centerY() - trackH * 0.5f;
    const Rect track{tx, ty, trackW, trackH};

    Color trackOff = Color::mix(th.track, th.trackHover, h);
    Color trackOn = Color::mix(th.accent, th.accentHover, h);
    trackOn = Color::mix(trackOn, th.accentPressed, p * 0.6f);
    const Color trackFill = Color::mix(trackOff, trackOn, v);
    const Color border = Color::mix(th.strokeStrong, Color::white(0.0f), v);

    RoundRectStyle st;
    st.fill = fade(trackFill, da);
    st.fillBottom = st.fill;
    st.radius = trackH * 0.5f;
    st.stroke = fade(border, da);
    st.strokeWidth = 1.0f;
    r.drawRoundRect(track, st);

    const float thumbR = 6.0f + 1.0f * h - 0.8f * p;
    const float cx = tx + 10.0f + 20.0f * v;
    const Color thumbOff = Color::mix(th.textSecondary, th.textPrimary, h);
    const Color thumbCol = Color::mix(thumbOff, th.textOnAccent, v);
    r.fillCircle({cx, rect.centerY()}, thumbR, fade(thumbCol, da));

    if (!label.empty()) {
        TextStyle ts = makeStyle(th.fontBody, fade(th.textPrimary, da));
        ts.align = TextAlign::Left;
        ts.valign = TextVAlign::Middle;
        r.drawText(label, tx + trackW + 12.0f, rect.centerY(), ts);
    }
    return changed;
}

// ===========================================================================
// Slider
// ===========================================================================
bool UiContext::slider(std::string_view id, const Rect& rect, float& value, float min, float max, float step,
    bool disabled) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    if (max <= min) max = min + 1.0f;
    const bool enabled = I.allowInput && !disabled;
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    if (I.pressEdge() && over) I.activeId = key;
    bool activeNow = enabled && I.activeId == key;
    if (activeNow && I.input.mouseReleased) {
        I.activeId = 0;
        activeNow = false;
    }
    if (activeNow && !I.input.mouseDown) {
        I.activeId = 0;
        activeNow = false;
    }

    const float inset = 10.0f;
    const float trackL = rect.x + inset;
    const float trackR = rect.right() - inset;
    const float trackW = std::max(1.0f, trackR - trackL);

    bool changed = false;
    if (activeNow && I.input.mouseDown) {
        const float t = clampf((I.input.mouseX - trackL) / trackW, 0.0f, 1.0f);
        float nv = clampf(min + (max - min) * t, min, max);
        if (step > 0.0f) {
            nv = clampf(min + std::round((nv - min) / step) * step, min, max);
        }
        if (nv != value) {
            value = nv;
            changed = true;
        }
    }
    value = clampf(value, min, max);
    const float v = clampf((value - min) / (max - min), 0.0f, 1.0f);

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over || activeNow);
    const float p = I.pressTween(a, activeNow);
    const float da = disabled ? 0.38f : 1.0f;
    const float cy = rect.centerY();
    const float th_ = 4.0f;

    const Color trackBg = Color::mix(th.track, th.trackHover, h);
    r.fillRoundRect({trackL, cy - th_ * 0.5f, trackW, th_}, th_ * 0.5f, fade(trackBg, da));

    const float fillW = trackW * v;
    if (fillW > 0.5f) {
        Color fill = Color::mix(th.accent, th.accentHover, h);
        fill = Color::mix(fill, th.accentPressed, p * 0.5f);
        r.fillRoundRect({trackL, cy - th_ * 0.5f, fillW, th_}, th_ * 0.5f, fade(fill, da));
    }

    const float cx = trackL + trackW * v;
    const float rad = 9.5f + 1.0f * h - 0.5f * p;
    if (h > 0.01f || p > 0.01f) {
        r.fillCircle({cx, cy}, 15.0f + 2.0f * h, fade(th.accent, (0.14f * h + 0.10f * p) * da));
    }
    {
        ShadowStyle sh;
        sh.color = fade(th.shadow, 0.55f * da);
        sh.blur = 6.0f;
        sh.offsetY = 2.0f;
        r.drawShadow({cx - rad, cy - rad, rad * 2.0f, rad * 2.0f}, rad, sh);
    }
    Color thumbFill = Color::mix(th.accent, th.accentHover, h);
    thumbFill = Color::mix(thumbFill, th.accentPressed, p * 0.4f);
    r.fillCircle({cx, cy}, rad, fade(thumbFill, da));
    r.fillCircle({cx, cy}, 3.0f, fade(th.textOnAccent, 0.92f * da));
    return changed;
}

// ===========================================================================
// SegmentedControl
// ===========================================================================
bool UiContext::segmented(std::string_view id, const Rect& rect, std::initializer_list<std::string_view> options,
    int& selected, bool disabled) {
    return segmented(id, rect, std::span<const std::string_view>(options.begin(), options.size()), selected, disabled);
}

bool UiContext::segmented(std::string_view id, const Rect& rect, std::span<const std::string_view> options,
    int& selected, bool disabled) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const int n = static_cast<int>(options.size());
    if (n <= 0) return false;
    selected = clampi(selected, 0, n - 1);
    const std::uint64_t key = hashId(id);
    const bool enabled = I.allowInput && !disabled;
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    const float pad = 3.0f;
    const Rect inner = rect.inset(pad);
    const float segW = inner.w / static_cast<float>(n);
    auto segX = [&](int i) { return inner.x + static_cast<float>(i) * segW; };
    auto segAt = [&](float mx) -> int {
        if (mx < inner.x || mx >= inner.x + inner.w) return -1;
        return clampi(static_cast<int>((mx - inner.x) / std::max(1.0f, segW)), 0, n - 1);
    };

    if (I.pressEdge() && over) I.activeId = key;
    bool activeNow = enabled && I.activeId == key;
    bool changed = false;
    if (activeNow && I.input.mouseReleased) {
        if (over) {
            const int idx = segAt(I.input.mouseX);
            if (idx >= 0 && idx != selected) {
                selected = idx;
                changed = true;
            }
        }
        I.activeId = 0;
        activeNow = false;
    }
    if (activeNow && !I.input.mouseDown) {
        I.activeId = 0;
        activeNow = false;
    }

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over);
    const float p = I.pressTween(a, activeNow);
    const float da = disabled ? 0.38f : 1.0f;

    const float cr = std::min(th.radiusMedium + 2.0f, std::max(4.0f, rect.h * 0.5f));
    const float pillR = std::max(2.0f, cr - pad);
    const int hoveredIdx = over ? segAt(I.input.mouseX) : -1;

    // container
    {
        RoundRectStyle st;
        st.fill = fade(th.track, da);
        st.fillBottom = st.fill;
        st.radius = cr;
        st.stroke = fade(th.stroke, da);
        st.strokeWidth = 1.0f;
        r.drawRoundRect(rect, st);
    }

    // hover/press overlay on unselected segments
    if (enabled) {
        for (int i = 0; i < n; ++i) {
            if (i == selected || i != hoveredIdx) continue;
            const Rect sr{segX(i) + 1.0f, inner.y + 1.0f, segW - 2.0f, inner.h - 2.0f};
            const Color bg = activeNow ? th.subtlePressed : th.subtleHover;
            r.fillRoundRect(sr, std::max(2.0f, pillR - 1.0f), bg);
        }
    }

    // sliding selected pill
    const float targetX = segX(selected);
    const float targetW = segW;
    if (a.lastSeg < 0) {
        a.segFromX = a.segToX = targetX;
        a.segFromW = a.segToW = targetW;
        a.lastSeg = selected;
        a.sel.snap(1.0);
    } else if (a.lastSeg != selected) {
        const float e0 = static_cast<float>(a.sel.value());
        const float curX = a.segFromX + (a.segToX - a.segFromX) * e0;
        const float curW = a.segFromW + (a.segToW - a.segFromW) * e0;
        a.segFromX = curX;
        a.segFromW = curW;
        a.segToX = targetX;
        a.segToW = targetW;
        a.sel.snap(0.0);
        a.lastSeg = selected;
    }
    const float e = static_cast<float>(a.sel.update(I.now, 1.0, I.dur(kHoverDur), motion::PointToPoint));
    const float pillX = a.segFromX + (a.segToX - a.segFromX) * e;
    const float pillW = a.segFromW + (a.segToW - a.segFromW) * e;
    {
        const Rect pill{pillX, inner.y, pillW, inner.h};
        Color base = Color::mix(th.accent, th.accentHover, h);
        base = Color::mix(base, th.accentPressed, p * 0.5f);
        RoundRectStyle st;
        st.fill = fade(lighten(base, 0.08f), da);
        st.fillBottom = fade(base, da);
        st.radius = pillR;
        st.stroke = fade(Color::white(0.18f), da);
        st.strokeWidth = 1.0f;
        st.shadow.enabled = true;
        st.shadow.color = fade(th.accent, 0.22f * da);
        st.shadow.blur = 8.0f;
        st.shadow.offsetY = 2.0f;
        r.drawRoundRect(pill, st);
    }

    // labels
    const float fs = std::min(th.fontBody, std::max(11.0f, inner.h * 0.52f));
    for (int i = 0; i < n; ++i) {
        const bool sel = i == selected;
        Color color = sel ? th.textOnAccent : (i == hoveredIdx ? th.textPrimary : th.textSecondary);
        TextStyle ts = makeStyle(fs, fade(color, da), sel ? FontWeight::SemiBold : FontWeight::Regular);
        ts.align = TextAlign::Center;
        ts.valign = TextVAlign::Middle;
        r.drawText(options[static_cast<size_t>(i)], segX(i) + segW * 0.5f, rect.centerY(), ts);
    }
    return changed;
}

// ===========================================================================
// NavItem
// ===========================================================================
bool UiContext::navItem(std::string_view id, const Rect& rect, Icon icon, std::string_view label, bool selected,
    bool disabled) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    const bool enabled = I.allowInput && !disabled;
    bool activeNow = false;
    const bool clicked = I.runPress(key, rect, enabled, activeNow);
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over);
    const float p = I.pressTween(a, activeNow);
    const float s = static_cast<float>(a.sel.update(I.now, selected ? 1.0 : 0.0, I.dur(kHoverDur), motion::PointToPoint));
    const float da = disabled ? 0.38f : 1.0f;

    Color fill = selected ? th.accentSubtle : Color::white(0.0f);
    fill = Color::over(fade(th.subtleHover, h), fill);
    fill = Color::over(fade(th.subtlePressed, p), fill);
    RoundRectStyle st;
    st.fill = fade(fill, da);
    st.fillBottom = st.fill;
    st.radius = th.radiusMedium;
    st.stroke = fade(th.accent, 0.22f * s * da);
    st.strokeWidth = s > 0.01f ? 1.0f : 0.0f;
    r.drawRoundRect(rect, st);

    // selected indicator bar (grows in with the selection tween)
    if (s > 0.01f) {
        const float barH = 6.0f + 10.0f * s;
        const float barX = rect.x + 5.0f;
        r.fillRoundRect({barX, rect.centerY() - barH * 0.5f, 3.0f, barH}, 1.5f, fade(th.accent, s * da));
    }

    const Color iconCol = Color::mix(Color::mix(th.textSecondary, th.textPrimary, h * (1.0f - s)), th.accent, s);
    const Color labelCol = Color::mix(th.textSecondary, th.textPrimary, std::max(h, s));
    float labelX = rect.x + 16.0f;
    if (icon != Icon::None) {
        r.drawIcon(icon, rect.x + 24.0f, rect.centerY(), 18.0f, fade(iconCol, da));
        labelX = rect.x + 44.0f;
    }
    if (!label.empty()) {
        TextStyle ts = makeStyle(th.fontBody, fade(labelCol, da), selected ? FontWeight::SemiBold : FontWeight::Regular);
        ts.align = TextAlign::Left;
        ts.valign = TextVAlign::Middle;
        r.drawText(label, labelX, rect.centerY(), ts);
    }
    return clicked;
}

// ===========================================================================
// Cards
// ===========================================================================
void UiContext::card(const Rect& rect, float radius, bool elevated) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const float rad = radius >= 0.0f ? radius : th.radiusLarge;
    RoundRectStyle st;
    st.fill = th.isDark ? Color::mix(th.card, Color::white(1.0f), 0.02f) : th.card;
    st.fillBottom = th.card;
    st.radius = rad;
    st.stroke = th.stroke;
    st.strokeWidth = 1.0f;
    if (elevated) {
        st.shadow.enabled = true;
        st.shadow.color = th.shadow;
        st.shadow.blur = th.shadowBlur;
        st.shadow.offsetY = th.shadowOffsetY;
    }
    r.drawRoundRect(rect, st);
}

bool UiContext::cardButton(std::string_view id, const Rect& rect, bool selected, bool elevated, float radius) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    const bool enabled = I.allowInput;
    bool activeNow = false;
    const bool clicked = I.runPress(key, rect, enabled, activeNow);
    const bool over = enabled && rect.contains(I.input.mouseX, I.input.mouseY);

    Anim& a = I.anims[key];
    const float h = I.hoverTween(a, over);
    const float p = I.pressTween(a, activeNow);
    const float rad = radius >= 0.0f ? radius : th.radiusLarge;

    Color base = Color::mix(th.card, th.cardHover, h);
    base = Color::mix(base, th.cardPressed, p);
    RoundRectStyle st;
    st.fill = th.isDark ? Color::mix(base, Color::white(1.0f), 0.02f) : base;
    st.fillBottom = base;
    st.radius = rad;
    st.stroke = selected ? fade(th.accent, 0.55f + 0.25f * h) : Color::mix(th.stroke, th.strokeStrong, 0.5f * h);
    st.strokeWidth = selected ? 1.5f : 1.0f;
    if (elevated) {
        st.shadow.enabled = true;
        st.shadow.color = fade(th.shadow, std::min(1.0f, 1.0f + 0.25f * h));
        st.shadow.blur = th.shadowBlur + 6.0f * h;
        st.shadow.offsetY = th.shadowOffsetY + 2.0f * h;
    }
    r.drawRoundRect(rect, st);
    return clicked;
}

// ===========================================================================
// Scroll area
// ===========================================================================
float UiContext::beginScroll(std::string_view id, const Rect& rect, float contentHeight, float wheelStep) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const std::uint64_t key = hashId(id);
    ScrollState& st = I.scrolls[key];
    if (!st.initialized) {
        st.initialized = true;
        st.value.snap(0.0);
        st.hoverTween.snap(0.0);
        st.target = 0.0f;
    }
    st.content = std::max(0.0f, contentHeight);
    const float maxScroll = std::max(0.0f, st.content - rect.h);
    st.target = clampf(st.target, 0.0f, maxScroll);

    const float mx = I.input.mouseX;
    const float my = I.input.mouseY;
    const bool inside = rect.contains(mx, my) && I.inClip(mx, my);
    const bool hot = I.allowInput && (inside || st.drag);
    st.hoverTween.update(I.now, hot ? 1.0 : 0.0, I.dur(kHoverDur), motion::PointToPoint);

    const float trackTop = rect.y + 6.0f;
    const float trackH = std::max(1.0f, rect.h - 12.0f);
    float thumbH = std::max(28.0f, trackH * (rect.h / std::max(1.0f, st.content)));
    thumbH = std::min(thumbH, trackH);
    const float cur = clampf(static_cast<float>(st.value.value()), 0.0f, maxScroll);
    const float t0 = maxScroll > 0.0f ? clampf(cur / maxScroll, 0.0f, 1.0f) : 0.0f;
    const float thumbY = trackTop + t0 * (trackH - thumbH);

    // Grab the scrollbar thumb first; a press on the scrollbar must not activate
    // a button underneath it.
    if (maxScroll > 0.0f && I.allowInput && inside && I.input.mousePressed && !I.suppressPress && !st.drag) {
        const Rect thumbHit{rect.right() - 16.0f, thumbY - 5.0f, 16.0f, thumbH + 10.0f};
        if (thumbHit.contains(mx, my)) {
            st.drag = true;
            st.dragOffset = my - thumbY;
            I.suppressPress = true;
        }
    }
    if (st.drag) {
        if (!I.allowInput || !I.input.mouseDown) {
            st.drag = false;
        } else {
            const float span = trackH - thumbH;
            const float newThumbY = clampf(my - st.dragOffset, trackTop, trackTop + span);
            const float v = span > 0.5f ? ((newThumbY - trackTop) / span) * maxScroll : 0.0f;
            st.target = clampf(v, 0.0f, maxScroll);
            st.value.snap(st.target);
        }
    }
    // Wheel: only when the pointer is inside the (clipped) area and input is enabled.
    if (I.allowInput && inside && I.input.wheelY != 0.0f && !st.drag) {
        st.target = clampf(st.target - I.input.wheelY * wheelStep, 0.0f, maxScroll);
    }
    st.target = clampf(st.target, 0.0f, maxScroll);
    float scrollY = static_cast<float>(st.value.update(I.now, st.target, I.dur(kHoverDur), motion::PointToPoint));
    scrollY = clampf(scrollY, 0.0f, maxScroll);

    I.scrollFrames.push_back(ScrollFrame{key, rect, st.content, maxScroll, scrollY});
    I.clipRects.push_back(rect);
    r.pushClip(rect);
    return scrollY;
}

void UiContext::endScroll() {
    Impl& I = *impl_;
    if (I.scrollFrames.empty()) return;
    const ScrollFrame fr = I.scrollFrames.back();
    I.scrollFrames.pop_back();
    if (!I.clipRects.empty()) I.clipRects.pop_back();
    Renderer& r = I.renderer;
    r.popClip();

    auto it = I.scrolls.find(fr.key);
    if (it == I.scrolls.end()) return;
    ScrollState& st = it->second;
    if (fr.maxScroll <= 0.0f || fr.rect.h <= 0.0f) return;
    const Theme& th = *I.theme;

    const float trackTop = fr.rect.y + 6.0f;
    const float trackH = std::max(1.0f, fr.rect.h - 12.0f);
    float thumbH = std::max(28.0f, trackH * (fr.rect.h / std::max(1.0f, fr.content)));
    thumbH = std::min(thumbH, trackH);
    const float t = clampf(fr.scrollY / fr.maxScroll, 0.0f, 1.0f);
    const float thumbY = trackTop + t * (trackH - thumbH);

    const float hover = static_cast<float>(st.hoverTween.value());
    const float moving = std::abs(static_cast<float>(st.value.value()) - st.target) > 0.5f ? 1.0f : 0.0f;
    const float emph = std::max(hover, std::max(st.drag ? 1.0f : 0.0f, moving));
    const float w = 4.0f + 2.0f * emph;
    const float cx = fr.rect.right() - 7.0f;
    const Rect thumb{cx - w * 0.5f, thumbY, w, thumbH};
    Color col = th.textTertiary;
    col.a = 0.38f + 0.42f * emph;
    r.fillRoundRect(thumb, w * 0.5f, col);
}

// ===========================================================================
// Dialog
// ===========================================================================
bool UiContext::dialog(std::string_view id, const Rect& rect, const std::function<void()>& body,
    const DialogOptions& options) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    DialogState& st = I.dialogs[key];
    const bool fresh = st.lastFrame != I.frame - 1;
    if (fresh) {
        st.appear.snap(0.0);
        st.scrim.snap(0.0);
    }
    st.lastFrame = I.frame;

    const float a = static_cast<float>(st.appear.update(I.now, 1.0, I.dur(kAppearDur), motion::Enter));
    const float s = static_cast<float>(st.scrim.update(I.now, 1.0, I.dur(kFadeDur), motion::Linear));

    // Scrim covers the whole window.
    const Color scrim = fade(th.scrim, s);
    if (scrim.a > 0.0f) r.fillRect({0.0f, 0.0f, r.logicalWidth(), r.logicalHeight()}, scrim);

    // Dismissal requests (press on the scrim / Escape).
    bool closeReq = false;
    if (options.dismissOnEscape && I.input.escapePressed) closeReq = true;
    if (options.dismissOnScrimClick && I.input.mousePressed && !rect.contains(I.input.mouseX, I.input.mouseY))
        closeReq = true;

    const float scaleFrom = clampf(options.appearScaleFrom, 0.5f, 1.0f);
    const float scale = scaleFrom + (1.0f - scaleFrom) * a;
    const float dy = options.appearOffsetY * (1.0f - a);
    const float cx = rect.centerX();
    const float cy = rect.centerY();
    const float tx = cx * (1.0f - scale);
    const float ty = cy * (1.0f - scale) + dy;

    r.pushTransform(tx, ty, scale);
    r.pushOpacity(a);

    const float rad = options.radius >= 0.0f ? options.radius : th.radiusXLarge;
    RoundRectStyle cs;
    cs.fill = th.isDark ? Color::mix(th.card, Color::white(1.0f), 0.02f) : th.card;
    cs.fillBottom = th.card;
    cs.radius = rad;
    cs.stroke = th.strokeStrong;
    cs.strokeWidth = 1.0f;
    if (options.drawShadow) {
        cs.shadow.enabled = true;
        cs.shadow.color = th.shadowStrong;
        cs.shadow.blur = th.dialogShadowBlur;
        cs.shadow.offsetY = th.dialogShadowOffsetY;
    }
    r.drawRoundRect(rect, cs);

    // Dialog content gets its own input scope once the entrance is almost done
    // (the scale error at that point is < 1%, so hit-testing matches the visuals).
    const bool prevAllow = I.allowInput;
    I.allowInput = a > 0.85f;
    I.suppressPress = false;
    if (body) body();
    I.allowInput = prevAllow;

    r.popOpacity();
    r.popTransform();
    return closeReq;
}

// ===========================================================================
// Toasts
// ===========================================================================
void UiContext::pushToast(std::string_view message, const ToastOptions& options) {
    Impl& I = *impl_;
    ToastItem t;
    t.text = std::string(message);
    t.kind = options.kind;
    t.duration = std::max(0.2, options.duration);
    t.born = I.now;
    t.appear.snap(0.0);
    t.exit.snap(0.0);
    I.toasts.push_back(std::move(t));
}

void UiContext::pushToast(std::string_view message, ToastKind kind, double duration) {
    ToastOptions o;
    o.kind = kind;
    o.duration = duration;
    pushToast(message, o);
}

void UiContext::clearToasts() {
    impl_->toasts.clear();
}

void UiContext::drawToasts() {
    drawToasts(impl_->renderer.logicalWidth() * 0.5f, impl_->renderer.logicalHeight() - 24.0f);
}

void UiContext::drawToasts(float centerX, float bottomY) {
    Impl& I = *impl_;
    Renderer& r = I.renderer;
    const Theme& th = I.theme ? *I.theme : Theme::darkTheme();

    // Retire expired toasts.
    {
        std::vector<ToastItem> kept;
        kept.reserve(I.toasts.size());
        for (auto& t : I.toasts) {
            if (!t.dying && (I.now - t.born) >= t.duration) {
                t.dying = true;
                t.dieStart = I.now;
                t.exit.snap(0.0);
            }
            if (t.dying && (I.now - t.dieStart) >= static_cast<double>(kExitDur)) continue;
            kept.push_back(std::move(t));
        }
        I.toasts = std::move(kept);
    }
    if (I.toasts.empty()) return;

    // Newest toast sits at the bottom; older ones stack upward.
    float cursorBottom = bottomY;
    for (size_t idx = I.toasts.size(); idx-- > 0;) {
        ToastItem& t = I.toasts[idx];
        const float ap = static_cast<float>(t.appear.update(I.now, 1.0, I.dur(kAppearDur), motion::Enter));
        float ex = 0.0f;
        if (t.dying) ex = static_cast<float>(t.exit.update(I.now, 1.0, I.dur(kExitDur), motion::GentleExit));
        const float alpha = clampf(ap * (1.0f - ex), 0.0f, 1.0f);
        const float offY = (1.0f - ap) * 14.0f + ex * 10.0f;

        TextStyle ts = makeStyle(th.fontBody, th.textPrimary, FontWeight::Regular);
        ts.align = TextAlign::Left;
        ts.valign = TextVAlign::Middle;
        const TextMetrics tm = r.measureText(t.text, ts);
        const float iconSize = 16.0f;
        const float padX = 14.0f;
        const float gap = 8.0f;
        const float w = padX + iconSize + gap + tm.width + 16.0f;
        const float h = std::max(40.0f, tm.height + 18.0f);
        float x = centerX - w * 0.5f;
        x = clampf(x, 12.0f, std::max(12.0f, r.logicalWidth() - 12.0f - w));
        const float y = cursorBottom - h + offY;
        cursorBottom -= h + 8.0f;

        Icon icon = Icon::Info;
        Color accent = th.accent;
        switch (t.kind) {
            case ToastKind::Info: icon = Icon::Info; accent = th.accent; break;
            case ToastKind::Success: icon = Icon::CheckMark; accent = th.success; break;
            case ToastKind::Warning: icon = Icon::Warning; accent = th.warning; break;
            case ToastKind::Error: icon = Icon::Error; accent = th.danger; break;
        }

        if (alpha <= 0.001f) continue;
        r.pushOpacity(alpha);
        const float rad = std::min(th.radiusMedium + 2.0f, h * 0.5f);
        {
            ShadowStyle sh;
            sh.color = th.shadowStrong;
            sh.blur = 24.0f;
            sh.offsetY = 8.0f;
            r.drawShadow({x, y, w, h}, rad, sh);
            RoundRectStyle st;
            st.fill = th.toastBackground;
            st.fillBottom = th.toastBackground;
            st.radius = rad;
            st.stroke = Color::mix(th.stroke, th.strokeStrong, 0.3f);
            st.strokeWidth = 1.0f;
            r.drawRoundRect({x, y, w, h}, st);
        }
        r.drawIcon(icon, x + padX + iconSize * 0.5f, y + h * 0.5f, iconSize, accent);
        r.drawText(t.text, x + padX + iconSize + gap, y + h * 0.5f, ts);
        r.popOpacity();
    }
}

// ===========================================================================
// Tooltip
// ===========================================================================
void UiContext::tooltip(std::string_view id, const Rect& anchor, std::string_view text) {
    Impl& I = *impl_;
    if (text.empty()) return;
    Renderer& r = I.renderer;
    const Theme& th = *I.theme;
    const std::uint64_t key = hashId(id);
    Anim& a = I.anims[key];

    const bool over = I.allowInput && I.inClip(I.input.mouseX, I.input.mouseY) &&
                      anchor.contains(I.input.mouseX, I.input.mouseY) && !I.input.mouseDown;
    if (over) {
        if (a.hoverStart < 0.0) a.hoverStart = I.now;
    } else {
        a.hoverStart = -1.0;
    }
    const bool show = over && (I.now - a.hoverStart) >= 0.45;
    const float ap = static_cast<float>(a.appear.update(I.now, show ? 1.0 : 0.0, I.dur(show ? kHoverDur : kFadeDur),
        show ? motion::PointToPoint : motion::GentleExit));
    if (ap <= 0.01f) return;

    TextStyle ts = makeStyle(th.fontCaption, th.tooltipText, FontWeight::Regular);
    ts.align = TextAlign::Left;
    ts.valign = TextVAlign::Middle;
    const TextMetrics tm = r.measureText(text, ts);
    const float w = tm.width + 20.0f;
    const float h = std::max(28.0f, tm.height + 10.0f);
    float x = clampf(anchor.centerX() - w * 0.5f, 8.0f, std::max(8.0f, r.logicalWidth() - 8.0f - w));
    float y = anchor.y - 8.0f - h;
    if (y < 8.0f) y = anchor.bottom() + 8.0f;
    if (y + h > r.logicalHeight() - 8.0f) y = std::max(8.0f, r.logicalHeight() - 8.0f - h);

    r.pushOpacity(ap);
    const float rad = std::min(th.radiusMedium, h * 0.5f);
    {
        ShadowStyle sh;
        sh.color = th.shadowStrong;
        sh.blur = 16.0f;
        sh.offsetY = 5.0f;
        r.drawShadow({x, y, w, h}, rad, sh);
        RoundRectStyle st;
        st.fill = th.tooltipBackground;
        st.fillBottom = th.tooltipBackground;
        st.radius = rad;
        st.stroke = Color::mix(th.stroke, th.strokeStrong, 0.4f);
        st.strokeWidth = 1.0f;
        r.drawRoundRect({x, y, w, h}, st);
    }
    r.drawText(text, x + 10.0f, y + h * 0.5f, ts);
    r.popOpacity();
}

} // namespace rb::ui

