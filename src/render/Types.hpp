#pragma once

// RasterBeat 2D rendering primitives: geometry, color and shared style structs.
//
// Conventions used everywhere in src/render and src/ui:
//   * Coordinates are LOGICAL pixels (the same units SDL reports for window size
//     and mouse events), origin at the top-left, +x right, +y down.
//   * Rotation is in radians and positive = clockwise on screen (because +y is down).
//   * All draw calls are immediate-mode: they append quads to an internal batch
//     that is flushed by Renderer::endFrame()/flush().
//   * Colors are straight (non-premultiplied) RGBA in 0..1.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rb {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

inline constexpr float degToRad(float degrees) noexcept { return degrees * (kPi / 180.0f); }

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline constexpr Vec2 operator+(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
inline constexpr Vec2 operator-(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
inline constexpr Vec2 operator*(Vec2 a, float s) noexcept { return {a.x * s, a.y * s}; }

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    [[nodiscard]] constexpr float left() const noexcept { return x; }
    [[nodiscard]] constexpr float top() const noexcept { return y; }
    [[nodiscard]] constexpr float right() const noexcept { return x + w; }
    [[nodiscard]] constexpr float bottom() const noexcept { return y + h; }
    [[nodiscard]] constexpr float centerX() const noexcept { return x + w * 0.5f; }
    [[nodiscard]] constexpr float centerY() const noexcept { return y + h * 0.5f; }
    [[nodiscard]] constexpr Vec2 center() const noexcept { return {centerX(), centerY()}; }
    [[nodiscard]] constexpr bool empty() const noexcept { return w <= 0.0f || h <= 0.0f; }
    [[nodiscard]] constexpr bool contains(float px, float py) const noexcept {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    [[nodiscard]] constexpr bool contains(Vec2 p) const noexcept { return contains(p.x, p.y); }
    [[nodiscard]] constexpr Rect inset(float d) const noexcept { return {x + d, y + d, w - 2.0f * d, h - 2.0f * d}; }
    [[nodiscard]] constexpr Rect inset(float dx, float dy) const noexcept {
        return {x + dx, y + dy, w - 2.0f * dx, h - 2.0f * dy};
    }
    [[nodiscard]] constexpr Rect expanded(float d) const noexcept { return {x - d, y - d, w + 2.0f * d, h + 2.0f * d}; }
    [[nodiscard]] constexpr Rect translated(float dx, float dy) const noexcept { return {x + dx, y + dy, w, h}; }

    [[nodiscard]] static constexpr Rect fromLTRB(float l, float t, float r, float b) noexcept {
        return {l, t, r - l, b - t};
    }
};

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    // 0xRRGGBB with an optional alpha.
    [[nodiscard]] static constexpr Color hex(std::uint32_t rrggbb, float alpha = 1.0f) noexcept {
        return {static_cast<float>((rrggbb >> 16) & 0xFFu) / 255.0f,
            static_cast<float>((rrggbb >> 8) & 0xFFu) / 255.0f,
            static_cast<float>(rrggbb & 0xFFu) / 255.0f, alpha};
    }

    // 0xRRGGBBAA.
    [[nodiscard]] static constexpr Color hex8(std::uint32_t rrggbbaa) noexcept {
        return {static_cast<float>((rrggbbaa >> 24) & 0xFFu) / 255.0f,
            static_cast<float>((rrggbbaa >> 16) & 0xFFu) / 255.0f,
            static_cast<float>((rrggbbaa >> 8) & 0xFFu) / 255.0f,
            static_cast<float>(rrggbbaa & 0xFFu) / 255.0f};
    }

    [[nodiscard]] static constexpr Color white(float alpha = 1.0f) noexcept { return {1.0f, 1.0f, 1.0f, alpha}; }
    [[nodiscard]] static constexpr Color black(float alpha = 1.0f) noexcept { return {0.0f, 0.0f, 0.0f, alpha}; }

    // Same color with a new alpha (handy for hover/highlight variants).
    [[nodiscard]] constexpr Color withAlpha(float alpha) const noexcept { return {r, g, b, alpha}; }

    // Component-wise linear interpolation (alpha included).
    [[nodiscard]] static constexpr Color mix(const Color& a, const Color& b, float t) noexcept {
        t = std::clamp(t, 0.0f, 1.0f);
        return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
    }

    // Porter-Duff "fg over bg" for straight-alpha colors. Useful for layering a
    // translucent tint over a theme surface without doing the math by hand.
    [[nodiscard]] static Color over(const Color& fg, const Color& bg) noexcept {
        const float outA = fg.a + bg.a * (1.0f - fg.a);
        if (outA <= 1e-6f) return {0.0f, 0.0f, 0.0f, 0.0f};
        const float inv = 1.0f / outA;
        return {(fg.r * fg.a + bg.r * bg.a * (1.0f - fg.a)) * inv,
            (fg.g * fg.a + bg.g * bg.a * (1.0f - fg.a)) * inv,
            (fg.b * fg.a + bg.b * bg.a * (1.0f - fg.a)) * inv, outA};
    }
};

inline Color withAlpha(Color c, float alpha) noexcept {
    c.a = alpha;
    return c;
}

// Move the RGB toward white / black; alpha is preserved.
inline Color lighten(Color c, float amount) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    return {c.r + (1.0f - c.r) * amount, c.g + (1.0f - c.g) * amount, c.b + (1.0f - c.b) * amount, c.a};
}

inline Color darken(Color c, float amount) noexcept {
    amount = std::clamp(amount, 0.0f, 1.0f);
    const float k = 1.0f - amount;
    return {c.r * k, c.g * k, c.b * k, c.a};
}

enum class GradientDirection {
    Vertical,   // top -> bottom
    Horizontal, // left -> right
};

// Soft shadow / glow drawn behind a rounded rectangle (SDF falloff).
struct ShadowStyle {
    bool enabled = false;
    Color color = Color::black(0.35f);
    float blur = 24.0f;     // falloff radius in logical px (0 = hard-edged offset)
    float spread = 0.0f;    // additional expansion of the shadow shape
    float offsetX = 0.0f;
    float offsetY = 8.0f;
};

// Full style for a rounded rectangle: fill (solid or gradient), inside stroke,
// optional soft shadow and rotation.
struct RoundRectStyle {
    Color fill = Color::white();        // top / left color (or the only color)
    Color fillBottom = Color::white();  // bottom / right color; equal to fill = solid
    GradientDirection gradient = GradientDirection::Vertical;
    float radius = 0.0f;
    Color stroke = Color::black(0.0f);
    float strokeWidth = 0.0f;           // stroke is drawn INSIDE the rect bounds
    ShadowStyle shadow{};
    float rotation = 0.0f;              // radians, clockwise, around the rect center
};

enum class ImageFit {
    Stretch, // fill the destination rect exactly (may distort)
    Cover,   // preserve aspect, crop overflow (default; good for cover art)
    Contain, // preserve aspect, letterbox inside the destination
};

struct ImageOptions {
    float radius = 0.0f;            // rounded-corner clip in logical px
    float rotation = 0.0f;          // radians, clockwise, around the destination center
    Color tint = Color::white();    // multiplied with the texture; alpha = opacity
    ImageFit fit = ImageFit::Cover; // how the source maps into the destination
    Rect source{};                  // optional normalized (0..1) sub-rectangle of the source; empty = whole texture
    bool placeholderLight = false;  // palette used when the texture is invalid (missing image fallback)
};

// Options for Renderer::loadTexture()/loadTextureFromMemory().
struct TextureLoadOptions {
    // If > 0, the CPU-side image is downsampled and Gaussian-blurred before upload
    // (sigma expressed in source pixels). Used for ambient/cover backgrounds.
    float blur = 0.0f;
};

} // namespace rb
