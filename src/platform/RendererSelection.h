#pragma once

// Native entry points only. Select a sibling executable before opening a
// window, starting model loaders or initializing either graphics API.
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <vector>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace platform {
enum class Renderer { Legacy, Ogre };

inline int launchSibling(Renderer renderer, int argc, char** argv) {
    std::error_code ec;
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> path(size);
    if (_NSGetExecutablePath(path.data(), &size) != 0) return 1;
    auto executable = std::filesystem::canonical(path.data(), ec);
#else
    auto executable = std::filesystem::read_symlink("/proc/self/exe", ec);
#endif
    if (ec) {
        std::fprintf(stderr, "Cannot locate the running executable: %s\n", ec.message().c_str());
        return 1;
    }
    auto sibling = (executable.parent_path() / (renderer == Renderer::Ogre ? "fpsgame-ogre" : "fpsgame")).string();
    std::vector<char*> args(argv, argv + argc);
    args[0] = sibling.data();
    args.push_back(nullptr);
    execv(sibling.c_str(), args.data());
    std::fprintf(stderr, "Cannot start %s: %s. Build it with %s.\n", sibling.c_str(), std::strerror(errno),
                 renderer == Renderer::Ogre ? "make ogre" : "make");
    return 1;
}

// V15: on macOS the Metal build is the default game. An interactive launch of the legacy executable with no renderer
// chosen (no --renderer, --classic or --screenshot, and DEADZONE_RENDERER not "legacy") hands over to fpsgame-ogre
// when that is built next to it. Scripted runs (--screenshot: captures, baselines) and Linux stay on legacy.
inline bool prefersOgre(int argc, char** argv) {
#if defined(__APPLE__)
    if (const char* env = std::getenv("DEADZONE_RENDERER"); env && std::strcmp(env, "legacy") == 0) return false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--renderer") == 0 || std::strcmp(argv[i], "--classic") == 0 ||
            std::strcmp(argv[i], "--screenshot") == 0)
            return false;
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> path(size);
    if (_NSGetExecutablePath(path.data(), &size) != 0) return false;
    std::error_code ec;
    const auto exe = std::filesystem::canonical(path.data(), ec);
    return !ec && access((exe.parent_path() / "fpsgame-ogre").c_str(), X_OK) == 0;
#else
    (void)argc, (void)argv;
    return false;
#endif
}

// A negative result tells main to continue here with the selector removed.
inline int selectRenderer(Renderer current, int& argc, char** argv) {
    if (argc < 2 || std::strcmp(argv[1], "--renderer") != 0) return -1;
    if (argc < 3 || (std::strcmp(argv[2], "legacy") != 0 && std::strcmp(argv[2], "ogre") != 0)) {
        std::fputs("Usage: --renderer legacy|ogre [game options]\n", stderr);
        return 2;
    }
    const auto selected = std::strcmp(argv[2], "ogre") == 0 ? Renderer::Ogre : Renderer::Legacy;
    // Keep the explicit choice across exec. The legacy entry point checks the macOS default first.
    if (selected != current) return launchSibling(selected, argc, argv);
    std::memmove(argv + 1, argv + 3, sizeof(*argv) * (argc - 2)); // include the null terminator
    argc -= 2;
    return -1;
}
} // namespace platform
