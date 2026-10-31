#pragma once

#include "core/Rgba.h"

// ============================================================
// CHARACTER CUSTOMISATION CATALOG
// ============================================================
//
// Uniforms are free to wear. Helmets and night-vision goggles are bought
// with money earned in missions (see Balance.h: REWARD_*).

namespace cosmetics {

struct UniformDef {
    const char* name;
    RGBA uniform, uniformDark, pants, vest, helmet, gear;
};

inline constexpr int kUniformCount = 6;

inline const UniformDef& uniform(int i) {
    static const UniformDef kUniforms[kUniformCount] = {
        {"WOODLAND", RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56), RGBA(70, 78, 58), RGBA(30, 33, 28)},
        {"DESERT", RGBA(150, 128, 96), RGBA(110, 92, 66), RGBA(128, 110, 82), RGBA(118, 104, 76), RGBA(136, 118, 88), RGBA(58, 50, 40)},
        {"URBAN", RGBA(76, 82, 96), RGBA(50, 54, 66), RGBA(58, 62, 74), RGBA(40, 44, 50), RGBA(46, 50, 56), RGBA(26, 28, 32)},
        {"ARCTIC", RGBA(206, 210, 214), RGBA(150, 156, 164), RGBA(184, 190, 198), RGBA(160, 168, 176), RGBA(196, 202, 208), RGBA(70, 74, 80)},
        {"MIDNIGHT", RGBA(36, 38, 44), RGBA(22, 24, 28), RGBA(28, 30, 36), RGBA(24, 26, 30), RGBA(30, 32, 38), RGBA(14, 15, 17)},
        {"RANGER", RGBA(94, 98, 66), RGBA(60, 64, 42), RGBA(96, 84, 60), RGBA(80, 76, 52), RGBA(90, 92, 62), RGBA(40, 38, 30)},
    };
    return kUniforms[i];
}

// ---- appearance (free): skin, face gear, plate carrier, gloves and pack ----
inline constexpr int kSkinCount = 6;
inline const char* skinName(int i) {
    static const char* const n[kSkinCount] = {"LIGHT", "FAIR", "TAN", "OLIVE", "BROWN", "DEEP"};
    return n[i < 0 ? 0 : i >= kSkinCount ? kSkinCount - 1 : i];
}
inline RGBA skinTone(int i) {
    static const RGBA c[kSkinCount] = {RGBA(236, 198, 168), RGBA(214, 164, 128), RGBA(190, 140, 100),
                                       RGBA(166, 126, 92), RGBA(124, 88, 62), RGBA(84, 58, 42)};
    return c[i < 0 ? 0 : i >= kSkinCount ? kSkinCount - 1 : i];
}

inline constexpr int kFaceCount = 5;
inline const char* faceName(int i) {
    static const char* const n[kFaceCount] = {"BARE", "BALACLAVA", "SCARF", "SUNGLASSES", "FACE PAINT"};
    return n[i < 0 ? 0 : i >= kFaceCount ? kFaceCount - 1 : i];
}

inline constexpr int kVestStyleCount = 5;
inline const char* vestStyleName(int i) {
    static const char* const n[kVestStyleCount] = {"UNIFORM", "BLACK", "COYOTE", "OLIVE", "NAVY"};
    return n[i < 0 ? 0 : i >= kVestStyleCount ? kVestStyleCount - 1 : i];
}
// The plate carrier's colour; style 0 follows the uniform.
inline RGBA vestStyleColor(int i, RGBA uniformVest) {
    static const RGBA c[kVestStyleCount] = {RGBA(0, 0, 0), RGBA(30, 31, 34), RGBA(150, 128, 92), RGBA(74, 82, 56),
                                            RGBA(36, 44, 66)};
    return i <= 0 || i >= kVestStyleCount ? uniformVest : c[i];
}

inline constexpr int kGloveCount = 4;
inline const char* gloveName(int i) {
    static const char* const n[kGloveCount] = {"BLACK", "TAN", "GREY", "OD GREEN"};
    return n[i < 0 ? 0 : i >= kGloveCount ? kGloveCount - 1 : i];
}
inline RGBA gloveColor(int i) {
    static const RGBA c[kGloveCount] = {RGBA(52, 54, 60), RGBA(150, 128, 92), RGBA(110, 112, 118), RGBA(72, 82, 58)};
    return c[i < 0 ? 0 : i >= kGloveCount ? kGloveCount - 1 : i];
}

inline constexpr int kPackCount = 4;
inline const char* packName(int i) {
    static const char* const n[kPackCount] = {"ASSAULT PACK", "RADIO PACK", "LOW PROFILE", "NO PACK"};
    return n[i < 0 ? 0 : i >= kPackCount ? kPackCount - 1 : i];
}

// How a helmet is drawn on the soldier model.
enum class HelmetStyle { Standard, Boonie, Fast, Ballistic, Heavy, Beanie };

struct HelmetDef {
    const char* name;
    const char* blurb;
    HelmetStyle style;
    int price;
    double armor;   // fraction of incoming damage absorbed
};

inline constexpr int kHelmetCount = 6;

inline const HelmetDef& helmet(int i) {
    static const HelmetDef kHelmets[kHelmetCount] = {
        {"STANDARD", "Issue combat helmet.", HelmetStyle::Standard, 0, 0.00},
        {"BOONIE HAT", "Soft and light. Looks the part.", HelmetStyle::Boonie, 60, 0.00},
        {"WOOL BEANIE", "Quiet-looking cold weather cap.", HelmetStyle::Beanie, 80, 0.00},
        {"FAST HELMET", "High-cut with rails. Light protection.", HelmetStyle::Fast, 180, 0.06},
        {"BALLISTIC", "Full coverage ballistic shell.", HelmetStyle::Ballistic, 320, 0.12},
        {"HEAVY VISOR", "Face shield and mandible guard. Best protection.", HelmetStyle::Heavy, 500, 0.18},
    };
    return kHelmets[i];
}

// Night vision. Index 0 is "none".
struct NvgDef {
    const char* name;
    const char* blurb;
    int price;
    RGBA tint;          // phosphor colour
    double gain;        // brightness boost
};

inline constexpr int kNvgCount = 3;

inline const NvgDef& nvg(int i) {
    static const NvgDef kNvgs[kNvgCount] = {
        {"NONE", "No night vision fitted.", 0, RGBA(0, 0, 0), 1.0},
        {"GREEN PHOSPHOR", "Classic green tubes. Bright, grainy.", 300, RGBA(70, 255, 100), 2.4},
        {"WHITE PHOSPHOR", "Sharper monochrome image, less eye strain.", 550, RGBA(226, 240, 255), 2.8},
    };
    return kNvgs[i];
}

} // namespace cosmetics
