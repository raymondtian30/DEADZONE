#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Objectives on a staged map besides clearing sections and extracting: optional jobs, and each section's goal. Which sections carry one is
// decided from a key the map gives (so the same seed always gives the same objectives).
namespace objective {

// "1 SECTION", "3 SECTIONS" (#539).
inline std::string sectionCount(size_t n) { return std::to_string(n) + (n == 1 ? " SECTION" : " SECTIONS"); }

// Intel and Cache are the optional jobs; Data and a primary Cache are a section's own goal (Goal::Data, Goal::Destroy).
enum class Kind : uint8_t { None = 0, Intel, Cache, Data };

// What opens a section's gate besides wiping out its garrison (#97). The first section of several is always Clear (the
// way in); a map of one section always has a goal (#864), so it need not be a matter of killing everyone.
enum class Goal : uint8_t { Clear = 0, Hvt, Data, Destroy };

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

inline const char* name(Kind k) {
    return k == Kind::Intel ? "INTEL" : k == Kind::Cache ? "WEAPONS CACHE" : k == Kind::Data ? "DATA" : "";
}

// One goal per section, from the same kind of key: the first of several is always Clear; of the others, at least one
// has a goal of its own. A lone section always has one.
inline std::vector<Goal> pickGoals(uint64_t key, int stages) {
    std::vector<Goal> out(static_cast<size_t>(stages < 0 ? 0 : stages), Goal::Clear);
    if (out.size() == 1) {
        out[0] = static_cast<Goal>(1 + mix(key * 131 + 7) % 3);
    }
    bool any = false;
    for (size_t i = 1; i < out.size(); i++) {
        out[i] = static_cast<Goal>(mix(key * 131 + i + 7) % 4);
        if (out[i] != Goal::Clear && out[i] == out[i - 1]) {
            out[i] = static_cast<Goal>(1 + static_cast<int>(out[i]) % 3);   // never the same job twice running (#871)
        }
        any = any || out[i] != Goal::Clear;
    }
    if (!any && out.size() > 1) {
        out[out.size() - 1] = static_cast<Goal>(1 + mix(key ^ 0x60a1) % 3);
    }
    return out;
}

// A seeded extra on some maps (#871): more money for finishing the last section fast, or without ever being seen.
enum class Contract : uint8_t { None = 0, Swift, Quiet };
inline Contract pickContract(uint64_t key) { return static_cast<Contract>(mix(key ^ 0xc047ac7ull) % 3); }

// The place a section title names: "CLEAR THE WAREHOUSES" -> "WAREHOUSES" (the whole title when it has no "THE").
inline std::string placeOf(const std::string& title) {
    const size_t at = title.find(" THE ");
    return at == std::string::npos ? title : title.substr(at + 5);
}

// The section's line on the objective panel, the GPS and the briefing: its title for Clear, else its goal there.
inline std::string goalLine(Goal g, const std::string& title) {
    switch (g) {
        case Goal::Hvt: return "TAKE OUT THE OFFICER IN THE " + placeOf(title);
        case Goal::Data: return "DOWNLOAD THE DATA IN THE " + placeOf(title);
        case Goal::Destroy: return "DESTROY THE RADIO RELAY IN THE " + placeOf(title);
        default: return title;
    }
}

} // namespace objective
