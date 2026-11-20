#pragma once

// Native entry points only. Select a sibling executable before opening a
// window, starting model loaders or initializing either graphics API.
#include <cerrno>
#include <cstdio>
#include <cstring>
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

// A negative result tells main to continue here with the selector removed.
inline int selectRenderer(Renderer current, int& argc, char** argv) {
    if (argc < 2 || std::strcmp(argv[1], "--renderer") != 0) return -1;
    if (argc < 3 || (std::strcmp(argv[2], "legacy") != 0 && std::strcmp(argv[2], "ogre") != 0)) {
        std::fputs("Usage: --renderer legacy|ogre [game options]\n", stderr);
        return 2;
    }
    const auto selected = std::strcmp(argv[2], "ogre") == 0 ? Renderer::Ogre : Renderer::Legacy;
    std::memmove(argv + 1, argv + 3, sizeof(*argv) * (argc - 2)); // include the null terminator
    argc -= 2;
    return selected == current ? -1 : launchSibling(selected, argc, argv);
}
} // namespace platform
