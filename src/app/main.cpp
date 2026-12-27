#include "Application.hpp"

#include "rechigros/app/SelfTest.hpp"
#include "rechigros/platform/EmbeddedAssets.hpp"
#include "rechigros/platform/FileSystem.hpp"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>

int main(int argc, char** argv) {
  for (int index = 1; index < argc; ++index) {
    const char* argument = argv[index];
    if (argument == nullptr) continue;
    if (std::strcmp(argument, "--self-test") == 0) return rechigros::app::runSelfTest();
    if (std::strcmp(argument, "--help") == 0 || std::strcmp(argument, "-h") == 0) {
      std::printf("RasterBeat\n");
      std::printf("  RasterBeat [chart-or-package]\n");
      std::printf("  RasterBeat --self-test            headless end-to-end check\n");
      std::printf("  RasterBeat <chart> --frames 240   hidden-window loop for N frames\n");
      std::printf("    --expect-pause                 verify pause/resume state machine\n");
      std::printf("    --expect-result                verify gameplay settles into results\n");
      std::printf("    --record-replay <file>         write the run's replay file\n");
      std::printf("    --replay-playback <file>       replay a file through the touch pipeline\n");
      return 0;
    }
  }
  // Fill in the system-facing identity before SDL initialises: audio mixers, the Windows
  // taskbar and platform about panels read it from here instead of the inherited project name.
  SDL_SetAppMetadata("RasterBeat", RECHIGROS_VERSION, "com.wuying.rasterbeat");
  try {
    // A single-file Windows copy has no assets folder beside it. Only when no usable external
    // assets exist does the executable fall back to its embedded archive; running from the
    // build tree and the RECHIGROS_ASSETS override are therefore untouched.
    const char* externalAssets = std::getenv("RECHIGROS_ASSETS");
    if (externalAssets == nullptr || *externalAssets == '\0') {
      if (!rechigros::platform::assetsLookComplete(rechigros::platform::assetRoot())) {
        const auto embedded =
            rechigros::platform::unpackEmbeddedAssets(RECHIGROS_VERSION);
        if (!embedded.empty()) rechigros::platform::setAssetRootOverride(embedded);
      }
    }
    return rechigros::app::Application{argc, argv}.run();
  } catch (const std::exception& error) {
    // A failure thrown out of the startup path would otherwise terminate the process without
    // a word, which on a packaged platform is indistinguishable from a crash loop.
    std::fprintf(stderr, "fatal: %s\n", error.what());
  } catch (...) {
    std::fprintf(stderr, "fatal: unknown exception\n");
  }
  return 1;
}
