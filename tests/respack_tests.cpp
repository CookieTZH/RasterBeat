// Resource pack loader self-check.
//
//   g++ -std=c++20 -O2 -Wall -Wextra -Isrc -Ithird_party/nlohmann ^
//       tests/respack_tests.cpp src/respack/ResourcePack.cpp -o build/respack_tests.exe
//   build/respack_tests.exe "<path-to-assets>/presets"
//
// Exit 0 = every assertion passed. Real packs are checked when the argument is
// given; the synthetic parsing/geometry checks always run.

#include "respack/ResourcePack.hpp"

#include <algorithm>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int failures = 0;
int checks = 0;

void check(bool ok, const std::string& what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("  FAIL  %s\n", what.c_str());
    }
}

void testParsing() {
    std::printf("[info.yml parsing]\n");
    std::vector<std::string> issues;

    const std::string frosted =
        "name: \"毛玻璃（必看描述）\"\n"
        "description: 使用我的资源包录制视频时需要@我本人\n"
        "author: YN\n"
        "hitFx: [5, 12]\n"
        "hitFxDuration: 1.1\n"
        "holdAtlas: [50, 50]\n"
        "holdAtlasMH: [50, 50]\n"
        "colorPerfect: 0x79FF9F\n"
        "colorGood: 0xFF7B00\n";
    const auto cfg = rb::respack::parseInfoYml(frosted, &issues);
    check(cfg.hitFxCols == 5 && cfg.hitFxRows == 12, "hitFx [5,12]");
    check(cfg.hitFxDuration > 1.09f && cfg.hitFxDuration < 1.11f, "hitFxDuration 1.1");
    check(cfg.holdAtlasW == 50 && cfg.holdAtlasH == 50, "holdAtlas 50x50");
    check(cfg.colorPerfect == 0x79FF9F, "colorPerfect hex literal");
    check(cfg.colorGood == 0xFF7B00, "colorGood hex literal");
    check(!cfg.hitFxRotate && !cfg.holdCompact && !cfg.hideParticles, "booleans default false");
    check(issues.empty(), "well-formed pack produces no issues");

    const std::string relics =
        "\xEF\xBB\xBF" // BOM
        "name: \"星遗物 - Relics of Stars\"\r\n"
        "hitFx: [8, 8]\r\n"
        "holdAtlas: [70, 130]\r\n"
        "holdAtlasMH: [70, 430]\r\n"
        "hitFxDuration: 0.45\r\n"
        "hitFxScale: 1.3\r\n"
        "hitFxRotate: True\r\n"     // capitalised, as shipped
        "holdCompact: true\r\n"
        "hideParticles: true\r\n"
        "colorPerfect: 16766080\r\n" // decimal, as prprBlog lists it
        "colorGood: 9027292\r\n"
        "# a comment line\r\n"
        "someFutureKey: [1, 2, 3]\r\n";
    const auto cfg2 = rb::respack::parseInfoYml(relics, &issues);
    check(cfg2.hitFxRotate, "hitFxRotate: True accepted");
    check(cfg2.holdCompact && cfg2.hideParticles, "holdCompact / hideParticles");
    check(cfg2.holdAtlasW == 70 && cfg2.holdAtlasH == 130, "holdAtlas 70x130");
    check(cfg2.holdAtlasMhW == 70 && cfg2.holdAtlasMhH == 430, "holdAtlasMH 70x430");
    check(cfg2.colorPerfect == 0xFFD480, "decimal colour -> 0xFFD480");
    check(cfg2.colorGood == 0x89BEDC, "decimal colour -> 0x89BEDC");
    check(cfg2.hitFxScale > 1.29f && cfg2.hitFxScale < 1.31f, "hitFxScale 1.3");

    const auto cfg3 = rb::respack::parseInfoYml("colorGood: \"#B1FCFF\"\nhitFxRotate: off\n", &issues);
    check(cfg3.colorGood == 0xB1FCFF, "quoted #RRGGBB colour");
    check(!cfg3.hitFxRotate, "'off' is false");

    const auto cfg4 = rb::respack::parseInfoYml("hitFx: nonsense\ncolorPerfect: zzz\n", &issues);
    check(cfg4.hitFxCols == 8 && cfg4.hitFxRows == 7, "broken hitFx falls back to default");
    check(cfg4.colorPerfect == 0xFFFFA0, "broken colour falls back to default");
    check(!issues.empty(), "broken input is reported, not silent");
}

void testGeometry() {
    std::printf("[atlas geometry]\n");
    rb::respack::RenderConfig cfg;
    cfg.hitFxCols = 8;
    cfg.hitFxRows = 7;

    // nomo: 1000x875, 8x7 grid -> 125x125 cells.
    const auto r0 = rb::respack::hitFxFrameRect(cfg, 1000, 875, 0);
    check(r0.x == 0 && r0.y == 0 && r0.w == 125 && r0.h == 125, "hit_fx frame 0");
    const auto r9 = rb::respack::hitFxFrameRect(cfg, 1000, 875, 9);
    check(r9.x == 125 && r9.y == 125, "hit_fx frame 9 = row 1 col 1");
    const auto uv = rb::respack::hitFxFrameUv(cfg, 1000, 875, 9);
    check(uv.u0 > 0.124f && uv.u0 < 0.126f && uv.v0 > 0.142f && uv.v0 < 0.144f, "hit_fx uv normalised");

    check(rb::respack::hitFxFrameAt(cfg, 0.0f) == 0, "frame at t=0");
    check(rb::respack::hitFxFrameAt(cfg, 0.25f) == 28, "frame mid animation (0.25/0.5 * 56)");
    check(!rb::respack::hitFxFinished(cfg, 0.4f), "not finished at 0.4s");
    check(rb::respack::hitFxFinished(cfg, 0.5f), "finished at 0.5s");
    check(rb::respack::hitFxFrameAt(cfg, 99.0f) == 55, "frame clamped to last");

    // mika: 20x3 grid on a 14400x2160 sheet -> 720x720 cells.
    cfg.hitFxCols = 20;
    cfg.hitFxRows = 3;
    const auto mika = rb::respack::hitFxFrameRect(cfg, 14400, 2160, 21);
    check(mika.w == 720 && mika.h == 720 && mika.x == 720 && mika.y == 720, "mika 20x3 frame 21");

    // relics hold atlas: 70x130 cells on 1060x1146 -> 15 x 8 = 120 frames.
    check(rb::respack::holdFrameCount(70, 130, 1060, 1146) == 120, "hold frame count 120");
    const auto hold = rb::respack::holdFrameRect(70, 130, 1060, 1146, 16);
    check(hold.x == 70 && hold.y == 130 && hold.w == 70 && hold.h == 130, "hold frame 16 = row 1 col 1");

    cfg.holdCompact = true; // as relics-of-stars ships it
    check(rb::respack::holdBodyFrameAt(cfg, 1.0f) == 0, "holdCompact pins body frame 0");

    cfg.holdCompact = false;
    check(rb::respack::holdBodyFrameAt(cfg, 1.0f) == 30, "scrolling hold advances 30fps");

    rb::respack::PackTexture square;
    square.width = 1500;
    square.height = 1500;
    check(rb::respack::noteAspectRatio(square) == 1.0f, "square canvas aspect = 1");
    rb::respack::PackTexture strip;
    strip.width = 1000;
    strip.height = 100;
    check(rb::respack::noteAspectRatio(strip) == 10.0f, "long strip aspect = 10");
}

void testRealPacks(const std::filesystem::path& presetsDir) {
    std::printf("[real packs] %s\n", presetsDir.string().c_str());
    std::vector<std::string> issues;
    const auto packs = rb::respack::scanPacks(presetsDir, &issues);
    for (const auto& issue : issues) std::printf("  note: %s\n", issue.c_str());
    check(packs.size() == 5, "five presets discovered");

    struct Expected {
        const char* id;
        int cols;
        int rows;
        int atlasW;
        int atlasH;
        int mhW;
        int mhH;
        std::uint32_t perfect;
        std::uint32_t good;
        bool rotate;
        bool compact;
        bool keepHead;
        bool hideParticles;
    };
    const Expected expected[] = {
        {"frosted-glass", 5, 12, 50, 50, 50, 50, 0x79FF9F, 0xFF7B00, false, false, false, false},
        {"pixelcrisis", 5, 4, 30, 150, 30, 150, 0xEDB5FF, 0xB3FFD2, false, true, true, false},
        {"mika", 20, 3, 140, 225, 140, 225, 0xEBD6FC, 0xB1FCFF, false, false, false, true},
        {"sakura", 8, 8, 50, 50, 187, 187, 0xF5A3D0, 0xAE7DE8, false, false, false, false},
        {"relics-of-stars", 8, 8, 70, 130, 70, 430, 0xFFD480, 0x89BEDC, true, true, false, true},
    };

    for (const auto& want : expected) {
        const auto it = std::find_if(packs.begin(), packs.end(),
                                     [&](const rb::respack::ResourcePack& p) { return p.id == want.id; });
        if (it == packs.end()) {
            check(false, std::string("preset present: ") + want.id);
            continue;
        }
        const auto& p = *it;
        const std::string tag = std::string(want.id) + ": ";
        check(p.config.hitFxCols == want.cols && p.config.hitFxRows == want.rows, tag + "hitFx grid");
        check(p.config.holdAtlasW == want.atlasW && p.config.holdAtlasH == want.atlasH, tag + "holdAtlas");
        check(p.config.holdAtlasMhW == want.mhW && p.config.holdAtlasMhH == want.mhH, tag + "holdAtlasMH");
        check(p.config.colorPerfect == want.perfect, tag + "colorPerfect");
        check(p.config.colorGood == want.good, tag + "colorGood");
        check(p.config.hitFxRotate == want.rotate, tag + "hitFxRotate");
        check(p.config.holdCompact == want.compact, tag + "holdCompact");
        check(p.config.holdKeepHead == want.keepHead, tag + "holdKeepHead");
        check(p.config.hideParticles == want.hideParticles, tag + "hideParticles");
        check(!p.author.empty(), tag + "author preserved for attribution");
        check(!p.previewFile.empty(), tag + "preview cover present");
        check(p.issues.empty(), tag + "no parse issues");

        for (const char* key : {"click", "click_mh", "drag", "drag_mh", "flick", "flick_mh", "hold", "hold_mh", "hit_fx"}) {
            check(p.texture(key) != nullptr, tag + "texture " + key);
            check(!p.texturePath(key).empty() && std::filesystem::exists(p.texturePath(key)),
                  tag + "file exists " + key);
        }
        for (const char* key : {"click", "drag", "flick"}) {
            check(p.sound(key) != nullptr, tag + "sound " + key);
            check(std::filesystem::exists(p.soundPath(key)), tag + "audio exists " + key);
        }
        const auto* click = p.texture("click");
        check(click != nullptr && click->width > 0 && click->height > 0, tag + "manifest texture size");

        std::printf("  OK  %-15s %-24s hitFx %2dx%-2d  atlas %3dx%-3d  %s\n", p.id.c_str(),
                    p.author.c_str(), p.config.hitFxCols, p.config.hitFxRows,
                    p.config.holdAtlasW, p.config.holdAtlasH,
                    click ? (std::to_string(click->width) + "x" + std::to_string(click->height)).c_str() : "?");
    }

    // A directory that is not a pack must be skipped, not invented.
    const auto notAPack = rb::respack::loadPack(presetsDir / "does-not-exist");
    check(!notAPack.has_value(), "missing directory yields nullopt");
}

} // namespace

int main(int argc, char** argv) {
    testParsing();
    testGeometry();
    if (argc > 1) {
        testRealPacks(argv[1]);
    } else {
        std::printf("[real packs] skipped (pass the presets directory as argv[1])\n");
    }
    std::printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
