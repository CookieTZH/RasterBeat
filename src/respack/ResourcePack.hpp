#pragma once

// RasterBeat - community resource pack (Phira / prpr respack) support.
//
// Self-contained, dependency-light: only <nlohmann/json.hpp> from third_party.
// No SDL, no OpenGL, no global state. The harness agent can drop this folder in
// and call it from its own gameplay layer without merging anything else.
//
// What this gives you
//   * a tolerant reader for the community `info.yml` descriptor
//     (nested `key: [a, b]`, `0xRRGGBB` colours, `true/True/1/on`, missing fields)
//   * a scan of a pack directory or .zip -> ResourcePackManifest (presets.json style)
//   * helpers to cut `hit_fx.png` / `hold.png` atlases into source rectangles
//   * judgement colours and per-pack render parameters (no global constants!)
//
// A pack is a directory (or zip) containing:
//   click.png click_mh.png drag.png drag_mh.png flick.png flick_mh.png
//   hold.png  hold_mh.png  hit_fx.png  info.yml
//   click.ogg drag.ogg flick.ogg   (optional: ending.mp3)
//
// IMPORTANT - copyright. Bundled community packs are *personal works* whose
// authors require attribution and, for some, explicit permission before
// redistribution. Ship only after written permission; see the accompanying
// PRESETS.md for the per-pack licence notes. Never extract and bundle Phigros
// official assets.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace rb::respack {

// Every parameter the renderer needs to draw a community pack. Values mirror
// the community info.yml keys one-to-one so packs behave identically to Phira.
struct RenderConfig {
    // hit_fx.png atlas layout: columns x rows. A frame is
    // (imageWidth / hitFxCols) x (imageHeight / hitFxRows) pixels.
    int hitFxCols = 8;
    int hitFxRows = 7;
    float hitFxDuration = 0.5f; // seconds, whole animation
    float hitFxScale = 1.0f;    // multiplier on note size
    bool hitFxRotate = false;   // spin the hit effect while it plays

    // hold.png / hold_mh.png atlas frame size in pixels (not a grid count).
    int holdAtlasW = 50;
    int holdAtlasH = 50;
    int holdAtlasMhW = 50;
    int holdAtlasMhH = 50;

    bool holdCompact = false;   // hold body repeats a single frame, no scrolling
    bool holdKeepHead = false;  // keep the hold head visible while holding
    bool hideParticles = false; // suppress the free particle burst

    // 0x00RRGGBB. Draw judgement text in these, otherwise the pack looks "off".
    std::uint32_t colorPerfect = 0xFFFFA0;
    std::uint32_t colorGood = 0xB4E1FF;
};

struct PackTexture {
    // Relative POSIX-style path inside the pack, e.g. "click.png".
    std::string file;
    int width = 0;  // 0 until measured (stb_image) or declared in presets.json
    int height = 0;
};

struct ResourcePack {
    std::string id;          // stable slug, e.g. "relics-of-stars"
    std::string name;        // display name from info.yml `name`
    std::string author;      // info.yml `author`
    std::string description; // info.yml `description` (may contain the licence!)
    std::filesystem::path root; // pack directory (absolute when scanned)
    std::string previewFile = "preview.png"; // optional cover, "" if absent

    RenderConfig config;
    // key -> texture. Keys: click, click_mh, drag, drag_mh, flick, flick_mh,
    // hold, hold_mh, hit_fx. Missing entries mean "use engine fallback".
    std::unordered_map<std::string, PackTexture> textures;
    // key -> sound file relative path. Keys: click, drag, flick, ending.
    std::unordered_map<std::string, std::string> sounds;

    std::vector<std::string> issues; // non-fatal parse/validation notes

    [[nodiscard]] const PackTexture* texture(const std::string& key) const;
    [[nodiscard]] const std::string* sound(const std::string& key) const;
    [[nodiscard]] std::filesystem::path texturePath(const std::string& key) const;
    [[nodiscard]] std::filesystem::path soundPath(const std::string& key) const;
};

// ---------------------------------------------------------------------------
// info.yml
// ---------------------------------------------------------------------------

// Parse the raw text of an info.yml. Never throws: failures become issues and
// keep defaults, so a malformed third-party pack degrades instead of crashing.
RenderConfig parseInfoYml(const std::string& text, std::vector<std::string>* issues = nullptr);

// Parse `name` / `author` / `description` as well (used when scanning a pack).
void parseInfoYmlMetadata(const std::string& text, ResourcePack& pack);

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

// Load a single pack directory. Returns std::nullopt only when `dir` has no
// readable info.yml AND no note textures at all (i.e. it is not a pack).
std::optional<ResourcePack> loadPack(const std::filesystem::path& dir);

// Scan `root` for packs. Two layouts are accepted:
//   * root/presets.json            -> a curated list (RasterBeat presets.json)
//   * root/<child>/info.yml        -> loose community packs, one per subfolder
// Results keep manifest order (curated) or alphabetical order (loose).
std::vector<ResourcePack> scanPacks(const std::filesystem::path& root,
                                    std::vector<std::string>* issues = nullptr);

// ---------------------------------------------------------------------------
// Atlas helpers (pure geometry; no GL required)
// ---------------------------------------------------------------------------

struct IntRect { int x = 0, y = 0, w = 0, h = 0; };

// Normalised UV rect (0..1, top-left origin) ready for Renderer::drawImage's
// source-rectangle support. Add it to your ImageOptions when wiring up.
struct UvRect { float u0 = 0, v0 = 0, u1 = 1, v1 = 1; };

IntRect hitFxFrameRect(const RenderConfig& cfg, int imageW, int imageH, int frameIndex);
UvRect hitFxFrameUv(const RenderConfig& cfg, int imageW, int imageH, int frameIndex);

// Which hit_fx frame should be showing `elapsed` seconds after the judgement.
// Clamped to the last frame; use hitFxFinished() to know when to stop drawing.
int hitFxFrameCount(const RenderConfig& cfg);
int hitFxFrameAt(const RenderConfig& cfg, float elapsed);
bool hitFxFinished(const RenderConfig& cfg, float elapsed);

IntRect holdFrameRect(int atlasW, int atlasH, int imageW, int imageH, int frameIndex);
UvRect holdFrameUv(int atlasW, int atlasH, int imageW, int imageH, int frameIndex);
int holdFrameCount(int atlasW, int atlasH, int imageW, int imageH);

// Hold frame for a body that scrolls with the song. `holdCompact` packs repeat
// frame 0 for the body; the head keeps its own frame when holdKeepHead is set.
int holdBodyFrameAt(const RenderConfig& cfg, float elapsed, float fps = 30.0f);

// 0x00RRGGBB -> normalised floats, for Renderer::Color.
void colorToRgb(std::uint32_t rgb, float out[3]);

// Note display aspect ratio. Long-strip packs (nomo, sakura) and square-canvas
// packs (PixelCrisis 1500x1500) must NOT share one hard-coded height:
// scale by the texture's own aspect ratio or square packs collapse to a line.
float noteAspectRatio(const PackTexture& texture); // width / height, 0 if unknown

} // namespace rb::respack
