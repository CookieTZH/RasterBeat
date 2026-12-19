// RasterBeat 2D renderer implementation.
//
// Architecture (see Renderer.hpp for the public contract):
//   * One GLSL 330 core shader handles every primitive via a mode in the vertex
//     stream: 0 fill, 1 inside stroke, 2 soft SDF shadow, 3 textured quad with
//     optional rounded-corner SDF mask, 4 glyph/icon quad (atlas alpha), 5 ring/arc.
//   * Every vertex carries position (already in NDC), UV, unrotated local offset
//     (used for SDFs and gradients), two colors (fill + gradient bottom / tint),
//     parameters, half extents and arc angles. Rotation is baked into the vertex
//     positions on the CPU; the local attribute stays unrotated so SDFs work.
//   * A single shared glyph atlas (2048x2048 RGBA, coverage in alpha) holds every
//     font face and all icons. Shapes do not sample the texture, so fills, strokes,
//     shadows, text and icons batch together with no texture switches; only
//     drawImage() switches textures (and flushes).
//   * Clipping uses glScissor; pushClip/popClip flush the batch before changing
//     the scissor rectangle. Clips are axis-aligned logical rects intersected with
//     the parent and transformed by the current pushTransform().
//   * Text: UTF-8 decode -> fallback-aware shaping (advances + kerning) -> wrapping
//     / ellipsis layout -> stb_truetype rasterization into the atlas -> quads
//     snapped to the pixel grid when no transform is active.

#include "render/Renderer.hpp"

#include "render/GL.hpp"

#include "stb_image.h"
#include "stb_image_write.h"
#include "stb_truetype.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace rb {

using namespace rb::gl;

namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

constexpr float kAaPad = 1.0f;

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

std::filesystem::path pathFromUtf8(std::string_view utf8) {
    std::u8string u;
    u.reserve(utf8.size());
    for (const char c : utf8) u.push_back(static_cast<char8_t>(static_cast<unsigned char>(c)));
    return std::filesystem::path(u);
}

bool readFileBytes(std::string_view utf8Path, std::vector<unsigned char>& out) {
    std::error_code ec;
    const std::filesystem::path p = pathFromUtf8(utf8Path);
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    const auto size = std::filesystem::file_size(p, ec);
    if (ec || size == 0 || size > (512u * 1024u * 1024u)) return false;
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.resize(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return in.gcount() == static_cast<std::streamsize>(out.size());
}

bool writeFileBytes(std::string_view utf8Path, const void* data, size_t size) {
    std::error_code ec;
    const std::filesystem::path p = pathFromUtf8(utf8Path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(out);
}

// ---------------------------------------------------------------------------
// Vertex layout: 22 floats / 88 bytes. Must match the attribute setup + shader.
// ---------------------------------------------------------------------------
struct Vtx {
    float x, y;           // NDC position
    float u, v;           // texture coords (atlas or image)
    float lx, ly;         // local offset from shape center (unrotated, logical px)
    float r, g, b, a;     // color (fill top / stroke / shadow / tint / glyph)
    float r2, g2, b2, a2; // second color (gradient end)
    float mode, radius, stroke, aux; // aux: gradient dir (fill/stroke) or blur (shadow)
    float hx, hy;         // SDF half extents
    float arc0, arc1;     // ring start angle / sweep
};
static_assert(sizeof(Vtx) == 22 * sizeof(float), "Vtx layout changed");

constexpr float kModeFill = 0.0f;
constexpr float kModeStroke = 1.0f;
constexpr float kModeShadow = 2.0f;
constexpr float kModeImage = 3.0f;
constexpr float kModeGlyph = 4.0f;
constexpr float kModeRing = 5.0f;
constexpr float kModeSkewFill = 6.0f;
constexpr float kModeSkewImage = 7.0f;
constexpr float kModePoly = 8.0f;
constexpr int kMaxPolyEdges = 24;
constexpr float kFullSweep = 6.2831853f;

const char* kVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec2 aLocal;
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec4 aColor2;
layout(location = 5) in vec4 aParams;
layout(location = 6) in vec2 aHalf;
layout(location = 7) in vec2 aArc;

out vec2 vUV;
out vec2 vLocal;
out vec4 vColor;
out vec4 vColor2;
out vec4 vParams;
out vec2 vHalf;
out vec2 vArc;

void main() {
    vUV = aUV;
    vLocal = aLocal;
    vColor = aColor;
    vColor2 = aColor2;
    vParams = aParams;
    vHalf = aHalf;
    vArc = aArc;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)GLSL";

const char* kFragmentShader = R"GLSL(#version 330 core
in vec2 vUV;
in vec2 vLocal;
in vec4 vColor;
in vec4 vColor2;
in vec4 vParams;
in vec2 vHalf;
in vec2 vArc;

uniform sampler2D uTex;
// Convex-polygon mode: up to 24 inward half-planes f(p) = x*p.x + y*p.y + z >= 0
// (normalised so |(x,y)| = 1, in pre-transform logical units), and the linear
// gradient endpoints uGrad.xy -> uGrad.zw.
uniform vec3 uEdges[24];
uniform int uEdgeCount;
uniform vec4 uGrad;

out vec4 fragColor;

float sdRoundBox(vec2 p, vec2 b, float r) {
    r = min(r, min(b.x, b.y));
    r = max(r, 0.0);
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

// Pixel coverage from a signed distance: 1 inside, 0 outside, 0.5 on the edge.
float coverage(float d) {
    float w = fwidth(d);
    return clamp(0.5 - d / max(w, 1e-5), 0.0, 1.0);
}

void main() {
    int mode = int(vParams.x + 0.5);
    vec4 result = vec4(0.0);

    if (mode == 6 || mode == 7) {
        // Sheared-rectangle mask. vLocal carries the parallelogram's own (u, v)
        // frame: u in [0, w] across the edge (un-sheared x), v in [0, h] down.
        // Each edge gets its own 1-pixel coverage ramp; the product is the
        // anti-aliased coverage of the slanted shape.
        float u = vLocal.x;
        float v = vLocal.y;
        float gu = max(length(vec2(dFdx(u), dFdy(u))), 1e-5);
        float gv = max(length(vec2(dFdx(v), dFdy(v))), 1e-5);
        float a = clamp(0.5 + u / gu, 0.0, 1.0) * clamp(0.5 + (vHalf.x - u) / gu, 0.0, 1.0)
                * clamp(0.5 + v / gv, 0.0, 1.0) * clamp(0.5 + (vHalf.y - v) / gv, 0.0, 1.0);
        if (mode == 7) {
            // Upright image (vUV is the un-sheared content mapping) masked by the
            // slanted shape: content stays upright, only the crop is skewed.
            vec4 t = texture(uTex, vUV);
            result = vec4(t.rgb * vColor.rgb, t.a * vColor.a * a);
        } else {
            // Solid / vertical-gradient fill in the sheared frame.
            float g = clamp(v / max(vHalf.y, 1e-4), 0.0, 1.0);
            vec3 rgb = mix(vColor.rgb, vColor2.rgb, g);
            float ga = mix(vColor.a, vColor2.a, g);
            result = vec4(rgb, ga * a);
        }
    } else if (mode == 8) {
        // Convex polygon: product of per-edge half-plane coverages. Edge functions
        // are signed distances in pre-transform logical units; fwidth() converts
        // the ramp to one screen pixel, so it stays correct under pushTransform.
        vec2 p = vUV;
        float a = 1.0;
        for (int i = 0; i < uEdgeCount; ++i) {
            vec3 e = uEdges[i];
            float f = e.x * p.x + e.y * p.y + e.z;
            a *= clamp(0.5 + f / max(fwidth(f), 1e-5), 0.0, 1.0);
        }
        vec2 gd = uGrad.zw - uGrad.xy;
        float gt = clamp(dot(p - uGrad.xy, gd) / max(dot(gd, gd), 1e-6), 0.0, 1.0);
        vec4 base = mix(vColor, vColor2, gt);
        result = vec4(base.rgb, base.a * a);
    } else if (mode == 3 || mode == 4) {
        vec4 t = texture(uTex, vUV);
        vec3 rgb = t.rgb * vColor.rgb;
        float a = t.a * vColor.a;
        if (mode == 3) {
            float d = sdRoundBox(vLocal, vHalf, vParams.y);
            a *= coverage(d);
        }
        result = vec4(rgb, a);
    } else if (mode == 5) {
        float len = length(vLocal);
        float d = len - vParams.y;
        float a = coverage(d);
        if (vParams.z < vParams.y - 0.05) {
            float inner = len - (vParams.y - vParams.z);
            a *= 1.0 - coverage(inner);
        }
        if (vArc.y < 6.28318) {
            float ang = atan(vLocal.y, vLocal.x);
            float d0 = mod(ang - vArc.x + 6.2831853, 6.2831853);
            float aa = clamp(fwidth(ang), 1e-4, 0.08);
            a *= smoothstep(-aa, aa, d0) * (1.0 - smoothstep(vArc.y - aa, vArc.y + aa, d0));
        }
        result = vec4(vColor.rgb, vColor.a * a);
    } else if (mode == 2) {
        float d = sdRoundBox(vLocal, vHalf, vParams.y);
        float blur = max(vParams.w, 0.001);
        float t = clamp(1.0 - d / blur, 0.0, 1.0);
        float a = t * t * (3.0 - 2.0 * t);
        result = vec4(vColor.rgb, vColor.a * a);
    } else {
        float d = sdRoundBox(vLocal, vHalf, vParams.y);
        float a = coverage(d);
        if (mode == 1) {
            a *= 1.0 - coverage(d + vParams.z);
        }
        float g;
        if (vParams.w < 0.5) {
            g = clamp(0.5 + vLocal.y / max(2.0 * vHalf.y, 1e-4), 0.0, 1.0);
        } else {
            g = clamp(0.5 + vLocal.x / max(2.0 * vHalf.x, 1e-4), 0.0, 1.0);
        }
        vec3 rgb = mix(vColor.rgb, vColor2.rgb, g);
        float ga = mix(vColor.a, vColor2.a, g);
        result = vec4(rgb, ga * a);
    }

    if (result.a <= 0.0005) discard;
    fragColor = result;
}
)GLSL";

enum FontRole {
    RoleRegular = 0,
    RoleSemiBold = 1,
    RoleBold = 2,
    RoleIcon = 3,
    RoleCount = 4,
};

int roleForWeight(FontWeight w) {
    switch (w) {
        case FontWeight::SemiBold: return RoleSemiBold;
        case FontWeight::Bold: return RoleBold;
        case FontWeight::Regular:
        default: return RoleRegular;
    }
}

bool isCjk(uint32_t cp) {
    return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFFEF) || (cp >= 0x20000 && cp <= 0x2FA1F) ||
           (cp >= 0x3040 && cp <= 0x30FF);
}

void decodeUtf8(std::string_view s, std::vector<uint32_t>& out) {
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        const unsigned char c = p[i];
        uint32_t cp = 0;
        int len = 0;
        if (c < 0x80) {
            cp = c;
            len = 1;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1Fu;
            len = 2;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0Fu;
            len = 3;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07u;
            len = 4;
        } else {
            ++i;
            continue;
        }
        if (i + static_cast<size_t>(len) > n) break;
        bool ok = true;
        for (int k = 1; k < len; ++k) {
            if ((p[i + static_cast<size_t>(k)] & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (p[i + static_cast<size_t>(k)] & 0x3Fu);
        }
        if (!ok) {
            ++i;
            continue;
        }
        i += static_cast<size_t>(len);
        if (cp == 0 || cp == 0xFEFF) continue;
        out.push_back(cp);
    }
}

struct Face {
    std::string name;
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    bool ok = false;
};

struct Glyph {
    int ax = 0;
    int ay = 0;
    int w = 0;
    int h = 0;
    int xoff = 0;
    int yoff = 0;
};

struct LItem {
    uint32_t cp = 0;
    int face = -1;
    float x = 0.0f;
    float adv = 0.0f;
};

struct LLine {
    std::vector<LItem> items;
    float width = 0.0f;
};

struct LLayout {
    std::vector<LLine> lines;
    float width = 0.0f;
    float height = 0.0f;
    float lineHeight = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    float gap = 0.0f;
    float baselineOffset = 0.0f;
    bool truncated = false;
};

} // namespace

// ---------------------------------------------------------------------------
// Renderer::Impl
// ---------------------------------------------------------------------------
struct Renderer::Impl {
    // ---- lifecycle / GL objects ----
    SDL_Window* window = nullptr;
    bool ready = false;
    std::string lastError;

    GLuint program = 0;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLint uTex = -1;
    GLint uEdges = -1;
    GLint uEdgeCount = -1;
    GLint uGrad = -1;

    // ---- sizes ----
    float logicalW = 1280.0f;
    float logicalH = 800.0f;
    int pixelW = 0;
    int pixelH = 0;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float contentScale = 1.0f;
    Color clearColor = Color::hex(0x1C1C1C);

    // ---- state stacks ----
    std::vector<Transform2D> xfStack;
    std::vector<float> opacityStack;
    float opacity = 1.0f;
    std::vector<Rect> clipStack;

    // ---- batch ----
    std::vector<Vtx> verts;
    GLuint boundTexture = 0;

    // ---- fonts ----
    std::vector<Face> faces;
    std::vector<int> chains[RoleCount];
    std::unordered_map<uint64_t, Glyph> glyphCache;
    GLuint atlasTex = 0;
    static constexpr int kAtlasW = 2048;
    static constexpr int kAtlasH = 2048;
    int penX = 0;
    int penY = 0;
    int rowH = 0;
    std::string fontReport;
    bool fontsLoaded = false;

    static constexpr size_t kMaxVerts = 6 * 16384;

    // ------------------------------------------------------------------ state
    [[nodiscard]] bool identityTransform() const {
        return xfStack.size() == 1 && xfStack.back().tx == 0.0f && xfStack.back().ty == 0.0f &&
               xfStack.back().scale == 1.0f;
    }

    [[nodiscard]] Vec2 applyXf(Vec2 p) const {
        const Transform2D& t = xfStack.back();
        return {t.tx + p.x * t.scale, t.ty + p.y * t.scale};
    }

    [[nodiscard]] Rect applyXfRect(const Rect& r) const {
        const Transform2D& t = xfStack.back();
        return {t.tx + r.x * t.scale, t.ty + r.y * t.scale, r.w * t.scale, r.h * t.scale};
    }

    static Rect intersectRect(const Rect& a, const Rect& b) {
        const float l = std::max(a.x, b.x);
        const float t = std::max(a.y, b.y);
        const float r = std::min(a.x + a.w, b.x + b.w);
        const float bo = std::min(a.y + a.h, b.y + b.h);
        return {l, t, std::max(0.0f, r - l), std::max(0.0f, bo - t)};
    }

    void applyScissor() {
        if (!gl::fn.Scissor) return;
        Rect c{0.0f, 0.0f, logicalW, logicalH};
        if (!clipStack.empty()) c = clipStack.back();
        if (pixelW <= 0 || pixelH <= 0) {
            gl::fn.Scissor(0, 0, 0, 0);
            return;
        }
        int ix0 = static_cast<int>(std::lround(c.x * scaleX));
        int iy0 = static_cast<int>(std::lround(c.y * scaleY));
        int ix1 = static_cast<int>(std::lround((c.x + c.w) * scaleX));
        int iy1 = static_cast<int>(std::lround((c.y + c.h) * scaleY));
        ix0 = std::clamp(ix0, 0, pixelW);
        ix1 = std::clamp(ix1, 0, pixelW);
        iy0 = std::clamp(iy0, 0, pixelH);
        iy1 = std::clamp(iy1, 0, pixelH);
        const int w = std::max(0, ix1 - ix0);
        const int h = std::max(0, iy1 - iy0);
        gl::fn.Scissor(ix0, pixelH - iy1, w, h);
    }

    void syncSizes() {
        int lw = 0;
        int lh = 0;
        int pw = 0;
        int ph = 0;
        if (window) {
            SDL_GetWindowSize(window, &lw, &lh);
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
        }
        logicalW = static_cast<float>(std::max(1, lw));
        logicalH = static_cast<float>(std::max(1, lh));
        if (pw <= 0 || ph <= 0) {
            pixelW = 0;
            pixelH = 0;
            return;
        }
        pixelW = pw;
        pixelH = ph;
        scaleX = static_cast<float>(pixelW) / logicalW;
        scaleY = static_cast<float>(pixelH) / logicalH;
        const float cs = 0.5f * (scaleX + scaleY);
        contentScale = clampf(cs, 0.5f, 4.0f);
    }

    // ------------------------------------------------------------------ flush
    void flush() {
        if (!ready || verts.empty() || !gl::fn.DrawArrays) {
            verts.clear();
            return;
        }
        gl::fn.BindVertexArray(vao);
        gl::fn.BindBuffer(GL_ARRAY_BUFFER, vbo);
        gl::fn.BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vtx)), verts.data(),
            GL_STREAM_DRAW);
        const GLsizei count = static_cast<GLsizei>(verts.size());
        gl::fn.DrawArrays(GL_TRIANGLES, 0, count);
        verts.clear();
    }

    void bindTexture(GLuint tex) {
        if (boundTexture == tex) return;
        flush();
        gl::fn.BindTexture(GL_TEXTURE_2D, tex);
        boundTexture = tex;
    }

    void reserveVerts(size_t n) {
        if (verts.size() + n > kMaxVerts) flush();
    }

    // ------------------------------------------------------------------ emit
    // Note: capacity is managed per primitive by the callers (reserveVerts),
    // never per vertex here. Flushing in the middle of a primitive used to
    // split a quad and corrupt the triangle topology of the following batch.
    void put(float lx, float ly, float px, float py, float u, float v, const Color& c1, const Color& c2, float mode,
        float radius, float stroke, float aux, float hx, float hy, float arc0 = 0.0f, float arc1 = 0.0f) {
        if (opacity <= 0.0f) return;
        if (pixelW <= 0 || pixelH <= 0) return;
        const Vec2 sp = applyXf({px, py});
        Vtx vt{};
        vt.x = sp.x / logicalW * 2.0f - 1.0f;
        vt.y = 1.0f - sp.y / logicalH * 2.0f;
        vt.u = u;
        vt.v = v;
        vt.lx = lx;
        vt.ly = ly;
        vt.r = c1.r;
        vt.g = c1.g;
        vt.b = c1.b;
        vt.a = c1.a * opacity;
        vt.r2 = c2.r;
        vt.g2 = c2.g;
        vt.b2 = c2.b;
        vt.a2 = c2.a * opacity;
        vt.mode = mode;
        vt.radius = radius;
        vt.stroke = stroke;
        vt.aux = aux;
        vt.hx = hx;
        vt.hy = hy;
        vt.arc0 = arc0;
        vt.arc1 = arc1;
        verts.push_back(vt);
    }

    void emitTri(int i0, int i1, int i2, const float* lx, const float* ly, const float* px, const float* py,
        const Color& c1, const Color& c2, float mode, float radius, float stroke, float aux, float hx, float hy,
        float arc0 = 0.0f, float arc1 = 0.0f) {
        reserveVerts(3);
        const int idx[3] = {i0, i1, i2};
        for (const int i : idx) {
            put(lx[i], ly[i], px[i], py[i], 0.0f, 0.0f, c1, c2, mode, radius, stroke, aux, hx, hy, arc0, arc1);
        }
    }

    // Rounded rect fill / stroke / shadow geometry is generated as 4 local corners
    // expanded by an antialias pad so the SDF can fade across the shape edge.
    void emitRoundRect(const Rect& r, float radius, const Color& c1, const Color& c2, float gradDir, float mode,
        float strokeWidth, float rotation, float pad) {
        if (r.w <= 0.0f || r.h <= 0.0f) return;
        if (c1.a <= 0.0f && c2.a <= 0.0f) return;
        const float hx = r.w * 0.5f;
        const float hy = r.h * 0.5f;
        const float ex = hx + pad;
        const float ey = hy + pad;
        const Vec2 c = r.center();
        const float cs = std::cos(rotation);
        const float sn = std::sin(rotation);
        const float lxs[4] = {-ex, ex, ex, -ex};
        const float lys[4] = {-ey, -ey, ey, ey};
        float px[4];
        float py[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = c.x + lxs[i] * cs - lys[i] * sn;
            py[i] = c.y + lxs[i] * sn + lys[i] * cs;
        }
        const float rad = std::max(0.0f, radius);
        const float sw = std::max(0.0f, strokeWidth);
        emitTri(0, 1, 2, lxs, lys, px, py, c1, c2, mode, rad, sw, gradDir, hx, hy);
        emitTri(0, 2, 3, lxs, lys, px, py, c1, c2, mode, rad, sw, gradDir, hx, hy);
    }

    void emitShadow(const Rect& r, float radius, const ShadowStyle& sh, float rotation) {
        if (r.w <= 0.0f || r.h <= 0.0f || sh.color.a <= 0.0f || opacity <= 0.0f) return;
        const float spread = std::max(0.0f, sh.spread);
        const float blur = std::max(0.0f, sh.blur);
        const float hsx = r.w * 0.5f + spread;
        const float hsy = r.h * 0.5f + spread;
        const float rad = std::max(0.0f, radius + spread);
        const float ex = hsx + blur + 1.0f;
        const float ey = hsy + blur + 1.0f;
        const Vec2 c{r.centerX() + sh.offsetX, r.centerY() + sh.offsetY};
        const float cs = std::cos(rotation);
        const float sn = std::sin(rotation);
        const float lxs[4] = {-ex, ex, ex, -ex};
        const float lys[4] = {-ey, -ey, ey, ey};
        float px[4];
        float py[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = c.x + lxs[i] * cs - lys[i] * sn;
            py[i] = c.y + lxs[i] * sn + lys[i] * cs;
        }
        emitTri(0, 1, 2, lxs, lys, px, py, sh.color, sh.color, kModeShadow, rad, 0.0f, blur, hsx, hsy);
        emitTri(0, 2, 3, lxs, lys, px, py, sh.color, sh.color, kModeShadow, rad, 0.0f, blur, hsx, hsy);
    }

    void emitRing(Vec2 center, float radius, float thickness, const Color& color, float startAngle, float sweep) {
        if (radius <= 0.0f || thickness <= 0.0f || color.a <= 0.0f || opacity <= 0.0f) return;
        const float e = radius + kAaPad;
        const float lxs[4] = {-e, e, e, -e};
        const float lys[4] = {-e, -e, e, e};
        float px[4];
        float py[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = center.x + lxs[i];
            py[i] = center.y + lys[i];
        }
        const float sw = std::min(thickness, radius);
        emitTri(0, 1, 2, lxs, lys, px, py, color, color, kModeRing, radius, sw, 0.0f, e, e, startAngle, sweep);
        emitTri(0, 2, 3, lxs, lys, px, py, color, color, kModeRing, radius, sw, 0.0f, e, e, startAngle, sweep);
    }

    void emitGlyphQuad(float cx, float cy, float w, float h, float u0, float v0, float u1, float v1,
        const Color& color, float rotation, bool snap) {
        if (w <= 0.0f || h <= 0.0f || color.a <= 0.0f || opacity <= 0.0f) return;
        const float hx = w * 0.5f;
        const float hy = h * 0.5f;
        if (snap && rotation == 0.0f) {
            // Snap the quad's top-left to the physical pixel grid in screen space,
            // then map back through the current transform. Glyphs are rasterized at
            // contentScale * transformScale, so text is crisp at 1:1 and at integer
            // pixel positions even under a uniform stage scale / translation.
            const Transform2D& xt = xfStack.back();
            if (xt.scale > 0.01f) {
                const float x0 = cx - hx;
                const float y0 = cy - hy;
                const float sx =
                    (std::round((xt.tx + x0 * xt.scale) * scaleX) / scaleX - xt.tx) / xt.scale;
                const float sy =
                    (std::round((xt.ty + y0 * xt.scale) * scaleY) / scaleY - xt.ty) / xt.scale;
                cx = sx + hx;
                cy = sy + hy;
            }
        }
        const float cs = std::cos(rotation);
        const float sn = std::sin(rotation);
        const float lxs[4] = {-hx, hx, hx, -hx};
        const float lys[4] = {-hy, -hy, hy, hy};
        float px[4];
        float py[4];
        float us[4];
        float vs[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = cx + lxs[i] * cs - lys[i] * sn;
            py[i] = cy + lxs[i] * sn + lys[i] * cs;
            us[i] = u0 + (lxs[i] + hx) / w * (u1 - u0);
            vs[i] = v0 + (lys[i] + hy) / h * (v1 - v0);
        }
        reserveVerts(6);
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : tris) {
            for (const int i : tri) {
                put(lxs[i], lys[i], px[i], py[i], us[i], vs[i], color, color, kModeGlyph, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            }
        }
    }

    // ------------------------------------------------------------------ fonts
    static std::filesystem::path fontDirectory() {
        const char* dir = std::getenv("WINDIR");
        if (!dir || !*dir) dir = std::getenv("SystemRoot");
        std::filesystem::path base;
        if (dir && *dir) {
            base = pathFromUtf8(dir);
        } else {
            base = "C:/Windows";
        }
        return base / "Fonts";
    }

    int addFace(const std::filesystem::path& dir, const char* filename) {
        const std::filesystem::path p = dir / filename;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(p, ec)) return -1;
        std::ifstream in(p, std::ios::binary);
        if (!in) return -1;
        Face face;
        face.name = filename;
        in.seekg(0, std::ios::end);
        const std::streamoff len = in.tellg();
        if (len <= 0 || len > (128 * 1024 * 1024)) return -1;
        in.seekg(0, std::ios::beg);
        face.data.resize(static_cast<size_t>(len));
        in.read(reinterpret_cast<char*>(face.data.data()), static_cast<std::streamsize>(face.data.size()));
        if (in.gcount() != static_cast<std::streamsize>(face.data.size())) return -1;
        const int offset = stbtt_GetFontOffsetForIndex(face.data.data(), 0);
        if (offset < 0) return -1;
        if (!stbtt_InitFont(&face.info, face.data.data(), offset)) return -1;
        face.ok = true;
        faces.push_back(std::move(face));
        return static_cast<int>(faces.size()) - 1;
    }

    void buildChains() {
        for (auto& c : chains) c.clear();
        // Face indices by role; -1 = missing.
        int fReg = -1, fArial = -1, fSb = -1, fBold = -1, fMsyh = -1, fMsyhBd = -1, fSimhei = -1, fSimsun = -1,
            fIcon = -1;
        const std::filesystem::path dir = fontDirectory();
        fReg = addFace(dir, "segoeui.ttf");
        fArial = addFace(dir, "arial.ttf");
        fSb = addFace(dir, "seguisb.ttf");
        fBold = addFace(dir, "segoeuib.ttf");
        fMsyh = addFace(dir, "msyh.ttc");
        fMsyhBd = addFace(dir, "msyhbd.ttc");
        fSimhei = addFace(dir, "simhei.ttf");
        fSimsun = addFace(dir, "simsun.ttc");
        fIcon = addFace(dir, "segmdl2.ttf");

        auto add = [&](int role, std::initializer_list<int> ids) {
            for (const int id : ids) {
                if (id >= 0 && std::find(chains[role].begin(), chains[role].end(), id) == chains[role].end())
                    chains[role].push_back(id);
            }
        };
        add(RoleRegular, {fReg, fArial, fMsyh, fSimhei, fSimsun});
        add(RoleSemiBold, {fSb, fBold, fArial, fMsyhBd, fMsyh, fSimhei, fSimsun});
        add(RoleBold, {fBold, fMsyhBd, fArial, fMsyh, fSimhei, fSimsun});
        add(RoleIcon, {fIcon});
        // If the preferred Latin faces are all missing, let the text roles borrow
        // whatever face is available (e.g. a CJK font that also carries Latin).
        for (const int role : {RoleRegular, RoleSemiBold, RoleBold}) {
            if (chains[role].empty()) {
                for (const int id : {fReg, fArial, fSb, fBold, fMsyh, fMsyhBd, fSimhei, fSimsun}) {
                    if (id >= 0) {
                        chains[role].push_back(id);
                        break;
                    }
                }
            }
        }
        if (chains[RoleSemiBold].empty()) chains[RoleSemiBold] = chains[RoleRegular];
        if (chains[RoleBold].empty()) chains[RoleBold] = chains[RoleRegular];

        std::string rep;
        const char* names[RoleCount] = {"Regular", "SemiBold", "Bold", "Icons"};
        for (int role = 0; role < RoleCount; ++role) {
            if (role) rep += " | ";
            rep += names[role];
            rep += "=";
            if (chains[role].empty()) {
                rep += "(none)";
            } else {
                for (size_t i = 0; i < chains[role].size(); ++i) {
                    if (i) rep += ",";
                    rep += faces[chains[role][i]].name;
                }
            }
        }
        fontReport = rep;
        fontsLoaded = true;
    }

    [[nodiscard]] bool fontsAvailable() const {
        return !chains[RoleRegular].empty() || !chains[RoleSemiBold].empty() || !chains[RoleBold].empty();
    }

    [[nodiscard]] bool iconsAvailable() const { return !chains[RoleIcon].empty(); }

    int findFace(int role, uint32_t cp) const {
        if (role < 0 || role >= RoleCount) return -1;
        for (const int id : chains[role]) {
            if (id >= 0 && id < static_cast<int>(faces.size()) && faces[id].ok) {
                if (stbtt_FindGlyphIndex(&faces[id].info, static_cast<int>(cp)) != 0) return id;
            }
        }
        return -1;
    }

    // Advances / kerning are returned in pre-transform logical units. Glyphs are
    // rasterized at `px` pixels, which already includes contentScale * transform
    // scale, so text under pushTransform() stays pixel-crisp after transformation.
    float advanceFor(int faceIdx, uint32_t cp, int px, float size, float xfScale) const {
        if (faceIdx < 0 || faceIdx >= static_cast<int>(faces.size())) {
            if (cp == ' ') return size * 0.28f;
            return size * 0.55f;
        }
        const float sc = stbtt_ScaleForPixelHeight(&faces[faceIdx].info, static_cast<float>(px));
        int adv = 0;
        int lsb = 0;
        stbtt_GetCodepointHMetrics(&faces[faceIdx].info, static_cast<int>(cp), &adv, &lsb);
        return static_cast<float>(adv) * sc / (contentScale * xfScale);
    }

    float kernFor(int faceIdx, uint32_t a, uint32_t b, int px, float xfScale) const {
        if (faceIdx < 0 || faceIdx >= static_cast<int>(faces.size())) return 0.0f;
        const float sc = stbtt_ScaleForPixelHeight(&faces[faceIdx].info, static_cast<float>(px));
        return static_cast<float>(stbtt_GetCodepointKernAdvance(&faces[faceIdx].info, static_cast<int>(a),
                   static_cast<int>(b))) *
               sc / (contentScale * xfScale);
    }

    // ---- atlas ----
    void uploadAtlasEntry(int x, int y, int w, int h, const unsigned char* coverage) {
        if (w <= 0 || h <= 0) return;
        std::vector<unsigned char> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 255u);
        for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h); ++i) {
            rgba[i * 4u + 3u] = coverage[i];
        }
        gl::fn.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }

    bool initAtlas() {
        if (!gl::fn.GenTextures || !gl::fn.TexImage2D) return false;
        gl::fn.GenTextures(1, &atlasTex);
        if (atlasTex == 0) return false;
        gl::fn.BindTexture(GL_TEXTURE_2D, atlasTex);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        std::vector<unsigned char> zeros(static_cast<size_t>(kAtlasW) * static_cast<size_t>(kAtlasH) * 4u, 0u);
        gl::fn.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kAtlasW, kAtlasH, 0, GL_RGBA, GL_UNSIGNED_BYTE, zeros.data());
        penX = 0;
        penY = 0;
        rowH = 0;
        glyphCache.clear();
        boundTexture = atlasTex;
        return true;
    }

    void resetAtlas() {
        if (!atlasTex) return;
        if (boundTexture != atlasTex) {
            flush();
            gl::fn.BindTexture(GL_TEXTURE_2D, atlasTex);
            boundTexture = atlasTex;
        }
        std::vector<unsigned char> zeros(static_cast<size_t>(kAtlasW) * static_cast<size_t>(kAtlasH) * 4u, 0u);
        gl::fn.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kAtlasW, kAtlasH, GL_RGBA, GL_UNSIGNED_BYTE, zeros.data());
        penX = 0;
        penY = 0;
        rowH = 0;
        glyphCache.clear();
    }

    // Rasterizes one glyph into the atlas. Returns false when the atlas is full
    // (caller flushes + resets + retries once). Atlas must be bound.
    bool rasterizeGlyph(int faceIdx, uint32_t cp, int px, Glyph& out) {
        if (faceIdx < 0 || faceIdx >= static_cast<int>(faces.size())) return false;
        Face& face = faces[faceIdx];
        const float sc = stbtt_ScaleForPixelHeight(&face.info, static_cast<float>(px));
        int w = 0;
        int h = 0;
        int xoff = 0;
        int yoff = 0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(&face.info, 0.0f, sc, static_cast<int>(cp), &w, &h, &xoff, &yoff);
        if (!bmp || w <= 0 || h <= 0) {
            if (bmp) stbtt_FreeBitmap(bmp, nullptr);
            out = Glyph{};
            return true; // whitespace / empty glyph: valid, no bitmap
        }
        if (w + 2 > kAtlasW || h + 2 > kAtlasH) {
            stbtt_FreeBitmap(bmp, nullptr);
            return false;
        }
        if (penX + w + 2 > kAtlasW) {
            penX = 0;
            penY += rowH;
            rowH = 0;
        }
        if (penY + h + 2 > kAtlasH) {
            stbtt_FreeBitmap(bmp, nullptr);
            return false;
        }
        const int ax = penX;
        const int ay = penY;
        penX += w + 2;
        rowH = std::max(rowH, h + 2);
        uploadAtlasEntry(ax, ay, w, h, bmp);
        stbtt_FreeBitmap(bmp, nullptr);
        out.ax = ax;
        out.ay = ay;
        out.w = w;
        out.h = h;
        out.xoff = xoff;
        out.yoff = yoff;
        return true;
    }

    bool ensureGlyph(int faceIdx, uint32_t cp, int px, Glyph& out) {
        if (faceIdx < 0 || faceIdx >= static_cast<int>(faces.size())) return false;
        px = std::max(1, px);
        const uint64_t key =
            (static_cast<uint64_t>(px) << 48) | (static_cast<uint64_t>(faceIdx & 0xFFFF) << 32) | cp;
        const auto it = glyphCache.find(key);
        if (it != glyphCache.end()) {
            out = it->second;
            return true;
        }
        bindTexture(atlasTex);
        Glyph g{};
        if (!rasterizeGlyph(faceIdx, cp, px, g)) {
            flush();
            resetAtlas();
            if (!rasterizeGlyph(faceIdx, cp, px, g)) return false;
        }
        glyphCache.emplace(key, g);
        out = g;
        return true;
    }

    // ------------------------------------------------------------------ text layout
    LLayout layoutText(std::string_view utf8, const TextStyle& style) const {
        LLayout out;
        const int role = roleForWeight(style.weight);
        const float size = std::max(1.0f, style.size);
        const float xfScale = std::max(0.05f, xfStack.back().scale);
        const int px = std::max(1, static_cast<int>(std::lround(size * contentScale * xfScale)));
        const float denom = contentScale * xfScale;

        float asc = size * 0.8f;
        float desc = -size * 0.22f;
        float gap = 0.0f;
        if (!chains[role].empty()) {
            const Face& f = faces[chains[role][0]];
            int a = 0;
            int d = 0;
            int g = 0;
            stbtt_GetFontVMetrics(&f.info, &a, &d, &g);
            const float sc = stbtt_ScaleForPixelHeight(&f.info, static_cast<float>(px));
            asc = static_cast<float>(a) * sc / denom;
            desc = static_cast<float>(d) * sc / denom;
            gap = static_cast<float>(g) * sc / denom;
        }
        out.ascent = asc;
        out.descent = desc;
        out.gap = gap;
        out.lineHeight = style.lineHeight > 0.0f ? style.lineHeight : (asc - desc + gap) * 1.30f;
        out.baselineOffset = (out.lineHeight - (asc - desc)) * 0.5f + asc;

        std::vector<uint32_t> cps;
        decodeUtf8(utf8, cps);
        if (cps.empty()) return out;

        // Normalize control characters: \r dropped, \t -> 4 spaces.
        std::vector<uint32_t> norm;
        norm.reserve(cps.size() + 8);
        for (const uint32_t cp : cps) {
            if (cp == '\r') continue;
            if (cp == '\t') {
                for (int k = 0; k < 4; ++k) norm.push_back(' ');
            } else {
                norm.push_back(cp);
            }
        }

        std::vector<std::vector<uint32_t>> paragraphs;
        paragraphs.emplace_back();
        for (const uint32_t cp : norm) {
            if (cp == '\n') {
                paragraphs.emplace_back();
            } else {
                paragraphs.back().push_back(cp);
            }
        }

        struct Tok {
            std::vector<uint32_t> cps;
            bool space = false;
        };

        auto tokenize = [](const std::vector<uint32_t>& p) {
            std::vector<Tok> toks;
            Tok word;
            auto flushWord = [&]() {
                if (!word.cps.empty()) {
                    toks.push_back(std::move(word));
                    word = Tok{};
                }
            };
            for (const uint32_t cp : p) {
                if (cp == ' ') {
                    flushWord();
                    Tok t;
                    t.space = true;
                    t.cps.push_back(cp);
                    toks.push_back(std::move(t));
                } else if (isCjk(cp)) {
                    flushWord();
                    Tok t;
                    t.cps.push_back(cp);
                    toks.push_back(std::move(t));
                } else {
                    word.cps.push_back(cp);
                }
            }
            flushWord();
            return toks;
        };

        auto buildItems = [&](const Tok& tok, std::vector<LItem>& items) -> float {
            items.clear();
            float x = 0.0f;
            int prevFace = -1;
            uint32_t prevCp = 0;
            for (const uint32_t cp : tok.cps) {
                const int f = findFace(role, cp);
                const float adv = advanceFor(f, cp, px, size, xfScale);
                float k = 0.0f;
                if (f >= 0 && f == prevFace) k = kernFor(f, prevCp, cp, px, xfScale);
                LItem it;
                it.cp = cp;
                it.face = f;
                it.x = x + k;
                it.adv = adv + style.letterSpacing;
                x = it.x + it.adv;
                items.push_back(it);
                prevFace = f;
                prevCp = cp;
            }
            return x;
        };

        std::vector<LLine> lines;
        for (const auto& para : paragraphs) {
            const std::vector<Tok> toks = tokenize(para);
            LLine cur;
            float curW = 0.0f;
            auto finishLine = [&]() {
                cur.width = cur.items.empty() ? 0.0f : (cur.items.back().x + cur.items.back().adv);
                lines.push_back(std::move(cur));
                cur = LLine{};
                curW = 0.0f;
            };
            std::vector<LItem> items;
            for (const Tok& tok : toks) {
                const float tw = buildItems(tok, items);
                if (style.wrap && style.maxWidth > 0.0f) {
                    if (cur.items.empty() && tok.space) continue;
                    if (!cur.items.empty() && curW + tw > style.maxWidth + 0.01f) {
                        finishLine();
                        if (tok.space) continue;
                    }
                    if (tw > style.maxWidth + 0.01f && !items.empty()) {
                        for (const LItem& it : items) {
                            if (!cur.items.empty() && curW + it.adv > style.maxWidth + 0.01f) finishLine();
                            LItem ni = it;
                            ni.x = curW;
                            cur.items.push_back(ni);
                            curW += ni.adv;
                        }
                        continue;
                    }
                }
                for (const LItem& it : items) {
                    LItem ni = it;
                    ni.x = it.x + curW;
                    cur.items.push_back(ni);
                }
                curW += tw;
            }
            finishLine();
        }

        // ---- ellipsis / maxLines ----
        bool truncated = false;
        auto truncateLine = [&](LLine& line) {
            while (!line.items.empty() && line.items.back().cp == ' ') line.items.pop_back();
            bool ell = style.ellipsis;
            int eFace = -1;
            float eAdv = 0.0f;
            if (ell) {
                eFace = findFace(role, 0x2026u);
                if (eFace >= 0) {
                    eAdv = advanceFor(eFace, 0x2026u, px, size, xfScale);
                } else {
                    ell = false;
                }
            }
            const float budget = style.maxWidth > 0.0f ? style.maxWidth - (ell ? eAdv : 0.0f) : 1e9f;
            while (!line.items.empty()) {
                const float endX = line.items.back().x + line.items.back().adv;
                if (endX <= budget + 0.01f) break;
                line.items.pop_back();
            }
            while (!line.items.empty() && line.items.back().cp == ' ') line.items.pop_back();
            if (ell) {
                const float x = line.items.empty() ? 0.0f : (line.items.back().x + line.items.back().adv);
                if (style.maxWidth <= 0.0f || x + eAdv <= style.maxWidth + 0.01f) {
                    LItem e;
                    e.cp = 0x2026u;
                    e.face = eFace;
                    e.x = x;
                    e.adv = eAdv;
                    line.items.push_back(e);
                }
            }
            line.width = line.items.empty() ? 0.0f : (line.items.back().x + line.items.back().adv);
            truncated = true;
        };

        if (!style.wrap) {
            if (style.maxWidth > 0.0f) {
                for (LLine& line : lines) {
                    if (line.width > style.maxWidth + 0.01f) truncateLine(line);
                }
            }
        } else {
            if (style.maxLines > 0 && static_cast<int>(lines.size()) > style.maxLines) {
                lines.resize(static_cast<size_t>(style.maxLines));
                if (!lines.empty()) truncateLine(lines.back());
            }
        }
        // Non-wrap + maxLines doesn't really apply (one line per paragraph); honor
        // it anyway for symmetric behaviour.
        if (!style.wrap && style.maxLines > 0 && static_cast<int>(lines.size()) > style.maxLines) {
            lines.resize(static_cast<size_t>(style.maxLines));
            if (!lines.empty()) truncateLine(lines.back());
        }
        out.truncated = truncated;
        out.lines = std::move(lines);
        float maxW = 0.0f;
        for (const LLine& line : out.lines) maxW = std::max(maxW, line.width);
        out.width = maxW;
        out.height = static_cast<float>(out.lines.size()) * out.lineHeight;
        return out;
    }

    TextMetrics drawTextImpl(std::string_view utf8, float x, float y, const TextStyle& style) {
        const LLayout L = layoutText(utf8, style);
        if (L.lines.empty()) return {};
        TextMetrics m;
        m.width = L.width;
        m.height = L.height;
        m.lineCount = static_cast<int>(L.lines.size());
        m.truncated = L.truncated;
        if (opacity <= 0.0f || pixelW <= 0 || pixelH <= 0) return m;

        const float size = std::max(1.0f, style.size);
        const float xfScale = std::max(0.05f, xfStack.back().scale);
        const int px = std::max(1, static_cast<int>(std::lround(size * contentScale * xfScale)));
        const float denom = contentScale * xfScale;
        float originX = x;
        if (style.align == TextAlign::Center) originX = x - L.width * 0.5f;
        else if (style.align == TextAlign::Right) originX = x - L.width;
        float topY = y;
        if (style.valign == TextVAlign::Middle) topY = y - L.height * 0.5f;
        else if (style.valign == TextVAlign::Bottom) topY = y - L.height;

        auto pass = [&](const Color& color, float dy) {
            if (color.a <= 0.0f) return;
            bindTexture(atlasTex);
            for (size_t li = 0; li < L.lines.size(); ++li) {
                const LLine& line = L.lines[li];
                float lineLeft = originX;
                if (style.align == TextAlign::Center) lineLeft = originX + (L.width - line.width) * 0.5f;
                else if (style.align == TextAlign::Right) lineLeft = originX + (L.width - line.width);
                const float baseline = topY + L.baselineOffset + static_cast<float>(li) * L.lineHeight + dy;
                for (const LItem& it : line.items) {
                    if (it.face < 0 || it.cp == ' ') continue;
                    Glyph g{};
                    if (!ensureGlyph(it.face, it.cp, px, g)) continue;
                    if (g.w <= 0 || g.h <= 0) continue;
                    const float qx = lineLeft + it.x + static_cast<float>(g.xoff) / denom;
                    const float qy = baseline + static_cast<float>(g.yoff) / denom;
                    const float qw = static_cast<float>(g.w) / denom;
                    const float qh = static_cast<float>(g.h) / denom;
                    const float u0 = static_cast<float>(g.ax) / static_cast<float>(kAtlasW);
                    const float v0 = static_cast<float>(g.ay) / static_cast<float>(kAtlasH);
                    const float u1 = static_cast<float>(g.ax + g.w) / static_cast<float>(kAtlasW);
                    const float v1 = static_cast<float>(g.ay + g.h) / static_cast<float>(kAtlasH);
                    emitGlyphQuad(qx + qw * 0.5f, qy + qh * 0.5f, qw, qh, u0, v0, u1, v1, color, 0.0f, true);
                }
            }
        };

        if (style.shadow && style.shadowColor.a > 0.0f) pass(style.shadowColor, style.shadowOffsetY);
        pass(style.color, 0.0f);
        return m;
    }

    // ------------------------------------------------------------------ images
    GLuint uploadTextureRGBA(const unsigned char* rgba, int w, int h) {
        if (!rgba || w <= 0 || h <= 0) return 0;
        if (boundTexture != 0) {
            flush();
            gl::fn.BindTexture(GL_TEXTURE_2D, 0);
            boundTexture = 0;
        }
        GLuint id = 0;
        gl::fn.GenTextures(1, &id);
        if (!id) return 0;
        gl::fn.BindTexture(GL_TEXTURE_2D, id);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl::fn.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl::fn.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl::fn.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        // Restore the atlas binding so text/shape draws continue without a switch.
        if (atlasTex) {
            gl::fn.BindTexture(GL_TEXTURE_2D, atlasTex);
            boundTexture = atlasTex;
        }
        return id;
    }

    static std::vector<unsigned char> blurPixels(const std::vector<unsigned char>& src, int w, int h, float radius,
        int& outW, int& outH) {
        float scale = 1.0f;
        if (radius > 0.0f) {
            const float m = static_cast<float>(std::max(w, h));
            if (m > 160.0f) scale = 160.0f / m;
        }
        const int dw = std::max(1, static_cast<int>(std::lround(static_cast<float>(w) * scale)));
        const int dh = std::max(1, static_cast<int>(std::lround(static_cast<float>(h) * scale)));
        std::vector<float> buf(static_cast<size_t>(dw) * static_cast<size_t>(dh) * 4u, 0.0f);
        for (int y = 0; y < dh; ++y) {
            const int sy0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(y) * h / dh)), 0, h - 1);
            const int sy1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(y + 1) * h / dh)), sy0 + 1, h);
            for (int x = 0; x < dw; ++x) {
                const int sx0 = std::clamp(static_cast<int>(std::floor(static_cast<float>(x) * w / dw)), 0, w - 1);
                const int sx1 = std::clamp(static_cast<int>(std::ceil(static_cast<float>(x + 1) * w / dw)), sx0 + 1, w);
                float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                int cnt = 0;
                for (int yy = sy0; yy < sy1; ++yy) {
                    for (int xx = sx0; xx < sx1; ++xx) {
                        const size_t si = (static_cast<size_t>(yy) * static_cast<size_t>(w) + static_cast<size_t>(xx)) * 4u;
                        sum[0] += src[si + 0];
                        sum[1] += src[si + 1];
                        sum[2] += src[si + 2];
                        sum[3] += src[si + 3];
                        ++cnt;
                    }
                }
                const float inv = cnt > 0 ? 1.0f / static_cast<float>(cnt) : 0.0f;
                const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(x)) * 4u;
                for (int c = 0; c < 4; ++c) buf[di + c] = sum[c] * inv;
            }
        }
        const float sigma = radius * scale;
        if (sigma > 0.3f) {
            const int kr = std::min(48, std::max(1, static_cast<int>(std::ceil(sigma * 2.5f))));
            std::vector<float> kernel(static_cast<size_t>(2 * kr + 1), 0.0f);
            float ksum = 0.0f;
            for (int i = -kr; i <= kr; ++i) {
                const float v = std::exp(-0.5f * (static_cast<float>(i) / sigma) * (static_cast<float>(i) / sigma));
                kernel[static_cast<size_t>(i + kr)] = v;
                ksum += v;
            }
            for (float& v : kernel) v /= ksum;
            std::vector<float> tmp(buf.size(), 0.0f);
            // horizontal
            for (int y = 0; y < dh; ++y) {
                for (int x = 0; x < dw; ++x) {
                    float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                    for (int i = -kr; i <= kr; ++i) {
                        const int xx = std::clamp(x + i, 0, dw - 1);
                        const float kv = kernel[static_cast<size_t>(i + kr)];
                        const size_t si = (static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(xx)) * 4u;
                        for (int c = 0; c < 4; ++c) acc[c] += buf[si + c] * kv;
                    }
                    const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(x)) * 4u;
                    for (int c = 0; c < 4; ++c) tmp[di + c] = acc[c];
                }
            }
            // vertical
            for (int y = 0; y < dh; ++y) {
                for (int x = 0; x < dw; ++x) {
                    float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                    for (int i = -kr; i <= kr; ++i) {
                        const int yy = std::clamp(y + i, 0, dh - 1);
                        const float kv = kernel[static_cast<size_t>(i + kr)];
                        const size_t si = (static_cast<size_t>(yy) * static_cast<size_t>(dw) + static_cast<size_t>(x)) * 4u;
                        for (int c = 0; c < 4; ++c) acc[c] += tmp[si + c] * kv;
                    }
                    const size_t di = (static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(x)) * 4u;
                    for (int c = 0; c < 4; ++c) buf[di + c] = acc[c];
                }
            }
        }
        std::vector<unsigned char> out(buf.size());
        for (size_t i = 0; i < buf.size(); ++i) {
            out[i] = static_cast<unsigned char>(std::clamp(std::lround(buf[i]), 0L, 255L));
        }
        outW = dw;
        outH = dh;
        return out;
    }

    bool readTexturePixels(GLuint id, int w, int h, std::vector<unsigned char>& out) {
        if (!gl::fn.GetTexImage) {
            lastError = "glGetTexImage is not available in this OpenGL driver";
            return false;
        }
        if (boundTexture != 0) {
            flush();
            gl::fn.BindTexture(GL_TEXTURE_2D, 0);
            boundTexture = 0;
        }
        gl::fn.BindTexture(GL_TEXTURE_2D, id);
        gl::fn.PixelStorei(GL_PACK_ALIGNMENT, 1);
        out.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
        gl::fn.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
        if (atlasTex) {
            gl::fn.BindTexture(GL_TEXTURE_2D, atlasTex);
            boundTexture = atlasTex;
        }
        return true;
    }

    void drawImageQuad(GLuint texId, int texW, int texH, const Rect& dst, const ImageOptions& o) {
        if (texId == 0 || texW <= 0 || texH <= 0 || dst.w <= 0.0f || dst.h <= 0.0f) return;
        if (o.tint.a <= 0.0f || opacity <= 0.0f) return;

        float sx = 0.0f;
        float sy = 0.0f;
        float sw = 1.0f;
        float sh = 1.0f;
        if (o.source.w > 0.0f && o.source.h > 0.0f) {
            sx = o.source.x;
            sy = o.source.y;
            sw = o.source.w;
            sh = o.source.h;
        }
        const float srcAspect = (sw * static_cast<float>(texW)) / (sh * static_cast<float>(texH));
        const float dstAspect = dst.w / dst.h;
        Rect q = dst;
        float u0 = sx;
        float v0 = sy;
        float u1 = sx + sw;
        float v1 = sy + sh;
        if (o.fit == ImageFit::Cover) {
            if (srcAspect > dstAspect) {
                const float f = dstAspect / srcAspect;
                const float cut = (sw - sw * f) * 0.5f;
                u0 = sx + cut;
                u1 = sx + sw - cut;
            } else {
                const float f = srcAspect / dstAspect;
                const float cut = (sh - sh * f) * 0.5f;
                v0 = sy + cut;
                v1 = sy + sh - cut;
            }
        } else if (o.fit == ImageFit::Contain) {
            if (srcAspect > dstAspect) {
                const float nh = dst.w / srcAspect;
                q = {dst.x, dst.y + (dst.h - nh) * 0.5f, dst.w, nh};
            } else {
                const float nw = dst.h * srcAspect;
                q = {dst.x + (dst.w - nw) * 0.5f, dst.y, nw, dst.h};
            }
        }

        const float hx = q.w * 0.5f;
        const float hy = q.h * 0.5f;
        const float ex = hx + kAaPad;
        const float ey = hy + kAaPad;
        const Vec2 c = q.center();
        const float cs = std::cos(o.rotation);
        const float sn = std::sin(o.rotation);
        const float lxs[4] = {-ex, ex, ex, -ex};
        const float lys[4] = {-ey, -ey, ey, ey};
        float px[4];
        float py[4];
        float us[4];
        float vs[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = c.x + lxs[i] * cs - lys[i] * sn;
            py[i] = c.y + lxs[i] * sn + lys[i] * cs;
            // The quad is expanded by kAaPad for the antialiased SDF edge, but
            // UVs of a sub-rectangle (atlases) must stay inside the source
            // rectangle so the pad never samples the neighbouring atlas frame.
            const float cu0 = std::min(u0, u1);
            const float cu1 = std::max(u0, u1);
            const float cv0 = std::min(v0, v1);
            const float cv1 = std::max(v0, v1);
            us[i] = std::clamp(u0 + (lxs[i] + hx) / (2.0f * hx) * (u1 - u0), cu0, cu1);
            vs[i] = std::clamp(v0 + (lys[i] + hy) / (2.0f * hy) * (v1 - v0), cv0, cv1);
        }
        bindTexture(texId);
        const float rad = std::max(0.0f, o.radius);
        reserveVerts(6);
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : tris) {
            for (const int i : tri) {
                put(lxs[i], lys[i], px[i], py[i], us[i], vs[i], o.tint, o.tint, kModeImage, rad, 0.0f, 0.0f, hx, hy);
            }
        }
    }

    void drawPlaceholder(const Rect& dst, float radius, bool light, float rotation) {
        if (dst.w <= 0.0f || dst.h <= 0.0f) return;
        const Color top = light ? Color::hex(0xE7EDF4) : Color::hex(0x3D4E60);
        const Color bottom = light ? Color::hex(0xCBD7E4) : Color::hex(0x25313D);
        const Color border = light ? Color::hex(0xAEBCCB, 0.85f) : Color::white(0.10f);
        RoundRectStyle st;
        st.fill = top;
        st.fillBottom = bottom;
        st.radius = std::max(0.0f, radius);
        st.stroke = border;
        st.strokeWidth = 1.0f;
        st.rotation = rotation;
        emitRoundRect(dst, st.radius, st.fill, st.fillBottom, 0.0f, kModeFill, 0.0f, rotation, kAaPad);
        emitRoundRect(dst, st.radius, st.stroke, st.stroke, 0.0f, kModeStroke, st.strokeWidth, rotation, kAaPad);
        const float iconSize = std::min(dst.w, dst.h) * 0.34f;
        const Color ink = light ? Color::hex(0x5C6E82, 0.80f) : Color::white(0.55f);
        // Inline icon draw with rotation (uses the atlas; rebind in case the batch
        // is still bound to another image texture).
        bindTexture(atlasTex);
        const int face = findFace(RoleIcon, static_cast<uint32_t>(Icon::MusicNote));
        const float xfScale = std::max(0.05f, xfStack.back().scale);
        const float denom = contentScale * xfScale;
        const int iconPx = std::max(1, static_cast<int>(std::lround(iconSize * denom)));
        Glyph g{};
        if (face >= 0 && ensureGlyph(face, static_cast<uint32_t>(Icon::MusicNote), iconPx, g) && g.w > 0 &&
            g.h > 0) {
            const float w = static_cast<float>(g.w) / denom;
            const float h = static_cast<float>(g.h) / denom;
            emitGlyphQuad(dst.centerX(), dst.centerY(), w, h, static_cast<float>(g.ax) / kAtlasW,
                static_cast<float>(g.ay) / kAtlasH, static_cast<float>(g.ax + g.w) / kAtlasW,
                static_cast<float>(g.ay + g.h) / kAtlasH, ink, rotation, rotation == 0.0f);
        } else {
            emitRing(dst.center(), iconSize * 0.28f, iconSize * 0.10f, ink, 0.0f, kFullSweep);
        }
    }

    // ------------------------------------------------------- skewed primitives
    // Filled parallelogram, anti-aliased via the sheared-rectangle mask in the
    // shader. Vertices are the four sheared corners expanded by one logical pixel
    // in the parallelogram's own (u, v) frame; vLocal = (u, v), vHalf = (w, h).
    void fillParallelogramImpl(const Parallelogram& shape, Color top, Color bottom) {
        if (shape.w <= 0.0f || shape.h <= 0.0f) return;
        if (top.a <= 0.0f && bottom.a <= 0.0f) return;
        if (opacity <= 0.0f || pixelW <= 0 || pixelH <= 0) return;
        const float pad = kAaPad;
        const float us[4] = {-pad, shape.w + pad, shape.w + pad, -pad};
        const float vs[4] = {-pad, -pad, shape.h + pad, shape.h + pad};
        float px[4];
        float py[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = shape.x + us[i] + shape.bottomShift * (vs[i] / shape.h);
            py[i] = shape.y + vs[i];
        }
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : tris) {
            for (const int i : tri) {
                put(us[i], vs[i], px[i], py[i], 0.0f, 0.0f, top, bottom, kModeSkewFill, 0.0f, 0.0f, 0.0f, shape.w,
                    shape.h);
            }
        }
    }

    // Upright image clipped to a parallelogram. The emitted quad is upright in the
    // content rect (UV mapping is never sheared); vLocal carries the sheared-frame
    // (u, v) of each vertex relative to the shape, so the shader can mask the
    // slanted shape with anti-aliased edges.
    void drawParallelogramImageImpl(GLuint texId, int texW, int texH, const Parallelogram& shape,
        const SkewImageOptions& o) {
        if (texId == 0 || texW <= 0 || texH <= 0 || shape.w <= 0.0f || shape.h <= 0.0f) return;
        if (o.tint.a <= 0.0f || opacity <= 0.0f || pixelW <= 0 || pixelH <= 0) return;
        const Rect content = (o.content.w > 0.0f && o.content.h > 0.0f) ? o.content : shape.bounds();
        if (content.w <= 0.0f || content.h <= 0.0f) return;

        float sx = 0.0f;
        float sy = 0.0f;
        float sw = 1.0f;
        float sh = 1.0f;
        if (o.source.w > 0.0f && o.source.h > 0.0f) {
            sx = o.source.x;
            sy = o.source.y;
            sw = o.source.w;
            sh = o.source.h;
        }
        const float srcAspect = (sw * static_cast<float>(texW)) / (sh * static_cast<float>(texH));
        const float dstAspect = content.w / content.h;
        Rect q = content;
        float u0 = sx;
        float v0 = sy;
        float u1 = sx + sw;
        float v1 = sy + sh;
        if (o.fit == ImageFit::Cover) {
            if (srcAspect > dstAspect) {
                const float f = dstAspect / srcAspect;
                const float cut = (sw - sw * f) * 0.5f;
                u0 = sx + cut;
                u1 = sx + sw - cut;
            } else {
                const float f = srcAspect / dstAspect;
                const float cut = (sh - sh * f) * 0.5f;
                v0 = sy + cut;
                v1 = sy + sh - cut;
            }
        } else if (o.fit == ImageFit::Contain) {
            if (srcAspect > dstAspect) {
                const float nh = content.w / srcAspect;
                q = {content.x, content.y + (content.h - nh) * 0.5f, content.w, nh};
            } else {
                const float nw = content.h * srcAspect;
                q = {content.x + (content.w - nw) * 0.5f, content.y, nw, content.h};
            }
        }

        const float hx = q.w * 0.5f;
        const float hy = q.h * 0.5f;
        const float ex = hx + kAaPad;
        const float ey = hy + kAaPad;
        const Vec2 c = q.center();
        const float offx[4] = {-ex, ex, ex, -ex};
        const float offy[4] = {-ey, -ey, ey, ey};
        float px[4];
        float py[4];
        float us[4];
        float vs[4];
        float mu[4];
        float mv[4];
        for (int i = 0; i < 4; ++i) {
            px[i] = c.x + offx[i];
            py[i] = c.y + offy[i];
            us[i] = u0 + (offx[i] + hx) / (2.0f * hx) * (u1 - u0);
            vs[i] = v0 + (offy[i] + hy) / (2.0f * hy) * (v1 - v0);
            // Sheared-frame coordinates relative to the shape's top-left.
            const float ly = py[i] - shape.y;
            const float lx = px[i] - shape.x;
            mv[i] = ly;
            mu[i] = lx - shape.bottomShift * (ly / shape.h);
        }
        bindTexture(texId);
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : tris) {
            for (const int i : tri) {
                put(mu[i], mv[i], px[i], py[i], us[i], vs[i], o.tint, o.tint, kModeSkewImage, 0.0f, 0.0f, 0.0f,
                    shape.w, shape.h);
            }
        }
    }

    void drawSkewPlaceholderImpl(const Parallelogram& shape, bool light) {
        const Color top = light ? Color::hex(0xE7EDF4) : Color::hex(0x3D4E60);
        const Color bottom = light ? Color::hex(0xCBD7E4) : Color::hex(0x25313D);
        fillParallelogramImpl(shape, top, bottom);
    }

    // Convex polygon fill: emits one axis-aligned quad (pre-transform logical
    // coords) covering the polygon bbox plus an AA margin, and uploads the inward
    // half-plane equations + gradient endpoints as uniforms. The shader computes
    // the per-edge coverage product; vUV carries the pre-transform position.
    void fillPolygonImpl(std::span<const Vec2> pts, Color c1, Color c2, Vec2 gradFrom, Vec2 gradTo) {
        const int n = static_cast<int>(pts.size());
        if (n < 3 || n > kMaxPolyEdges) return;
        if (opacity <= 0.0f || pixelW <= 0 || pixelH <= 0) return;
        if (c1.a <= 0.0f && c2.a <= 0.0f) return;
        if (!gl::fn.Uniform3fv || !gl::fn.Uniform4f || uEdges < 0 || uEdgeCount < 0 || uGrad < 0) return;

        float cx = 0.0f;
        float cy = 0.0f;
        float minx = pts[0].x;
        float miny = pts[0].y;
        float maxx = pts[0].x;
        float maxy = pts[0].y;
        for (const Vec2& p : pts) {
            cx += p.x;
            cy += p.y;
            minx = std::min(minx, p.x);
            miny = std::min(miny, p.y);
            maxx = std::max(maxx, p.x);
            maxy = std::max(maxy, p.y);
        }
        cx /= static_cast<float>(n);
        cy /= static_cast<float>(n);

        std::array<float, kMaxPolyEdges * 3> edges{};
        int ec = 0;
        for (int i = 0; i < n; ++i) {
            const Vec2 a = pts[static_cast<size_t>(i)];
            const Vec2 b = pts[static_cast<size_t>((i + 1) % n)];
            const float dx = b.x - a.x;
            const float dy = b.y - a.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-5f) continue;
            float nx = -dy / len;
            float ny = dx / len;
            // Make the half-plane face the polygon centroid (inside = f >= 0).
            if (nx * (cx - a.x) + ny * (cy - a.y) < 0.0f) {
                nx = -nx;
                ny = -ny;
            }
            edges[static_cast<size_t>(ec) * 3u + 0u] = nx;
            edges[static_cast<size_t>(ec) * 3u + 1u] = ny;
            edges[static_cast<size_t>(ec) * 3u + 2u] = -(nx * a.x + ny * a.y);
            ++ec;
        }
        if (ec < 3) return;

        // AA margin: cover pixels whose centres sit up to ~1.5 physical pixels
        // outside the polygon (the quad is in pre-transform logical units).
        const float prePerPx = 1.0f / std::max(0.05f, xfStack.back().scale * contentScale);
        const float pad = 2.0f * prePerPx + 0.5f;
        const float x0 = minx - pad;
        const float y0 = miny - pad;
        const float x1 = maxx + pad;
        const float y1 = maxy + pad;

        flush();
        gl::fn.Uniform3fv(uEdges, ec, edges.data());
        gl::fn.Uniform1i(uEdgeCount, ec);
        gl::fn.Uniform4f(uGrad, gradFrom.x, gradFrom.y, gradTo.x, gradTo.y);

        const float px[4] = {x0, x1, x1, x0};
        const float py[4] = {y0, y0, y1, y1};
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& tri : tris) {
            for (const int i : tri) {
                // vUV = pre-transform logical position for the half-plane tests.
                put(0.0f, 0.0f, px[i], py[i], px[i], py[i], c1, c2, kModePoly, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            }
        }
        flush();
    }
};

// ===========================================================================
// Renderer public methods
// ===========================================================================

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (impl_ && impl_->ready) shutdown();
}

bool Renderer::init(SDL_Window* window, std::string* error) {
    if (impl_ && impl_->ready) shutdown();
    impl_ = std::make_unique<Impl>();
    Impl& I = *impl_;
    I.window = window;

    auto fail = [&](const std::string& message) {
        I.lastError = message;
        if (error) *error = message;
        // Tear down anything that was created; keep the window/context untouched.
        if (I.atlasTex && gl::fn.DeleteTextures) gl::fn.DeleteTextures(1, &I.atlasTex);
        if (I.vbo && gl::fn.DeleteBuffers) gl::fn.DeleteBuffers(1, &I.vbo);
        if (I.vao && gl::fn.DeleteVertexArrays) gl::fn.DeleteVertexArrays(1, &I.vao);
        if (I.program && gl::fn.DeleteProgram) gl::fn.DeleteProgram(I.program);
        I.atlasTex = 0;
        I.vbo = 0;
        I.vao = 0;
        I.program = 0;
        I.ready = false;
        gl::unload();
        return false;
    };

    if (!window) return fail("Renderer::init: window is null");
    if (!SDL_GL_GetCurrentContext()) {
        return fail("Renderer::init: no current OpenGL context. Create an OpenGL 3.3 Core context with "
                    "platform::createAppWindow() or SDL_GL_CreateContext() first.");
    }
    std::string glErr;
    if (!gl::load(&glErr)) return fail("Renderer::init: " + glErr);

    {
        const char* version = reinterpret_cast<const char*>(gl::fn.GetString(GL_VERSION));
        int major = 0;
        int minor = 0;
        const bool parsed = version && std::sscanf(version, "%d.%d", &major, &minor) == 2;
        if (!parsed || major < 3 || (major == 3 && minor < 3)) {
            std::string msg = "Renderer::init: OpenGL 3.3 Core is required, but the current driver reports \"";
            msg += version ? version : "unknown";
            const char* renderer = reinterpret_cast<const char*>(gl::fn.GetString(GL_RENDERER));
            if (renderer && *renderer) {
                msg += " (";
                msg += renderer;
                msg += ")";
            }
            msg += "\". This is usually the Microsoft GDI Generic 1.1 fallback on a machine without a GPU "
                   "OpenGL 3.3+ driver; place a Mesa llvmpipe opengl32.dll next to the executable.";
            return fail(msg);
        }
    }

    // ---- compile shaders ----
    auto compile = [&](GLenum type, const char* src, GLuint& out) -> bool {
        GLuint sh = gl::fn.CreateShader(type);
        if (!sh) {
            I.lastError = "Renderer::init: glCreateShader failed";
            return false;
        }
        gl::fn.ShaderSource(sh, 1, &src, nullptr);
        gl::fn.CompileShader(sh);
        GLint ok = 0;
        gl::fn.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            GLint len = 0;
            gl::fn.GetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
            std::string log(static_cast<size_t>(std::max(1, len)), '\0');
            gl::fn.GetShaderInfoLog(sh, static_cast<GLsizei>(log.size()), nullptr, log.data());
            I.lastError = std::string("Renderer::init: shader compile failed: ") + log;
            gl::fn.DeleteShader(sh);
            return false;
        }
        out = sh;
        return true;
    };
    GLuint vs = 0;
    GLuint fs = 0;
    if (!compile(GL_VERTEX_SHADER, kVertexShader, vs)) return fail(I.lastError);
    if (!compile(GL_FRAGMENT_SHADER, kFragmentShader, fs)) {
        gl::fn.DeleteShader(vs);
        return fail(I.lastError);
    }
    I.program = gl::fn.CreateProgram();
    gl::fn.AttachShader(I.program, vs);
    gl::fn.AttachShader(I.program, fs);
    gl::fn.LinkProgram(I.program);
    gl::fn.DeleteShader(vs);
    gl::fn.DeleteShader(fs);
    {
        GLint ok = 0;
        gl::fn.GetProgramiv(I.program, GL_LINK_STATUS, &ok);
        if (!ok) {
            GLint len = 0;
            gl::fn.GetProgramiv(I.program, GL_INFO_LOG_LENGTH, &len);
            std::string log(static_cast<size_t>(std::max(1, len)), '\0');
            gl::fn.GetProgramInfoLog(I.program, static_cast<GLsizei>(log.size()), nullptr, log.data());
            return fail(std::string("Renderer::init: shader link failed: ") + log);
        }
    }
    I.uTex = gl::fn.GetUniformLocation(I.program, "uTex");
    I.uEdges = gl::fn.GetUniformLocation(I.program, "uEdges");
    I.uEdgeCount = gl::fn.GetUniformLocation(I.program, "uEdgeCount");
    I.uGrad = gl::fn.GetUniformLocation(I.program, "uGrad");
    if (I.uEdges < 0 || I.uEdgeCount < 0 || I.uGrad < 0) {
        return fail("Renderer::init: shader uniforms uEdges/uEdgeCount/uGrad were not found");
    }

    // ---- VAO / VBO ----
    gl::fn.GenVertexArrays(1, &I.vao);
    gl::fn.BindVertexArray(I.vao);
    gl::fn.GenBuffers(1, &I.vbo);
    gl::fn.BindBuffer(GL_ARRAY_BUFFER, I.vbo);
    const GLsizei stride = static_cast<GLsizei>(sizeof(Vtx));
    auto attrib = [&](GLuint loc, GLint comps, size_t offset) {
        gl::fn.EnableVertexAttribArray(loc);
        gl::fn.VertexAttribPointer(loc, comps, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offset));
    };
    attrib(0, 2, offsetof(Vtx, x));
    attrib(1, 2, offsetof(Vtx, u));
    attrib(2, 2, offsetof(Vtx, lx));
    attrib(3, 4, offsetof(Vtx, r));
    attrib(4, 4, offsetof(Vtx, r2));
    attrib(5, 4, offsetof(Vtx, mode));
    attrib(6, 2, offsetof(Vtx, hx));
    attrib(7, 2, offsetof(Vtx, arc0));
    gl::fn.BindVertexArray(0);

    gl::fn.UseProgram(I.program);
    if (I.uTex >= 0) gl::fn.Uniform1i(I.uTex, 0);
    gl::fn.ActiveTexture(GL_TEXTURE0);
    gl::fn.Disable(GL_DEPTH_TEST);
    gl::fn.Disable(GL_CULL_FACE);
    gl::fn.Enable(GL_BLEND);
    gl::fn.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl::fn.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl::fn.PixelStorei(GL_PACK_ALIGNMENT, 1);

    I.xfStack.push_back(Transform2D{});
    I.syncSizes();
    I.verts.reserve(6 * 2048);

    I.buildChains();
    if (!I.initAtlas()) return fail("Renderer::init: failed to create the glyph atlas texture");

    I.ready = true;
    I.lastError.clear();
    return true;
}

void Renderer::shutdown() {
    if (!impl_) return;
    Impl& I = *impl_;
    const bool contextAlive = SDL_GL_GetCurrentContext() != nullptr;
    if (I.ready && contextAlive) {
        I.flush();
        if (I.atlasTex && gl::fn.DeleteTextures) gl::fn.DeleteTextures(1, &I.atlasTex);
        if (I.vbo && gl::fn.DeleteBuffers) gl::fn.DeleteBuffers(1, &I.vbo);
        if (I.vao && gl::fn.DeleteVertexArrays) gl::fn.DeleteVertexArrays(1, &I.vao);
        if (I.program && gl::fn.DeleteProgram) gl::fn.DeleteProgram(I.program);
        I.atlasTex = 0;
        I.vbo = 0;
        I.vao = 0;
        I.program = 0;
    }
    I.ready = false;
    I.verts.clear();
    I.glyphCache.clear();
    I.faces.clear();
    // After this point Texture destructors become safe no-ops.
    gl::unload();
    impl_.reset();
}

bool Renderer::ready() const {
    return impl_ && impl_->ready;
}

SDL_Window* Renderer::window() const {
    return impl_ ? impl_->window : nullptr;
}

void Renderer::setClearColor(Color color) {
    if (impl_) impl_->clearColor = color;
}

bool Renderer::bindWindow(SDL_Window* window, SDL_GLContext context) {
    if (!ready() || !window || !context || !SDL_GL_MakeCurrent(window, context)) return false;
    impl_->window = window;
    impl_->syncSizes();
    return true;
}

void Renderer::beginFrame() {
    beginFrame(impl_ ? impl_->clearColor : Color::hex(0x1C1C1C));
}

void Renderer::beginFrame(Color clear) {
    if (!impl_ || !impl_->ready) return;
    Impl& I = *impl_;
    I.clearColor = clear;
    I.verts.clear();
    I.boundTexture = 0;
    I.xfStack.clear();
    I.xfStack.push_back(Transform2D{});
    I.opacityStack.clear();
    I.opacity = 1.0f;
    I.clipStack.clear();
    I.syncSizes();
    if (I.pixelW <= 0 || I.pixelH <= 0 || !I.window) return;

    gl::fn.Viewport(0, 0, I.pixelW, I.pixelH);
    gl::fn.UseProgram(I.program);
    gl::fn.ActiveTexture(GL_TEXTURE0);
    gl::fn.Enable(GL_BLEND);
    gl::fn.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl::fn.Disable(GL_DEPTH_TEST);
    gl::fn.Disable(GL_CULL_FACE);
    gl::fn.Disable(GL_SCISSOR_TEST);
    gl::fn.ClearColor(clear.r, clear.g, clear.b, 1.0f);
    gl::fn.Clear(GL_COLOR_BUFFER_BIT);
    gl::fn.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl::fn.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl::fn.BindTexture(GL_TEXTURE_2D, I.atlasTex);
    I.boundTexture = I.atlasTex;
    gl::fn.Enable(GL_SCISSOR_TEST);
    I.applyScissor();
}

void Renderer::endFrame() {
    if (impl_) impl_->flush();
}

void Renderer::present() {
    if (impl_ && impl_->window && impl_->ready) SDL_GL_SwapWindow(impl_->window);
}

void Renderer::flush() {
    if (impl_) impl_->flush();
}

float Renderer::logicalWidth() const {
    return impl_ ? impl_->logicalW : 0.0f;
}
float Renderer::logicalHeight() const {
    return impl_ ? impl_->logicalH : 0.0f;
}
int Renderer::pixelWidth() const {
    return impl_ ? impl_->pixelW : 0;
}
int Renderer::pixelHeight() const {
    return impl_ ? impl_->pixelH : 0;
}
float Renderer::contentScale() const {
    return impl_ ? impl_->contentScale : 1.0f;
}

// ------------------------------------------------------------------ transforms
void Renderer::pushTransform(const Transform2D& transform) {
    if (!impl_) return;
    Impl& I = *impl_;
    const Transform2D cur = I.xfStack.back();
    Transform2D next;
    next.tx = cur.tx + transform.tx * cur.scale;
    next.ty = cur.ty + transform.ty * cur.scale;
    next.scale = cur.scale * transform.scale;
    I.xfStack.push_back(next);
}

void Renderer::pushTransform(float tx, float ty, float scale) {
    pushTransform(Transform2D{tx, ty, scale});
}

void Renderer::popTransform() {
    if (impl_ && impl_->xfStack.size() > 1) impl_->xfStack.pop_back();
}

void Renderer::resetTransform() {
    if (!impl_) return;
    impl_->xfStack.clear();
    impl_->xfStack.push_back(Transform2D{});
}

// ------------------------------------------------------------------ opacity
void Renderer::pushOpacity(float alpha) {
    if (!impl_) return;
    Impl& I = *impl_;
    I.opacityStack.push_back(I.opacity);
    I.opacity *= clampf(alpha, 0.0f, 1.0f);
}

void Renderer::popOpacity() {
    if (!impl_) return;
    Impl& I = *impl_;
    if (!I.opacityStack.empty()) {
        I.opacity = I.opacityStack.back();
        I.opacityStack.pop_back();
    }
}

void Renderer::resetOpacity() {
    if (!impl_) return;
    impl_->opacityStack.clear();
    impl_->opacity = 1.0f;
}

// ------------------------------------------------------------------ clip
void Renderer::pushClip(const Rect& rect) {
    if (!impl_ || !impl_->ready) return;
    Impl& I = *impl_;
    const Rect screen = I.applyXfRect(rect);
    const Rect parent = I.clipStack.empty() ? Rect{0.0f, 0.0f, I.logicalW, I.logicalH} : I.clipStack.back();
    const Rect inter = Impl::intersectRect(parent, screen);
    I.flush();
    I.clipStack.push_back(inter);
    I.applyScissor();
}

void Renderer::popClip() {
    if (!impl_ || !impl_->ready) return;
    Impl& I = *impl_;
    if (I.clipStack.empty()) return;
    I.flush();
    I.clipStack.pop_back();
    I.applyScissor();
}

void Renderer::resetClip() {
    if (!impl_ || !impl_->ready) return;
    Impl& I = *impl_;
    if (I.clipStack.empty()) return;
    I.flush();
    I.clipStack.clear();
    I.applyScissor();
}

// ------------------------------------------------------------------ shapes
void Renderer::fillRect(const Rect& rect, Color color) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRoundRect(rect, 0.0f, color, color, 0.0f, kModeFill, 0.0f, 0.0f, kAaPad);
}

void Renderer::fillRoundRect(const Rect& rect, float radius, Color color) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRoundRect(rect, radius, color, color, 0.0f, kModeFill, 0.0f, 0.0f, kAaPad);
}

void Renderer::fillRoundRect(const Rect& rect, float radius, Color top, Color bottom, GradientDirection dir) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRoundRect(rect, radius, top, bottom, dir == GradientDirection::Horizontal ? 1.0f : 0.0f, kModeFill, 0.0f,
        0.0f, kAaPad);
}

void Renderer::strokeRoundRect(const Rect& rect, float radius, Color color, float width) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRoundRect(rect, radius, color, color, 0.0f, kModeStroke, width, 0.0f, kAaPad);
}

void Renderer::drawRoundRect(const Rect& rect, const RoundRectStyle& style) {
    if (!impl_ || !impl_->ready) return;
    Impl& I = *impl_;
    if (style.shadow.enabled) I.emitShadow(rect, style.radius, style.shadow, style.rotation);
    I.emitRoundRect(rect, style.radius, style.fill, style.fillBottom,
        style.gradient == GradientDirection::Horizontal ? 1.0f : 0.0f, kModeFill, 0.0f, style.rotation, kAaPad);
    if (style.strokeWidth > 0.0f && style.stroke.a > 0.0f) {
        I.emitRoundRect(rect, style.radius, style.stroke, style.stroke, 0.0f, kModeStroke, style.strokeWidth,
            style.rotation, kAaPad);
    }
}

void Renderer::drawShadow(const Rect& rect, float radius, const ShadowStyle& shadow) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitShadow(rect, radius, shadow, 0.0f);
}

void Renderer::fillRotatedRect(const Rect& rect, float rotation, Color color, float radius) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRoundRect(rect, radius, color, color, 0.0f, kModeFill, 0.0f, rotation, kAaPad);
}

void Renderer::fillCircle(Vec2 center, float radius, Color color) {
    if (!impl_ || !impl_->ready) return;
    impl_->emitRing(center, radius, radius, color, 0.0f, kFullSweep);
}

void Renderer::drawRing(Vec2 center, float radius, float thickness, Color color, float startAngle, float sweep) {
    if (!impl_ || !impl_->ready) return;
    if (radius <= 0.0f || thickness <= 0.0f) return;
    if (sweep <= 0.0f) return;
    if (sweep >= kTwoPi - 0.0001f) sweep = kFullSweep;
    impl_->emitRing(center, radius, std::min(thickness, radius), color, startAngle, sweep);
}

void Renderer::drawLine(Vec2 a, Vec2 b, float thickness, Color color, bool roundCaps) {
    if (!impl_ || !impl_->ready) return;
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (thickness <= 0.0f || color.a <= 0.0f) return;
    if (len < 0.01f) {
        if (roundCaps) fillCircle(a, thickness * 0.5f, color);
        return;
    }
    const float ang = std::atan2(dy, dx);
    const Rect r{(a.x + b.x) * 0.5f - len * 0.5f, (a.y + b.y) * 0.5f - thickness * 0.5f, len, thickness};
    impl_->emitRoundRect(r, roundCaps ? thickness * 0.5f : 0.0f, color, color, 0.0f, kModeFill, 0.0f, ang, kAaPad);
}

// ------------------------------------------------------------------ skewed / parallelogram
Parallelogram skewBox(const Rect& cssBox, float skewDegrees) {
    const float t = std::tan(degToRad(skewDegrees));
    Parallelogram p;
    p.y = cssBox.y;
    p.h = cssBox.h;
    p.w = cssBox.w;
    p.bottomShift = cssBox.h * t;
    p.x = cssBox.x - 0.5f * cssBox.h * t;
    return p;
}

Parallelogram skewBounds(const Rect& bounds, float skewDegrees) {
    const float t = std::tan(degToRad(skewDegrees));
    const float shift = bounds.h * t;
    Parallelogram p;
    p.y = bounds.y;
    p.h = bounds.h;
    p.bottomShift = shift;
    p.x = bounds.x - std::min(0.0f, shift);
    p.w = std::max(0.0f, bounds.w - std::fabs(shift));
    return p;
}

void Renderer::fillParallelogram(const Parallelogram& shape, Color color) {
    if (!impl_ || !impl_->ready) return;
    impl_->fillParallelogramImpl(shape, color, color);
}

void Renderer::fillParallelogram(const Parallelogram& shape, Color top, Color bottom) {
    if (!impl_ || !impl_->ready) return;
    impl_->fillParallelogramImpl(shape, top, bottom);
}

void Renderer::fillSkewedRect(const Rect& box, float skewDegrees, Color color) {
    fillParallelogram(skewBox(box, skewDegrees), color);
}

void Renderer::fillTriangle(Vec2 a, Vec2 b, Vec2 c, Color color) {
    if (!impl_ || !impl_->ready) return;
    const Vec2 pts[3] = {a, b, c};
    impl_->fillPolygonImpl(std::span<const Vec2>(pts, 3), color, color, Vec2{0.0f, 0.0f}, Vec2{0.0f, 0.0f});
}

void Renderer::fillTriangleGradient(Vec2 a, Vec2 b, Vec2 c, Vec2 gradFrom, Vec2 gradTo, Color colorFrom,
    Color colorTo) {
    if (!impl_ || !impl_->ready) return;
    const Vec2 pts[3] = {a, b, c};
    impl_->fillPolygonImpl(std::span<const Vec2>(pts, 3), colorFrom, colorTo, gradFrom, gradTo);
}

void Renderer::fillConvexPolygon(std::span<const Vec2> points, Color color) {
    if (!impl_ || !impl_->ready) return;
    impl_->fillPolygonImpl(points, color, color, Vec2{0.0f, 0.0f}, Vec2{0.0f, 0.0f});
}

void Renderer::fillConvexPolygonGradient(std::span<const Vec2> points, Vec2 gradFrom, Vec2 gradTo, Color colorFrom,
    Color colorTo) {
    if (!impl_ || !impl_->ready) return;
    impl_->fillPolygonImpl(points, colorFrom, colorTo, gradFrom, gradTo);
}

void Renderer::drawParallelogramImage(const Texture& texture, const Parallelogram& shape,
    const SkewImageOptions& options) {
    if (!impl_ || !impl_->ready || shape.empty()) return;
    if (texture.id_ == 0) {
        pushOpacity(options.tint.a);
        impl_->drawSkewPlaceholderImpl(shape, options.placeholderLight);
        const Vec2 c = shape.center();
        const float iconSize = std::min(shape.w, shape.h) * 0.34f;
        const Color ink = options.placeholderLight ? Color::hex(0x5C6E82, 0.80f) : Color::white(0.55f);
        drawIcon(Icon::MusicNote, c.x, c.y, iconSize, ink);
        popOpacity();
        return;
    }
    impl_->drawParallelogramImageImpl(texture.id_, texture.width_, texture.height_, shape, options);
}

void Renderer::drawSkewedImage(const Texture& texture, const Rect& box, float skewDegrees,
    const SkewImageOptions& options) {
    drawParallelogramImage(texture, skewBox(box, skewDegrees), options);
}

// ------------------------------------------------------------------ images
void Renderer::drawImage(const Texture& texture, const Rect& dst, const ImageOptions& options) {
    if (!impl_ || !impl_->ready || dst.w <= 0.0f || dst.h <= 0.0f) return;
    if (texture.id_ == 0) {
        pushOpacity(options.tint.a);
        impl_->drawPlaceholder(dst, options.radius, options.placeholderLight, options.rotation);
        popOpacity();
        return;
    }
    impl_->drawImageQuad(texture.id_, texture.width_, texture.height_, dst, options);
}

void Renderer::drawImage(const Texture& texture, float x, float y, float w, float h, float radius, Color tint) {
    ImageOptions o;
    o.radius = radius;
    o.tint = tint;
    drawImage(texture, Rect{x, y, w, h}, o);
}

void Renderer::drawImagePlaceholder(const Rect& dst, float radius, bool light, const ImageOptions* options) {
    if (!impl_ || !impl_->ready) return;
    const float rotation = options ? options->rotation : 0.0f;
    const bool useLight = light || (options && options->placeholderLight);
    impl_->drawPlaceholder(dst, radius, useLight, rotation);
}

Texture Renderer::loadTexture(std::string_view path, const TextureLoadOptions& options) {
    if (!impl_ || !impl_->ready) return {};
    std::vector<unsigned char> bytes;
    if (!readFileBytes(path, bytes)) {
        impl_->lastError = "loadTexture: cannot read file: " + std::string(path);
        return {};
    }
    Texture t = loadTextureFromMemory(bytes.data(), bytes.size(), options);
    if (!t.valid()) impl_->lastError = "loadTexture(" + std::string(path) + "): " + impl_->lastError;
    return t;
}

Texture Renderer::loadTextureFromMemory(const void* data, std::size_t size, const TextureLoadOptions& options) {
    if (!impl_ || !impl_->ready) return {};
    Impl& I = *impl_;
    if (!data || size == 0) {
        I.lastError = "loadTextureFromMemory: empty data";
        return {};
    }
    int w = 0;
    int h = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load_from_memory(static_cast<const unsigned char*>(data), static_cast<int>(size), &w,
        &h, &channels, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        const char* reason = stbi_failure_reason();
        I.lastError = std::string("image decode failed: ") + (reason ? reason : "unknown");
        return {};
    }
    GLuint id = 0;
    int outW = w;
    int outH = h;
    if (options.blur > 0.0f) {
        std::vector<unsigned char> src(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
        std::vector<unsigned char> blurred = Impl::blurPixels(src, w, h, options.blur, outW, outH);
        id = I.uploadTextureRGBA(blurred.data(), outW, outH);
    } else {
        id = I.uploadTextureRGBA(pixels, w, h);
    }
    stbi_image_free(pixels);
    if (id == 0) {
        I.lastError = "loadTexture: GL texture upload failed";
        return {};
    }
    Texture t;
    t.id_ = id;
    t.width_ = outW;
    t.height_ = outH;
    return t;
}

Texture Renderer::blurTexture(const Texture& source, float radius) {
    if (!impl_ || !impl_->ready || !source.valid()) return {};
    Impl& I = *impl_;
    std::vector<unsigned char> raw;
    if (!I.readTexturePixels(source.id_, source.width_, source.height_, raw)) return {};
    int outW = source.width_;
    int outH = source.height_;
    std::vector<unsigned char> blurred = Impl::blurPixels(raw, source.width_, source.height_, std::max(0.0f, radius), outW, outH);
    const GLuint id = I.uploadTextureRGBA(blurred.data(), outW, outH);
    if (id == 0) {
        I.lastError = "blurTexture: GL texture upload failed";
        return {};
    }
    Texture t;
    t.id_ = id;
    t.width_ = outW;
    t.height_ = outH;
    return t;
}

void Renderer::destroyTexture(Texture& texture) {
    texture.reset();
}

// ------------------------------------------------------------------ text
TextMetrics Renderer::measureText(std::string_view utf8, const TextStyle& style) const {
    if (!impl_ || !impl_->ready) return {};
    const LLayout L = impl_->layoutText(utf8, style);
    TextMetrics m;
    m.width = L.width;
    m.height = L.height;
    m.lineCount = static_cast<int>(L.lines.size());
    m.truncated = L.truncated;
    return m;
}

TextMetrics Renderer::drawText(std::string_view utf8, float x, float y, const TextStyle& style) {
    if (!impl_ || !impl_->ready) return {};
    return impl_->drawTextImpl(utf8, x, y, style);
}

void Renderer::drawIcon(Icon icon, float cx, float cy, float size, Color color) {
    drawIcon(icon, cx, cy, size, color, 0.0f);
}

void Renderer::drawIcon(Icon icon, float cx, float cy, float size, Color color, float rotationRad) {
    if (!impl_ || !impl_->ready || icon == Icon::None || size <= 0.0f) return;
    if (color.a <= 0.0f || impl_->opacity <= 0.0f) return;
    Impl& I = *impl_;
    // Glyph quads always sample the atlas. If the last draw was an image, the batch
    // is bound to that image texture, so switch back to the atlas *before*
    // ensureGlyph() (a cached glyph returns early without rebinding).
    I.bindTexture(I.atlasTex);
    const uint32_t cp = static_cast<uint32_t>(icon);
    const int face = I.findFace(RoleIcon, cp);
    const float xfScale = std::max(0.05f, I.xfStack.back().scale);
    const float denom = I.contentScale * xfScale;
    const int px = std::max(1, static_cast<int>(std::lround(size * denom)));
    Glyph g{};
    if (face >= 0 && I.ensureGlyph(face, cp, px, g) && g.w > 0 && g.h > 0) {
        const float w = static_cast<float>(g.w) / denom;
        const float h = static_cast<float>(g.h) / denom;
        I.emitGlyphQuad(cx, cy, w, h, static_cast<float>(g.ax) / Impl::kAtlasW, static_cast<float>(g.ay) / Impl::kAtlasH,
            static_cast<float>(g.ax + g.w) / Impl::kAtlasW, static_cast<float>(g.ay + g.h) / Impl::kAtlasH, color,
            rotationRad, rotationRad == 0.0f);
    } else {
        // Missing icon font / glyph: small neutral placeholder dot instead of tofu.
        I.emitRing({cx, cy}, std::max(1.5f, size * 0.13f), std::max(1.5f, size * 0.13f),
            withAlpha(color, color.a * 0.55f), 0.0f, kFullSweep);
    }
}

TextMetrics Renderer::measureIcon(Icon icon, float size) const {
    if (!impl_ || !impl_->ready || icon == Icon::None || size <= 0.0f) return {};
    const Impl& I = *impl_;
    const uint32_t cp = static_cast<uint32_t>(icon);
    const int face = I.findFace(RoleIcon, cp);
    if (face < 0) return {size * 0.26f, size * 0.26f, 1, false};
    const float xfScale = std::max(0.05f, I.xfStack.back().scale);
    const float denom = I.contentScale * xfScale;
    const int px = std::max(1, static_cast<int>(std::lround(size * denom)));
    const float sc = stbtt_ScaleForPixelHeight(&I.faces[face].info, static_cast<float>(px));
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    stbtt_GetCodepointBitmapBox(&I.faces[face].info, static_cast<int>(cp), sc, sc, &x0, &y0, &x1, &y1);
    TextMetrics m;
    m.width = static_cast<float>(x1 - x0) / denom;
    m.height = static_cast<float>(y1 - y0) / denom;
    m.lineCount = 1;
    return m;
}

bool Renderer::iconsAvailable() const {
    return impl_ && impl_->iconsAvailable();
}

bool Renderer::fontsAvailable() const {
    return impl_ && impl_->fontsAvailable();
}

const std::string& Renderer::fontReport() const {
    static const std::string empty;
    return impl_ ? impl_->fontReport : empty;
}

// ------------------------------------------------------------------ screenshot
bool Renderer::saveScreenshot(std::string_view path, std::string* error) {
    if (!impl_ || !impl_->ready) {
        if (error) *error = "saveScreenshot: renderer is not initialized";
        return false;
    }
    Impl& I = *impl_;
    I.flush();
    if (I.pixelW <= 0 || I.pixelH <= 0) {
        if (error) *error = "saveScreenshot: window has no drawable pixels";
        return false;
    }
    const int w = I.pixelW;
    const int h = I.pixelH;
    std::vector<unsigned char> raw(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    gl::fn.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl::fn.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    std::vector<unsigned char> flipped(raw.size());
    const size_t rowBytes = static_cast<size_t>(w) * 4u;
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = raw.data() + static_cast<size_t>(h - 1 - y) * rowBytes;
        unsigned char* dst = flipped.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(dst, src, rowBytes);
        for (int x = 0; x < w; ++x) dst[static_cast<size_t>(x) * 4u + 3u] = 255u;
    }
    std::vector<unsigned char> png;
    png.reserve(flipped.size() / 2u + 1024u);
    auto writeCb = [](void* ctx, void* data, int size) {
        auto* v = static_cast<std::vector<unsigned char>*>(ctx);
        const auto* p = static_cast<const unsigned char*>(data);
        v->insert(v->end(), p, p + size);
    };
    const int ok = stbi_write_png_to_func(writeCb, &png, w, h, 4, flipped.data(), w * 4);
    if (ok == 0 || png.empty()) {
        I.lastError = "saveScreenshot: PNG encoding failed";
        if (error) *error = I.lastError;
        return false;
    }
    if (!writeFileBytes(path, png.data(), png.size())) {
        I.lastError = "saveScreenshot: cannot write " + std::string(path);
        if (error) *error = I.lastError;
        return false;
    }
    return true;
}

const std::string& Renderer::lastError() const {
    static const std::string empty;
    return impl_ ? impl_->lastError : empty;
}

} // namespace rb
