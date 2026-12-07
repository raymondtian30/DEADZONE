#pragma once

#include <string>
#include <vector>

// Where the UI typeface comes from (#82). The game bundles Barlow Semi Condensed (SIL Open Font Licence, licence in
// assets/fonts/OFL.txt), so menus and the HUD look the same on every machine. Order of preference: a player's own
// override (assets/fonts/regular.ttf or bold.ttf), the bundled face, then system fonts as a fallback for a build
// that ships without the assets folder. Platform independent; the canvas loads the first file that exists.
namespace fontfiles {

inline constexpr const char* kBundledRegular = "fonts/BarlowSemiCondensed-Regular.ttf";
inline constexpr const char* kBundledBold = "fonts/BarlowSemiCondensed-Bold.ttf";

inline std::vector<std::string> candidates(const std::string& assetsDir, bool bold) {
    static const char* const kRegularSystem[] = {
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "/Library/Fonts/Arial.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/TTF/DejaVuSans.ttf",
            "C:/Windows/Fonts/arial.ttf",
    };
    static const char* const kBoldSystem[] = {
            "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
            "/Library/Fonts/Arial Bold.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
            "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
            "C:/Windows/Fonts/arialbd.ttf",
    };
    std::vector<std::string> out;
    out.push_back(assetsDir + (bold ? "/fonts/bold.ttf" : "/fonts/regular.ttf"));
    out.push_back(assetsDir + "/" + (bold ? kBundledBold : kBundledRegular));
    for (const char* path : bold ? kBoldSystem : kRegularSystem) {
        out.emplace_back(path);
    }
    return out;
}

} // namespace fontfiles
