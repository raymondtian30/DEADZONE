#pragma once

#include <cstdint>
#include <vector>

// Optional objectives on a staged map (besides clearing sections and extracting). Which sections carry one is
// decided from a key the map gives (so the same seed always gives the same objectives).
namespace objective {

enum class Kind : uint8_t { None = 0, Intel, Cache };

inline uint64_t mix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// One kind per section: roughly half carry an objective, never none at all when there are sections.
inline std::vector<Kind> pick(uint64_t key, int stages) {
    std::vector<Kind> out(static_cast<size_t>(stages < 0 ? 0 : stages), Kind::None);
    bool any = false;
    for (size_t i = 0; i < out.size(); i++) {
        const uint64_t h = mix(key * 31 + i + 1) % 4;
        out[i] = h == 0 ? Kind::None : (h <= 2 ? Kind::Intel : Kind::Cache);
        any = any || out[i] != Kind::None;
    }
    if (!any && !out.empty()) {
        out[out.size() > 1 ? 1 : 0] = (mix(key) & 1) ? Kind::Intel : Kind::Cache;
    }
    return out;
}

inline const char* name(Kind k) { return k == Kind::Intel ? "INTEL" : k == Kind::Cache ? "WEAPONS CACHE" : ""; }

} // namespace objective
