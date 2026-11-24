#pragma once

#include <cstdio>
#include <fstream>
#include <string>

// Writes a text file through `write(std::ostream&)` into `path` + ".tmp", then renames it over `path`, so a crash or a
// full disk part-way through cannot leave a half-written (or empty) file behind. False on any failure (the
// temporary file is removed; the old file, if any, is left as it was).
template <class Write> bool saveFileAtomically(const std::string& path, Write write) {
    if (path.empty()) {
        return false;
    }
    const std::string tmp = path + ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) {
        return false;
    }
    write(out);
    out.close();
    if (!out) {
        std::remove(tmp.c_str());
        return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}
