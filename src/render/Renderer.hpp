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
#include <span>
#include <string>
#include <string_view>

struct SDL_Window;
struct SDL_GLContextState;

namespace rb {

// Stackable 2D transform: p' = (tx, ty) + p * scale. Uniform scale only.
struct Transform2D {
    float tx = 0.0f;
    float ty = 0.0f;
    float scale = 1.0f;
};

// ===========================================================================
// Skewed / parallelogram primitives (Phigros-style song-select UI)
// ===========================================================================
//
// A Parallelogram is anchored at its TOP edge and defined as:
//
//           (x, y) ______________________________ (x + w, y)
//                 /                              /
//                /                              /
//               /                              /
//   (x + bottomShift, y + h) ________________ (x + bottomShift + w, y + h)
//
//   * top edge    : (x, y) .. (x + w, y)
//   * bottom edge : (x + bottomShift, y + h) .. (x + bottomShift + w, y + h)
//   * left / right edges join the top and bottom edges; slant = bottomShift / h
//   * `bottomShift` is the horizontal offset of the bottom edge relative to the
//     top edge:
//       bottomShift < 0 -> bottom edge shifted LEFT, top edge shifted RIGHT
//                          (the Phigros / CSS skewX(-15deg) look: the slants
//                           lean like "/", the shape sits further right at the
//                           top; a 50px-high bar shifts by 13.40px)
//       bottomShift > 0 -> bottom edge shifted RIGHT, top edge shifted LEFT
//       bottomShift == 0 -> plain axis-aligned rectangle
//
// CSS equivalence: `transform: skewX(deg)` (default transform-origin: 50% 50%)
// on a CSS layout box {x, y, w, h} produces
//       bottomShift = h * tan(deg)
//       top edge x  = box.x - 0.5 * h * tan(deg)
// so CSS `skewX(-15deg)` is a parallelogram with
//       bottomShift = -h * tan(15deg) = -0.267949 * h
//       top edge    = [box.x + 0.5*h*tan15, box.x + w + 0.5*h*tan15]
//       bottom edge = [box.x - 0.5*h*tan15, box.x + w - 0.5*h*tan15]
// `skewBox(cssBox, -15.0f)` returns exactly that shape; `fillSkewedRect()` and
// `drawSkewedImage()` accept the CSS box + angle directly.
//
// If you lay out by the shape's VISIBLE axis-aligned bounding box (e.g. boxes
// measured from a screenshot) instead of by a CSS layout box, use
//       skewBounds({x, y, w, h}, -15.0f)
// which returns the parallelogram whose tight AABB is exactly that rect (its
// top edge is |h*tan(deg)| shorter than the AABB width). `shape.bounds()`
// returns the tight AABB of any Parallelogram.
//
// TL;DR for Phigros: `bottomShift = -0.267949f * h`, top edge is to the RIGHT
// of the bottom edge; `skewBox`/`skewBounds` compute this for you.
struct Parallelogram {
    float x = 0.0f;           // top edge left x
    float y = 0.0f;           // top edge y (top of the shape)
    float w = 0.0f;           // top/bottom edge length (horizontal width)
    float h = 0.0f;           // height
    float bottomShift = 0.0f; // bottom edge x offset relative to the top edge

    // Tight axis-aligned bounding box (min x .. max x, y .. y + h).
    [[nodiscard]] Rect bounds() const noexcept {
        const float left = x + (bottomShift < 0.0f ? bottomShift : 0.0f);
        return {left, y, w + (bottomShift < 0.0f ? -bottomShift : bottomShift), h};
    }
    // Visual centre = centroid of the four corners.
    [[nodiscard]] Vec2 center() const noexcept { return {x + w * 0.5f + bottomShift * 0.5f, y + h * 0.5f}; }
    [[nodiscard]] bool empty() const noexcept { return w <= 0.0f || h <= 0.0f; }
};

// CSS `skewX(skewDegrees)` on an untransformed layout box, about its centre.
// Negative angles lean the top edge to the right (Phigros: -15.0f).
[[nodiscard]] Parallelogram skewBox(const Rect& cssBox, float skewDegrees);

// Parallelogram with the given tight axis-aligned bounding box whose slant is
// CSS skewX(skewDegrees). Use this when positioning by visible bounds.
[[nodiscard]] Parallelogram skewBounds(const Rect& bounds, float skewDegrees);

// Options for drawParallelogramImage() / drawSkewedImage().
struct SkewImageOptions {
    Color tint = Color::white();    // multiplied with the texture; alpha = opacity
    ImageFit fit = ImageFit::Cover; // how the upright image maps into the content rect
    Rect source{};                  // optional normalized 0..1 sub-rect of the texture; empty = whole
    Rect content{};                 // optional upright content rect (logical px, unskewed); empty = shape.bounds()
    bool placeholderLight = false;  // placeholder palette when the texture is invalid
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
    // Between frames only: rebind the same GL context and all cached assets.
    bool bindWindow(SDL_Window* window, SDL_GLContextState* context);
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

    // ------------------------------------------------- skewed / parallelogram
    // Anti-aliased filled parallelogram (see Parallelogram at the top of this
    // header for the geometry). The solid overload fills with one color; the
    // two-color overload interpolates vertically in the sheared frame (top edge
    // color -> bottom edge color). Obeys transform/opacity and the scissor clip.
    void fillParallelogram(const Parallelogram& shape, Color color);
    void fillParallelogram(const Parallelogram& shape, Color top, Color bottom);

    // CSS-box convenience: `box` is the UNTRANSFORMED layout box, `skewDegrees`
    // is the CSS skewX() angle (Phigros: -15.0f). The shape is skewed about the
    // box centre. Equivalent to fillParallelogram(skewBox(box, skewDegrees), color).
    // NOTE: the visible AABB is wider than `box` by |h*tan(deg)|; if you position
    // by visible bounds use fillParallelogram(skewBounds(bounds, deg), color).
    void fillSkewedRect(const Rect& box, float skewDegrees, Color color);

    // Upright image clipped to a parallelogram: "content stays upright, only the
    // frame / clip is slanted". The texture is mapped upright (never sheared)
    // into the content rect with `fit`/`source`, then masked by the shape with
    // anti-aliased slanted edges; pixels outside the shape are transparent.
    //   * content rect = options.content if non-empty, else shape.bounds() (the
    //     tight AABB) -> by default the upright image covers the whole visible
    //     shape with no gaps. If you provide a smaller content rect, only that
    //     region is painted (still clipped to the shape).
    //   * tint (incl. alpha/opacity), source sub-rect, Cover/Contain/Stretch,
    //     rounded/placeholder fallback for an invalid texture are supported.
    //   * Obeys the transform/opacity stacks and the current scissor clip.
    //   * `fit` is applied inside the content rect; aspect is preserved for
    //     Cover/Contain, Stretch fills the content rect.
    void drawParallelogramImage(const Texture& texture, const Parallelogram& shape,
        const SkewImageOptions& options = {});
    // CSS-box convenience: shape = skewBox(box, skewDegrees); image content
    // defaults to the shape's tight AABB (upright, cover-fitted), clipped to the
    // slanted shape. E.g. the big song cover:
    //   r.drawSkewedImage(cover, {x, y, w, h}, -15.0f, {.fit = ImageFit::Cover});
    void drawSkewedImage(const Texture& texture, const Rect& box, float skewDegrees,
        const SkewImageOptions& options = {});

    // --------------------------------------- triangles / convex polygons
    // Anti-aliased solid fills for light cones, wedges, play triangles, black
    // corner wedges, etc. Points are in pre-transform logical pixels, any winding
    // order, 3..24 vertices, and the polygon must be CONVEX (split concave shapes
    // yourself). Alpha in `color` blends normally. Each call is its own draw call
    // (the batch is flushed around it); use them sparingly.
    void fillTriangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void fillConvexPolygon(std::span<const Vec2> points, Color color);
    // Linear-gradient variants: color and alpha interpolate from `gradFrom` to
    // `gradTo` (logical px, same coordinate space as the points; clamped outside
    // the segment). Ideal for a soft light cone: alpha 0.35 at the icon, 0 at
    // the far end. Use the same point for both endpoints for a solid fill.
    void fillTriangleGradient(Vec2 a, Vec2 b, Vec2 c, Vec2 gradFrom, Vec2 gradTo, Color colorFrom, Color colorTo);
    void fillConvexPolygonGradient(std::span<const Vec2> points, Vec2 gradFrom, Vec2 gradTo, Color colorFrom,
        Color colorTo);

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
