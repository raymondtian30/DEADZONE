#pragma once

// V12: where the Metal build finds its files. From the source tree (the developer build) everything is relative to
// the working directory, as before. Packaged (DEADZONE.app, tools/package_ogre_mac.sh), the executable sits in
// Contents/MacOS: the game's assets and OGRE's HLMS templates are in Contents/Resources, the Metal plugin in
// Contents/Frameworks, and the texture cache goes to ~/Library/Caches/DEADZONE. bundled() decides once, at startup,
// from the executable's location: Contents/MacOS next to a Resources/assets folder (V14b: not from the working
// directory, which may hold an unrelated `assets`). DEADZONE_DEV=1 forces the source-tree layout.

#include "OgreModes.h"

#include <mach-o/dyld.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace ogrepaths {

namespace detail {
inline std::filesystem::path& resources() {
    static std::filesystem::path dir;
    return dir;
}
inline std::filesystem::path executableDir() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buf(size + 1);
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    std::error_code ec;
    const auto exe = std::filesystem::canonical(buf.data(), ec);
    return ec ? std::filesystem::path() : exe.parent_path();
}
} // namespace detail

// Call first thing in main. Packaged: returns true and makes the bundle's Resources the working directory, after
// turning the relative output paths in argv (the value after --screenshot; the viewers' first argument) absolute
// against the directory the game was started from.
inline bool enterBundle(int argc, char** argv, std::vector<std::string>& storage) {
    std::error_code ec;
    if (const char* dev = std::getenv("DEADZONE_DEV"); dev && *dev && std::string(dev) != "0") return false;
    const auto exeDir = detail::executableDir();
    if (exeDir.filename() != "MacOS") return false;
    const auto res = exeDir.parent_path() / "Resources";
    if (exeDir.empty() || !std::filesystem::is_directory(res / "assets", ec)) return false;
    const auto start = std::filesystem::current_path(ec);
    storage.reserve(size_t(argc));
    auto absolute = [&](int i) {
        if (i >= argc || argv[i][0] == '-' || std::filesystem::path(argv[i]).is_absolute()) return;
        storage.push_back((start / argv[i]).string());
        argv[i] = storage.back().data();
    };
    // The first argument after an optional `--renderer NAME` (RendererSelection.h drops that pair later): a viewer's
    // or a diagnostic mode's output; and every `--screenshot` value.
    const int first = argc > 2 && std::string(argv[1]) == "--renderer" ? 3 : 1;
    if (first < argc) {
        const std::string mode = argv[first];
        if (mode == "--gunview" || mode == "--soldierview" || mode == "--lensview" || ogremodes::isMode(mode))
            absolute(first + 1);
    }
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == "--screenshot") absolute(i + 1);
    std::filesystem::current_path(res, ec);
    if (ec) return false;
    detail::resources() = res;
    return true;
}

inline bool bundled() { return !detail::resources().empty(); }

// OGRE's HLMS templates (Hlms/Common, Pbs, Unlit).
inline std::string media(const char* sourceTreeMedia) {
    return bundled() ? (detail::resources() / "ogre-media").string() : std::string(sourceTreeMedia);
}

// The Metal render system plugin, for Root::loadPlugin.
inline std::string metalPlugin() {
    return bundled() ? (detail::resources().parent_path() / "Frameworks" / "RenderSystem_Metal.dylib").string()
                     : std::string("RenderSystem_Metal");
}

// Where generated texture variants are written and read back (W04).
inline std::string textureCache() {
    if (!bundled()) return "build/ogre-textures";
    const char* home = std::getenv("HOME");
    return (std::filesystem::path(home ? home : "/tmp") / "Library/Caches/DEADZONE/ogre-textures").string();
}

} // namespace ogrepaths
