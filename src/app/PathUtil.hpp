#pragma once

// UTF-8 <-> std::filesystem::path helpers for the app layer.
//
// On Windows the native wide-character path is the only lossless representation
// of non-ASCII (e.g. Chinese) folder names. CLI arguments, SDL dialog results
// and LibraryEntry ids/paths are all UTF-8, so convert explicitly instead of
// relying on the process ANSI code page.

#include <filesystem>
#include <string>
#include <string_view>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace rb::app {

inline std::filesystem::path pathFromUtf8(std::string_view utf8) {
    if (utf8.empty()) return {};
#ifdef _WIN32
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return std::filesystem::path(std::string(utf8));
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return std::filesystem::path(wide);
#else
    return std::filesystem::path(std::string(utf8));
#endif
}

inline std::string pathToUtf8(const std::filesystem::path& path) {
#ifdef _WIN32
    const std::wstring& wide = path.native();
    if (wide.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
        nullptr, nullptr);
    if (needed <= 0) return {};
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
    return utf8;
#else
    return path.string();
#endif
}

} // namespace rb::app
