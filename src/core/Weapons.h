#pragma once

#include <algorithm>
#include <cmath>

#include "core/Balance.h"
#include "core/Config.h"

// ============================================================
// WEAPONS, UTILITIES AND LOADOUTS
// ============================================================
//
// Every gun's numbers live in this table (damage, fire rate, spread,
// recoil, noise ...), so balancing a weapon is a one-line edit. Noise is
// in the same gameplay dB as Balance.h.

namespace loadout {

enum WeaponId {
    M4 = 0,
    AK,
    SMG,
    SHOTGUN,
    SNIPER,
    LMG,
    M9,
    REVOLVER,
    MACHINE_PISTOL,
    // Added later (saved kits hold these ids, so new guns go on the end):
    HK416,
    SCAR_H,
    G36C,
    AKM,
    AUG,
    MP7,
    UMP45,
    P90,
    VECTOR,
    M110,
    SVD,
    MK14,
    AWM,
    M82,
    M1014,
    SAIGA12,
    PKM,
    RPK,
    DEAGLE,
    FIVESEVEN,
    USP,
    WEAPON_COUNT
};

enum class GunStyle { Carbine, Ak, Smg, Shotgun, Sniper, Lmg, Pistol, Revolver, MachinePistol };

// Bits of WeaponDef::modes. The indices match Player::fireMode.
enum Mode { AUTO = 0, BURST = 1, SEMI = 2 };
inline constexpr int kAuto = 1 << AUTO;
inline constexpr int kBurst = 1 << BURST;
inline constexpr int kSemi = 1 << SEMI;

enum class Report { Rifle, Pistol, Smg, Shotgun, Sniper, Revolver };

struct WeaponDef {
    const char* name;
    const char* kind;       // class label in the menu
    bool primary;
    GunStyle style;
    Report report;          // which shot sample it uses
    const char* blurb;

    double damage;
    int pellets;            // 1 except shotguns
    double fireDelay;       // seconds between rounds
    int modes;              // allowed fire modes (kAuto | kBurst | kSemi)
    int magSize;
    int reserve;
    double reloadTime;

    double spread;          // radians at rest, hip fire
    double moveSpread;      // multiplier on the movement spread penalty
    double recoil;          // viewmodel kick per shot (px)
    double recoilPitch;     // camera climb per shot
    double bulletLife;      // seconds a round flies (shotgun pellets fall off sooner)

    double noiseDb;
    double suppressedDb;    // 0 = cannot take a suppressor (the revolver, whose cylinder gap leaks the blast; the Desert Eagle)
    double adsFov;          // zoom when aiming (smaller = more zoom)
    double moveSpeed;       // walking speed multiplier (heavy guns slow you)

    // Menu bars, 0..1.
    double sDamage, sRate, sAccuracy, sControl, sQuiet;

    // What attachments change (stock values; see core/Attachments.h).
    double adsSpeed = 1.0;      // how fast the sights come up
    double firingVis = 1.0;     // share of the "muzzle flash gives you away" penalty that applies
    bool scoped = false;        // aiming looks through a magnifying scope
    int scopeStyle = 0;         // 0 mil-dot sniper scope, 1 short combat scope
    double hipSpread = 1.0;     // multiplier on the spread when not aiming down the sights
    int laser = 0;              // 0 none, 1 red, 2 green, 3 infrared (visible only through night vision)
    bool light = false;         // a flashlight is fitted (its own slot, apart from the laser)
};

inline constexpr double kRifleSpread = cfg::BULLET_SPREAD;

// How much wall a round can punch through (see world/Materials.h). A rifle
// goes through drywall and thin brick, the sniper through nearly anything.
inline double penetration(GunStyle st) {
    switch (st) {
        case GunStyle::Carbine: return 70;
        case GunStyle::Ak: return 85;
        case GunStyle::Smg: return 45;
        case GunStyle::Shotgun: return 30;   // per pellet
        case GunStyle::Sniper: return 220;
        case GunStyle::Lmg: return 90;
        case GunStyle::Pistol: return 32;
        case GunStyle::Revolver: return 70;
        case GunStyle::MachinePistol: return 30;
    }
    return 50;
}

inline const WeaponDef& def(int id) {
    static const WeaponDef kDefs[WEAPON_COUNT] = {
        // ---- primaries ----
        {"M4A1", "ASSAULT RIFLE", true, GunStyle::Carbine, Report::Rifle,
         "Reliable all-rounder. Auto, burst or semi.",
         25, 1, 0.11, kAuto | kBurst | kSemi, 30, 240, 1.6,
         kRifleSpread, 1.0, 6, 0.010, 1.5,
         bal::NOISE_RIFLE, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.0, 1.0,
         0.55, 0.65, 0.72, 0.65, 0.35},
        {"AK-74", "ASSAULT RIFLE", true, GunStyle::Ak, Report::Rifle,
         "Hits harder than the M4 but kicks and wanders.",
         31, 1, 0.125, kAuto | kSemi, 30, 210, 1.8,
         cfg::toRadians(0.80), 1.15, 8, 0.014, 1.5,
         bal::NOISE_RIFLE + 2, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 1.0,
         0.70, 0.58, 0.58, 0.48, 0.30},
        {"MP5A3", "SUBMACHINE GUN", true, GunStyle::Smg, Report::Smg,
         "Fast and light. Weaker rounds, but quiet.",
         17, 1, 0.07, kAuto | kBurst | kSemi, 32, 256, 1.4,
         cfg::toRadians(0.95), 0.45, 3.5, 0.006, 1.5,
         bal::NOISE_RIFLE - 12, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.9, 1.06,
         0.30, 0.95, 0.60, 0.85, 0.62},
        {"REMINGTON 870", "PUMP SHOTGUN", true, GunStyle::Shotgun, Report::Shotgun,
         "Devastating at close range. Slow and loud; takes a suppressor.",
         16, 9, 0.85, kSemi, 6, 36, 2.5,
         cfg::toRadians(2.9), 1.4, 15, 0.030, 0.42,
         bal::NOISE_RIFLE + 6, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 0.98,
         0.95, 0.15, 0.30, 0.25, 0.10},
        {"M24 SWS", "SNIPER RIFLE", true, GunStyle::Sniper, Report::Sniper,
         "One or two rounds kill. Heavy zoom, slow cycling, long range.",
         95, 1, 1.0, kSemi, 5, 30, 2.6,
         cfg::toRadians(0.06), 3.0, 13, 0.028, 2.2,
         bal::NOISE_RIFLE + 4, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 11.0, 0.94,
         1.00, 0.08, 1.00, 0.30, 0.30},
        {"M249", "LIGHT MACHINE GUN", true, GunStyle::Lmg, Report::Rifle,
         "100 rounds and sustained fire. Heavy, loud, hard to aim on the move.",
         27, 1, 0.085, kAuto, 100, 200, 4.4,
         cfg::toRadians(1.05), 1.4, 7, 0.012, 1.5,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.4, 0.88,
         0.62, 0.80, 0.50, 0.42, 0.12},
        // ---- secondaries ----
        {"BERETTA M9", "PISTOL", false, GunStyle::Pistol, Report::Pistol,
         "Accurate sidearm.",
         35, 1, 0.22, kSemi, 12, 72, 1.5,
         0.0055, 1.0, 8, 0.014, 1.5,
         bal::NOISE_PISTOL, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.8, 1.03,
         0.48, 0.40, 0.66, 0.70, 0.45},
        {"S&W 686", ".357 REVOLVER", false, GunStyle::Revolver, Report::Revolver,
         "Two shots drop most enemies. Six rounds, slow reload, very loud.",
         52, 1, 0.5, kSemi, 6, 36, 2.6,
         0.0046, 1.0, 14, 0.030, 1.5,
         bal::NOISE_PISTOL + 7, 0, cfg::kPi / 3.4, 1.02,
         0.63, 0.20, 0.70, 0.35, 0.15},
        {"GLOCK 18", "MACHINE PISTOL", false, GunStyle::MachinePistol, Report::Smg,
         "Fully automatic sidearm. Eats ammo and climbs fast.",
         16, 1, 0.065, kAuto | kSemi, 20, 100, 1.5,
         0.0070, 0.9, 5.5, 0.010, 1.5,
         bal::NOISE_PISTOL - 4, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.8, 1.04,
         0.22, 1.00, 0.30, 0.50, 0.55},
        // ---- added primaries ----
        {"HK416", "ASSAULT RIFLE", true, GunStyle::Carbine, Report::Rifle,
         "Piston-driven AR: runs fast and clean, a long rail for everything. Flip-up iron sights.",
         25, 1, 0.0706, kAuto | kSemi, 30, 240, 1.7,
         cfg::toRadians(0.68), 1.0, 6.2, 0.0105, 1.5,
         bal::NOISE_RIFLE, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.0, 0.99,
         0.55, 0.82, 0.70, 0.62, 0.35},
        {"SCAR-H", "BATTLE RIFLE", true, GunStyle::Carbine, Report::Rifle,
         "7.62 NATO: hits like a hammer and reaches far, 20 rounds, heavy kick.",
         38, 1, 0.10, kAuto | kSemi, 20, 160, 1.9,
         cfg::toRadians(0.60), 1.15, 9.5, 0.0165, 1.6,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 0.96,
         0.85, 0.58, 0.76, 0.42, 0.28},
        {"G36C", "COMPACT RIFLE", true, GunStyle::Carbine, Report::Rifle,
         "Short and light: quickest to the shoulder of the rifles, a little less reach.",
         23, 1, 0.08, kAuto | kBurst | kSemi, 30, 240, 1.5,
         cfg::toRadians(0.85), 0.9, 5.6, 0.0095, 1.35,
         bal::NOISE_RIFLE - 1, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.95, 1.03,
         0.50, 0.75, 0.62, 0.70, 0.38},
        {"AKM", "ASSAULT RIFLE", true, GunStyle::Ak, Report::Rifle,
         "7.62x39: heavier hitting than the AK-74, and it climbs harder. No rails without a mount.",
         36, 1, 0.10, kAuto | kSemi, 30, 210, 1.9,
         cfg::toRadians(0.90), 1.2, 9.0, 0.0158, 1.45,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 0.99,
         0.80, 0.58, 0.52, 0.40, 0.28},
        {"STEYR AUG", "BULLPUP RIFLE", true, GunStyle::Carbine, Report::Rifle,
         "Bullpup: a long barrel in a short gun. Very accurate, the magazine sits behind the grip.",
         26, 1, 0.088, kAuto | kSemi, 30, 240, 2.0,
         cfg::toRadians(0.55), 1.0, 5.8, 0.0100, 1.6,
         bal::NOISE_RIFLE, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.1, 1.0,
         0.58, 0.68, 0.82, 0.66, 0.35},
        {"MP7A1", "PDW", true, GunStyle::Smg, Report::Smg,
         "4.6 mm PDW: tiny, very fast and flat-shooting, with almost no kick.",
         18, 1, 0.0632, kAuto | kSemi, 30, 240, 1.6,
         cfg::toRadians(0.95), 0.5, 3.2, 0.0055, 1.3,
         bal::NOISE_RIFLE - 10, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.9, 1.07,
         0.30, 0.96, 0.62, 0.86, 0.58},
        {"UMP45", "SUBMACHINE GUN", true, GunStyle::Smg, Report::Smg,
         ".45: slow and heavy-hitting for an SMG, and quiet. 25 rounds.",
         24, 1, 0.10, kAuto | kBurst | kSemi, 25, 200, 1.6,
         cfg::toRadians(1.0), 0.5, 4.2, 0.0075, 1.3,
         bal::NOISE_RIFLE - 13, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.95, 1.05,
         0.45, 0.58, 0.60, 0.74, 0.66},
        {"P90", "PDW", true, GunStyle::Smg, Report::Smg,
         "Bullpup PDW with a 50-round magazine on top and a ring sight built in.",
         19, 1, 0.0667, kAuto | kSemi, 50, 300, 2.4,
         cfg::toRadians(0.9), 0.5, 3.4, 0.006, 1.3,
         bal::NOISE_RIFLE - 9, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.0, 1.05,
         0.32, 0.92, 0.64, 0.82, 0.55},
        {"KRISS VECTOR", "SUBMACHINE GUN", true, GunStyle::Smg, Report::Smg,
         ".45 at 1200 rounds a minute with almost no muzzle climb. Empties fast.",
         22, 1, 0.05, kAuto | kBurst | kSemi, 25, 200, 1.5,
         cfg::toRadians(1.05), 0.55, 2.6, 0.005, 1.2,
         bal::NOISE_RIFLE - 13, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.95, 1.06,
         0.42, 1.00, 0.58, 0.92, 0.64},
        {"M110 SASS", "MARKSMAN RIFLE", true, GunStyle::Sniper, Report::Sniper,
         "Semi-auto 7.62 marksman rifle: shot after shot without working a bolt, a lighter scope than the M24.",
         55, 1, 0.25, kSemi, 20, 100, 2.3,
         cfg::toRadians(0.15), 2.4, 10, 0.022, 2.0,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 8.0, 0.95,
         0.61, 0.30, 0.90, 0.45, 0.30},
        {"SVD DRAGUNOV", "MARKSMAN RIFLE", true, GunStyle::Sniper, Report::Sniper,
         "7.62x54R semi-auto with a PSO scope: ten rounds, long reach, a stiff kick.",
         58, 1, 0.30, kSemi, 10, 60, 2.4,
         cfg::toRadians(0.18), 2.6, 11, 0.024, 2.0,
         bal::NOISE_RIFLE + 4, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 7.5, 0.95,
         0.65, 0.24, 0.86, 0.40, 0.28},
        {"MK 14 EBR", "MARKSMAN RIFLE", true, GunStyle::Sniper, Report::Sniper,
         "An M14 in a railed chassis: the quickest of the scoped rifles, 20 rounds, low power scope.",
         53, 1, 0.20, kSemi, 20, 120, 2.2,
         cfg::toRadians(0.20), 2.2, 11, 0.023, 1.9,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 7.0, 0.93,
         0.57, 0.38, 0.84, 0.42, 0.30},
        {"AWM", "SNIPER RIFLE", true, GunStyle::Sniper, Report::Sniper,
         ".338 Lapua bolt action: one shot from very far, five rounds, a slow bolt.",
         120, 1, 1.2, kSemi, 5, 30, 3.0,
         cfg::toRadians(0.04), 3.0, 15, 0.032, 2.4,
         bal::NOISE_RIFLE + 6, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 12.0, 0.92,
         1.00, 0.06, 1.00, 0.24, 0.22},
        {"BARRETT M82", "ANTI-MATERIEL RIFLE", true, GunStyle::Sniper, Report::Sniper,
         ".50 BMG semi-auto: nothing stops it. Huge kick, very loud, heavy to carry.",
         160, 1, 0.5, kSemi, 10, 40, 3.4,
         cfg::toRadians(0.08), 3.2, 22, 0.05, 2.6,
         bal::NOISE_RIFLE + 8, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 11.0, 0.85,
         1.00, 0.16, 0.92, 0.10, 0.05},
        {"BENELLI M1014", "SEMI-AUTO SHOTGUN", true, GunStyle::Shotgun, Report::Shotgun,
         "Semi-auto 12 gauge: as fast as you can pull the trigger, loaded shell by shell.",
         9, 8, 0.30, kSemi, 7, 42, 2.6,
         cfg::toRadians(4.5), 1.4, 13, 0.026, 0.42,
         bal::NOISE_RIFLE + 6, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 0.98,
         0.72, 0.45, 0.22, 0.32, 0.10},
        {"SAIGA-12", "SEMI-AUTO SHOTGUN", true, GunStyle::Shotgun, Report::Shotgun,
         "A 12 gauge on the AK action: eight-shell box magazines, quick to reload. Takes a mount.",
         9, 8, 0.28, kSemi, 8, 40, 2.4,
         cfg::toRadians(4.5), 1.4, 14, 0.028, 0.42,
         bal::NOISE_RIFLE + 6, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.2, 0.97,
         0.72, 0.48, 0.21, 0.28, 0.10},
        {"PKM", "MACHINE GUN", true, GunStyle::Lmg, Report::Rifle,
         "7.62x54R belt-fed: 100 rounds of heavy fire. The heaviest gun to carry.",
         34, 1, 0.092, kAuto, 100, 200, 5.0,
         cfg::toRadians(1.15), 1.5, 9, 0.016, 1.6,
         bal::NOISE_RIFLE + 5, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.4, 0.84,
         0.78, 0.72, 0.46, 0.34, 0.10},
        {"RPK", "LIGHT MACHINE GUN", true, GunStyle::Lmg, Report::Rifle,
         "The AK's machine gun: a long heavy barrel and a 75-round drum. Takes a mount.",
         33, 1, 0.10, kAuto | kSemi, 75, 150, 4.0,
         cfg::toRadians(0.95), 1.3, 8, 0.014, 1.5,
         bal::NOISE_RIFLE + 3, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 3.3, 0.90,
         0.74, 0.62, 0.56, 0.44, 0.20},
        // ---- added secondaries ----
        {"DESERT EAGLE", ".50 AE PISTOL", false, GunStyle::Pistol, Report::Revolver,
         ".50 AE: seven rounds, a brutal kick. Takes a red dot on its rail.",
         56, 1, 0.35, kSemi, 7, 42, 1.8,
         0.0070, 1.1, 16, 0.034, 1.5,
         bal::NOISE_PISTOL + 8, 0, cfg::kPi / 3.0, 1.0,
         0.67, 0.25, 0.58, 0.20, 0.10},
        {"FIVE-SEVEN", "PISTOL", false, GunStyle::Pistol, Report::Pistol,
         "5.7x28: twenty light, fast rounds; barely kicks.",
         28, 1, 0.16, kSemi, 20, 120, 1.5,
         0.0048, 0.9, 6, 0.011, 1.5,
         bal::NOISE_PISTOL - 1, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.8, 1.04,
         0.40, 0.60, 0.69, 0.80, 0.48},
        {"USP45", "PISTOL", false, GunStyle::Pistol, Report::Pistol,
         ".45: hits harder than the M9, quiet with a can, twelve rounds.",
         40, 1, 0.24, kSemi, 12, 72, 1.6,
         0.0052, 1.0, 9, 0.016, 1.5,
         bal::NOISE_PISTOL + 1, bal::NOISE_RIFLE_SUPPRESSED, cfg::kPi / 2.8, 1.02,
         0.55, 0.38, 0.67, 0.62, 0.50},
    };
    return kDefs[id];
}

// How each gun works and where its model lives: what used to be guessed from its class. `action`: how a round is
// chambered after a shot; `stockOptic`: the sight it comes with (0 open sights, 1 red dot, 2 scope); `shellFed`:
// reloaded one round at a time (tube shotguns, revolvers); `folder`: assets/models/guns/<folder>.
enum class Action { SelfLoading, Bolt, Pump };
struct Traits {
    Action action;
    int stockOptic;
    bool shellFed;
    const char* folder;
    int calibre = -1;   // inv::Calibre of its rounds (-1: the usual one for its class)
};
inline const Traits& traits(int id) {
    static const Traits kTraits[WEAPON_COUNT] = {
        {Action::SelfLoading, 1, false, "m4a1"},
        {Action::SelfLoading, 0, false, "ak74"},
        {Action::SelfLoading, 0, false, "mp5a3"},
        {Action::Pump, 0, true, "remington870"},
        {Action::Bolt, 2, false, "m24"},
        {Action::SelfLoading, 0, false, "m249"},
        {Action::SelfLoading, 0, false, "beretta_m9"},
        {Action::SelfLoading, 0, true, "sw686"},
        {Action::SelfLoading, 0, false, "glock18"},
        {Action::SelfLoading, 0, false, "hk416"},
        {Action::SelfLoading, 0, false, "scar_h", 5},     // .308 (inv::C_308)
        {Action::SelfLoading, 1, false, "g36c"},           // no iron sights: comes with a red dot
        {Action::SelfLoading, 0, false, "akm", 6},        // 7.62x39 (inv::C_762X39)
        {Action::SelfLoading, 1, false, "aug"},            // the A3 has no iron sights: comes with a red dot
        {Action::SelfLoading, 0, false, "mp7", 7},        // 4.6x30
        {Action::SelfLoading, 0, false, "ump45", 8},      // .45 ACP
        {Action::SelfLoading, 1, false, "p90", 9},        // 5.7x28; its ring sight
        {Action::SelfLoading, 0, false, "vector", 8},     // .45 ACP
        {Action::SelfLoading, 2, false, "m110", 5},       // .308
        {Action::SelfLoading, 2, false, "svd", 10},       // 7.62x54R
        {Action::SelfLoading, 2, false, "mk14", 5},       // .308
        {Action::Bolt, 2, false, "awm", 11},              // .338 Lapua
        {Action::SelfLoading, 2, false, "m82", 12},       // .50 BMG
        {Action::SelfLoading, 0, true, "m1014"},          // semi-auto, loaded shell by shell
        {Action::SelfLoading, 0, false, "saiga12"},       // box magazines
        {Action::SelfLoading, 0, false, "pkm", 10},       // 7.62x54R
        {Action::SelfLoading, 0, false, "rpk", 6},        // 7.62x39
        {Action::SelfLoading, 0, false, "deagle", 13},    // .50 AE
        {Action::SelfLoading, 0, false, "fiveseven", 9},  // 5.7x28
        {Action::SelfLoading, 0, false, "usp", 8},        // .45 ACP
    };
    return kTraits[id < 0 || id >= WEAPON_COUNT ? 0 : id];
}

// Each family's recoil pattern (#118): for the first ten rounds of a burst, the sideways kick (in units of the gun's
// vertical kick, + to the right) and how hard that round climbs (x the gun's vertical kick). Later rounds repeat the
// last four. A little noise rides on top (bal::RECOIL_NOISE) so it is learnable, not robotic.
struct RecoilPattern {
    double yaw[10];
    double pitch[10];
};
inline const RecoilPattern& recoilPattern(int id) {
    // AK family: climbs hard, kicks right, then swings left.
    static const RecoilPattern kAk{{0.10, 0.35, 0.50, 0.40, 0.10, -0.30, -0.55, -0.45, -0.10, 0.30},
                                   {1.0, 1.1, 1.15, 1.1, 1.0, 1.0, 0.95, 0.95, 1.0, 1.0}};
    // AR family: mostly straight up with a slight drift right.
    static const RecoilPattern kAr{{0.0, 0.05, 0.12, 0.10, 0.05, 0.12, 0.18, 0.10, 0.02, 0.10},
                                   {1.0, 1.05, 1.05, 1.0, 1.0, 0.95, 0.95, 0.95, 0.95, 0.95}};
    // SMGs and machine pistols: small and jittery.
    static const RecoilPattern kSmg{{0.15, -0.20, 0.25, -0.15, 0.20, -0.25, 0.15, -0.20, 0.25, -0.15},
                                    {0.9, 0.9, 0.95, 0.9, 0.9, 0.95, 0.9, 0.9, 0.95, 0.9}};
    // LMGs: a slow climb that wanders left.
    static const RecoilPattern kLmg{{0.0, -0.10, -0.20, -0.25, -0.20, -0.10, 0.0, -0.15, -0.25, -0.15},
                                    {0.8, 0.85, 0.9, 0.9, 0.9, 0.85, 0.85, 0.85, 0.85, 0.85}};
    // Everything else (pistols, shotguns, rifles fired one at a time): up, a touch right.
    static const RecoilPattern kOther{{0.10, 0.15, 0.05, 0.20, 0.10, 0.15, 0.05, 0.20, 0.10, 0.15},
                                      {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0}};
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Ak: return kAk;
        case GunStyle::Carbine: return kAr;
        case GunStyle::Smg: case GunStyle::MachinePistol: return kSmg;
        case GunStyle::Lmg: return kLmg;
        default: return kOther;
    }
}
inline double recoilYawStep(const RecoilPattern& p, int shot) { return p.yaw[shot < 10 ? shot : 6 + (shot - 10) % 4]; }
inline double recoilPitchStep(const RecoilPattern& p, int shot) { return p.pitch[shot < 10 ? shot : 6 + (shot - 10) % 4]; }

// Seconds to raise the sights from the hip, before attachments (WeaponDef::adsSpeed divides it) (#125): light guns come
// up fast, heavy ones slowly.
inline double adsTime(int id) {
    switch (id) {
        case M82: return 0.50;
        case M110: case SVD: case MK14: case SCAR_H: return 0.32;
        default: break;
    }
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Pistol: return 0.15;
        case GunStyle::Revolver: return 0.17;
        case GunStyle::MachinePistol: return 0.18;
        case GunStyle::Smg: return 0.21;
        case GunStyle::Carbine: return 0.25;
        case GunStyle::Ak: return 0.27;
        case GunStyle::Shotgun: return 0.28;
        case GunStyle::Lmg: return 0.40;
        case GunStyle::Sniper: return 0.42;
    }
    return 0.25;
}

// Seconds from the end of a sprint until the gun can fire or aim (#132): the gun comes up out of the run.
inline double sprintToFire(int id) {
    switch (id) {
        case M82: return 0.40;
        case M110: case SVD: case MK14: case SCAR_H: return 0.28;
        default: break;
    }
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Pistol: return 0.12;
        case GunStyle::Revolver: return 0.13;
        case GunStyle::MachinePistol: return 0.14;
        case GunStyle::Smg: return 0.16;
        case GunStyle::Carbine: return 0.20;
        case GunStyle::Ak: return 0.22;
        case GunStyle::Shotgun: return 0.22;
        case GunStyle::Lmg: return 0.32;
        case GunStyle::Sniper: return 0.35;
    }
    return 0.2;
}

// Seconds to swap to this gun and bring it up (the old one lowered, this one drawn) before it can fire or aim (#130).
inline double drawTime(int id) {
    switch (id) {
        case M82: return 0.85;
        default: break;
    }
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Pistol: return 0.35;
        case GunStyle::Revolver: return 0.38;
        case GunStyle::MachinePistol: return 0.4;
        case GunStyle::Smg: return 0.45;
        case GunStyle::Carbine: return 0.55;
        case GunStyle::Ak: return 0.58;
        case GunStyle::Shotgun: return 0.6;
        case GunStyle::Lmg: return 0.8;
        case GunStyle::Sniper: return 0.7;
    }
    return 0.55;
}

// The held gun's kick (#854) is a damped spring back to rest, its own for each class: `rate` in rad/s (higher returns
// sooner), `damping` as a ratio under 1. A heavy gun comes back slowly, so a burst piles up higher.
struct RecoilSpring {
    double rate, damping;
    // Exact for any dt. `x` is the kick (never below rest), `v` its speed.
    void step(double& x, double& v, double dt) const {
        const double a = damping * rate, wd = rate * std::sqrt(1.0 - damping * damping);
        const double e = std::exp(-a * dt), c = e * std::cos(wd * dt), s = e * std::sin(wd * dt) / wd;
        const double x0 = x, v0 = v;
        x = c * x0 + s * (v0 + a * x0);
        v = c * v0 - s * (rate * rate * x0 + a * v0);
        if (x <= 0) {
            x = v = 0;
        }
    }
};
inline RecoilSpring recoilSpring(int id) {
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Pistol: return {18, 0.65};
        case GunStyle::Revolver: return {12, 0.75};
        case GunStyle::MachinePistol: return {24, 0.70};
        case GunStyle::Smg: return {22, 0.85};
        case GunStyle::Carbine: return {14, 0.80};
        case GunStyle::Ak: return {12, 0.75};
        case GunStyle::Shotgun: return {10, 0.80};
        case GunStyle::Lmg: return {11, 0.65};
        case GunStyle::Sniper: return {8, 0.90};
    }
    return {14, 0.80};
}

// How much each round widens the next one's cone, as a share of the gun's spread (#853: handguns lose it faster).
inline double bloomPerShot(int id) {
    switch (def(id < 0 || id >= WEAPON_COUNT ? 0 : id).style) {
        case GunStyle::Pistol: return bal::BLOOM_PER_SHOT_PISTOL;
        case GunStyle::Revolver: return bal::BLOOM_PER_SHOT_REVOLVER;
        default: return bal::BLOOM_PER_SHOT;
    }
}

// ---- utilities ----

enum UtilType { UTIL_FRAG = 0, UTIL_FLASH, UTIL_DECOY, UTIL_SMOKE, UTIL_BREACH, UTIL_COUNT };

struct UtilDef {
    const char* name;
    const char* blurb;
    int count;
    double fuse;
};

inline const UtilDef& utilDef(int t) {
    static const UtilDef kUtils[UTIL_COUNT] = {
        {"FRAG GRENADE", "Lethal blast. Loud, and the explosion gives your position away.", 2, bal::GRENADE_FUSE},
        {"FLASHBANG", "Blinds and deafens everyone who sees it go off, you included.", 3, 1.6},
        {"DECOY", "Lands and makes noise for several seconds. Pulls enemies to it.", 2, 0.8},
        {"SMOKE GRENADE", "15 seconds of thick smoke. Nobody sees through it, you included.", 2, 1.4},
        {"BREACH CHARGE", "Slap it on a door. It blows the door in and stuns anyone behind.", 1, bal::BREACH_FUSE},
    };
    return kUtils[t];
}

// ---- melee ----

enum MeleeId { KNIFE = 0, MACHETE, CROWBAR, TOMAHAWK, MELEE_COUNT };

struct MeleeDef {
    const char* name;
    const char* blurb;
    double damage;
    // World units (43 units = 1 m) from the player's centre to the victim's edge (GameCombat: d > reach + radius
    // misses). Deliberately longer than an arm and blade (108 is about 2.5 m): it stands for the lunge and step of a
    // swing, so a melee attack connects at the distance it looks like it should on screen, where depth is hard to
    // judge (#758).
    double reach;
    double time;      // seconds for the whole swing
    double noiseDb;
};

inline const MeleeDef& melee(int id) {
    static const MeleeDef kMelee[MELEE_COUNT] = {
        {"COMBAT KNIFE", "Fast and nearly silent. Kills the unwary, or from behind.",
         45, 108, 0.42, 40},
        {"MACHETE", "Heavy chop, longer reach; a bit louder. One hit drops a rifleman.", 70, 132, 0.72, 48},
        {"CROWBAR", "Slow and it clangs. Two hits on an alert man who faces you.", 50, 122, 0.85, 70},
        {"TOMAHAWK", "Quick, hard hit with decent reach. Breaks crates in one swing.", 58, 116, 0.55, 45},
    };
    return kMelee[id];
}

// What the player takes into a mission.
struct Loadout {
    int primary = M4;
    int secondary = M9;
    // How many of each utility you take (bal::MAX_UTILS each). The first three are on your belt, equipped; every one
    // beyond those is carried in the backpack and takes a slot (core/Pack.h).
    int utils[UTIL_COUNT] = {2, 1, 0, 0, 0};
    int melee = KNIFE;
    int medkits = 2;                        // brought with you: K uses one
    // Backpack and what goes in it (see core/Pack.h). Spare magazines come full; ammo boxes hold loose
    // rounds that must be loaded into empty magazines by hand. Index 0 primary, 1 secondary.
    int backpack = 1;                       // 0 none (pockets), 1 small, 2 large
    int mags[2] = {4, 2};                   // spare full magazines
    int boxes[2] = {0, 0};                  // ammo boxes
};

// A pump shotgun is loaded one shell at a time through the port, so a reload takes longer the emptier
// the tube is. The phases scale with the gun's reload time (2.5 s stock): lift, one slot per shell,
// a rack when the gun was empty (nothing chambered), then the gun comes back up.
struct ShellPlan {
    double start, each, rack, end;   // seconds
    int shells;                      // shells to load
    bool racks;                      // the gun was empty: rack once the shells are in
    double total() const { return start + each * shells + (racks ? rack : 0) + end; }
    double shellsDone() const { return start + each * shells; }   // when the last shell is in
};
// A revolver is the same shape of reload: swing the cylinder out and punch out the spent cases (`start`), a round into
// each empty chamber (`each`), swing it shut and bring the gun up (`end`). It never racks. A full reload (six rounds)
// takes the gun's reload time; topping up two is much quicker. `start` is opening then ejecting: openShare of it opens.
inline constexpr double kRevolverOpenShare = 0.46;
inline ShellPlan revolverPlan(double reloadTime, int inGun, int magSize, int spare) {
    ShellPlan p;
    p.start = reloadTime * 0.25;
    p.each = reloadTime * 0.615 / std::max(1, magSize);
    p.rack = 0;
    p.end = reloadTime * 0.135;
    p.shells = std::max(0, std::min(magSize - inGun, spare));
    p.racks = false;
    return p;
}
inline ShellPlan shellPlan(double reloadTime, int inGun, int magSize, int spare) {
    ShellPlan p;
    p.start = reloadTime * 0.16;
    p.each = reloadTime * 0.20;
    p.rack = reloadTime * 0.20;
    p.end = reloadTime * 0.12;
    p.shells = std::max(0, std::min(magSize - inGun, spare));
    p.racks = inGun <= 0;
    return p;
}

} // namespace loadout
