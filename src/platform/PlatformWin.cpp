// Windows platform helpers: SDL window + OpenGL 3.3 context, DWM chrome,
// window icon, ShellExecute and system preference queries.
//
// All functions are best-effort and never throw/crash. Unsupported DWM
// attributes (rounded corners / Mica on Windows 10) are silently ignored and
// reported as false; the OpenGL client area remains opaque and fully self-drawn.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "platform/PlatformWin.hpp"

#include <dwmapi.h>
#include <shellapi.h>
#include <windows.h>

#include "stb_image.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace rb::platform {

namespace {

// DWM attribute ids (values from dwmapi.h on recent Windows SDKs; defined
// locally so older MinGW headers still compile).
constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
constexpr DWORD kDwmwaUseImmersiveDarkModeLegacy = 19;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwaSystemBackdropType = 38;
constexpr int kDwmwcpDoNotRound = 1;
constexpr int kDwmwcpRound = 2;
constexpr int kDwmsbtMainWindow = 2;

std::wstring toWide(std::string_view utf8) {
    if (utf8.empty()) return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (need <= 0) return {};
    std::wstring out(static_cast<size_t>(need), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), need);
    return out;
}

std::filesystem::path toPath(std::string_view utf8) {
    std::u8string u;
    u.reserve(utf8.size());
    for (const char c : utf8) u.push_back(static_cast<char8_t>(static_cast<unsigned char>(c)));
    return std::filesystem::path(u);
}

std::string lowerExtension(std::string_view path) {
    const size_t dot = path.find_last_of('.');
    if (dot == std::string_view::npos) return {};
    std::string ext(path.substr(dot));
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

bool readFileBytes(std::string_view utf8Path, std::vector<unsigned char>& out) {
    std::error_code ec;
    const std::filesystem::path p = toPath(utf8Path);
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    const auto size = std::filesystem::file_size(p, ec);
    if (ec || size == 0 || size > (256u * 1024u * 1024u)) return false;
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.resize(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(in) || in.gcount() == static_cast<std::streamsize>(out.size());
}

// Parses "major.minor" from a GL_VERSION string. Returns false when unparsable.
bool parseGlVersion(const char* version, int& major, int& minor) {
    if (!version) return false;
    major = 0;
    minor = 0;
    if (std::sscanf(version, "%d.%d", &major, &minor) != 2) return false;
    return true;
}

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

} // namespace

// ---------------------------------------------------------------------------
// Software OpenGL (Mesa llvmpipe) convenience
// ---------------------------------------------------------------------------

bool configureMesaSoftGL() {
    wchar_t modulePath[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    std::filesystem::path dir(modulePath);
    dir.remove_filename();
    std::error_code ec;
    if (!std::filesystem::is_regular_file(dir / L"opengl32.dll", ec)) return false;

    const char* existing = std::getenv("GALLIUM_DRIVER");
    if (existing && *existing) return true; // respect an explicit user choice
    // Mesa's D3D12/WARP backend is unreliable on the dev VM; llvmpipe is the
    // tested software rasterizer for the bundled runtime.
    if (_putenv_s("GALLIUM_DRIVER", "llvmpipe") != 0) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Window creation / destruction
// ---------------------------------------------------------------------------

bool createAppWindow(const WindowOptions& options, AppWindow& out, std::string* error) {
    out = AppWindow{};
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        setError(error, std::string("SDL_InitSubSystem(SDL_INIT_VIDEO) failed: ") + SDL_GetError());
        return false;
    }

    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);

    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
    if (options.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (options.highDpi) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;

    const int width = std::max(320, options.width);
    const int height = std::max(240, options.height);
    SDL_Window* window = SDL_CreateWindow(options.title.c_str(), width, height, flags);
    if (!window) {
        setError(error, std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        return false;
    }

    if (options.minWidth > 0 && options.minHeight > 0) {
        SDL_SetWindowMinimumSize(window, std::max(320, options.minWidth), std::max(240, options.minHeight));
    }

    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) {
        const std::string message = std::string("SDL_GL_CreateContext failed: ") + SDL_GetError();
        SDL_DestroyWindow(window);
        setError(error, message);
        return false;
    }
    SDL_GL_MakeCurrent(window, context);
    SDL_GL_SetSwapInterval(options.vsync ? 1 : 0);

    // Validate that the driver really provides OpenGL 3.3 Core. Windows without
    // a GPU driver falls back to "GDI Generic" OpenGL 1.1, where SDL can still
    // create a context - fail here with an actionable message instead of
    // failing later inside the renderer.
    {
        // x64 has a single calling convention, so __stdcall is not needed here.
        using GetStringFn = const unsigned char* (*)(unsigned int);
        auto getString = reinterpret_cast<GetStringFn>(SDL_GL_GetProcAddress("glGetString"));
        int major = 0;
        int minor = 0;
        const char* version = getString ? reinterpret_cast<const char*>(getString(0x1F02)) : nullptr;
        const char* renderer = getString ? reinterpret_cast<const char*>(getString(0x1F01)) : nullptr;
        const bool parsed = parseGlVersion(version, major, minor);
        if (!getString || !parsed || major < 3 || (major == 3 && minor < 3)) {
            std::string message = "OpenGL 3.3 Core is required, but the current driver reports \"";
            message += version ? version : "unknown";
            message += "\"";
            if (renderer && *renderer) {
                message += " (";
                message += renderer;
                message += ")";
            }
            message += ". On a machine without a GPU OpenGL 3.3+ driver this is usually the "
                       "Microsoft GDI Generic 1.1 fallback; place a software OpenGL (Mesa llvmpipe) "
                       "opengl32.dll next to the executable.";
            SDL_GL_DestroyContext(context);
            SDL_DestroyWindow(window);
            setError(error, message);
            return false;
        }
    }

    // Chrome is applied while the window is still hidden to avoid a title-bar flash.
    if (options.darkTitleBar || options.roundedCorners || options.mica) {
        applyWindowChrome(window, options.darkTitleBar, options.roundedCorners, options.mica);
    }

    if (options.maximized) SDL_MaximizeWindow(window);
    if (!options.hidden) SDL_ShowWindow(window);

    out.window = window;
    out.glContext = context;
    return true;
}

void destroyAppWindow(AppWindow& appWindow) {
    if (appWindow.glContext) {
        if (appWindow.window) SDL_GL_MakeCurrent(appWindow.window, appWindow.glContext);
        SDL_GL_DestroyContext(appWindow.glContext);
        appWindow.glContext = nullptr;
    }
    if (appWindow.window) {
        SDL_DestroyWindow(appWindow.window);
        appWindow.window = nullptr;
    }
}

// ---------------------------------------------------------------------------
// DWM / chrome
// ---------------------------------------------------------------------------

void* getHWND(SDL_Window* window) {
    if (!window) return nullptr;
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    if (props == 0) return nullptr;
    return SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
}

bool setDarkTitleBar(SDL_Window* window, bool dark) {
    HWND hwnd = static_cast<HWND>(getHWND(window));
    if (!hwnd) return false;
    const BOOL value = dark ? TRUE : FALSE;
    if (SUCCEEDED(DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &value, sizeof(value)))) return true;
    return SUCCEEDED(DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkModeLegacy, &value, sizeof(value)));
}

bool setRoundedCorners(SDL_Window* window, bool rounded) {
    HWND hwnd = static_cast<HWND>(getHWND(window));
    if (!hwnd) return false;
    const int preference = rounded ? kDwmwcpRound : kDwmwcpDoNotRound;
    return SUCCEEDED(DwmSetWindowAttribute(hwnd, kDwmwaWindowCornerPreference, &preference, sizeof(preference)));
}

bool tryEnableMica(SDL_Window* window, bool dark) {
    HWND hwnd = static_cast<HWND>(getHWND(window));
    if (!hwnd) return false;
    const int backdrop = kDwmsbtMainWindow;
    if (FAILED(DwmSetWindowAttribute(hwnd, kDwmwaSystemBackdropType, &backdrop, sizeof(backdrop)))) return false;
    setDarkTitleBar(window, dark);
    return true;
}

bool applyWindowChrome(SDL_Window* window, bool darkTitleBar, bool roundedCorners, bool mica) {
    const bool darkOk = setDarkTitleBar(window, darkTitleBar);
    if (roundedCorners) setRoundedCorners(window, true);
    if (mica) tryEnableMica(window, darkTitleBar);
    return darkOk;
}

// ---------------------------------------------------------------------------
// Shell helpers
// ---------------------------------------------------------------------------

namespace {
bool shellOpen(std::string_view verb, std::string_view target) {
    if (target.empty()) return false;
    const std::wstring wideVerb = toWide(verb);
    const std::wstring wideTarget = toWide(target);
    if (wideTarget.empty()) return false;
    const HINSTANCE result =
        ShellExecuteW(nullptr, wideVerb.empty() ? nullptr : wideVerb.c_str(), wideTarget.c_str(), nullptr, nullptr,
            SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}
} // namespace

bool openUrl(std::string_view url) {
    if (url.empty()) return false;
    // Reject obviously non-URL input so we never hand arbitrary strings to ShellExecute.
    std::string lower(url.substr(0, 12));
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.rfind("http://", 0) != 0 && lower.rfind("https://", 0) != 0 && lower.rfind("mailto:", 0) != 0)
        return false;
    return shellOpen("open", url);
}

bool openFolder(std::string_view directory) {
    if (directory.empty()) return false;
    return shellOpen("explore", directory);
}

bool openPath(std::string_view path) {
    if (path.empty()) return false;
    std::error_code ec;
    const std::filesystem::path p = toPath(path);
    if (std::filesystem::is_directory(p, ec)) return shellOpen("explore", path);
    return shellOpen("open", path);
}

// ---------------------------------------------------------------------------
// Window icon
// ---------------------------------------------------------------------------

bool setWindowIconFromPng(SDL_Window* window, std::string_view pngPath) {
    if (!window || pngPath.empty()) return false;

    std::vector<unsigned char> bytes;
    if (!readFileBytes(pngPath, bytes)) return false;

    int w = 0;
    int h = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &channels, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!surface) {
        stbi_image_free(pixels);
        return false;
    }

    bool copied = false;
    if (SDL_LockSurface(surface)) {
        auto* dst = static_cast<unsigned char*>(surface->pixels);
        for (int y = 0; y < h; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * static_cast<size_t>(surface->pitch),
                pixels + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u, static_cast<size_t>(w) * 4u);
        }
        SDL_UnlockSurface(surface);
        copied = true;
    }
    stbi_image_free(pixels);

    bool ok = false;
    if (copied) ok = SDL_SetWindowIcon(window, surface);
    SDL_DestroySurface(surface);
    return ok;
}

namespace {
// Keeps the HICON alive for the lifetime of the process (WM_SETICON does not
// take ownership of the handle).
HICON g_keepAliveIcon = nullptr;

bool setWindowIconFromIco(SDL_Window* window, std::string_view icoPath) {
    HWND hwnd = static_cast<HWND>(getHWND(window));
    if (!hwnd) return false;
    const std::wstring wide = toWide(icoPath);
    if (wide.empty()) return false;
    HICON icon = static_cast<HICON>(
        LoadImageW(nullptr, wide.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (!icon) return false;
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    g_keepAliveIcon = icon;
    return true;
}
} // namespace

bool setWindowIconFromFile(SDL_Window* window, std::string_view imagePath) {
    if (!window || imagePath.empty()) return false;
    if (lowerExtension(imagePath) == ".ico") {
        if (setWindowIconFromIco(window, imagePath)) return true;
    }
    if (setWindowIconFromPng(window, imagePath)) return true;
    if (lowerExtension(imagePath) != ".ico") return setWindowIconFromIco(window, imagePath);
    return false;
}

// ---------------------------------------------------------------------------
// System preferences
// ---------------------------------------------------------------------------

bool systemPrefersDarkMode() {
    return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

bool systemPrefersReducedMotion() {
    BOOL animationsOn = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsOn, 0)) return animationsOn == FALSE;
    return false;
}

float windowContentScale(SDL_Window* window) {
    if (!window) return 1.0f;
    const float scale = SDL_GetWindowDisplayScale(window);
    return scale > 0.0f ? scale : 1.0f;
}

} // namespace rb::platform
