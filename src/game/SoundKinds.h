#pragma once

#include <cstdint>

#include "core/MathUtil.h"
#include "core/Weapons.h"
#include "entities/Entities.h"
#include "world/MapLayout.h"

// Pure (platform independent) classification used to pick sounds: what the
// ground is made of at a spot, and which sample set a gun uses.

// What a footstep lands on. Audio only: the enemy-hearing model does not look at it.
enum class Surface : uint8_t { Concrete, Gravel, Grass, Wood, Metal, Carpet, Tile, Puddle, Count };
inline constexpr int kSurfaceCount = static_cast<int>(Surface::Count);

inline const char* surfaceName(Surface s) {
    static const char* const names[kSurfaceCount] = {"concrete", "gravel", "grass", "wood", "metal", "carpet", "tile", "puddle"};
    return names[static_cast<int>(s)];
}

// How loud a footfall is on each surface, relative to concrete (carpet and grass swallow it, metal and gravel carry).
inline double surfaceLoudness(Surface s) {
    static const double k[kSurfaceCount] = {1.0, 1.25, 0.6, 1.0, 1.35, 0.45, 1.1, 1.15};
    return k[static_cast<int>(s)];
}

// zone: ZoneType of the cell. paint: Paint kind of the decal cell. patchNoise = materialNoise(x >> 7, y >> 7) and
// puddleNoise = materialNoise(x >> 6, y >> 6): the same hashes renderGroundAndCeiling uses to draw grass patches
// and puddles, so what you hear matches what you see. levelKind: 0 ground, +1 upper floor, -1 basement.
inline Surface classifySurface(ZoneType zone, uint8_t paint, uint32_t patchNoise, uint32_t puddleNoise, bool wet, int levelKind) {
    switch (paint) {
        case kPaintStairUp:
        case kPaintStairDown:
        case kPaintManhole:
        case kPaintDrain:
            return Surface::Metal;
        case kPaintCarpetBlue:
        case kPaintCarpetSand:
            return Surface::Carpet;
        default:
            break;
    }
    if (wet && outdoor(zone) && ((puddleNoise >> 28) < 2 || paint == kPaintStain)) {
        return Surface::Puddle;
    }
    switch (zone) {
        case ZoneType::Courtyard: return (patchNoise >> 29) == 0 ? Surface::Grass : Surface::Concrete;
        case ZoneType::Yard: return Surface::Gravel;
        case ZoneType::Field: return (patchNoise >> 30) == 0 ? Surface::Gravel : Surface::Grass;
        case ZoneType::Interior: return levelKind > 0 ? Surface::Wood : Surface::Tile;
        case ZoneType::Warehouse: return paint == kPaintHazard ? Surface::Metal : Surface::Concrete;
        case ZoneType::Street:
        case ZoneType::Basement:
        default: return Surface::Concrete;
    }
}

// Gun sample sets (assets/sounds/real/gun_<name>_{in,out,far}_<n>.wav).
enum class GunClass : uint8_t { Rifle, Lmg, Smg, Pistol, Revolver, Shotgun, Sniper, SuppRifle, SuppPistol, Count };
inline constexpr int kGunClassCount = static_cast<int>(GunClass::Count);

inline GunClass gunClassForEnemy(EnemyType type) {
    switch (type) {
        case EnemyType::MachineGunner: return GunClass::Lmg;
        case EnemyType::Sniper: return GunClass::Sniper;
        case EnemyType::Rifleman: return GunClass::Rifle;
        case EnemyType::Heavy: return GunClass::Rifle;
    }
    return GunClass::Rifle;
}

inline const char* gunClassName(GunClass c) {
    static const char* const names[kGunClassCount] = {"rifle", "lmg", "smg", "pistol", "revolver", "shotgun", "sniper",
                                                      "supp_rifle", "supp_pistol"};
    return names[static_cast<int>(c)];
}

inline GunClass gunClassFor(loadout::Report report, loadout::GunStyle style, bool suppressed) {
    using loadout::Report;
    if (suppressed) {
        return report == Report::Pistol || report == Report::Smg || report == Report::Revolver ? GunClass::SuppPistol
                                                                                              : GunClass::SuppRifle;
    }
    switch (report) {
        case Report::Rifle: return style == loadout::GunStyle::Lmg ? GunClass::Lmg : GunClass::Rifle;
        case Report::Pistol: return GunClass::Pistol;
        case Report::Smg: return GunClass::Smg;
        case Report::Shotgun: return GunClass::Shotgun;
        case Report::Sniper: return GunClass::Sniper;
        case Report::Revolver: return GunClass::Revolver;
    }
    return GunClass::Rifle;
}

// Staged magazine reloads (#93): which handling set a gun uses (assets/sounds/real/reload_<family>_<event>_<n>.wav)
// and the events of one reload, timed to the reload animation (gunmodel::magReload, reloadRack).
enum class ReloadFamily : uint8_t { Rifle, Lmg, Sniper, Pistol, Smg, Count };
inline constexpr int kReloadFamilyCount = static_cast<int>(ReloadFamily::Count);
enum class ReloadEvent : uint8_t { MagOut, MagIn, BoltRelease, Count };
inline constexpr int kReloadEventCount = static_cast<int>(ReloadEvent::Count);

inline const char* reloadFamilyName(ReloadFamily f) {
    static const char* const names[kReloadFamilyCount] = {"rifle", "lmg", "sniper", "pistol", "smg"};
    return names[static_cast<int>(f)];
}

inline const char* reloadEventName(ReloadEvent e) {
    static const char* const names[kReloadEventCount] = {"magout", "magin", "boltrelease"};
    return names[static_cast<int>(e)];
}

inline ReloadFamily reloadFamilyFor(loadout::GunStyle style) {
    using loadout::GunStyle;
    switch (style) {
        case GunStyle::Lmg: return ReloadFamily::Lmg;
        case GunStyle::Sniper: return ReloadFamily::Sniper;
        case GunStyle::Pistol:
        case GunStyle::MachinePistol:
        case GunStyle::Revolver:
            return ReloadFamily::Pistol;
        case GunStyle::Smg: return ReloadFamily::Smg;
        case GunStyle::Carbine:
        case GunStyle::Ak:
        case GunStyle::Shotgun:
            break;
    }
    return ReloadFamily::Rifle;
}

// The recorded set a family borrows when it has none of its own, and the pitch it is played at then
// (a light machine gun's box is heavier, a sniper's magazine a little heavier, an SMG's a little longer).
inline ReloadFamily reloadFamilyBase(ReloadFamily f) {
    return f == ReloadFamily::Pistol || f == ReloadFamily::Smg ? ReloadFamily::Pistol : ReloadFamily::Rifle;
}
inline double reloadFamilyPitch(ReloadFamily f) {
    static const double k[kReloadFamilyCount] = {1.0, 0.86, 0.93, 1.0, 0.95};
    return k[static_cast<int>(f)];
}
// What a bullet impact sounds like (assets/sounds/real/impact_<name>_<n>.wav, #81).
enum class ImpactMat : uint8_t { Concrete, Metal, Wood, Dirt, Count };
inline constexpr int kImpactMatCount = static_cast<int>(ImpactMat::Count);

inline const char* impactMatName(ImpactMat m) {
    static const char* const names[kImpactMatCount] = {"concrete", "metal", "wood", "dirt"};
    return names[static_cast<int>(m)];
}

// A round striking a wall or a prop of this material.
inline ImpactMat impactMatForWall(WallMat m) {
    switch (m) {
        case WallMat::Rack:
        case WallMat::Container:
        case WallMat::Car:
        case WallMat::Lamp:
        case WallMat::Barrel:
        case WallMat::Dumpster:
        case WallMat::Cooler:
            return ImpactMat::Metal;
        case WallMat::Crate:
        case WallMat::Desk:
        case WallMat::Tree:
            return ImpactMat::Wood;
        case WallMat::Sandbag:
        case WallMat::Hedge:
        case WallMat::Cardboard:
        case WallMat::Water:
            return ImpactMat::Dirt;
        case WallMat::Concrete:
        case WallMat::Brick:
        case WallMat::Plaster:
        case WallMat::Planter:
        case WallMat::Barrier:
        case WallMat::Rock:
            break;
    }
    return ImpactMat::Concrete;
}

// A round striking the floor (the same classification as the footsteps).
inline ImpactMat impactMatForSurface(Surface s) {
    switch (s) {
        case Surface::Metal: return ImpactMat::Metal;
        case Surface::Wood: return ImpactMat::Wood;
        case Surface::Gravel:
        case Surface::Grass:
        case Surface::Carpet:
        case Surface::Puddle:
            return ImpactMat::Dirt;
        case Surface::Concrete:
        case Surface::Tile:
        default:
            return ImpactMat::Concrete;
    }
}

// Hard surfaces can send the round off whining.
inline bool impactCanRicochet(ImpactMat m) { return m == ImpactMat::Concrete || m == ImpactMat::Metal; }
