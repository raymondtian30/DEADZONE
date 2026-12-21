#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace materialcache {
// One receipt per output keeps space bounded across revisions. Fingerprint encoded bytes so
// even truncated PNGs miss without calling an image decoder on the warm path.
inline std::string fingerprint(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    uint64_t h = 14695981039346656037ull;
    char buf[32768];
    while (in.read(buf, sizeof(buf)) || in.gcount()) {
        for (std::streamsize i = 0; i < in.gcount(); ++i)
            h = (h ^ static_cast<unsigned char>(buf[i])) * 1099511628211ull;
    }
    return in.eof() && !in.bad() ? std::to_string(h) : "";
}

inline bool hit(const std::string& path, const std::string& key) {
    std::ifstream receipt(path + ".stamp");
    std::string source, output;
    return (receipt >> source >> output) && source == key && output == fingerprint(path);
}

inline void publish(const std::string& path, const std::string& key, const std::string& digest) {
    const std::string stamp = path + ".stamp", tmp = stamp + "." + std::to_string(::getpid());
    std::error_code ec;
    std::ofstream out(tmp);
    out << key << ' ' << digest << '\n';
    out.close();
    if (out) std::filesystem::rename(tmp, stamp, ec);
    if (!out || ec) std::filesystem::remove(tmp, ec);
}
} // namespace materialcache
