#pragma once

// RasterBeat motion toolkit.
//
// The curves and durations in this file mirror the Windows 11 motion guidance
// published on Microsoft Learn ("Motion in Windows" and "Timing and easing"):
//   * Direct entrance: cubic-bezier(0, 0, 0, 1), 167 / 250 / 333 ms
//   * Existing elements (point-to-point): cubic-bezier(0.55, 0.55, 0, 1)
//   * Gentle exit: cubic-bezier(1, 0, 1, 1), 167 ms
//   * Fade: linear, 83 ms
//   * Strong entrance keyframes: (0.85, 0, 0, 1) / (0.85, 0, 0.75, 1) / (0.85, 0, 0, 1)
// WinUI 3 control durations: 250 ms (normal), 167 ms (fast), 83 ms (faster).

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rb::motion {

struct CubicBezier {
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 1.0f;
    float y2 = 1.0f;

    [[nodiscard]] float x(float t) const {
        const float u = 1.0f - t;
        return 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t;
    }

    [[nodiscard]] float y(float t) const {
        const float u = 1.0f - t;
        return 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t;
    }

    [[nodiscard]] float dx(float t) const {
        const float u = 1.0f - t;
        return 3.0f * u * u * x1 + 6.0f * u * t * (x2 - x1) + 3.0f * t * t * (1.0f - x2);
    }

    // Solve x(t) = progress for t, then evaluate y(t). This is the standard
    // cubic-bezier timing function used by CSS and WinUI.
    [[nodiscard]] float eval(float progress) const {
        progress = std::clamp(progress, 0.0f, 1.0f);
        if (progress <= 0.0f) return 0.0f;
        if (progress >= 1.0f) return 1.0f;
        if (std::abs(x1 - y1) < 1e-6f && std::abs(x2 - y2) < 1e-6f) return progress;

        float t = progress;
        for (int i = 0; i < 8; ++i) {
            const float error = x(t) - progress;
            if (std::abs(error) < 1e-6f) return y(t);
            const float slope = dx(t);
            if (std::abs(slope) < 1e-6f) break;
            t -= error / slope;
            if (t < 0.0f || t > 1.0f) {
                t = std::clamp(t, 0.0f, 1.0f);
                break;
            }
        }

        // Guaranteed fallback: bisection on the monotonic x(t) curve.
        float lo = 0.0f;
        float hi = 1.0f;
        for (int i = 0; i < 24; ++i) {
            t = (lo + hi) * 0.5f;
            if (x(t) < progress)
                lo = t;
            else
                hi = t;
        }
        return y((lo + hi) * 0.5f);
    }
};

inline constexpr CubicBezier Enter{0.0f, 0.0f, 0.0f, 1.0f};          // Fast Out, Slow In
inline constexpr CubicBezier PointToPoint{0.55f, 0.55f, 0.0f, 1.0f}; // Existing elements
inline constexpr CubicBezier GentleExit{1.0f, 0.0f, 1.0f, 1.0f};     // Slow Out, Fast In
inline constexpr CubicBezier Linear{0.0f, 0.0f, 1.0f, 1.0f};
inline constexpr CubicBezier StrongKey1{0.85f, 0.0f, 0.0f, 1.0f};
inline constexpr CubicBezier StrongKey2{0.85f, 0.0f, 0.75f, 1.0f};
inline constexpr CubicBezier StrongKey3{0.85f, 0.0f, 0.0f, 1.0f};

inline constexpr double DurFaster = 0.083; // WinUI ControlFasterAnimationDuration
inline constexpr double DurFast = 0.167;   // WinUI ControlFastAnimationDuration
inline constexpr double DurNormal = 0.250; // WinUI ControlNormalAnimationDuration
inline constexpr double DurSlow = 0.333;

// Windows' three-keyframe "strong entrance" (167 ms + 167 ms + 333 ms).
// Returns progress in the same 0..1 space; callers map it onto opacity or scale.
[[nodiscard]] inline float strongEntrance(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float k1 = 167.0f / 667.0f;
    const float k2 = 334.0f / 667.0f;
    if (u < k1) return StrongKey1.eval(u / k1) * 0.45f;
    if (u < k2) return 0.45f + StrongKey2.eval((u - k1) / (k2 - k1)) * 0.35f;
    return 0.80f + StrongKey3.eval((u - k2) / (1.0f - k2)) * 0.20f;
}

// A small, dependency-free tween used by every animated control.
class Tween {
public:
    [[nodiscard]] double value() const noexcept { return value_; }
    [[nodiscard]] double target() const noexcept { return to_; }
    [[nodiscard]] bool active() const noexcept { return !(value_ == to_); }

    void snap(double v) noexcept {
        value_ = from_ = to_ = v;
        initialized_ = true;
    }

    double update(double now, double target, double duration, const CubicBezier& curve = Enter) noexcept {
        if (!initialized_) {
            value_ = from_ = to_ = target;
            start_ = now;
            duration_ = duration;
            curve_ = curve;
            initialized_ = true;
            return value_;
        }
        if (target != to_) {
            from_ = value_;
            to_ = target;
            start_ = now;
            duration_ = std::max(0.0, duration);
            curve_ = curve;
        }
        if (duration_ <= 0.0) {
            value_ = to_;
            return value_;
        }
        const double u = (now - start_) / duration_;
        if (u >= 1.0) {
            value_ = to_;
        } else if (u > 0.0) {
            value_ = from_ + (to_ - from_) * static_cast<double>(curve_.eval(static_cast<float>(u)));
        }
        return value_;
    }

private:
    double value_ = 0.0;
    double from_ = 0.0;
    double to_ = 0.0;
    double start_ = 0.0;
    double duration_ = 0.0;
    CubicBezier curve_{};
    bool initialized_ = false;
};

} // namespace rb::motion
