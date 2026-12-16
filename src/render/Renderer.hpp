#pragma once

// RasterBeat 2D renderer: batched OpenGL 3.3 Core, logical-pixel coordinates,
// top-left origin. Designed for Fluent-style UI and rhythm-game gameplay/HUD.
//
// Quick start (see tests/render_smoke.cpp for a complete working example):
//
//   rb::platform::AppWindow app;
//   rb::platform::createAppWindow({.width = 1280, .height = 800, .title = "RasterBeat"}, app, &err);
//   rb::platform::setWindowIconFromPng(app.window, "doc/img/icon.png");
//
//   rb::Renderer r;
//   r.init(app.window, &err);              // requires the GL 3.3 core context to be current
//   r.setClearColor(rb::Color::hex(0x1C1C1C));
//
//   while (running) {
//       // collect SDL events (mouse coords are logical window points)
//       r.beginFrame();                    // queries window/pixel size, sets viewport + scissor, clears
//       r.drawText("RasterBeat", 32, 24, {.size = 28, .weight = rb::FontWeight::Bold});
//       r.fillRoundRect({32, 80, 240, 48}, 8, theme.accent);
//       r.endFrame();                      // flushes the batch
//       if (wantScreenshot) r.saveScreenshot("shot.png"); // must run BEFORE present()
//       r.present();                       // SDL_GL_SwapWindow
//   }
//   r.shutdown();
//   rb::platform::destroyAppWindow(app);
//
// Key facts:
//   * One shared shader + one glyph atlas texture + one dynamic vertex buffer. Draw
//     calls are cheap and append quads; the batch flushes on clip changes, image
//     texture changes, vertex-buffer capacity, endFrame() and saveScreenshot().
//   * Clip rects are axis-aligned logical-pixel rects implemented with glScissor,
//     nested and intersected with the parent. pushClip()/popClip() flush the batch.
//   * pushTransform() is a stackable translate + uniform scale applied to every
//     primitive (including text/icons/images); rotation is per-primitive (rects,
//     images, icons) via the `rotation` fields. Clips pushed after a transform are
//     transformed; clips pushed before stay in screen space. Rotation of a whole
//     group is not supported by the transform stack - build rotated shapes with
//     drawLine()/drawRoundRect(style.rotation)/drawRing(arc).
//   * pushOpacity() multiplies the alpha of everything drawn until popOpacity()
//     (useful for dialog/page fades and disabled groups).
//   * HiDPI: logical window size (SDL_GetWindowSize) vs. pixel size
//     (SDL_GetWindowSizeInPixels). The viewport maps logical -> pixels and glyphs
//     are rasterized at the content scale, so text stays crisp. Mouse events from
//     SDL are in logical points and line up with all draw coordinates.
//   * saveScreenshot() reads the back buffer; call it after endFrame() and before
//     present(). The PNG is written in top-down row order at physical resolution.

#include "render/Text.hpp"
#include "render/Texture.hpp"
#include "render/Types.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

struct SDL_Window;

namespace rb {

// Stackable 2D transform: p' = (tx, ty) + p * scale. Uniform scale only.
struct Transform2D {
    float tx = 0.0f;
    float ty = 0.0f;
    float scale = 1.0f;
};

class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // ---------------------------------------------------------------- lifecycle
    // `window` must already own a current OpenGL 3.3+ core context (create one
    // with platform::createAppWindow(), or SDL_GL_CreateContext yourself after
    // requesting a 3.3 core profile). Loads GL entry points through
    // SDL_GL_GetProcAddress, compiles the shader, creates the glyph atlas and
    // loads system fonts. Returns false and fills *error (if given) on failure,
    // e.g. when the driver only offers OpenGL 1.1 (GDI Generic software fallback).
    bool init(SDL_Window* window, std::string* error = nullptr);
    void shutdown();
    [[nodiscard]] bool ready() const;
    [[nodiscard]] SDL_Window* window() const;

    // ------------------------------------------------------------------- frame
    // beginFrame(): queries the current window/pixel size, updates the viewport
    // and scissor, clears the framebuffer with `clear` (or the stored color),
    // and resets transforms, opacity and the clip stack.
    // endFrame(): flushes remaining geometry. present(): swaps buffers.
    // Typical order: beginFrame -> draws -> endFrame -> [saveScreenshot] -> present.
    void setClearColor(Color color);
    void beginFrame();
    void beginFrame(Color clear);
    void endFrame();
    void present();
    void flush();

    // Current logical size (same units as mouse events), physical pixel size and
    // pixel/logical ratio. Refreshed by beginFrame().
    [[nodiscard]] float logicalWidth() const;
    [[nodiscard]] float logicalHeight() const;
    [[nodiscard]] int pixelWidth() const;
    [[nodiscard]] int pixelHeight() const;
    [[nodiscard]] float contentScale() const;

    // --------------------------------------------------------------- transforms
    void pushTransform(const Transform2D& transform);
    void pushTransform(float tx, float ty, float scale = 1.0f);
    void popTransform();
    void resetTransform();

    // ------------------------------------------------------------------ opacity
    void pushOpacity(float alpha); // multiplies the alpha of everything drawn until popOpacity()
    void popOpacity();
    void resetOpacity();

    // --------------------------------------------------------------------- clip
    // Axis-aligned clip in logical pixels. Nested clips intersect with the parent.
    // Any clip outside the window or with non-positive size clips everything.
    void pushClip(const Rect& rect);
    void popClip();
    void resetClip();

    // ------------------------------------------------------------------- shapes
    // All shape calls are affected by the current transform + opacity.
    void fillRect(const Rect& rect, Color color);
    void fillRoundRect(const Rect& rect, float radius, Color color);
    void fillRoundRect(const Rect& rect, float radius, Color top, Color bottom,
        GradientDirection dir = GradientDirection::Vertical);
    void strokeRoundRect(const Rect& rect, float radius, Color color, float width = 1.5f);
    // Full-featured rounded rect: solid/gradient fill + inside stroke + soft shadow
    // + rotation (radians, clockwise around the rect center).
    void drawRoundRect(const Rect& rect, const RoundRectStyle& style);
    // Soft SDF shadow behind a rounded rect (no fill). `shadow.enabled` is ignored here.
    void drawShadow(const Rect& rect, float radius, const ShadowStyle& shadow);
    // Rotated filled rect with optional corner radius (shortcut for RoundRectStyle).
    void fillRotatedRect(const Rect& rect, float rotation, Color color, float radius = 0.0f);
    void fillCircle(Vec2 center, float radius, Color color);
    // Ring or arc. radius = outer radius; thickness grows inward. Angles in radians:
    // 0 = +x (right), positive = clockwise on screen. sweep = kTwoPi for a full ring,
    // e.g. startAngle = -kPi * 0.5f, sweep = progress * kTwoPi for a progress arc.
    void drawRing(Vec2 center, float radius, float thickness, Color color, float startAngle = 0.0f,
        float sweep = kTwoPi);
    // Arbitrary-angle line. roundCaps = true draws a capsule (radius = thickness/2);
    // false draws square ends. Useful for judgement lines, holds, flick decorations.
    void drawLine(Vec2 a, Vec2 b, float thickness, Color color, bool roundCaps = true);

    // ------------------------------------------------------------------- images
    // Draws a texture into `dst`. Cover/Contain/Stretch mapping, rounded-corner
    // clip, rotation, tint (multiplied with the texture; alpha = opacity). If the
    // texture is invalid (missing file), a Fluent gradient placeholder with a
    // music-note glyph is drawn instead - never a crash or a black box.
    void drawImage(const Texture& texture, const Rect& dst, const ImageOptions& options = {});
    // Convenience: cover-fit image with a rounded corner radius and optional tint.
    void drawImage(const Texture& texture, float x, float y, float w, float h, float radius = 0.0f,
        Color tint = Color::white());
    // Fluent gradient placeholder (auto-used by drawImage for invalid textures).
    void drawImagePlaceholder(const Rect& dst, float radius = 12.0f, bool light = false,
        const ImageOptions* options = nullptr);

    // Loads a PNG/JPG/BMP from disk (stb_image, RGBA preserved). Returns an invalid
    // Texture on failure (no crash). `options.blur` pre-blurs on the CPU.
    // Load once and keep the Texture; do not reload every frame.
    Texture loadTexture(std::string_view path, const TextureLoadOptions& options = {});
    Texture loadTextureFromMemory(const void* data, std::size_t size, const TextureLoadOptions& options = {});
    // Pre-blurred copy of an existing texture (ambient/cover background). `radius`
    // is a Gaussian sigma in source pixels; the image is downsampled to a small
    // working size first, so large radii are cheap. Returns an invalid Texture on
    // failure (e.g. texture invalid or context lost).
    Texture blurTexture(const Texture& source, float radius);
    // Explicit release (same as texture.reset()).
    void destroyTexture(Texture& texture);

    // -------------------------------------------------------------- text & icons
    // Measures text without rasterizing. Handles multi-line, wrapping, maxWidth
    // ellipsis and fallback fonts. const; does not draw.
    TextMetrics measureText(std::string_view utf8, const TextStyle& style = {}) const;

    // Draws UTF-8 text. (x, y) is the anchor selected by style.align/valign.
    // Supports Chinese/English/digits/punctuation, Regular/SemiBold/Bold,
    // multi-line '\n', wrapping and ellipsis truncation, optional drop shadow.
    // Returns the measured block that was drawn.
    TextMetrics drawText(std::string_view utf8, float x, float y, const TextStyle& style = {});

    // Segoe MDL2 Assets icon centred on (cx, cy); `size` is the em box in logical
    // pixels (18-20 looks like a standard Fluent icon). Missing glyphs draw a small
    // neutral placeholder dot instead of tofu. The rotation overload rotates the
    // glyph around (cx, cy).
    void drawIcon(Icon icon, float cx, float cy, float size, Color color);
    void drawIcon(Icon icon, float cx, float cy, float size, Color color, float rotationRad);
    // Ink bounding box of the icon at `size` (width/height), for layout.
    TextMetrics measureIcon(Icon icon, float size) const;
    // False only when no usable icon font was found (all icons become placeholders).
    [[nodiscard]] bool iconsAvailable() const;
    [[nodiscard]] bool fontsAvailable() const;
    // Diagnostic summary of the loaded font files (e.g. "Regular=segoeui.ttf ...").
    [[nodiscard]] const std::string& fontReport() const;

    // ---------------------------------------------------------------- screenshot
    // Reads the current back buffer (glReadPixels) and writes a PNG with
    // stb_image_write, flipping rows to top-down order and forcing opaque alpha.
    // Call after endFrame() and BEFORE present() (the back buffer is undefined
    // after a swap). Returns false and fills *error on failure.
    bool saveScreenshot(std::string_view path, std::string* error = nullptr);

    // Last error message (init/shader/texture/screenshot).
    [[nodiscard]] const std::string& lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace rb
