#pragma once

// Single source of truth for the application version shown by --version, the
// log header and the UI. The value comes from CMake's project(VERSION ...)
// through the RB_VERSION compile definition; the fallback keeps standalone
// syntax checks working without the CMake target.
#ifndef RB_VERSION
#define RB_VERSION "0.1.0"
#endif

namespace rb {

inline constexpr const char* kVersionString = RB_VERSION;

} // namespace rb
