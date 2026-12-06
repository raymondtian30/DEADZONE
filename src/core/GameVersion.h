#pragma once

// The game's name and version (#72). The version is README.md's `version` line: the Makefile passes it as
// DEADZONE_VERSION (and rebuilds what shows it when the README changes). Other builds show "dev".
#ifndef DEADZONE_VERSION
#define DEADZONE_VERSION "dev"
#endif

namespace gameinfo {
inline constexpr const char* kName = "DEADZONE";
inline constexpr const char* kVersion = DEADZONE_VERSION;
}  // namespace gameinfo
