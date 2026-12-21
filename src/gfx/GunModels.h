#pragma once

#include <string>

#include "core/Attachments.h"
#include "core/Rgba.h"
#include "gfx/Model3D.h"

namespace m3 {
struct RasterOut;
}

// 3D first-person models of every weapon, built from boxes and cylinders.
// Model space: origin on the bore axis near the middle of the receiver,
// +z toward the muzzle, +y up, +x to the shooter's right. Units: metres.

namespace gunmodel {

// Charging handle / slide / pump rack at the end of a reload (reload progress 0..1 -> 0 rest .. 1 fully back).
double reloadRack(double t);

struct Params {
    int weapon = 0;               // loadout::WeaponId
    bool suppressor = false;      // a can is on (or being fitted)
    double canOff = 0;            // 0 seated on the barrel .. 1 well in front of it
    double canSpin = 0;           // twist while fitting (radians)
    double slide = 0;             // slide / bolt kicked back (cm)
    double pump = 0;              // shotgun forend pulled back (cm)
    double supportBlend = 0;      // 0 support hand on the handguard .. 1 on the suppressor can
    bool supportBehind = false;   // aimed: the support hand is drawn under the gun, not over it
    double reload = -1;           // reload progress 0..1 (-1: not reloading): old magazine out, new one in
    // Shotgun shell loading, as fractions of the reload: the hand reaches the port by shellFrom, works
    // `shells` shells between shellFrom and shellTo, then is back on the forend shellBack later.
    int shells = 3;
    double shellFrom = 0.1, shellTo = 0.9, shellBack = 0.1;
    bool firingHand = true;       // false while that hand is throwing a grenade
    double hammer = 0;            // revolver hammer drawn back 0..1
    double cylinderTurn = 0;      // revolver: how far the cylinder has turned (radians; a chamber is 60 degrees)
    double triggerPull = 0;       // 0 forward .. 1 squeezed back (a shot)
    double boltLift = 0;          // bolt action: handle turned up 0..1 (it unlocks before it can come back)
    double boltBack = 0;          // bolt action: bolt drawn back (cm)
    int liveRounds = 0;           // revolver reload: live rounds kept in the cylinder (the rest are spent cases)
    // The ammo check (T): rounds left and the capacity (-1: not checking). With `reload` held near 0.3 the magazine
    // is part way out; its witness holes show brass down to where the rounds end, the top round sits at the lips (or
    // the bare follower); a revolver's cylinder swings open on its live rounds and spent cases, nothing ejected.
    int checkRounds = -1;
    int checkCap = 0;
    attach::Fit fit;              // attachments (ones that do not fit this gun are ignored)
    bool magnifierIn = false;     // a fitted magnifier is flipped in behind the sight (else swung aside)
    bool magnifierView = false;   // aimed through the flipped-in magnifier: its tube is left out of the picture
    bool aimed = false;           // aimed down the sights with an optic fitted: the gun's own iron sights are out of its sight line
    bool aimedScope = false;      // aimed through a scope: its tube is left out so you look through the ocular, and a reticle sits in it
    bool fileAttachments = true;  // draw attachments from assets/models/attachments where a file is there
    bool fileModels = true;       // draw the gun from assets/models/guns where it has files (false: the built-in model)
    RGBA glove{52, 54, 60};
    RGBA sleeve{70, 82, 64};
};

struct Result {
    m3::Model model;
    m3::V3 muzzle;      // tip of the barrel / can
    double barrelZ = 0; // where the bare barrel ends (a long gun: a muzzle device starts there), metres along the bore
    m3::V3 sight;       // where the eye lines up when aiming
    m3::V3 railSpot[4];  // where the rails are, for clicking: top, right, left, underneath
    m3::V3 muzzleSpot;  // where the muzzle device is clicked (gunsmith)
    m3::V3 magSpot;     // where the magazine is clicked (gunsmith)
    m3::V3 opticMid;    // the middle of a fitted optic (a handle for dragging it along the rail)
    m3::V3 gripMid;     // the middle of a fitted foregrip (a handle for dragging it along the handguard)
    m3::V3 magnifierMid;   // the middle of a fitted magnifier (a handle for dragging it); zero when none
    m3::V3 laserLens;   // the front of a fitted laser module (the beam starts here); zero when none
    m3::V3 lightLens;   // the front of a fitted flashlight (a handle for dragging it); zero when none
    m3::V3 eject;       // ejection port
    m3::V3 supportHand;   // the middle of the support palm
    bool held = false;    // mid-reload: something is off its seat in the gun or in the support hand (a magazine,
    m3::V3 heldLo, heldHi;   // a shell, a revolver round), and its bounds
    double sightHeight = 0.06;   // metres above the bore the sight picture sits
    double adsDepth = 0.30;      // how far from the eye the gun sits when aimed
};

Result build(const Params& p);
// Does this gun come from model files in assets/models/guns/<gun>/ (read once per run)? Set FPS_MODELS=off to use the
// built-in models, or FPS_MODELS=<dir> to use <dir>/<gun>/ when that folder exists.
bool hasModelFiles(int weapon);
// Reads every gun's model files on a background thread, so the first draw of a gun does not wait for them.
void preload();

// Palm centred at the origin for the utility overlay.
m3::Model buildThrowHand(RGBA glove, RGBA sleeve);

// A melee weapon in the hand: origin at the grip, +z toward the tip. Glove and sleeve are layer 1.
m3::Model buildMelee(int meleeKind, RGBA glove, RGBA sleeve);
// Melee weapons and grenades from model files: assets/models/melee/<knife|machete|crowbar|tomahawk>/ and
// assets/models/grenades/<frag|flashbang|decoy>/ (the first .glb or .gltf in the folder; nullptr when there is none,
// and the built-in model or sprite is drawn). Melee files are made in the built-in knife's frame (metres, +Z along
// the blade, +Y the spine side, grip middle near z = -0.04); grenades centred on the origin, +Y up. Read once.
// FPS_MODELS=off turns them off; FPS_MODELS=<dir> reads <dir>/melee/<kind>/ and <dir>/grenades/<kind>/ where those
// folders exist.
const m3::Model* meleeModel(int meleeKind);
const m3::Model* grenadeModel(int utilKind);
// Resolves an existing override folder or the bundled path for melee, grenades and attachments.
std::string onePieceDir(const char* sub, const char* name);
std::string meleeModelDir(int meleeKind);    // the folder meleeModel reads
std::string grenadeModelDir(int utilKind);   // the folder grenadeModel reads
double grenadeRadius(int utilKind);   // the grenade model's largest distance from its centre, metres

// A grenade in the world (thrown, or dropped from the pack), not a menu picture: its camera depth, the scene's depth
// buffer (screen-sized, camera depths; null for none) so the parts behind nearer scenery are hidden, and how far it
// fades into the fog (0..1) toward the fog's colour, like a soldier standing there.
struct GrenadeInWorld {
    const float* sceneDepth = nullptr;
    double depth = 0;
    double haze = 0;
    RGBA fog;
    bool hasLight = false;   // light: the scene's light where it lies (else a plain light at `lit`)
    m3::Light light;
};
// The grenade's model rasterised centred at (cx, cy), about r pixels in radius, into out (screen w x h): turned by
// roll and lit by lit (as drawGrenadeSprite draws it). False when there is no model file or nothing shows.
bool rasterGrenade(int utilKind, double cx, double cy, double r, double roll, double lit, int screenW, int screenH,
                   const GrenadeInWorld* world, m3::RasterOut& out, m3::V3* lightScreen = nullptr);

// Where the gun sits in the view (metres) and how it is turned, hip and aimed.
struct Pose {
    m3::V3 pos;      // gun origin in view space
    double yaw = 0;  // turns the muzzle toward +x
    double pitch = 0;   // positive drops the muzzle, negative raises it
};
Pose hipPose(int weapon);
// How far a reload brings the gun round (dip 0 normal .. 1 fully turned): toward the middle of the screen, muzzle up
// and canted so the magazine well (or loading port) faces you and the new rounds can be seen going in.
struct ReloadTilt {
    m3::V3 move;
    double pitch = 0, yaw = 0, roll = 0;
    m3::V3 pivot;   // the turn is about this model point (the butt, at the shoulder), not the receiver
};
// Applies a tilt to a gun placed by rotation r and translation t (r = rotZ(roll) * rotY(yaw) * rotX(pitch) order).
m3::Xform tiltedPose(double pitch, double yaw, double roll, m3::V3 pos, const ReloadTilt& tilt);
ReloadTilt reloadTilt(int weapon, double dip);
// The turn of the gun for the H inspection at progress t (0..1): brought up and in, shown left side then right, put back.
ReloadTilt inspectTilt(int weapon, double t);
// The dip for a magazine reload at progress t (0..1): turned in over the first quarter, out over the last.
double magReloadDip(double t);
Pose adsPose(int weapon, const Result& gun);

// Tests: the magazine kind the model uses for this gun (5: a tube loaded shell by shell).
int specMagKind(int weapon);
// Does the ammo check (Params::checkRounds) show anything on this gun as fitted? Not on a belt-fed box, a
// shotgun's tube, a drum, or a model whose magazine is internal or could not be measured.
bool magCheckShows(const Params& p);

} // namespace gunmodel
