// RasterBeat entry point.
//
// The executable is built as a Windows GUI subsystem application, so double
// clicking rasterbeat.exe never flashes a console window. Diagnostics always go
// to a log file (rasterbeat.log next to the executable, or --log <file>). When
// the process is started from a terminal, we attach to the parent console so
// `--help`, `--version`, `--screenshot`, `--import` and `--autoplay-run` also
// print their output there.

#define SDL_MAIN_HANDLED

#include "app/App.hpp"
#include "core/Version.hpp"
#include "platform/PlatformWin.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

constexpr const char* kSourceDir = RB_SOURCE_DIR;

void enableParentConsole() {
#ifdef _WIN32
    // Only attach when stdout/stderr are not already connected to a console,
    // pipe or redirected file. Reopening them on "CONOUT$" unconditionally used
    // to throw away output captured by a caller (e.g. `rasterbeat --version >
    // file`, `$v = & rasterbeat --version`) whenever the parent had a console.
    auto validHandle = [](DWORD which) {
        const HANDLE h = GetStdHandle(which);
        return h != nullptr && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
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

std::filesystem::path executableDir() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH * 4] = {0};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length > 0 && length < std::size(buffer)) {
        std::error_code ec;
        std::filesystem::path path(buffer);
        std::filesystem::path dir = path.parent_path();
        if (!dir.empty()) return dir;
    }
#endif
    std::error_code ec;
    return std::filesystem::current_path(ec);
}

std::vector<std::string> collectArgs(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return args;
}

#ifdef _WIN32
std::vector<std::string> collectWindowsArgs() {
    std::vector<std::string> args;
    int argc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (wargv == nullptr) return args;
    for (int i = 1; i < argc; ++i) {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        if (needed <= 1) continue;
        std::string utf8(static_cast<std::size_t>(needed - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, utf8.data(), needed, nullptr, nullptr);
        args.push_back(std::move(utf8));
    }
    LocalFree(wargv);
    return args;
}
#endif

std::string lowerAscii(std::string text) {
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return text;
}

bool parseInteger(const std::string& text, int& out) {
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(text, &consumed);
        if (consumed != text.size()) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseDouble(const std::string& text, double& out) {
    try {
        std::size_t consumed = 0;
        const double value = std::stod(text, &consumed);
        if (consumed != text.size()) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

// Parses argv into CliOptions. Returns false and fills `error` on a bad option.
bool parseCli(const std::vector<std::string>& args, rb::app::CliOptions& out, std::string& error) {
    auto needValue = [&](std::size_t& i, const std::string& name, std::string& value) -> bool {
        if (i + 1 >= args.size()) {
            error = "参数 " + name + " 缺少取值";
            return false;
        }
        value = args[++i];
        return true;
    };

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string arg = args[i];
        const std::string key = lowerAscii(arg);
        std::string value;
        if (key == "--help" || key == "-h" || key == "/?") {
            out.help = true;
        } else if (key == "--version" || key == "-v") {
            out.version = true;
        } else if (key == "--screenshot") {
            if (!needValue(i, arg, value)) return false;
            out.screenshot = true;
            out.screenshotPath = value;
        } else if (key == "--page") {
            if (!needValue(i, arg, value)) return false;
            out.page = lowerAscii(value);
            if (out.page == "phigros") out.page = "select";  // legacy alias
            if (out.page != "select" && out.page != "library" && out.page != "settings" && out.page != "about" &&
                out.page != "manager" && out.page != "connect" && out.page != "friends" && out.page != "game") {
                error = "--page 只支持 select（别名 phigros）| library | manager | connect | friends | settings | about | game";
                return false;
            }
        } else if (key == "--chart") {
            if (!needValue(i, arg, value)) return false;
            out.chart = value;
        } else if (key == "--song") {
            if (!needValue(i, arg, value)) return false;
            out.song = value;
        } else if (key == "--difficulty") {
            if (!needValue(i, arg, value)) return false;
            const std::string diff = lowerAscii(value);
            if (diff == "ez" || diff == "0") out.difficulty = 0;
            else if (diff == "hd" || diff == "1") out.difficulty = 1;
            else if (diff == "in" || diff == "2") out.difficulty = 2;
            else if (diff == "at" || diff == "3") out.difficulty = 3;
            else {
                error = "--difficulty 只支持 ez | hd | in | at";
                return false;
            }
        } else if (key == "--sort") {
            if (!needValue(i, arg, value)) return false;
            const std::string sort = lowerAscii(value);
            if (sort == "default" || sort == "0") out.sort = 0;
            else if (sort == "difficulty" || sort == "1") out.sort = 1;
            else if (sort == "name" || sort == "2") out.sort = 2;
            else {
                error = "--sort 只支持 default | difficulty | name";
                return false;
            }
        } else if (key == "--demo-records") {
            out.demoRecords = true;
        } else if (key == "--local-duo-test") {
            out.localDuoTest = true;
        } else if (key == "--select-flow-test") {
            out.selectFlowTest = true;
        } else if (key == "--at") {
            if (!needValue(i, arg, value)) return false;
            if (!parseDouble(value, out.at) || out.at < 0.0) {
                error = "--at 需要非负秒数";
                return false;
            }
            out.atGiven = true;
        } else if (key == "--overlay") {
            if (!needValue(i, arg, value)) return false;
            out.overlay = lowerAscii(value);
            if (out.overlay != "none" && out.overlay != "pause" && out.overlay != "result") {
                error = "--overlay 只支持 none | pause | result";
                return false;
            }
        } else if (key == "--theme") {
            if (!needValue(i, arg, value)) return false;
            out.theme = lowerAscii(value);
            if (out.theme != "dark" && out.theme != "light") {
                error = "--theme 只支持 dark | light";
                return false;
            }
        } else if (key == "--autoplay") {
            out.autoplay = true;
            out.autoplayGiven = true;
        } else if (key == "--width") {
            if (!needValue(i, arg, value)) return false;
            if (!parseInteger(value, out.width) || out.width < 640 || out.width > 3840) {
                error = "--width 需要 640..3840 的整数";
                return false;
            }
        } else if (key == "--height") {
            if (!needValue(i, arg, value)) return false;
            if (!parseInteger(value, out.height) || out.height < 480 || out.height > 2160) {
                error = "--height 需要 480..2160 的整数";
                return false;
            }
        } else if (key == "--log") {
            if (!needValue(i, arg, value)) return false;
            out.logPath = value;
        } else if (key == "--import") {
            if (!needValue(i, arg, value)) return false;
            out.imports.push_back(value);
        } else if (key == "--user-dir") {
            if (!needValue(i, arg, value)) return false;
            out.userDir = value;
        } else if (key == "--pack") {
            if (!needValue(i, arg, value)) return false;
            out.pack = value;
        } else if (key == "--autoplay-run") {
            out.autoplayRun = true;
            out.autoplay = true;
            out.autoplayGiven = true;
        } else if (key == "--autoplay-run-limit") {
            if (!needValue(i, arg, value)) return false;
            if (!parseDouble(value, out.autoplayRunLimit) || out.autoplayRunLimit < 5.0 || out.autoplayRunLimit > 900.0) {
                error = "--autoplay-run-limit 需要 5..900 秒";
                return false;
            }
        } else {
            error = "未知参数：" + arg;
            return false;
        }
    }
    if (out.screenshot && out.screenshotPath.empty()) {
        error = "--screenshot 需要一个 PNG 输出路径";
        return false;
    }
    // The screen size has a documented floor so the Fluent layout never breaks.
    if (out.width < 1120) out.width = 1120;
    if (out.height < 700) out.height = 700;
    if (out.screenshot && out.overlay != "none") out.page = "game";
    return true;
}

} // namespace

namespace rb::app {

std::string usageText() {
    return
        "RasterBeat v" + std::string(rb::kVersionString) + " - 个人、非官方、非商业的 Windows 原生 Phigros 读谱器\n"
        "\n"
        "用法：\n"
        "  rasterbeat.exe [选项]\n"
        "\n"
        "常规：\n"
        "  --help, -h                 显示本帮助\n"
        "  --version, -v              显示版本\n"
        "  --log <file>               日志文件（默认 <exe 目录>/rasterbeat.log）\n"
        "  --user-dir <dir>           覆盖用户数据根目录（调试/隔离测试用；默认 %APPDATA%/CookieTZH/RasterBeat）\n"
        "  --import <path>            启动时导入 .pez/.zip 或谱面文件夹（可重复；用于验证导入流程）\n"
        "  --pack <id>                本次运行使用指定资源包（不写入设置；截图/演示用）\n"
        "  --width <px> --height <px> 窗口逻辑尺寸（默认 1280x800；最小 1120x700）\n"
        "\n"
        "选歌页（Phigros 风格，默认启动页）：\n"
        "  --song <子串>              进入选歌页时选中的曲目（匹配曲名或 id；默认曲库第一首）\n"
        "  --difficulty <ez|hd|in|at> 选歌页当前难度（默认 ez）\n"
        "  --sort <default|difficulty|name>  选歌页排序方式（默认 default = 曲库顺序）\n"
        "  --demo-records             选歌页写入演示成绩（截图/验收用，仅内存，不写 records.json）\n"
        "\n"
        "调试/验收：\n"
        "  --select-flow-test         无 UI 输入跑通选歌页→游玩→结算→记录→返回选歌（配 --song/--difficulty；\n"
        "                             加 --autoplay 时验证自动演示不写记录）；需配合 --user-dir 隔离曲库/记录\n"
        "\n"
        "截图（无头渲染固定画面后退出 0；失败退出非 0 并写日志）：\n"
        "  --screenshot <png>         输出 PNG 路径\n"
        "  --page <select|library|manager|connect|friends|settings|about|game>   目标页面（默认 select；phigros 为 select 的别名）\n"
        "  --theme <dark|light>       覆盖主题（不写入设置；选歌页固定黑白风格）\n"
        "  --chart <子串>             游玩截图所用谱面（匹配标题或 id；默认第一首）\n"
        "  --at <秒>                  游玩截图对应的歌曲时间（默认 17.1）\n"
        "  --overlay <none|pause|result>  游玩截图叠加层\n"
        "  --autoplay                 强制自动演示（--page game 默认开启自动演示）\n"
        "\n"
        "自动演示整局验证：\n"
        "  --autoplay-run             用真实音频时钟完整跑一局自动演示，打印 AP / 分数后退出\n"
        "  --autoplay-run-limit <秒>  超时保护（默认 90 秒）\n"
        "\n"
        "示例：\n"
        "  rasterbeat.exe --screenshot build/screenshots/songselect.png\n"
        "  rasterbeat.exe --song \"Glass Current\" --difficulty in --demo-records --screenshot build/screenshots/songselect-in.png\n"
        "  rasterbeat.exe --page library --screenshot build/screenshots/library-dark.png\n"
        "  rasterbeat.exe --page game --chart \"Neon Raster\" --at 17.1 --autoplay --screenshot build/screenshots/game.png\n"
        "  rasterbeat.exe --page game --chart \"Neon Raster\" --at 17.1 --autoplay --pack relics-of-stars --screenshot build/screenshots/game-pack.png\n"
        "  rasterbeat.exe --page game --overlay result --chart \"Neon Raster\" --screenshot build/screenshots/result.png\n"
        "  rasterbeat.exe --import build_assets/test.pez --user-dir build_assets/test_user\n";
}

int runApp(const AppOptions& options) {
    App app(options);
    return app.run();
}

} // namespace rb::app

// ---------------------------------------------------------------------------
// Entry points
// ---------------------------------------------------------------------------

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, LPSTR /*commandLine*/, int /*show*/) {
    enableParentConsole();
    // If a Mesa llvmpipe runtime (opengl32.dll) sits next to the executable,
    // select its software backend before SDL/OpenGL initialize. No-op on a
    // normal GPU driver install or when GALLIUM_DRIVER is already set.
    rb::platform::configureMesaSoftGL();
    std::vector<std::string> args = collectWindowsArgs();
#else
int main(int argc, char** argv) {
    rb::platform::configureMesaSoftGL();
    std::vector<std::string> args = collectArgs(argc, argv);
#endif
    rb::app::CliOptions cli;
    std::string error;
    if (!parseCli(args, cli, error)) {
        std::fprintf(stderr, "RasterBeat: %s\n\n%s", error.c_str(), rb::app::usageText().c_str());
        std::fflush(stderr);
        return 2;
    }
    if (cli.help) {
        std::fputs(rb::app::usageText().c_str(), stdout);
        std::fflush(stdout);
        return 0;
    }
    if (cli.version) {
        std::printf("RasterBeat v%s\n", rb::kVersionString);
        std::fflush(stdout);
        return 0;
    }

    rb::app::AppOptions options;
    options.cli = cli;
    options.exeDir = executableDir();
    options.sourceDir = kSourceDir;
    const int code = rb::app::runApp(options);
    std::fflush(stdout);
    std::fflush(stderr);
    return code;
}
