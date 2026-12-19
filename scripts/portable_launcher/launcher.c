/*
 * RasterBeat portable single-file launcher.
 *
 * The runtime payload (rasterbeat.exe + SDL3.dll + assets/ + resources/ +
 * README/CHANGELOG/licenses) is embedded as an RCDATA resource (id 101) by
 * scripts/build_portable.ps1. On first run (or whenever the payload id changes)
 * the launcher extracts it to
 *   %LOCALAPPDATA%\RasterBeat\portable\<payload-id>\
 * (override with RASTERBEAT_PORTABLE_DIR), then starts rasterbeat.exe with the
 * caller's arguments and returns its exit code. Later runs reuse the extracted
 * copy, so the launcher can sit anywhere (USB stick, Downloads, another drive)
 * and always works without the original folder layout.
 *
 * Extraction uses Windows' built-in tar.exe (bsdtar, Windows 10 1803+) with a
 * PowerShell Expand-Archive fallback. No third-party tools are required.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>

/* build_portable.ps1 generates rb_payload_id.h with the version + payload hash
 * (e.g. L"v0.2.0dev1-ab12cd34") so a rebuilt payload always re-extracts. */
#if defined(__has_include)
#  if __has_include("rb_payload_id.h")
#    include "rb_payload_id.h"
#  endif
#endif
#ifndef RB_PAYLOAD_ID
#define RB_PAYLOAD_ID L"v0.2.0dev1"
#endif
#define RB_PAYLOAD_RC 101
#define RB_MARKER L".payload-ok"
#define RB_MAX_PATH 32768

/* Diagnostic log: enabled with RASTERBEAT_PORTABLE_DEBUG=1, written to
 * %TEMP%\RasterBeat-portable.log (never to the repository). */
static int g_debug = -1;
static wchar_t g_log_path[RB_MAX_PATH];

static void debug_log(const wchar_t* fmt, ...) {
    if (g_debug < 0) {
        wchar_t flag[8];
        g_debug = GetEnvironmentVariableW(L"RASTERBEAT_PORTABLE_DEBUG", flag, 8) > 0 ? 1 : 0;
        if (g_debug) {
            wchar_t explicit_path[RB_MAX_PATH];
            DWORD e = GetEnvironmentVariableW(L"RASTERBEAT_PORTABLE_LOG", explicit_path, RB_MAX_PATH);
            if (e > 0 && e < RB_MAX_PATH) {
                wmemcpy(g_log_path, explicit_path, e + 1);
                g_log_path[RB_MAX_PATH - 1] = 0;
            } else {
                wchar_t tmp[MAX_PATH];
                DWORD t = GetTempPathW(MAX_PATH, tmp);
                if (t > 0 && t < MAX_PATH) {
                    _snwprintf(g_log_path, RB_MAX_PATH, L"%lsRasterBeat-portable.log", tmp);
                    g_log_path[RB_MAX_PATH - 1] = 0;
                }
            }
        }
    }
    if (!g_debug || !g_log_path[0]) return;
    wchar_t line[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(line, 2048, fmt, ap);
    va_end(ap);
    line[2047] = 0;
    char utf8[6144];
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8) - 3, NULL, NULL);
    if (n <= 0) return;
    utf8[n - 1] = '\r';
    utf8[n] = '\n';
    HANDLE h = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, utf8, (DWORD)n + 1, &written, NULL);
    CloseHandle(h);
}

static int ui_enabled(void) {
    wchar_t flag[8];
    return GetEnvironmentVariableW(L"RASTERBEAT_PORTABLE_NOUI", flag, 8) == 0;
}

static int file_exists(const wchar_t* path) {
    DWORD attrs = GetFileAttributesW(path);
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

static int dir_exists(const wchar_t* path) {
    DWORD attrs = GetFileAttributesW(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

static void join_path(wchar_t* out, size_t cap, const wchar_t* a, const wchar_t* b) {
    size_t len = wcslen(a);
    if (len > 0 && (a[len - 1] == L'\\' || a[len - 1] == L'/')) {
        _snwprintf(out, cap, L"%ls%ls", a, b);
    } else {
        _snwprintf(out, cap, L"%ls\\%ls", a, b);
    }
    out[cap - 1] = 0;
}

/* Create every missing component of a directory path. */
static int mkdir_recursive(const wchar_t* path) {
    wchar_t tmp[RB_MAX_PATH];
    size_t len = wcslen(path);
    if (len == 0 || len >= RB_MAX_PATH) return 0;
    wmemcpy(tmp, path, len + 1);
    for (size_t i = 0; i < len; i++) {
        if (tmp[i] == L'\\' || tmp[i] == L'/') {
            if (i == 0) continue;
            /* Keep "X:\" intact. */
            if (i == 2 && tmp[1] == L':') continue;
            wchar_t saved = tmp[i];
            tmp[i] = 0;
            if (!dir_exists(tmp) && !CreateDirectoryW(tmp, NULL) &&
                GetLastError() != ERROR_ALREADY_EXISTS) {
                debug_log(L"[mkdir] fail component=[%ls] err=%lu", tmp, GetLastError());
                return 0;
            }
            tmp[i] = saved;
        }
    }
    if (!dir_exists(tmp) && !CreateDirectoryW(tmp, NULL) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        debug_log(L"[mkdir] fail final=[%ls] err=%lu", tmp, GetLastError());
        return 0;
    }
    return dir_exists(tmp);
}

static void remove_tree(const wchar_t* path) {
    wchar_t pattern[RB_MAX_PATH];
    join_path(pattern, RB_MAX_PATH, path, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            wchar_t child[RB_MAX_PATH];
            join_path(child, RB_MAX_PATH, path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_tree(child);
            } else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    RemoveDirectoryW(path);
}

static void show_error(const wchar_t* message) {
    debug_log(L"[error] %ls", message);
    if (ui_enabled()) MessageBoxW(NULL, message, L"RasterBeat", MB_OK | MB_ICONERROR);
}

static int write_file(const wchar_t* path, const void* data, size_t size) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const unsigned char* p = (const unsigned char*)data;
    size_t left = size;
    int ok = 1;
    while (left > 0) {
        DWORD chunk = (DWORD)(left > 0x40000000u ? 0x40000000u : left);
        DWORD written = 0;
        if (!WriteFile(h, p, chunk, &written, NULL) || written == 0) { ok = 0; break; }
        p += written;
        left -= written;
    }
    CloseHandle(h);
    return ok;
}

/* Run a helper process; returns its exit code or -1 if it could not start. */
static int run_wait(const wchar_t* exe, wchar_t* cmdline) {
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    if (!CreateProcessW(exe, cmdline, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

static int extract_with_tar(const wchar_t* zip_path, const wchar_t* target_dir) {
    wchar_t tar_exe[MAX_PATH];
    UINT n = GetSystemDirectoryW(tar_exe, MAX_PATH - 20);
    if (n == 0 || n >= MAX_PATH - 20) return -1;
    wcscat(tar_exe, L"\\tar.exe");
    if (!file_exists(tar_exe)) return -1;

    static wchar_t cmd[RB_MAX_PATH * 3];
    _snwprintf(cmd, RB_MAX_PATH * 3, L"\"%ls\" -xf \"%ls\" -C \"%ls\"", tar_exe, zip_path, target_dir);
    cmd[RB_MAX_PATH * 3 - 1] = 0;
    return run_wait(tar_exe, cmd);
}

static int extract_with_powershell(const wchar_t* zip_path, const wchar_t* target_dir) {
    static wchar_t cmd[RB_MAX_PATH * 3];
    /* Paths are wrapped in single quotes; escape any single quote by doubling. */
    wchar_t zip_esc[RB_MAX_PATH * 2];
    wchar_t dst_esc[RB_MAX_PATH * 2];
    size_t zi = 0, di = 0;
    for (size_t i = 0; zip_path[i] && zi + 2 < RB_MAX_PATH * 2; i++) {
        if (zip_path[i] == L'\'') zip_esc[zi++] = L'\'';
        zip_esc[zi++] = zip_path[i];
    }
    zip_esc[zi] = 0;
    for (size_t i = 0; target_dir[i] && di + 2 < RB_MAX_PATH * 2; i++) {
        if (target_dir[i] == L'\'') dst_esc[di++] = L'\'';
        dst_esc[di++] = target_dir[i];
    }
    dst_esc[di] = 0;
    wchar_t exe[MAX_PATH];
    UINT n = GetEnvironmentVariableW(L"SystemRoot", exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 40) return -1;
    wcscat(exe, L"\\WindowsPowerShell\\v1.0\\powershell.exe");
    if (!file_exists(exe)) return -1;
    _snwprintf(cmd, RB_MAX_PATH * 3,
               L"\"%ls\" -NoProfile -ExecutionPolicy Bypass "
               L"-Command \"Expand-Archive -LiteralPath '%ls' -DestinationPath '%ls' -Force\"",
               exe, zip_esc, dst_esc);
    cmd[RB_MAX_PATH * 3 - 1] = 0;
    return run_wait(exe, cmd);
}

/*
 * Make sure the payload is extracted at final_dir. Returns 1 on success.
 * base_dir must be writable (initialized by caller).
 */
static int ensure_payload(const void* payload, DWORD payload_size, const wchar_t* base_dir, wchar_t* final_dir, size_t final_cap) {
    wchar_t marker[RB_MAX_PATH];
    join_path(marker, RB_MAX_PATH, final_dir, RB_MARKER);
    debug_log(L"[ensure] base=%ls final=%ls", base_dir, final_dir);
    if (dir_exists(final_dir) && file_exists(marker)) { debug_log(L"[ensure] cached"); return 1; }

    if (!mkdir_recursive(base_dir)) { debug_log(L"[ensure] mkdir base failed err=%lu", GetLastError()); return 0; }
    if (dir_exists(final_dir)) remove_tree(final_dir);

    wchar_t zip_path[RB_MAX_PATH];
    join_path(zip_path, RB_MAX_PATH, base_dir, L"payload-" RB_PAYLOAD_ID L".zip");
    DeleteFileW(zip_path);
    if (!write_file(zip_path, payload, payload_size)) { debug_log(L"[ensure] write zip failed err=%lu", GetLastError()); return 0; }
    debug_log(L"[ensure] wrote zip %ls", zip_path);

    if (!mkdir_recursive(final_dir)) { debug_log(L"[ensure] mkdir final failed err=%lu", GetLastError()); DeleteFileW(zip_path); return 0; }

    int code = extract_with_tar(zip_path, final_dir);
    debug_log(L"[ensure] tar exit=%d", code);
    if (code != 0) code = extract_with_powershell(zip_path, final_dir);
    DeleteFileW(zip_path);

    wchar_t exe[RB_MAX_PATH];
    join_path(exe, RB_MAX_PATH, final_dir, L"rasterbeat.exe");
    if (code != 0 || !file_exists(exe)) {
        debug_log(L"[ensure] extract failed code=%d exe=%d", code, (int)file_exists(exe));
        remove_tree(final_dir);
        return 0;
    }
    /* Marker written last: a half-extracted directory is never reused. */
    if (!write_file(marker, "ok", 2)) return 0;
    debug_log(L"[ensure] extracted -> %ls", final_dir);
    return 1;
}

static void build_child_cmdline(wchar_t* out, size_t cap, const wchar_t* exe_path, const wchar_t* original) {
    const wchar_t* p = original ? original : L"";
    if (*p == L'"') {
        p++;
        while (*p && *p != L'"') p++;
        if (*p == L'"') p++;
    } else {
        while (*p && *p != L' ' && *p != L'\t') p++;
    }
    _snwprintf(out, cap, L"\"%ls\"%ls", exe_path, p);
    out[cap - 1] = 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nShowCmd) {
    (void)hInstance; (void)hPrevInstance; (void)lpCmdLine; (void)nShowCmd;

    debug_log(L"[launch] id=" RB_PAYLOAD_ID L" exe=%ls", GetCommandLineW());
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(RB_PAYLOAD_RC), RT_RCDATA);
    if (!res) {
        debug_log(L"[launch] FindResource failed err=%lu", GetLastError());
        show_error(L"RasterBeat 便携版缺少内嵌运行时数据，无法启动。请重新下载完整的单文件 exe。");
        return 2;
    }
    DWORD payload_size = SizeofResource(NULL, res);
    HGLOBAL res_handle = LoadResource(NULL, res);
    const void* payload = res_handle ? LockResource(res_handle) : NULL;
    debug_log(L"[launch] payload size=%lu", (unsigned long)payload_size);
    if (!payload || payload_size == 0) {
        show_error(L"RasterBeat 便携版内嵌运行时数据损坏，请重新下载。");
        return 2;
    }

    wchar_t base_dir[RB_MAX_PATH];
    wchar_t final_dir[RB_MAX_PATH];
    int ok = 0;

    wchar_t override_dir[RB_MAX_PATH];
    DWORD ov = GetEnvironmentVariableW(L"RASTERBEAT_PORTABLE_DIR", override_dir, RB_MAX_PATH);
    if (ov > 0 && ov < RB_MAX_PATH) {
        wcscpy(final_dir, override_dir);
        wchar_t parent[RB_MAX_PATH];
        wcscpy(parent, override_dir);
        wchar_t* slash = wcsrchr(parent, L'\\');
        if (slash && slash != parent) { *slash = 0; } else { wcscpy(parent, override_dir); }
        /* When the override is used, extract next to it (a sibling temp dir is
         * not needed: the payload zip is written into its parent). */
        ok = ensure_payload(payload, payload_size, parent, final_dir, RB_MAX_PATH);
    }
    if (!ok) {
        wchar_t local[RB_MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, RB_MAX_PATH);
        if (n == 0 || n >= RB_MAX_PATH) {
            wchar_t tmp[MAX_PATH];
            DWORD t = GetTempPathW(MAX_PATH, tmp);
            if (t == 0 || t >= MAX_PATH) wcscpy(tmp, L"C:\\Temp\\");
            _snwprintf(local, RB_MAX_PATH, L"%lsRasterBeat", tmp);
        }
        _snwprintf(base_dir, RB_MAX_PATH, L"%ls\\RasterBeat\\portable", local);
        _snwprintf(final_dir, RB_MAX_PATH, L"%ls\\" RB_PAYLOAD_ID, base_dir);
        ok = ensure_payload(payload, payload_size, base_dir, final_dir, RB_MAX_PATH);
    }
    if (!ok) {
        /* Last resort: per-user temp directory. */
        wchar_t tmp[MAX_PATH];
        DWORD t = GetTempPathW(MAX_PATH, tmp);
        if (t > 0 && t < MAX_PATH) {
            if (tmp[t - 1] == L'\\') tmp[t - 1] = 0;
            _snwprintf(base_dir, RB_MAX_PATH, L"%ls\\RasterBeat-portable", tmp);
            _snwprintf(final_dir, RB_MAX_PATH, L"%ls\\" RB_PAYLOAD_ID, base_dir);
            ok = ensure_payload(payload, payload_size, base_dir, final_dir, RB_MAX_PATH);
        }
    }
    if (!ok) {
        show_error(L"RasterBeat 便携版无法解压运行时文件（请检查 %LOCALAPPDATA% 与临时目录的写入权限）。");
        return 3;
    }

    wchar_t exe_path[RB_MAX_PATH];
    join_path(exe_path, RB_MAX_PATH, final_dir, L"rasterbeat.exe");

    static wchar_t child_cmd[RB_MAX_PATH * 2];
    build_child_cmdline(child_cmd, RB_MAX_PATH * 2, exe_path, GetCommandLineW());

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    /* Pass the caller's standard handles through so `RB-Portable.exe --version`
     * etc. print to the same console/pipe as rasterbeat.exe does. When the
     * launcher is double-clicked there are no standard handles and the child
     * simply runs without them. */
    HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE h_err = GetStdHandle(STD_ERROR_HANDLE);
    BOOL pass_io = (h_in && h_in != INVALID_HANDLE_VALUE &&
                    h_out && h_out != INVALID_HANDLE_VALUE &&
                    h_err && h_err != INVALID_HANDLE_VALUE) ? TRUE : FALSE;
    if (pass_io) {
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdInput = h_in;
        si.hStdOutput = h_out;
        si.hStdError = h_err;
    }
    debug_log(L"[launch] child=%ls pass_io=%d", child_cmd, (int)pass_io);
    /* The child inherits the caller's working directory, so relative --screenshot
     * / --log / --user-dir paths keep the meaning they had on the command line. */
    if (!CreateProcessW(exe_path, child_cmd, NULL, NULL, pass_io, 0, NULL, NULL, &si, &pi)) {
        wchar_t msg[1024];
        _snwprintf(msg, 1024, L"无法启动 RasterBeat（%ls）。错误码：%lu。", exe_path, GetLastError());
        msg[1023] = 0;
        show_error(msg);
        return 4;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    debug_log(L"[launch] child exit=%lu", (unsigned long)exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)exit_code;
}
