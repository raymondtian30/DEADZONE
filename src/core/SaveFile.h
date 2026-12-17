#pragma once

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

// A normal save reuses the same temporary name. Also collect abandoned
// writes on load, allowing a day for a second running copy to finish.
inline void discardOldSaveTemp(const std::string& path) {
    namespace fs = std::filesystem;
    if (path.empty()) return;
    const fs::path tmp(path + ".tmp");
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(tmp, ec))) return;
    const auto modified = fs::last_write_time(tmp, ec);
    if (!ec && modified < fs::file_time_type::clock::now() - std::chrono::hours(24)) {
        fs::remove(tmp, ec);
    }
}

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
    // C++17 rename provides replacement semantics on Windows too. Never
    // delete the previous save first, even if replacement fails.
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}
