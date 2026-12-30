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

#if defined(_WIN32)
# include <windows.h>
#endif

namespace {

// The Windows build is a GUI-subsystem executable, so double-clicking it never flashes a
// console window. When it is started from an existing terminal the diagnostics printed to
// stdout/stderr would otherwise be lost: attach to the parent console, but only when the
// standard streams are not already connected to a console, pipe or redirected file. An
// unconditional reopen on "CONOUT$" used to discard output captured by the caller.
void enableParentConsole() {
#if defined(_WIN32)
  const auto validHandle = [](DWORD which) {
    const HANDLE handle = GetStdHandle(which);
    return handle != nullptr && handle != INVALID_HANDLE_VALUE
        && GetFileType(handle) != FILE_TYPE_UNKNOWN;
  };
  const bool stdoutOk = validHandle(STD_OUTPUT_HANDLE);
  const bool stderrOk = validHandle(STD_ERROR_HANDLE);
  if (stdoutOk && stderrOk) return;
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    if (!stdoutOk) {
      std::freopen("CONOUT$", "w", stdout);
      std::setvbuf(stdout, nullptr, _IONBF, 0);
    }
    if (!stderrOk) {
      std::freopen("CONOUT$", "w", stderr);
      std::setvbuf(stderr, nullptr, _IONBF, 0);
    }
    SetConsoleOutputCP(CP_UTF8);
  }
#endif
}

} // namespace

int main(int argc, char** argv) {
  enableParentConsole();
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
