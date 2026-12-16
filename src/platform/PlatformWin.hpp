#pragma once

// Windows platform helpers for RasterBeat: SDL window + OpenGL 3.3 context
// creation, DWM title bar / rounded corners / best-effort Mica, window icon,
// ShellExecute helpers and system preference queries.
//
// Every function is best-effort: failures are reported through the return value
// and/or *error and never crash. DWM calls that are unsupported by the running
// Windows build (e.g. rounded corners and Mica on Windows 10) silently return
// false; the app keeps drawing its opaque Fluent background in the OpenGL client
// area, so nothing depends on DWM composition/transparency.
//
// Link requirements: SDL3, opengl32, dwmapi, shell32, user32 (gdi32 is pulled in
// by SDL3; stb_image implementation lives in src/render/StbImpl.cpp).

#include <SDL3/SDL.h>

#include <string>
#include <string_view>

namespace rb::platform {

struct WindowOptions {
    int width = 1280;
    int height = 800;
    int minWidth = 960;
    int minHeight = 620;
    std::string title = "RasterBeat";
    bool resizable = true;
    bool maximized = false;
    bool hidden = false;
    bool highDpi = true;        // request SDL_WINDOW_HIGH_PIXEL_DENSITY
    bool vsync = true;
    bool darkTitleBar = true;   // DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 2004+ / Win11)
    bool roundedCorners = true; // DWMWA_WINDOW_CORNER_PREFERENCE (Win11; no-op on Win10)
    bool mica = false;          // best-effort Win11 Mica backdrop; silently ignored if unsupported
};

struct AppWindow {
    SDL_Window* window = nullptr;
    SDL_GLContext glContext = nullptr;

    [[nodiscard]] bool valid() const noexcept { return window != nullptr && glContext != nullptr; }
};

// ---------------------------------------------------------------------------
// Software OpenGL (Mesa llvmpipe) convenience
// ---------------------------------------------------------------------------
// Call once at the very start of main(), before SDL_Init / window creation.
// If an `opengl32.dll` sits next to the executable (i.e. the app was shipped with
// the Mesa llvmpipe runtime for machines without a GPU OpenGL 3.3+ driver) and
// the user has not chosen a GALLIUM_DRIVER, this sets GALLIUM_DRIVER=llvmpipe.
// On this VM Mesa's default D3D12/WARP backend fails during draw/readback; the
// llvmpipe driver is the tested one. Returns true when Mesa is present (env set
// or already provided); false means "use the system OpenGL driver as-is".
// Note: with Mesa, exit with _Exit() / ExitProcess() after flushing - see the
// note on destroyAppWindow().
bool configureMesaSoftGL();

// ---------------------------------------------------------------------------
// Window creation / destruction
// ---------------------------------------------------------------------------
// Creates an SDL window with an OpenGL 3.3 Core context (double buffered, no
// depth/stencil), makes it current, applies vsync, minimum size and the
// requested chrome (dark title bar / rounded corners / optional Mica), and
// validates that the driver really offers OpenGL 3.3+ (GDI Generic 1.1 drivers
// are rejected with a clear error instead of failing later in Renderer::init).
// SDL_Init(SDL_INIT_VIDEO) is called here if needed. The window is shown unless
// options.hidden is set; SDL_ShowWindow() can be called later by the app.
bool createAppWindow(const WindowOptions& options, AppWindow& out, std::string* error = nullptr);

// Destroys the GL context and the window. Safe on a default/empty AppWindow.
// KNOWN ISSUE: with the Mesa llvmpipe runtime on the Windows VM used for
// development, SDL_DestroyWindow() hangs (and can corrupt the heap at exit) while
// SDL_GL_DestroyContext() works. If configureMesaSoftGL() returned true, flush
// your logs and call std::_Exit(rc) / ExitProcess(rc) instead of
// destroyAppWindow + SDL_Quit; the OS reclaims the window and GL objects. On a
// real OpenGL driver the normal teardown path works.
void destroyAppWindow(AppWindow& appWindow);

// ---------------------------------------------------------------------------
// DWM / window chrome
// ---------------------------------------------------------------------------
// Raw HWND for the SDL window (via SDL_PROP_WINDOW_WIN32_HWND_POINTER), or
// nullptr when unavailable.
void* getHWND(SDL_Window* window);

// Immersive dark title bar. Tries DWMWA_USE_IMMERSIVE_DARK_MODE (20) and the
// pre-20H1 attribute (19). Returns true when DWM accepted the attribute.
bool setDarkTitleBar(SDL_Window* window, bool dark);

// Windows 11 rounded window corners (DWMWCP_ROUND). Returns false on Windows 10
// or when DWM rejects the attribute (harmless; square corners remain).
bool setRoundedCorners(SDL_Window* window, bool rounded);

// Best-effort Mica backdrop (DWMWA_SYSTEMBACKDROP_TYPE = DWMSBT_MAINWINDOW) for
// Windows 11 22H2+. The OpenGL client area stays opaque; only the frame/title
// bar area may pick up Mica. Returns false on unsupported systems and leaves the
// window unchanged.
bool tryEnableMica(SDL_Window* window, bool dark = true);

// Convenience: dark title bar + rounded corners + optional Mica, each best-effort.
// Returns true if the dark title bar was applied.
bool applyWindowChrome(SDL_Window* window, bool darkTitleBar = true, bool roundedCorners = true,
    bool mica = false);

// ---------------------------------------------------------------------------
// Shell helpers (ShellExecuteW; UTF-8 input)
// ---------------------------------------------------------------------------
bool openUrl(std::string_view url);       // https://... with the default browser
bool openFolder(std::string_view path);   // opens a directory in Explorer
bool openPath(std::string_view path);     // file -> default app, directory -> Explorer

// ---------------------------------------------------------------------------
// Window icon
// ---------------------------------------------------------------------------
// Decodes a PNG with stb_image and calls SDL_SetWindowIcon. Returns false if the
// file is missing/undecodable (the window keeps its current icon).
bool setWindowIconFromPng(SDL_Window* window, std::string_view pngPath);
// Dispatches on extension: .png/.jpg/.bmp via stb + SDL_SetWindowIcon, .ico via
// Win32 LoadImageW + WM_SETICON. Falls back to the other path on failure.
bool setWindowIconFromFile(SDL_Window* window, std::string_view imagePath);

// ---------------------------------------------------------------------------
// System preferences
// ---------------------------------------------------------------------------
// Windows app theme (reads SDL_GetSystemTheme -> AppsUseLightTheme).
bool systemPrefersDarkMode();
// True when the user disabled Windows animations (SPI_GETCLIENTAREAANIMATION).
// Feed into Theme::reduceMotion.
bool systemPrefersReducedMotion();
// Current display scale of the window (1.0 = 100%, 1.25, 1.5, ...). Kept for
// diagnostics; Renderer derives its own content scale from pixel/logical size.
float windowContentScale(SDL_Window* window);

} // namespace rb::platform
