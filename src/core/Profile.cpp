#include "core/Profile.h"
#include "core/SaveFile.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include "core/Difficulty.h"
#include "core/Hints.h"
#include <sstream>

#include "core/Pack.h"

bool Profile::buyOrEquipHelmet(int i) {
    if (i < 0 || i >= cosmetics::kHelmetCount) {
        return false;
    }
    if (!ownsHelmet(i)) {
        if (!unlocked(prog::HELMET, i)) {
            return false;
        }
        int price = cosmetics::helmet(i).price;
        if (money < price) {
            return false;
        }
        money -= price;
        helmetsOwned |= 1u << i;
    }
    helmet = i;
    return true;
}

bool Profile::buyOrEquipNvg(int i) {
    if (i < 0 || i >= cosmetics::kNvgCount) {
        return false;
    }
    if (!ownsNvg(i)) {
        if (!unlocked(prog::NVG, i)) {
            return false;
        }
        int price = cosmetics::nvg(i).price;
        if (money < price) {
            return false;
        }
        money -= price;
        nvgOwned |= 1u << i;
    }
    nvg = i;
    return true;
}

bool Profile::buyOrFit(int weapon, int id) {
    noRoom = false;
    if (weapon < 0 || weapon >= loadout::WEAPON_COUNT || !attach::fits(weapon, id)) {
        return false;
    }
    const attach::Def& a = attach::def(id);
    attach::Fit& f = fit[weapon];
    if (f[a.slot] == id) {
        f.clearPart(a.slot);
        f.clampMounts(weapon);
        return true;
    }
    if (!f.canFit(weapon, id)) {
        return false;   // no rail for it (fit a mount first), or a second magnifying optic
    }
    // A laser, flashlight, grip or magnifier needs room on a rail before any money changes hands.
    attach::Fit next = f;
    next[a.slot] = id;
    if (attach::Fit::laneSlot(a.slot) && a.slot != attach::OPTIC && !next.placeAnywhere(weapon, a.slot)) {
        noRoom = true;
        return false;
    }
    next.clampMounts(weapon);
    if (!ownsAttachment(id)) {
        if (!unlocked(prog::ATTACH, id) || money < a.price) {
            return false;
        }
        money -= a.price;
        attOwned |= uint64_t{1} << id;
    }
    f = next;
    return true;
}

bool Profile::buySkin(int id, int skin) {
    if (id <= attach::NONE || id >= attach::COUNT || skin < 0 || skin >= attach::kSkinCount) {
        return false;
    }
    if (ownsSkin(id, skin)) {
        return true;
    }
    if (!unlocked(prog::FINISH, skin) || money < bal::SKIN_PRICE) {
        return false;
    }
    money -= bal::SKIN_PRICE;
    skinsOwned[id] = static_cast<uint16_t>(skinsOwned[id] | (1u << skin));
    return true;
}

bool Profile::unlocked(int kind, int id) const {
    if (!locks || prog::requiredRank(kind, id) <= rank()) {
        return true;
    }
    if (kind >= 0 && kind < prog::KIND_COUNT && id >= 0 && id < 64 && ((granted[kind] >> id) & 1u)) {
        return true;
    }
    switch (kind) {
        case prog::ATTACH: return ownsAttachment(id);
        case prog::HELMET: return ownsHelmet(id);
        case prog::NVG: return ownsNvg(id);
        default: return false;
    }
}

void Profile::sanitizeKit(loadout::Loadout& k) const {
    const loadout::Loadout starter;
    if (!unlocked(prog::GUN, k.primary)) k.primary = starter.primary;
    if (!unlocked(prog::GUN, k.secondary)) k.secondary = starter.secondary;
    if (!unlocked(prog::MELEE, k.melee)) k.melee = starter.melee;
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        if (!unlocked(prog::UTIL, t)) k.utils[t] = 0;
    }
    if (!unlocked(prog::BACKPACK, k.backpack)) k.backpack = starter.backpack;
    pack::sanitize(k);
}

void Profile::sanitizeLooks() {
    if (!unlocked(prog::UNIFORM, uniform)) uniform = 0;
    if (!unlocked(prog::FACE, face)) face = 0;
    if (!unlocked(prog::VEST, vestStyle)) vestStyle = 0;
    if (!unlocked(prog::GLOVES, gloves)) gloves = 0;
    if (!unlocked(prog::PACK_STYLE, pack)) pack = 0;
    if (!unlocked(prog::HELMET, helmet)) helmet = 0;
    if (!unlocked(prog::NVG, nvg)) nvg = 0;
}

MapResult Profile::recordWin(const std::string& map, int level, int seconds, int grade, bool ghost, bool night, bool storm) {
    MapResult res;
    const auto key = std::make_pair(map, level);
    const auto t = bestSeconds.find(key);
    if (t == bestSeconds.end()) {
        bestSeconds[key] = seconds;
    } else if (seconds < t->second) {
        t->second = seconds;
        res.newBestTime = true;
    }
    MapRecord& r = mapRecords[key];
    res.firstClear = r.wins == 0;
    if (!res.firstClear && grade < r.bestGrade) {
        res.newBestGrade = true;   // (S is 0: a lower number is a better grade)
    }
    r.wins++;
    r.bestGrade = std::min(r.bestGrade, grade);
    r.ghost = r.ghost || ghost;
    r.night = r.night || night;
    r.storm = r.storm || storm;
    return res;
}

namespace {
// A checksum for accidental damage, including missing records in the middle of a save.
uint32_t profileChecksum(const std::string& text) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) hash = (hash ^ c) * 16777619u;
    return hash;
}

// Checked before any field is applied (#519). This build writes "profile_version 2" first and a checksum of
// everything before it last; such a file is whole only if both are there and agree. Older files load as they are:
// version 1 (no checksum yet) and unversioned ones, which may be sparse. A newer build's file is read too (the game
// keeps it read-only); its own footer is not this build's to judge.
bool validProfile(const std::string& text, int current) {
    std::istringstream lines(text);
    std::string line, key;
    int version = 0;
    bool record = false;
    size_t offset = 0;
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        if (fields >> key && key[0] != '#') {
            if (key == "profile_version") {
                long long v = 0;
                if (offset != 0 || !(fields >> v) || v < 1) return false;
                version = static_cast<int>(std::min<long long>(v, 1 << 30));
            } else if (key == "profile_checksum") {
                if (version != current) return version > current && record;
                return record && text.substr(offset) ==
                    "profile_checksum " + std::to_string(profileChecksum(text.substr(0, offset))) + "\n";
            } else {
                long long value;
                if (fields >> value) record = true;
            }
        }
        offset += line.size() + 1;
    }
    return record && version != current;   // a current-format file without its checksum was cut short
}
} // namespace

bool Profile::load(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    discardOldSaveTemp(path);
    std::ifstream file(path);
    if (!file) return false;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    const std::string text = buffer.str();
    if (file.bad() || !validProfile(text, kVersion)) return false;
    std::istringstream in(text);
    std::string line;
    bool oldUtilSeen = false;
    bool ranked = false;   // written since ranks exist ("progression 1")
    bool hinted = false;   // written since first-run tips exist ("hints_seen", #94)
    bool oldSupp[loadout::WEAPON_COUNT] = {};
    bool oldFlashlight[loadout::WEAPON_COUNT] = {};   // the flashlight read from the laser slot (moved to LIGHT, #528)
    bool lightMount[loadout::WEAPON_COUNT] = {};      // a mount_<gun>_4 or _5 line: the light's own place   // "supp_<gun> 1" from a profile written before the can was a part
    bestSeconds.clear();
    mapRecords.clear();
    fileVersion = 0;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        long long value = 0;
        if (!(ls >> key >> value)) {
            continue;
        }
        if (key == "profile_version") {
            fileVersion = static_cast<int>(std::max(0LL, std::min<long long>(value, std::numeric_limits<int>::max())));
        }
        if (key == "best_seconds") {
            int level;
            std::string map;
            if (value >= 0 && value <= std::numeric_limits<int>::max() && ls >> level >> std::quoted(map)
                    && !map.empty() && level >= 0 && level < difficulty::LEVEL_COUNT) {
                bestSeconds[{map, level}] = static_cast<int>(value);
            }
        }
        if (key == "map_record") {
            // map_record <wins> <level> <best grade> <flags: 1 ghost, 2 night, 4 storm> "<map>"
            int level, grade, flags;
            std::string map;
            if (value > 0 && value <= std::numeric_limits<int>::max() && ls >> level >> grade >> flags >> std::quoted(map)
                    && !map.empty() && level >= 0 && level < difficulty::LEVEL_COUNT) {
                MapRecord& r = mapRecords[{map, level}];
                r.wins = static_cast<int>(value);
                r.bestGrade = std::max(0, std::min(static_cast<int>(prog::GRADE_COUNT), grade));
                r.ghost = flags & 1;
                r.night = flags & 2;
                r.storm = flags & 4;
            }
        }
        if (key == "hints_seen") {
            hintsSeen = static_cast<uint32_t>(value) & hints::allBits();
            hinted = true;
        }
        if (key == "xp") {
            xp = static_cast<int>(std::max(0LL, std::min(value, 999999999LL)));
        }
        if (key == "progression") {
            ranked = value != 0;
        } else if (key.rfind("granted_", 0) == 0) {
            const int k = std::atoi(key.c_str() + 8);
            if (k >= 0 && k < prog::KIND_COUNT) {
                const int n = prog::kindCount(k);
                granted[k] = static_cast<uint64_t>(value) & (n >= 64 ? ~uint64_t{0} : (uint64_t{1} << n) - 1u);
            }
        } else if (key == "money") {
            money = static_cast<int>(std::max(0LL, std::min(value, 99999999LL)));
        } else if (key == "uniform") {
            uniform = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kUniformCount - 1)));
        } else if (key == "helmet") {
            helmet = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kHelmetCount - 1)));
        } else if (key == "nvg") {
            nvg = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kNvgCount - 1)));
        } else if (key == "skin") {
            skin = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kSkinCount - 1)));
        } else if (key == "face") {
            face = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kFaceCount - 1)));
        } else if (key == "vest_style") {
            vestStyle = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kVestStyleCount - 1)));
        } else if (key == "gloves") {
            gloves = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kGloveCount - 1)));
        } else if (key == "pack") {
            pack = static_cast<int>(std::max(0LL, std::min<long long>(value, cosmetics::kPackCount - 1)));
        } else if (key.rfind("kit_", 0) == 0) {
            const int v = static_cast<int>(std::max(-1000LL, std::min(1000LL, value)));
            const int n = loadout::WEAPON_COUNT;
            if (key == "kit_primary") kit.primary = std::max(0, std::min(n - 1, v));
            else if (key == "kit_secondary") kit.secondary = std::max(0, std::min(n - 1, v));
            else if (key == "kit_frag") kit.utils[loadout::UTIL_FRAG] = std::max(0, std::min(bal::MAX_UTILS, v));
            else if (key == "kit_flash") kit.utils[loadout::UTIL_FLASH] = std::max(0, std::min(bal::MAX_UTILS, v));
            else if (key == "kit_decoy") kit.utils[loadout::UTIL_DECOY] = std::max(0, std::min(bal::MAX_UTILS, v));
            else if (key == "kit_breach") kit.utils[loadout::UTIL_BREACH] = std::max(0, std::min(bal::MAX_UTILS, v));
            else if (key == "kit_smoke") kit.utils[loadout::UTIL_SMOKE] = std::max(0, std::min(bal::MAX_UTILS, v));
            else if (key == "kit_util0" || key == "kit_util1") {
                // An older profile picked two utility types: they come with their old counts, the third type with none.
                if (!oldUtilSeen) {
                    for (int& u : kit.utils) u = 0;
                    oldUtilSeen = true;
                }
                const int t = std::max(0, std::min(loadout::UTIL_COUNT - 1, v));
                kit.utils[t] = loadout::utilDef(t).count;
            }
            else if (key == "kit_melee") kit.melee = std::max(0, std::min(loadout::MELEE_COUNT - 1, v));
            else if (key == "kit_medkits") kit.medkits = v;
            else if (key == "kit_pack") kit.backpack = v;
            else if (key == "kit_mags0") kit.mags[0] = v;
            else if (key == "kit_mags1") kit.mags[1] = v;
            else if (key == "kit_boxes0") kit.boxes[0] = v;
            else if (key == "kit_boxes1") kit.boxes[1] = v;
        } else if (key == "helmets_owned") {
            helmetsOwned = static_cast<unsigned>(value) | 1u;
        } else if (key == "nvg_owned") {
            nvgOwned = static_cast<unsigned>(value) | 1u;
        } else if (key == "att_owned") {
            static_assert(attach::COUNT < 64, "attOwned is a 64-bit mask of attachment ids");
            attOwned = static_cast<uint64_t>(value) & ((uint64_t{1} << attach::COUNT) - 1u) & ~uint64_t{1};
        } else if (key.rfind("supp_", 0) == 0) {
            // Older profiles kept the suppressor as a per-gun switch; it is a muzzle attachment now, so the
            // switch becomes a can owned and screwed on (free: it was free before).
            const int w = std::atoi(key.c_str() + 5);
            if (w >= 0 && w < loadout::WEAPON_COUNT && value != 0) {
                oldSupp[w] = true;
            }
        } else if (key.rfind("mount_", 0) == 0) {
            // mount_<weapon>_<0 optic slide | 1 laser slide | 2 laser side | 3 grip slide | 4 light slide | 5 light side |
            //                6 magnifier slide>; any other k is ignored
            int w = -1, k = -1;
            if (std::sscanf(key.c_str(), "mount_%d_%d", &w, &k) == 2 && w >= 0 && w < loadout::WEAPON_COUNT && k >= 0 && k <= 6) {
                // Slides may carry a fraction (any place on the rail); old files hold whole centimetres.
                double v = static_cast<double>(std::max(-100LL, std::min(100LL, value)));
                const size_t at = line.find(key);
                if (at != std::string::npos) {
                    char* endp = nullptr;
                    const double d = std::strtod(line.c_str() + at + key.size(), &endp);
                    if (endp != line.c_str() + at + key.size() && std::isfinite(d)) {
                        v = std::max(-100.0, std::min(100.0, d));
                    }
                }
                attach::Fit& f = fit[w];
                if (k == 4 || k == 5) lightMount[w] = true;
                if (k == 6) {
                    f.magnifierSlide = v;
                } else if (k == 2 || k == 5) {
                    (k == 2 ? f.laserSide : f.lightSide) = static_cast<int>(std::lround(v));
                } else {
                    double* const fields[4] = {&f.opticSlide, &f.laserSlide, &f.gripSlide, &f.lightSlide};
                    *fields[k == 0 ? 0 : k == 1 ? 1 : k == 3 ? 2 : 3] = v;
                }
            }
        } else if (key.rfind("skins_", 0) == 0) {
            // skins_<attachment id> <bit per finish owned>
            int id = -1;
            if (std::sscanf(key.c_str(), "skins_%d", &id) == 1 && id > 0 && id < attach::COUNT) {
                skinsOwned[id] = static_cast<uint16_t>(value & ((1 << attach::kSkinCount) - 1) & ~1);
            }
        } else if (key.rfind("partskin_", 0) == 0) {
            // partskin_<weapon>_<slot> <finish index>
            int w = -1, s = -1;
            if (std::sscanf(key.c_str(), "partskin_%d_%d", &w, &s) == 2 && w >= 0 && w < loadout::WEAPON_COUNT && s >= 0
                && s < attach::SLOT_COUNT) {
                fit[w].skin[s] = static_cast<int>(std::max(0LL, std::min<long long>(value, attach::kSkinCount - 1)));
            }
        } else if (key.rfind("fit_", 0) == 0) {
            // fit_<weapon>_<slot> <attachment id>
            int w = -1, s = -1;
            if (std::sscanf(key.c_str(), "fit_%d_%d", &w, &s) == 2 && w >= 0 && w < loadout::WEAPON_COUNT && s >= 0
                && s < attach::SLOT_COUNT) {
                const int id = static_cast<int>(std::max(0LL, std::min<long long>(value, attach::COUNT - 1)));
                if (id == attach::FLASHLIGHT && s == attach::LASER) {
                    fit[w][attach::LIGHT] = id;   // older profiles kept the flashlight in the laser slot
                    fit[w][attach::LASER] = attach::NONE;
                    oldFlashlight[w] = true;
                } else {
                    fit[w][s] = id;
                }
            }
        }
    }
    // A flashlight moved out of the laser slot takes the place it had there with it (those files have no light
    // mount lines), and the laser slot goes back to its default place.
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        if (oldFlashlight[w] && !lightMount[w]) {
            attach::Fit& f = fit[w];
            f.lightSlide = f.laserSlide;
            f.lightSide = f.laserSide;
            f.laserSlide = attach::Fit{}.laserSlide;
            f.laserSide = attach::Fit{}.laserSide;
        }
    }
    // The old suppressor switches, applied after the whole file is read (att_owned may come after them).
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        if (oldSupp[w] && attach::fits(w, attach::SUPPRESSOR)) {
            attOwned |= uint64_t{1} << attach::SUPPRESSOR;
            fit[w][attach::MUZZLE] = attach::SUPPRESSOR;
        }
    }
    // A hand-edited or old file must still give a valid kit: right guns for the slots, and it must fit the pack.
    if (!loadout::def(kit.primary).primary) {
        kit.primary = loadout::Loadout().primary;
    }
    if (loadout::def(kit.secondary).primary) {
        kit.secondary = loadout::Loadout().secondary;
    }
    pack::sanitize(kit);
    if (!hinted && (xp > 0 || !mapRecords.empty())) {
        hintsSeen = hints::allBits();   // played before tips existed: no first-run tips for a veteran
    }
    if (!ranked) {
        // Saved before ranks existed: keep the kit and the look it had, even where they are above its rank now.
        // (Bought gear stays usable anyway: owning it counts as unlocked.)
        auto grant = [&](int k, int id) {
            if (id >= 0 && id < prog::kindCount(k) && id < 64) granted[k] |= uint64_t{1} << id;
        };
        grant(prog::GUN, kit.primary);
        grant(prog::GUN, kit.secondary);
        grant(prog::MELEE, kit.melee);
        for (int t = 0; t < loadout::UTIL_COUNT; t++) {
            if (kit.utils[t] > 0) grant(prog::UTIL, t);
        }
        grant(prog::BACKPACK, kit.backpack);
        grant(prog::UNIFORM, uniform);
        grant(prog::FACE, face);
        grant(prog::VEST, vestStyle);
        grant(prog::GLOVES, gloves);
        grant(prog::PACK_STYLE, pack);
    }
    // Never wear something that is not owned.
    if (!ownsHelmet(helmet)) {
        helmet = 0;
    }
    if (!ownsNvg(nvg)) {
        nvg = 0;
    }
    // Never wear a part that is not owned, or does not fit, or sits in the wrong slot.
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        for (int s = 0; s < attach::SLOT_COUNT; s++) {
            const int id = fit[w][s];
            if (id != attach::NONE && (!ownsAttachment(id) || !attach::fits(w, id) || attach::def(id).slot != s)) {
                fit[w][s] = attach::NONE;
            }
            if (fit[w][s] == attach::NONE) {
                fit[w].skin[s] = 0;
            } else if (fit[w].skin[s] != 0 && !ownsSkin(fit[w][s], fit[w].skin[s])) {
                // Worn before finishes cost money: keep it, as bought.
                skinsOwned[fit[w][s]] = static_cast<uint16_t>(skinsOwned[fit[w][s]] | (1u << fit[w].skin[s]));
            }
        }
        fit[w].clampMounts(w);
    }
    return true;
}

bool Profile::save(const std::string& path) const {
    // Written to a temporary file and renamed over the real one (core/SaveFile.h).
    return saveFileAtomically(path, [&](std::ostream& file) {
        std::ostringstream out;
        out << "profile_version " << kVersion << "\n";
        for (const auto& record : bestSeconds) {
            out << "best_seconds " << record.second << ' ' << record.first.second << ' '
                << std::quoted(record.first.first) << '\n';
        }
        for (const auto& record : mapRecords) {
            const MapRecord& r = record.second;
            out << "map_record " << r.wins << ' ' << record.first.second << ' ' << r.bestGrade << ' '
                << ((r.ghost ? 1 : 0) | (r.night ? 2 : 0) | (r.storm ? 4 : 0)) << ' ' << std::quoted(record.first.first) << '\n';
        }
        out << "progression 1\n"
            << "money " << money << "\n"
            << "xp " << xp << "\n"
            << "hints_seen " << hintsSeen << "\n"
            << "uniform " << uniform << "\n"
            << "helmet " << helmet << "\n"
            << "nvg " << nvg << "\n"
            << "skin " << skin << "\n"
            << "face " << face << "\n"
            << "vest_style " << vestStyle << "\n"
            << "gloves " << gloves << "\n"
            << "pack " << pack << "\n"
            << "helmets_owned " << helmetsOwned << "\n"
            << "nvg_owned " << nvgOwned << "\n"
            << "att_owned " << attOwned << "\n"
            << "kit_primary " << kit.primary << "\n"
            << "kit_secondary " << kit.secondary << "\n"
            << "kit_frag " << kit.utils[loadout::UTIL_FRAG] << "\n"
            << "kit_flash " << kit.utils[loadout::UTIL_FLASH] << "\n"
            << "kit_decoy " << kit.utils[loadout::UTIL_DECOY] << "\n"
            << "kit_smoke " << kit.utils[loadout::UTIL_SMOKE] << "\n"
            << "kit_breach " << kit.utils[loadout::UTIL_BREACH] << "\n"
            << "kit_melee " << kit.melee << "\n"
            << "kit_medkits " << kit.medkits << "\n"
            << "kit_pack " << kit.backpack << "\n"
            << "kit_mags0 " << kit.mags[0] << "\n"
            << "kit_mags1 " << kit.mags[1] << "\n"
            << "kit_boxes0 " << kit.boxes[0] << "\n"
            << "kit_boxes1 " << kit.boxes[1] << "\n";
        for (int k = 0; k < prog::KIND_COUNT; k++) {
            if (granted[k] != 0) {
                out << "granted_" << k << " " << granted[k] << "\n";
            }
        }
        for (int id = 1; id < attach::COUNT; id++) {
            if (skinsOwned[id] != 0) {
                out << "skins_" << id << " " << skinsOwned[id] << "\n";
            }
        }
        for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
            for (int s = 0; s < attach::SLOT_COUNT; s++) {
                if (fit[w][s] != attach::NONE) {
                    out << "fit_" << w << "_" << s << " " << fit[w][s] << "\n";
                    if (fit[w].skin[s] != 0) {
                        out << "partskin_" << w << "_" << s << " " << fit[w].skin[s] << "\n";
                    }
                }
            }
        }
        for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
            out << "mount_" << w << "_0 " << fit[w].opticSlide << "\n"
                << "mount_" << w << "_1 " << fit[w].laserSlide << "\n"
                << "mount_" << w << "_2 " << fit[w].laserSide << "\n"
                << "mount_" << w << "_3 " << fit[w].gripSlide << "\n"
                << "mount_" << w << "_4 " << fit[w].lightSlide << "\n"
                << "mount_" << w << "_5 " << fit[w].lightSide << "\n"
                << "mount_" << w << "_6 " << fit[w].magnifierSlide << "\n";
        }
        const std::string text = out.str();
        file << text << "profile_checksum " << profileChecksum(text) << "\n";
    });
}

std::string defaultProfilePath() {
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.fpsgame_profile.txt";
}
