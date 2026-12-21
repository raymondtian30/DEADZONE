#pragma once

#include "core/Flashlight.h"
#include "game/PoseMotion.h"

#include <chrono>
#include <limits>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ai/NavGrid.h"
#include "ai/SoundModel.h"
#include "audio/Audio.h"
#include "core/ShotSpace.h"
#include "core/AmbientBeds.h"
#include "core/Balance.h"
#include "core/CameraFeel.h"
#include "core/Config.h"
#include "core/MagWords.h"
#include "core/Environment.h"
#include "core/NvgBattery.h"
#include "core/Flinch.h"
#include "core/LandDip.h"
#include "core/Injury.h"
#include "core/InputState.h"
#include "core/Inventory.h"
#include "core/MathUtil.h"
#include "core/Profile.h"
#include "core/Settings.h"
#include "core/Smoke.h"
#include "core/VoiceLimiter.h"
#include "core/Random.h"
#include "core/Smoothing.h"
#include "core/Suppression.h"
#include "effects/Brass.h"
#include "effects/Effects.h"
#include "entities/Entities.h"
#include "game/HeliMesh.h"
#include "gfx/HeldGunMesh.h"
#include "game/SoldierTypes.h"
#include "core/Mix.h"
#include "core/Music.h"
#include "core/Difficulty.h"
#include "core/HudFade.h"
#include "game/SoundKinds.h"
#include "gfx/GunModels.h"
#include "gfx/Model3D.h"
#include "gfx/MuzzleFlash.h"
#include "gfx/PixelImage.h"
#include "gfx/World3D.h"
#include "world/Door.h"
#include "world/Geometry.h"
#include "world/MapLayout.h"
#include "world/Windows.h"

class Canvas;

// Start-up options (command line / tests).
struct GameOptions {
    std::string profilePath;  // save file for money / cosmetics ("" = no saving)
    std::string settingsPath; // save file for the settings screen ("" = no saving)
    env::Setting env;         // time of day / weather (-1 = random per map)
    int layout = -1;       // -1 = random map layout each time
    uint64_t seed = 0;     // 0 = random
    bool enemies = true;
    bool traffic = true;      // cars drive the roads of the maps that have them
    bool classicRenderer = false;   // draw the world with the old CPU raycaster instead of the GPU 3D renderer
    bool calledExtraction = true;   // the last section clear, you radio for the extraction helicopter and hold the LZ; off: just walk to the point (tests)
    bool reinforcements = true;     // a raid calls in the reinforcement helicopter (GameHeli.cpp)
    bool freeRoam = false;          // the standard maps as an open sandbox: no objective, no extraction (--free-roam; tests)
    bool locks = false;             // rank locks (core/Progression.h): on for real play; off for tests, screenshots, --unlock-all
    bool profileReadOnly = false;   // --unlock-all: the profile is read but never written (nothing bought there is kept)
    bool hints = false;             // first-run tips (core/Hints.h, #94): on for real play; off for tests and screenshots
};

// Enemy voice lines (Kenney voiceover pack); each also has a radio version.
enum class Voice : int {
    TargetEngaged,
    CallForBackup,
    CoverMe,
    GoGoGo,
    Hold,
    LookOut,
    Reloading,
    SuppressingFire,
    WatchMyBack,
    GetDown,
    Medic,
    TargetDown,
    Count,
};

struct RayHit {
    double dist;
    int idx;   // wall index, or -1
    int door;  // door index, or -1
    double hx, hy;
    double carExit = -1;  // exit distance for a bullet through a parked car
};

// One frame of a round's flight, swept through the world: the stretches it
// flew freely, the walls it went through, and whether a wall finally stopped it.
struct BulletLeg {
    double x0, y0, x1, y1;
};
struct BulletPath {
    std::vector<BulletLeg> legs;
    struct Hole {
        double x, y;
        double h01;            // the round's height there
        int wall = -1;         // the wall or prop it is on (-1: a door, no hole)
    };
    std::vector<Hole> holes;   // entry and exit point of every wall it punched through (one pair for overlapping pieces)
    struct Glass {
        int key;               // window pane it shattered
        double x, y;
    };
    std::vector<Glass> glass;
    struct Struck {
        int wall;              // a destructible prop it hit (before the hit slowed it)
        double damage, x, y;
        double h01 = 0.52;     // the round's height there
    };
    std::vector<Struck> struck;
    struct DoorHit {
        int door;
        double units, x, y;
    };
    std::vector<DoorHit> doorHits;   // closed doors the round struck
    std::vector<int> lamps;    // street lamps it hit near the head: light indices
    bool stopped = false;      // ended inside a wall (the bullet's x, y is that point)
    int stopWall = -1;         // ...that wall or prop (-1: a door, or a wall on the floor below: no hole)
};

// Low cover a render ray passes over before its full-height hit.
struct LowHits {
    // A ray down a flight of steps crosses a tread per step plus the two stringers, so this has to be
    // deeper than the two or three pieces of cover a ray used to cross. A hill is ten rings, and a ray can cross two.
    static constexpr int kMax = 24;
    struct Hit {
        double t0, t1;  // entry / exit distance along the ray
        int idx;
    };
    int n = 0;
    Hit h[kMax];
};

class Game;
SoldierLook lookFromProfile(const Profile& p);
SoldierLook lookForEnemy(const Enemy& enemy);
void flashSoldier(SoldierLook& look);
// View-space camera for the gun in hand: a fixed 75 degree lens (GameViewmodel.cpp).
m3::Camera viewmodelCamera();

// Frag grenade sprite (M67 style): shaded sphere with fragmentation grid,
// fuze, spoon lever and pin ring. roll spins the grid; blink > 0 lights the
// fuze when the fuse is nearly out.
// lit: how bright the spot is (1 in daylight, less in the dark), as a soldier standing there is lit.
// world: in the world (not a menu), what hides it and how far it fades into the fog (gfx/GunModels.h).
void drawGrenadeSprite(Canvas& g, double cx, double cy, double r, double roll, double blink, int kind = 0, double lit = 1.0,
                       const gunmodel::GrenadeInWorld* world = nullptr);

// The soldier as a 3D figure, one unit tall with the feet at the origin, facing +z (x to his right, y up):
// jointed legs and arms (the hands stay on the rifle), plate carrier with pouches, helmet, face gear, pack, and
// camouflage on the clothes. Colours are unlit; the rasteriser lights them.
// `detail`: 0 far (plain), 1 middle distance, 2 close up (six times the sides on every round part, bevelled edges,
// fingers, laces, straps). soldierDetailFor picks it from the figure's height on screen in pixels.
m3::Model buildSoldierModel(const SoldierPose& pose, const SoldierLook& look, int detail);
// One limb of that figure on its own (a leg, or with arm set an arm): the closed lofted mesh from root through the
// knee or elbow to the end, bending toward bendHint when straight. For tests.
m3::Model buildSoldierLimb(bool arm, m3::V3 root, m3::V3 joint, m3::V3 end, m3::V3 bendHint, int detail);
// The small moving weapon attachment for a GPU-skinned soldier (same rifle styles as the procedural figure).
m3::Model buildSoldierWeapon(const SoldierPose& pose, int detail);
// The same weapon model without the rifle cache (the rifle is memoised per muzzle/detail/kind), the number of rifles
// built so far on this thread, and a way to empty the cache. For tests.
m3::Model buildSoldierWeaponUncached(const SoldierPose& pose, int detail);
int soldierRifleBuilds();
void clearSoldierRifleCache();
// A key for everything in a SoldierLook (colours, helmet style, night vision, face gear, pack, side): the Character
// tab caches its preview figure by it, so any change to the look builds a new one.
uint64_t soldierLookKey(const SoldierLook& look);
// Optional MPFB CC0 face mesh used at middle and close detail; fall back to procedural heads if unavailable.
void setSoldierModelDir(const std::string& assetsDir);
// Close-up detail (some 30k polygons) only once a figure stands about half the screen tall: below that its extra
// parts are a pixel or two across and cost ten times the frame time of the mid level.
inline int soldierDetailFor(double heightPx) { return heightPx > 380 ? 2 : heightPx > 60 ? 1 : 0; }
// A body lying where its physics skeleton lies: `j` holds rag::POINT_COUNT joints in model space (one unit is the
// soldier's height, y up, the feet's floor at y = 0). `weapon` as SoldierPose::weapon.
m3::Model buildSoldierRagdollModel(const m3::V3* j, const SoldierLook& look, int detail, int weapon);
// Its dropped rifle alone, in the same model space (C04: the OGRE body is skinned; its rifle is a dynamic mesh).
m3::Model buildRagdollRifle(const m3::V3* j, int detail, int weapon);
m3::Model buildSurrenderRifle(int detail, int weapon);
// A skeleton's world points in the model space of a soldier drawn at (ox, oy) facing 0 (world +x is model +z, world
// +y is model +x), `tall` world units to one model unit.
void ragdollToModel(const rag::Ragdoll& r, double ox, double oy, double tall, m3::V3* out);
// How a soldier moving at this many units a second steps: 0 walking .. 1 running, and the gait phase covered per
// second at that speed and gait (matched to the model's stride, so planted feet keep their place).
double runBlend(double speed);
double gaitRate(double speed, double run);

// 3D projection of a point at a fractional wall height.
struct Projection {
    int horizon;
    int feetY;
    int wallH;
    int y;
};

// An enemy on the stairs, between floors: chasing the player, or going to see about a noise.
struct Transit {
    Enemy enemy;
    int toLevel = 0;
    double t = 0;          // seconds until it arrives
    Vec2 arrive;
    Vec2 lookAt;           // what it heard, or where the player went
    bool chase = false;
    int fromLevel = -1;    // the floor he left (#31: drawn and shot on its flight as he walks off it)
    double total = 0;      // the whole walk, seconds (t counts down from it)
};

// The whole game: world, simulation and the raycasting renderer. The
// implementation is split by concern across Game*.cpp, mirroring the old
// Java class chain (GameBase -> GameFx -> GameWorld -> GameActors ->
// GameCombat -> GameScene -> GameActorRender -> GameGunRender -> GameHud).
class Game {
public:
    Game(Audio& audio, const std::string& assetsDir, const GameOptions& options = {});

    // ---- per-frame driver ----
    void setInput(const InputState& in);
    void addMouseLook(double dx, double dy);
    // Third person: dragging swings the camera round the soldier. It stays where you leave it with empty hands,
    // and eases back behind you slowly when a gun is in hand.
    void addOrbit(double dx, double dy);
    void setOrbit(double yaw) { orbitYaw = yaw; }
    bool orbitAllowed() const { return thirdPerson; }
    bool unarmed() const { return player.holstered; }
    // Crouched with the gun away and the blade ready: no footstep noise at all, and far harder to pick out. Only an
    // enemy who actually sees you can find you.
    bool bladeSneak() const { return player.crouched && player.holstered && player.health > 0; }
    void updateGame(double dt);
    // One rendered frame of `frameTime` real seconds. The front ends call this, never updateGame directly.
    // A frame longer than bal::MAX_SIM_STEP runs in equal sub-steps, so a low frame rate keeps real time instead of
    // running in slow motion (#198); past bal::MAX_FRAME_TIME a stall is dropped rather than caught up.
    void advance(double frameTime);
    // Inside advance: which sub-step is running, and the whole frame's time. Work done once per rendered frame
    // (profile write, smoothing governor, path budget, the held orbit) keys off these; a direct updateGame call
    // (tests) is a whole frame of its own.
    int subStep_ = 0;
    bool lastSubStep_ = true;
    double frameTime_ = -1;     // < 0: not inside advance
    bool freshLevel_ = false;   // set on level load and cleared by the first advance
    bool levelPlayed_ = false;  // the level in hand has run a frame of play since it was built
    void render(Canvas& g);
    void drawHUD(Canvas& g, bool sharedDepth = false);
    // For a renderer that draws the world itself (the Metal build): sends the level mesh, with the floors in view,
    // to sink when it changed since the last send, as the legacy GPU path does each frame. True if it sent one.
    bool syncStaticMesh(w3d::WorldMeshSink& sink);
    // Doors, cars and bullet holes, rebuilt and sent every frame (soldiers' rifles are not included).
    void syncDynamicMesh(w3d::WorldMeshSink& sink);
    // Floor paint and zones (W06): this floor's grid with the other floor drawn with it stacked below; sent to sink
    // only when the paint, the zones or the lamps changed since the last send.
    void syncFloorGrids(w3d::WorldMeshSink& sink);
    void worldView(w3d::View& v) const {
        fillWorldView(v);
        const Vec2 shift = shakeOffset();
        v.cx += shift.x;
        v.cy += shift.y;
    }   // the camera and light the world is drawn with
    // C06a: what the GPU first-person pass draws this frame (the gun or the melee weapon in hand), as drawHeldItems
    // would show it: the mesh (rebuilt only when the build changes, C06c), its pose, the viewmodel lens and light,
    // and the aimed muzzle flash (behind the gun, so drawn with it). False when nothing is in hand or in view.
    struct HeldItem {
        const heldgun::Mesh* mesh = nullptr;
        m3::Xform xf;
        m3::Camera lens;
        heldgun::Light light;
        std::vector<heldgun::Vert> extraGlass;
    };
    bool heldItem(HeldItem& out) const;
    // The light the player stands in (#210): sun colour and shadow, nearby lamps, flashlight and the sky or room
    // ambient, as the key direction in the viewmodel's view space. Colours carry the level (brightness stays 1).
    heldgun::Light heldLight(m3::V3 sample = {0, 0, 0.4}) const;
    heldgun::Light sceneLight(double x, double y, double flash, bool muzzleOn) const;
    // One brightness (0.25..1.1) for a flat item held in view, such as a grenade in the throwing hand: the held
    // light's ambient and key averaged, so it is dark at night and in a dead room, and lifted by the flashlight.
    double heldItemLit() const;
    static m3::Light heldLightM3(const heldgun::Light& h) {
        m3::Light l;
        l.dir = h.dir;
        l.ambient = h.ambient;
        l.brightness = h.brightness;
        for (int i = 0; i < 3; i++) {
            l.key[i] = h.key[i];
            l.ambCol[i] = h.ambCol[i];
        }
        return l;
    }
    int smokeVeilAlpha() const;   // the smoke veil over the view (0 none): drawn under the held item on OGRE
    void renderWorld(Canvas& g);
    // Tools without a window (tools/lensview.cpp): the world drawn by the CPU raycaster (needs
    // GameOptions::classicRenderer), RGBA8 WIDTH x HEIGHT. No sprites, gun or HUD.
    void renderWorldCpu(std::vector<uint32_t>& rgbaOut);
    // Points the view (radians; 1e9 leaves that one as it is). For tools.
    void setViewForTools(double yaw, double pitch) {
        if (yaw < 1e8) player.angle = yaw;
        if (pitch < 1e8) player.pitch = pitch;
    }
    void drawHeldItems(Canvas& g);   // gun, blade or medkit in hand: part of the view, seen through the lens
    lens::Params lensParams() const;
    // You were hurt for dmg; bearing is the world direction toward what hurt you (directional: a shot, a blast,
    // a car), so the splash lands on that side of the lens. A fall is not directional.
    void playerHurt(double dmg, double bearing, bool directional);
    void updateInjury(double dt);   // drops, pulse, sweat, breathing and the heartbeat
    void drawInjuryFallback(Canvas& g, const lens::Params& p) const;   // without the lens shader (GameOverlays.cpp)
    double landStepVol_ = 0;  // volume scale of your last landing footstep (tests read it)
    double eyeStepOffset_ = 0;  // visual lag while crossing a low ledge, in wall heights
    bool mantleWindow = false;
    double mantleT = -1, mantleDur = 0;   // climbing onto a ledge (-1: not), and how long it takes (#147)
    struct { double x, y, z; } mantleFrom{}, mantleTo{};
    double landSlowT_ = 0;      // seconds of landing slowdown left (bal::LAND_SLOW_*)
    double landSlowLen_ = 0;    // its full length, for the fade back to full pace
    double jumpCooldownT_ = 0;  // seconds after a landing before you can jump again
    landdip::Dip landDip_;    // the eye dropped by a landing, easing back up (core/LandDip.h)
    flinch::Punch flinch_;    // the view knocked off by a hit, springing back (core/Flinch.h)
    double painVoiceCooldown = 0;
    double sinceHurt = 1e9;   // seconds since the last hit (the breathing and heart settle into the background)

    // ---- spawning soldiers ----
    // One soldier of the given type at `pos` on the floor in play, ready to act: type stats applied, a patrol
    // (rifleman) or a post facing the longest view (machine gunner, sniper). `stage` -2 works the section out from
    // the spot. Returned reference is valid until the enemy list next grows.
    Enemy& spawnEnemy(EnemyType type, Vec2 pos, int stage = -2);
    // A machine-gun nest: a U of sandbag walls (indices into the ground floor's walls) open at the back, the gun
    // on the front wall, and the spot the gunner stands at.
    struct Nest {
        Vec2 spot;            // where the gunner stands (behind the front wall)
        double facing = 0;    // the way the gun points
        int stage = -1;       // the section of a staged map it is in (-1: none)
        int walls[3] = {-1, -1, -1};   // front, left, right
    };

    // ---- the reinforcement helicopter (GameHeli.cpp) ----
    // Called in once per stage (once per round on an open map) when it goes from stealth to a raid: after a short
    // delay it flies in over the map, hovers over open ground near the player and its soldiers fast-rope down one at a
    // time (spawnEnemy at the foot of the rope). It can be shot down; anyone still aboard then dies with it.
    struct Heli {
        enum class Phase : uint8_t { None, Waiting, Inbound, Hover, Leaving, Falling, Wreck, Gone };
        struct Roper {               // a soldier on the way down a rope
            EnemyType type = EnemyType::Rifleman;
            int side = 1;            // +1 the left door, -1 the right
            double t = 0;            // seconds on the rope
            Vec2 top, ground;        // where the rope hangs from (map) and where he lands
            double topZ = 0;         // height of the rope's top
            double dur = 1.3;        // seconds the descent takes (short from a heli on the ground)
            double health = 0;       // set from his type when he takes the rope; rounds and blasts hurt him on the way down
        };
        Phase phase = Phase::None;
        double t = 0;                // seconds in this phase (Waiting: left to wait)
        double x = 0, y = 0, z = 0;  // the model's origin: under the mast, at the height of its wheels
        double vx = 0, vy = 0, vz = 0;
        double heading = 0;          // where the nose points
        double health = 0;
        Vec2 hover;                  // where it hovers (or, when landing, sets down) to unload
        bool friendly = false;       // the called extraction helicopter: not a target, never reinforces (see callExtraction)
        bool landing = false;        // it sets down on a helipad and the soldiers step out
        bool landed() const { return landing && z <= 8; }
        int cargo = 0;               // soldiers still aboard
        int spotTries = 0;           // failed looks for an open hover spot while Waiting
        int stage = -1;              // the stage it reinforces (-1: none)
        int dropped = 0;             // soldiers who have reached the ground
        int nextSide = 1;
        double dropT = 0;            // seconds to the next soldier leaving
        double rotor = 0, tailRotor = 0;   // blade angles
        double beatT = 0;            // seconds to the next rotor thump
        double burnT = 0;            // the wreck: seconds of fire left
        std::vector<Roper> ropers;
        bool active() const { return phase == Phase::Waiting || phase == Phase::Inbound || phase == Phase::Hover; }
        bool flying() const { return phase == Phase::Inbound || phase == Phase::Hover || phase == Phase::Leaving; }
        // In use: none may be called in its place (#769: a burning wreck counts, so a new heli no longer makes it vanish
        // mid-fight; once its fire is out the slot is free again).
        bool busy() const {
            return active() || phase == Phase::Leaving || phase == Phase::Falling || (phase == Phase::Wreck && burnT > 0);
        }
    };
    // ---- the called extraction (GameHeli.cpp) ----
    // Once every section is clear, the radio key calls a friendly helicopter: after EXTRACT_DELAY it flies in and
    // sets down on the extraction point (the LZ). Soldiers hear the rotor and come to look. It waits EXTRACT_WAIT
    // seconds on the ground; reach it while it is down and the mission is complete. It cannot be shot down.
    enum class Extract : uint8_t { Idle, Called, Inbound };   // Inbound: the bird is flying, landed or about to leave
    Extract extractState() const { return extract_; }
    double extractIn() const { return extractT_; }   // Called: seconds to go before it comes in
    bool extractionAvailable() const;   // every section clear and the mission still running
    void callExtraction();              // the radio key
    const Heli& heli() const { return heli_; }
    const std::vector<Vec2>& heliPads() const { return heliPads_; }
    // Soldiers aboard (or on a rope) who will join `stage`: they count toward the soldiers left there.
    int heliPending(int stage) const;
    int heliLoad(int stage) const;   // soldiers aboard when called, by difficulty (#867)
    // Calls the heli now for the stage in play (normally a raid does it); the delay is skipped when `now`.
    void callHeli(bool now = false);
    // Damage to the heli (shots, blasts). Past zero it falls, killing everyone aboard. True if it was hit.
    bool damageHeli(double damage);

    // ---- discrete actions (key / button presses) ----
    void pressTrigger();       // left mouse button went down
    void pressSpaceTrigger();  // SPACE went down
    void startReload();
    void toggleHolster();
    void releaseTrigger();     // left mouse button went up: throws a utility held ready
    void selectKey(int slot);  // 1 / 2: take that gun out; the same key again holsters it
    void utilityKey(int dir);  // 4: take out the next utility on the belt, cycling (past the last: put it away); dir -1 goes back
    void equipUtilSlot(int slot);   // the utility on that belt slot in hand
    void cycleWeapon(int dir);      // next (+1) / previous (-1) weapon: guns, melee, belt utilities (#114)
    bool wheelZoomsNow() const {    // the wheel changes a scope's power instead (aiming an LPVO or a variable scope)
        return ads01 > 0.5 && (slotFit[player.weapon][attach::OPTIC] == attach::LPVO || (wdef().scoped && wdef().scopeStyle == 0));
    }
    void equipMeleeKey();      // 3: take out the melee weapon (click swings); again puts it away
    void medkitKey();          // 5: take a medkit out (click uses it; again puts it away)
    void interactKey();        // F: a door in front is handled by the held key
    void shoutKey();           // L: "HANDS UP": a 72 dB shout; soldiers in front of you may give up (morale decides)
    // The kneeling soldier within reach and in front of you (index into enemies), or -1; holding the interact key on him
    // restrains him (bal::ARREST_TIME).
    int arrestTarget() const;
    double arrestProgress() const { return arrestId_ >= 0 ? arrestT_ / bal::ARREST_TIME : 0.0; }
    void toggleFlashlight();
    void useMedkit();          // click with a medkit in hand
    bool medkitWanted();       // a medkit left and health to restore; otherwise says why and returns false
    void updateHeal(double dt);
    void loadMagazines();      // U: thumb loose rounds from ammo boxes into an empty magazine
    void updateLoad(double dt);
    double carryKg() const;    // weight of the pack and everything in it
    inv::Bag backpackBag() const;                // the backpack screen (G) works on a copy of what is carried
    void setBackpackBag(inv::Bag& bag);    // ... and hands the changes back
    void settleMission(bool extracted);   // pay the mission's pot into the profile, once (#103)
    // Money earned this mission, into its pot; nothing once the mission is settled (the debrief total stays what was paid on).
    int earn(int source, int amount) {
        if (mission_.paid >= 0) return 0;
        const int earned = static_cast<int>(std::lround(amount * diff().reward));
        mission_.money[source] += earned;
        return earned;
    }
    int missionPot() const { return mission_.paid >= 0 ? 0 : mission_.moneyTotal(); }   // earned, not yet paid
    bool tryMantle();   // climb onto a ledge or prop ahead instead of jumping (#147)
    void setDifficulty(int level) { difficulty_ = level >= 0 && level < difficulty::LEVEL_COUNT ? level : difficulty::REGULAR; }   // per mission, from the Map tab (#106)
    int garrisonCount(int base) const { return static_cast<int>(std::lround(base * diff().garrison)); }
    bool freeRoamEnabled() const { return options.freeRoam; }
    static const char* standardOperationTitle(int layout);
    int difficultyLevel() const { return difficulty_; }
    // Menu sounds (#115): the pointer coming onto a button, a click, a new tab, a purchase.
    enum class UiSound { Hover, Click, Tab, Buy };
    void uiSound(UiSound s);
    void previewChannel(settings::VolumePreview preview);   // a moved volume slider plays a sample on its channel (audiomix::Channel, #98)
    // The music for the screen on show (#174): the platform layer calls it every frame, paused or not.
    void applyMusic(music::Mode mode);
    int musicLevel() const { return music_.level; }   // music::Level of the mission score
    const difficulty::Scales& diff() const { return difficulty::scales(difficulty_); }
    void jump();               // Space
    void toggleLaser();        // J: laser sight on / off      // 0: put the gun away / take it out
    void meleeKey();           // Z: swing the melee weapon
    void toggleBigMap();
    void regenerateMap();   // pause NEW MAP: a fresh level of the chosen layout (random stays random)
    // Pause RESTART MAP and debrief RETRY: the level in play built again from the same draws, so the same map, sky
    // and garrison (#76).
    void restartMap();
    void cycleFireMode();
    void toggleCamera();
    void kickDoor();
    // ---- profile (money, uniform, helmet, night vision) ----
    Profile& profile() { return profile_; }
    const Profile& profile() const { return profile_; }
    // Writes the profile now. A failed write keeps profileDirty_ set so the next flush retries it, and raises
    // profileSaveFailed_ (the HUD says PROGRESS NOT SAVED) until one gets through. True when it was written, or when
    // there is nothing to write to (no path, or a read-only profile file that must not be written over).
    bool saveProfile() const {
        const bool saved = options.profileReadOnly || options.profilePath.empty()
                || profile_.save(options.profilePath);
        profileDirty_ = !saved;
        profileSaveFailed_ = !saved;
        if (!saved) profileRetryAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        return saved;
    }
    // In play: mark the profile changed; updateGame writes it once at the start of the next frame (a multi-kill
    // used to write the file once per kill, synchronously, in the same frame).
    void requestProfileSave() { profileDirty_ = true; profileRetryAt_ = {}; }
    void flushProfile() {
        // A failed save is tried again every two seconds, not every frame.
        if (profileDirty_ && std::chrono::steady_clock::now() >= profileRetryAt_) {
            saveProfile();
        }
    }
    bool profileDirty() const { return profileDirty_; }
    bool profileSaveFailed() const { return profileSaveFailed_; }
    mutable bool profileDirty_ = false;
    mutable std::chrono::steady_clock::time_point profileRetryAt_{};
    mutable bool profileSaveFailed_ = false;   // the last save did not get through (it is retried)

    // ---- settings (sensitivity, volume, flash colour, ...) ----
    const settings::Settings& settings() const { return settings_; }
    int worldScale() const { return smoothGov_.scale; }   // GPU world samples per pixel each way (2 or 1)
    // Clamps and applies (audio takes effect straight away); saveSettings() persists.
    void setSettings(const settings::Settings& s);
    void saveSettings() const { settings_.save(options.settingsPath); }
    // Where the draggable parts of a previewed gun are on screen (for sliding them along the rails).
    struct PreviewHandles {
        bool hasOptic = false, hasLaser = false, hasGrip = false, hasLight = false, hasMag = false;
        bool laserFar = false, lightFar = false;   // on the side of the gun turned away: the gun hides the part
        Vec2 optic, laser, grip, light, mag;
        // Each part's length on screen, back to front: a press anywhere on the part picks it up, not only on its dot.
        Vec2 opticA, opticB, laserA, laserB, gripA, gripB, lightA, lightB, magA, magB;
        bool hasSpots = false;
        Vec2 spot[6];          // what you can click: top, right, left, underneath rails, then the muzzle and the magazine
        double pxPerCm = 1;    // screen pixels per centimetre along the barrel (side-on)
    };
    // `still` turns the gun side-on and stops it turning, so handles stay put under the mouse.
    // viewYaw / viewPitch (radians, 0 = the default side view) and zoom let the gunsmith turn and magnify the gun;
    // any turn stops the idle sway.
    PreviewHandles drawGunPreview(Canvas& g, double cx, double cy, double length, int weapon, const attach::Fit& fit,
                                  double time, bool still = false, double viewYaw = 0, double viewPitch = 0,
                                  double zoom = 1) const {
        return gunPreview(&g, cx, cy, length, weapon, fit, time, still, viewYaw, viewPitch, zoom);
    }
    // The same handles without drawing anything (tests drive the gunsmith's mouse with them).
    PreviewHandles gunPreviewHandles(double cx, double cy, double length, int weapon, const attach::Fit& fit,
                                     double time, bool still = false, double viewYaw = 0, double viewPitch = 0,
                                     double zoom = 1) const {
        return gunPreview(nullptr, cx, cy, length, weapon, fit, time, still, viewYaw, viewPitch, zoom);
    }
    PreviewHandles gunPreview(Canvas* g, double cx, double cy, double length, int weapon, const attach::Fit& fit,
                              double time, bool still, double viewYaw, double viewPitch, double zoom) const;
    void drawCharacterPreview(Canvas& g, double cx, double feetY, double height, const Profile& p, double yaw) const;
    void toggleNvg();
    // T: the ammo check (realistic UI system 4). The gun comes round, the support hand slides the magazine part way
    // out so its witness holes and top round show, then a glance down at the pouches on the rig. No numbers.
    void checkAmmo();
    magwords::Feed ammoFeed() const;   // what feeds the gun in hand (the ammo check names it)
    // Navigation (realistic UI system 5): K raises the left wrist and its compass; M (REALISTIC HUD) holds up a
    // handheld GPS with the map around you, north up, and the objective on its top line (GameNavigation.cpp).
    void toggleCompass();
    void radioKey() { callExtraction(); }
    void updateNavigation(double dt);
    void drawWristCompass(Canvas& g) const;   // GameNavigationRender.cpp
    void drawGps(Canvas& g) const;   // GameNavigationRender.cpp
    std::string objectiveText() const;   // the line the objective panel / the GPS shows
    std::string insertionObjective() const;
    void drawBanner(Canvas& g) const;
    void drawHint(Canvas& g) const;      // the first-run tip on screen, if any (GameStagesRender.cpp, #94)    // stage cleared / mission complete, in both HUDs (GameStagesRender.cpp)
    bool compassUp = false;
    double compassRaise = 0;   // 0 down .. 1 in front of you
    double gpsRaise = 0;
    double needle = 0, needleVel = 0;   // the compass card's heading, swinging and settling
    double ammoCheckT = -1;   // seconds into the check, -1 none
    int ammoCheckSlot = 0;
    int ammoCheckRounds() const;
    double ammoCheckPull() const;   // 0..1 how far the magazine is out
    double ammoCheckGlance() const;  // 0..1 how far you look down at the rig
    void drawGearCheck(Canvas& g) const;
    void inspectGun();   // H: turn the gun in front of you to look it over (ends on firing, aiming, reloading, a swap or sprint)
    void toggleAim();   // B: aim down the sights / scope until pressed again (or the gun changes, or you sprint)

    // ---- time of day and weather ----
    void setEnvChoice(const env::Setting& s) { envChoice = s; }
    // ---- the main menu's backdrop level (#202) ----
    // A new time of day or weather on the level already built: the sky, rain and fog, and every floor's lights and
    // baked shading, without generating the map again.
    void changeEnvironment(const env::Setting& s);
    // True when PLAY can use the level already built for the backdrop: the same map and sky were asked for, and it has
    // not been played yet.
    bool levelReusable(int layoutChoice, const env::Setting& s) const {
        return !levelPlayed_ && layoutChoice == options.layout && s.time == envChoice.time && s.weather == envChoice.weather;
    }
    // The sky asked for is the one in hand (a random choice counts as the same: clicking RANDOM again does not re-roll).
    const env::Setting& envChoiceNow() const { return envChoice; }
    bool sameEnvironment(const env::Setting& s) const { return s.time == envChoice.time && s.weather == envChoice.weather; }
    // A fresh round on the level already built (spawns, kit, stats): what newLevel does after generating the map.
    // Only for a level that has not been played (levelReusable): it does not reset stages, doors, wall damage or
    // broken panes.
    void startRoundOnThisLevel(const loadout::Loadout& l) {
        setLoadout(l);
        resetRound();
        resetWeatherFx();   // the menu's storm does not carry a flash or a thunder clap into the first seconds
        freshLevel_ = true;
    }
    void resetWeatherFx();
    void drawNvgOverlay(Canvas& g) const;
    void drawScopeReadouts(Canvas& g) const;
    void drawWeather(Canvas& g, bool withFlash = true) const;
    // F02c: the rain drops and splash rings drawWeather paints, as legacy generates them (in view, out of doors), for
    // both renderers. A drop: map position, height (wall heights) and the streak length a frame draws; a ring: map
    // position, radius (world units) and how far through its spread (0..1).
    struct RainDrop {
        double x, y, h, len, light;
    };
    struct RainRing {
        double x, y, radius, phase;
    };
    void rainDrops(std::vector<RainDrop>& out) const;
    void rainRings(std::vector<RainRing>& out) const;
    // Reused every frame by drawWeather and appendRain so the rain allocates nothing per frame (#890).
    mutable std::vector<RainDrop> rainDropBuf_;
    mutable std::vector<RainRing> rainRingBuf_;
    double rainFade() const { return std::max(0.0, 1.0 - 2.0 * rainIndoor); }
    // F02c: the same drops and rings as depth-tested effect geometry for a renderer with its own depth (OGRE; legacy
    // hides them with a depth readback). Called from appendWorldEffects.
    void appendRain(w3d::MeshData& mesh, const w3d::View& view) const;
    void drawLightningFlash(Canvas& g) const;   // the white of a lightning flash over the whole screen
    // Moves a point from where the camera puts it to where the lens shows it (HUD marks on lensed things).
    template <class T> void lensXY(T& x, T& y) const {
        double dx = x, dy = y;
        lens::toScreen(lens::params(settings_.lens, ads01, thirdPerson, 0), cfg::WIDTH, cfg::HEIGHT, dx, dy);
        x = static_cast<T>(dx);
        y = static_cast<T>(dy);
    }
    void applyEnvironment();
    void updateEnvironment(double dt);
    // Lightning as drawn: the settings can soften or remove it. The AI keeps using flashLevel.
    double flashVisual() const { return flashLevel * settings_.lightningScale(); }
    double ambientNow() const { return std::min(1.5, envLook.ambient + flashVisual() * 0.6); }
    // Light level at a spot: open air follows the sky, buildings stay lit inside.
    double lightAt(ZoneType z) const {
        double a = ambientNow();
        return outdoor(z) ? a : z == ZoneType::Basement ? 0.78 : (z == ZoneType::Warehouse ? 0.92 : 1.0) * (0.55 + 0.45 * std::min(1.0, a));
    }

    // Menu backdrop: the level without HUD, camera slowly panning.
    void renderBackdrop(Canvas& g, double dt);
    bool playerDead() const { return player.health <= 0; }
    // Build a fresh level (-1 = random layout); kept for N / restarts.
    void newLevel(int layout);
    // A round of `layout` without making it the chosen one (debrief RETRY / NEXT MAP after a random pick).
    void replayLayout(int layout) {
        const int chosen = options.layout;
        newLevel(layout);
        options.layout = chosen;
    }
    int chosenLayout() const { return options.layout; }   // -1 = random
    const std::string& currentMapName() const { return mapName; }
    // For the pause screen (#127): the time, weather and what they do to the enemy's sight and hearing; and the main
    // key bindings in one line (the classic HUD no longer shows either all the time).
    std::string conditionsText() const;
    std::string keyHintText() const;
    void selectWeapon(int weapon);
    void throwUtility();
    void setLoadout(const loadout::Loadout& l);
    const loadout::Loadout& currentLoadout() const { return kit; }
    // Screws the can on / off the gun in hand. There is no key for it: the can is chosen in the gunsmith and
    // is on from deployment (this stays for the screenshot tool and the tests).
    void setYaw(double radians) { player.angle = radians; }
    // Screenshots: every other pane of every window is gone.
    void shatterEveryOtherPane();
    void breakEveryOtherLight() {
        for (size_t i = 0; i < lights.size(); i += 2) {
            breakLight(static_cast<int>(i));
        }
    }
    void moveTo(double x, double y) { placePlayerAtSpawn({x, y}); }
    // Screenshots: stand a few steps from the first staircase, looking at it, on the ground floor or after
    // climbing it.
    void standByStairs(bool onTheFloor);
    bool standSoldierBelow();   // screenshots (--below): a soldier of the floor below where its flight comes down
    // Screenshots: stand out in the street looking at a building that has an upper floor.
    void standOutsideStoreyBuilding();
    void standByTraffic();   // screenshots: at the roadside, a car coming toward you
    void standByFieldTruck(); // screenshots: frame the parked field truck
    // F05b: take `damage` from ahead and to the right, as a hit (blood or grime on the lens, the hurt look) (screenshots).
    void hurtForShot(double damage) {
        player.health = std::max(1.0, player.health - damage);
        playerHurt(damage, player.angle + 0.8, true);
    }
    // F05d: a flashbang going off 150 units ahead (screenshots: the white-out and how it fades).
    void flashbangForShot() {
        const Vec2 e = eye();
        flashbangAt(e.x + std::cos(player.angle) * 150, e.y + std::sin(player.angle) * 150);
    }
    void killNearestForShot() {
        Enemy* best = nullptr;
        for (Enemy& e : enemies) {
            if (!e.dead && (best == nullptr || std::hypot(e.x - player.x, e.y - player.y) < std::hypot(best->x - player.x, best->y - player.y))) {
                best = &e;
            }
        }
        if (best != nullptr) {
            killEnemy(*best, false);
        }
    }
    void setPitchForShot(double p) { player.pitch = p; }
    void heliForShot();   // screenshots: the reinforcement helicopter already hovering near you, in view
    void demoBlast() { addBlastEffect(player.x + std::cos(player.angle) * 420, player.y + std::sin(player.angle) * 420, 1.0); }
    void setCrouchForShot(double c) { player.crouched = c > 0; player.crouchAmount = c; }
    void setFlashlightForShot() { player.flashOn = wdef().light; }
    void setSprintForShot() { sprint01 = 1; sprintPoseHold = true; }
    void setAirForShot(double h) { player.jumpH = h; player.jumpV = 0; }
    void frameNearestEnemy();
    void surrenderForShot() {   // screenshots: the first soldier framed, his hands up
        frameNearestEnemy();
        if (!enemies.empty()) surrender(enemies.front());
    }
    void dropDemoGrenade();
    void dropDemoSmoke(double dist);   // screenshots: a spread smoke cloud `dist` units ahead
    void moveToCenter();
    void skipFade() { fadeIn = 0; }
    // Points scored this round; every point also counts as experience in the profile, which never drops below 0.
    void addPoints(int pts) {
        player.score += pts;
        const int before = profile_.xp;
        profile_.xp = std::max(0, profile_.xp + pts);
        mission_.xp += profile_.xp - before;
    }
    // ---- the debrief (after-action report, ui/Menus.h DebriefMenu) ----
    struct Debrief {
        bool won = false;            // MISSION COMPLETE (otherwise K.I.A.)
        std::string map, cause;
        env::Setting env;
        double time = 0;             // seconds alive this mission
        int kills = 0, shotsFired = 0, shotsHit = 0;
        prog::MissionStats mission;
        prog::MissionGrade grade;    // the letter and the points behind it
        int xpAfter = 0;             // the profile's experience now
    };
    // True once the mission is won (bal::DEBRIEF_DELAY_WIN seconds ago) or the player is dead (DEBRIEF_DELAY_DEAD).
    bool debriefReady() const {
        return (missionDone && endT_ >= bal::DEBRIEF_DELAY_WIN) || (player.health <= 0 && endT_ >= bal::DEBRIEF_DELAY_DEAD);
    }
    Debrief debrief() const;
    // Checkpoints (#77): in a staged operation, standing in a section past a cleared one's gate records one (not on
    // REALISM). Killed after that, the debrief can retry from it: the same map and garrison, the sections before it
    // done (their soldiers gone, their gates open), you where you stood with the kit you had, and the mission's
    // money, experience and numbers as they were then (the K.I.A. payout taken back, nothing paid twice).
    int checkpointStage() const { return checkpoint_.stage; }   // the section it is in (0: none yet)
    bool canRetryCheckpoint() const { return checkpoint_.stage > 0 && player.health <= 0 && !missionDone; }
    bool retryFromCheckpoint();
    prog::MissionGrade gradeNow() const;   // the grade of the mission as it stands (fixed at extraction in the debrief)
    const prog::MissionStats& missionStats() const { return mission_; }
    int playedLayout() const { return playedLayout_; }   // the layout of the map in play (resolved when random)
    // Screenshots and tests: end the mission now, won or dead, with the debrief due at once.
    void forceMissionEnd(bool won);
    void demoDebriefForShot(bool won);   // screenshots: sample numbers (with a rank up), then forceMissionEnd
    void inspectAt(double frac) {
        inspectGun();
        inspectT = std::max(0.0, std::min(0.999, frac)) * bal::INSPECT_TIME;
    }
    // Screenshots: empty the magazine and freeze-frame a reload at `frac` of the way through (add --frames 2).
    void startReloadAt(double frac) {
        player.mag[player.weapon] = 0;
        startReload();
        if (player.reloading) {
            player.reloadT = std::max(0.0, std::min(0.999, frac)) * player.reloadTotal;
        }
    }

    // ---- C09f: set-up for the Metal check of soldiers on other floors (src/platform/ogre/LightingCheck.mm) ----
    // Not used in play.
    struct FloorsForCheck {
        int level = 0, otherLevel = -1, otherDz = 0;   // the floor in play and the one drawn with it (buildBelowMesh)
        IRect footprint;                               // this floor's building (an upper floor)
        std::vector<Stair> stairs;                     // this floor's staircases
        std::vector<Vec2> windows;                     // the middle of each window, on the plan
    };
    FloorsForCheck floorsForCheck() const;
    bool climbForCheck();           // from the ground, up a staircase to the first upper floor of a building
    void clearSoldiersForCheck();   // every floor's soldiers and bodies, and the walkers on the stairs
    bool placeForCheck(double x, double y, double angle, double pitch);   // false: not a free spot here
    void putSoldierForCheck(int level, double x, double y, double facing);   // a standing rifleman on another floor

private:
    friend struct GameTest;
    friend struct TiltScope;

    // ---- GameInit.cpp ----
    void loadLevel(int layout);
    // ---- floors (GameLevels.cpp) ----
    struct LevelData;
    void adoptLayout(MapLayout& layout);
    void stashInto(LevelData& out);
    void restoreFrom(LevelData& in);
    void spawnFloorEnemies();
    // ---- traffic (GameTraffic.cpp) ----
    void spawnCars();
    void updateCars(double dt);
    void carPose(Car& c) const;
    bool carPathBlocked(const Car& c) const;
    void carHits(Car& c);
    void damageCar(size_t i, double damage, double x, double y);   // a round or blast on a driving car; at 0 hp it blows up
    bool bulletHitsCar(const Bullet& bullet, const BulletPath& path, double hStart = -100);
    // The first driving car on a round's path at its height: its index, where, and how far along the path; -1 if none.
    // hStart: the round's height where this step began (it climbs or falls to bullet.height01 along it).
    int firstCarHit(const Bullet& bullet, const BulletPath& path, double& hitX, double& hitY, double& along,
                    double hStart = -100) const;
    // Cuts a round's path at the first driving car on it (legs, holes, glass, props, doors beyond are dropped);
    // returns whether a car is there (bulletHitsCar on the cut path then does its damage).
    bool clipPathAtCar(const Bullet& bullet, BulletPath& path, double hStart = -100) const;
    void wreckParkedCar(int wallIdx);   // a parked car prop at 0 hp: blast, and it stays as a burnt-out shell
    // Change floors. seamless: walked across on a staircase, so you keep your place, speed and view (no fade).
    void switchLevel(int to, Vec2 arrive, bool seamless = false);
    void updateStairs(double dt);
    void updateTransits(double dt);
    void transitFire(Transit& t);   // a soldier on a flight in your floor fires at you (#31)
    // A soldier coming to this floor walks the flight in the last seconds of his transit: where he is on it (out), how
    // far up (+) or down (-) from this floor his feet are, in storeys. False while he is not on it yet.
    bool transitOnFlight(const Transit& t, Enemy& out, double& rise) const;
    void hearAcrossFloors(double x, double y, double db);
    // ---- stages (GameStages.cpp) ----
    int stageAt(double x, double y) const;
    int stageEnemiesLeft(int stage) const;
    int currentStage() const;   // the first one not cleared, or the number of stages when all are
    // Soldiers of a section the player has not reached yet neither see nor hear them, and are not alerted by
    // radios or by a mate's death: the fight stays in the section you are clearing.
    bool dormant(const Enemy& e) const { return e.stage > currentStage(); }
    struct LastMark {
        double x, y;
        int dz;   // +1 on a floor above the one played, -1 below, 0 on it
    };
    std::vector<LastMark> lastEnemyMarks(int stage) const;   // where the section's soldiers are (drawLastEnemies)
    void setupStages(const MapLayout& layout);
    // Section goals (#97): the officer of each Goal::Hvt section is picked from its garrison once it is in place.
    void assignStageOfficers();
    bool stageGoalMet(int stage) const;          // the section's goal (not Clear) is done: its gate opens
    const Enemy* stageOfficer(int stage) const;  // the living officer of a Goal::Hvt section, or null
    std::string stageLine(int stage) const;      // the section's objective: its title, or its goal there
    // ---- optional objectives (GameObjectives.cpp) ----
    void setupObjectives(const MapLayout& layout);
    void updateObjectives(double dt);
    void takeObjective();                       // interact edge: pick up intel in reach
    int objectiveInReach() const;               // the objective within reach of the player, or -1
    void completeObjective(Objective& o, int reward, const char* radio);
    void detonateCache(Objective& o);
    void bankIntel();                           // at the extraction: carried intel is paid
    std::string objectiveHint(const Objective& o, const std::string& key) const;   // key: the interact key's name (#63)
    std::string objectiveSuffix(const std::string& prefix = "   |   OPTIONAL: ") const;        // "  |  OPTIONAL: ..." for the objective line
    void drawObjectiveProps(Canvas& g) const;   // GameStagesRender.cpp
    void spawnStageEnemies();
    void updateStages(double dt);
    void placeExtractionLz();
    void completeStage(int stage, bool overridden = false);   // overridden: its gate's lock was beaten, not the garrison (#99)
    int gateStage(int door) const;   // the section whose sealed gate this is, if it is the current one (else -1)
    // Drawn in GameStagesRender.cpp:
    void drawObjective(Canvas& g) const;
    void drawExtractionMarker(Canvas& g) const;   // beam, distance and an edge arrow toward the extraction point
    void drawLastEnemies(Canvas& g) const;   // marks the final few soldiers of the section, through walls
    static double stairRiseAt(const Stair& s, double x, double y);   // eye height on a flight, storeys over this floor
    Vec2 stairCentre(const Stair& s) const { return {s.rect.x + s.rect.width / 2.0, s.rect.y + s.rect.height / 2.0}; }
    void onMapBuilt();
    void placePlayerAtSpawn(const Vec2& preferred);
    void resetRound();

    // ---- GameFx.cpp: audio ----
    void loadSounds();
    void tagSoundChannels();   // the volume channel of each sample (#98)
    bool searchSpotTaken(const Enemy& enemy, Vec2 p) const;   // a mate is heading there or checked it lately (#180)
    struct HoleLook { uint32_t rim, pit; w3d::Mat surface; };
    static HoleLook holeLook(WallMat m);   // a bullet hole's colours by what it is in (#126)
    void applyHitFlinch(const Enemy& e, SoldierPose& pose) const;   // the jerk of a hit on his pose (#137)
    bool soundOpening(double x, double y, Vec2& via, double& len) const;   // an open way round for a walled-off sound
    bool spatialize(double x, double y, double volume, double range, float& vol, float& pan, float& pitch,
                    bool& muffled) const;
    bool playAt(SampleId id, double x, double y, double volume, double range, double pitch = 1.0);
    VoiceHandle playLocal(SampleId id, double volume, double pitch = 1.0, bool playerReport = false);
    SampleId pick(const std::vector<SampleId>& ids);
    void gunSound();
    void confirmHit(const Bullet& bullet, bool head, bool kill);
    void killChirp();
    void hitSound(bool head = false, bool kill = false);   // also sets hitMarkerHead
    static double hitSoundPitch(bool head, double jitter01);
    void enemyShotSound(const Enemy& enemy);
    void clickSound();
    void selectorClick();                       // fire-mode switch / laser toggle: a small mechanical click
    void shatterCarGlass(double x, double y);    // car windows going: glass, fx and sound (the caller sets the flag)
    void glassSound(double x, double y);        // a window pane or a lamp breaking
    ImpactMat impactMatAt(int wall, double x, double y) const;   // a wall's material, or the floor's when wall < 0
    bool impactSound(double x, double y, ImpactMat mat);   // a round striking something; false if out of range or capped
    void lockSound(bool opened);
    bool gunReport(GunClass cls, double x, double y, bool positional, double volume, double pitch, bool far);
    Surface surfaceAt(double x, double y) const;   // what the floor is made of there (audio only)
    void kickSound(double x, double y);
    void reloadSound();
    double reloadEventAt(ReloadEvent e) const;   // seconds into the magazine reload running now
    void updateReloadSounds();                   // the staged mag-out / mag-in / bolt-release sounds (#93)
    // How much longer than his base a soldier takes to react when he first sees the player (#85): 1 straight ahead,
    // close, in the light and clear weather. range01: distance / sight range; edge01: angle off his facing / half his
    // view; shadow 0..1; detect: the light and weather's detection scale (1 clear day).
    static double reactionNotice(double range01, double edge01, double shadow, double detect) {
        auto c = [](double v) { return std::max(0.0, std::min(1.0, v)); };
        return 1.0 + bal::REACTION_FAR * c(range01) + bal::REACTION_EDGE * c(edge01) + bal::REACTION_DARK * c(shadow)
             + bal::REACTION_WEATHER * c(1.0 - detect);
    }
    // Spread multiplier while a soldier's aim settles on the player (#80): 1 + AIM_WARMUP_MULT at first, 1 when settled.
    static double aimWarmup(const Enemy& e) {
        return 1.0 + bal::AIM_WARMUP_MULT * (1.0 - std::min(1.0, e.aimSettle / bal::AIM_WARMUP_TIME));
    }
    VoiceHandle reloadVoice_;   // the magazine reload clip now playing: cancelReload stops it (#96)
    void shellInSound();   // one shell pushed into a shotgun's tube
    void playerStepSound(double volumeScale = 1.0, double pitchScale = 1.0);
    void enemyStepSound(const Enemy& enemy);
    void enemyVoice(Enemy& enemy, Voice line, bool force = false);
    void radioChatter(const Enemy& receiver, Voice line);
    // Books one of the few concurrent enemy voice slots; false = stay silent.
    bool voiceSlot(const Enemy& e, VoiceLimiter::Priority prio, double duration);
    void enemyCry(const Enemy& e, const std::vector<SampleId>& bank, bool death, double volume, double range, double pitch);
    void explosionSound(double x, double y);

    void applyVignette(Canvas& g) const;   // GameOverlays.cpp
public:
    // F05e: the old screen vignette's numbers (applyVignette): radii in half screens, cover 0..1, closing in down the
    // sights. False when legacy would not draw it (lens optics on: the lens has its own; night vision: the tube's).
    bool screenVignette(double& r0, double& r1, double& maxAlpha) const;
    // F05e: applyAimFocus's strength at the edge of the view (0: off), for a renderer that blurs on the GPU.
    double aimFocusStrength() const { return ads01 < 0.04 || thirdPerson ? 0.0 : ads01 * 0.6; }
private:
    // ---- GameFx.cpp: visuals ----
    bool applyAimFocus();   // true when it blurred worldRgba this frame   // blurs the world outside the sight picture while aiming
    int texturedWallRgb(int albedo, double lit, double fog, bool highlight, bool shadow,
                        double tr = 1.0, double tg = 1.0, double tb = 1.0) const;
    int materialRgb(int wallIdx, bool xFace, double along, double v01, int texU, int texV, const windows::Row* upperRow = nullptr) const;
    static bool rackOpen(double along, double v01);   // a see-through spot on a shelving rack's face
    int materialRgbBase(int wallIdx, bool xFace, double along, double v01, int texU, int texV, const windows::Row* upperRow = nullptr) const;
    void renderGroundAndCeiling(int horizon, double ex, double ey);

    // ---- GameWorld.cpp ----
    // slopesOpen: a hill's rings (kTintSlope) do not block (soldiers walk up and down them).
    bool isFree(double x, double y, double margin, float ignoreBelow = 0.0f, bool slopesOpen = false) const;
    Vec2 freeSpot(double margin);
    void spawnEnemies(int count, const IRect* area = nullptr, int stage = -1, bool append = false);
    // A few riflemen walking the outside of the compound's perimeter wall (GameWorld.cpp).
    void spawnPerimeterGuards(int count);
    void applyEnemyType(Enemy& e, EnemyType type);   // stats, look and personality of the type
    EnemyType rollEnemyType(int stage);              // the garrison mix (more gunners and snipers later on)
    void setupPost(Enemy& e);                        // a posted soldier: Guard at his spot, facing the longest view (or the nest's gun)
    void assignPosts(size_t first, const IRect* area);   // gunners to free nests in reach, snipers to far-seeing spots
    bool sniperSpot(Vec2 from, const IRect* area, Vec2& out);
    void buildNests();                               // ground floor, after the map is built (rebuilds it if any were placed)
    bool nestFits(const IRect (&r)[3], Vec2 spot) const;
    std::vector<Nest> nests;
    // ---- the reinforcement helicopter (GameHeli.cpp) ----
    Heli heli_;
    Extract extract_ = Extract::Idle;
    double boardT_ = 0;   // seconds held at the extraction (EXTRACT_HOLD completes the mission; #89)
    double extractT_ = 0;
    double extractNoiseT_ = 0;
    double lzWaveT_ = -1;   // #865: seconds to the last ground wave at the LZ (-1: none due this call)
    void sendLzWave();      // #865: the wave itself (GameHeli.cpp)
    void updateExtraction(double dt);        // the call's delay, the bird's arrival, its rotor noise (GameHeli.cpp)
    bool extractionReached() const;          // the old walk-in point, or (called extraction) the bird down and you at the LZ
    std::vector<Vec2> heliPads_;    // open ground it can set down on, picked once the map is built
    std::vector<int> heliCalled_;   // stages (and -1 for an open map) that have had their heli this round
    // ---- the compound's alert bar (GameActors.cpp) ----
    double alertBar_ = 0;           // 0..1; full turns stealth into a raid
    double alertQuietT_ = 0;        // seconds since anything last raised it
    bool raid_ = false;             // the bar has filled: a raid until the next stage (or round)
    int alertStage_ = -1;           // the stage the bar belongs to (a new stage starts it over)
    int stageDetect0_ = 0;          // mission_.detections when this stage began (#99: how it was passed)
    int stageBodies_ = 0;           // bodies the soldiers have found in this stage
    void resetAlert();
    void updateAlert(double dt);
    void spotBodies();              // soldiers who see a body nobody has found yet raise the alarm
    void resetHeli();
    void updateHeli(double dt);
    void buildHeliPads();                  // open spots spread over the ground floor's map
    bool heliPadSpot(Vec2& out) const;     // the pad it lands on: reachable, in the player's stage, not near them
    bool heliHoverSpot(Vec2& out) const;   // open outdoor ground near the player, clear of walls round it
    void heliDropOne();                    // the next soldier leaves by the rope
    void heliLand(const Heli::Roper& r);   // ...and reaches the ground: a soldier in play
    void heliShotDown();
    void heliCrash();
    // Where (0..1 along the segment) a round from (x0, y0, z0) to (x1, y1, z1) (world units, z up) meets the hull;
    // negative when it misses.
    double heliHitAlong(double x0, double y0, double z0, double x1, double y1, double z1) const;
    // A soldier on a fast rope: where his feet are now (map and height in world units) and his body as a capsule.
    void roperPlace(const Heli::Roper& r, Vec2& at, double& feetZ) const;
    // The first roper a segment (world units, z up) passes through: his index, or -1; along (0..1) and the hit
    // height (walls) are filled in.
    int roperHitAlong(double x0, double y0, double z0, double x1, double y1, double z1, double& along, double& hitZ) const;
    // Hurts roper i; at zero health he falls dead under the rope (a kill like any other). True if he died.
    bool damageRoper(size_t i, double damage, bool headshot);
    void heliBlast(double x, double y, double radius, double damage);
    Vec2 heliLocal(double fwd, double left) const;   // a point in the heli's frame (model metres) on the map
    helimesh::State heliMeshState() const;   // where and how it is drawn this frame (GameHeli.cpp; C08c)
    SoldierLook roperLook() const;           // the soldiers sliding down the fast ropes (GameHeli.cpp)
    void appendRopers(std::vector<w3d::SkinActor>& actors, w3d::MeshData& dynamic, bool skins = true) const;   // C08d: them, for the OGRE sink (GameWorld3D.cpp)
    w3d::MeshData gpuVehicles_;   // C08e: the helicopter for the OGRE sink, every frame (setVehicles)
    void drawHeli(Canvas& g) const;    // GameHeliRender.cpp
    void drawRopes(Canvas& g) const;   // GameHeliRender.cpp
    void ensureSafeSpawn();       // moves the player's start out of any soldier's reach or sight
    double spawnGraceT = 0;       // seconds left in which soldiers cannot see the player after a spawn
    double enemyGrenadeCd = 0;    // squad-wide: no soldier starts another throw until this runs out (#95)
    bool enemyBlast_ = false;     // a soldier's own frag is going off: the men it kills are nobody's kill (#95)
    bool enemyRound_ = false;     // a soldier's round is striking a car or wall: a blast it sets off kills for nobody (#32)
    int cellX(double v) const;
    int cellY(double v) const;
    void buildWallGrid();
    void rebuildDoorCache();
    int wallAt(double px, double py, double minHeight = 0.0) const;
    bool wallsIntersect(const IRect& r, float ignoreBelow = 0.0f, bool slopesOpen = false) const;
    // Top (in walls) of the tallest low prop under a body of this radius that can be stood on (crates, barriers,
    // sandbags, car roofs); 0 on open ground. Taller walls are never stood on.
    double supportAt(double x, double y, double margin) const;
    // Walls lower than this do not stop the player: what is underfoot plus a low step, or, in a jump, anything below the feet.
    float footClear() const;
    // Walls lower than minHeight are ignored (or reported in low, if given).
    struct BulletRay { double height, slope; };
    RayHit raycast(double x, double y, double angle, double maxDist = 3000, double minHeight = 0.0,
                   LowHits* low = nullptr, int skipWall = -1, const BulletRay* bulletRay = nullptr) const;
    // Line of sight at a height: only walls at least minHeight tall block it.
    // glassClear: a window pane, intact or not, does not block (eyes see through glass; rounds and blasts do not
    // go through it unbroken, so they use los without it).
    bool los(double x1, double y1, double x2, double y2, double minHeight = 0.45, bool glassClear = false) const;
    // Standing on a rock or a ledge lifts the head too: up there you are seen over low cover.
    double playerHeadHeight() const { return (player.crouched ? 0.28 : 0.48) + player.jumpH; }
    void occluders(double x1, double y1, double x2, double y2, int& wallsCrossed, int& doorsCrossed) const;
    bool segmentWalkable(double x1, double y1, double x2, double y2, double margin) const;
    void buildZoneGrid();
    bool ceilingOverPlayer() const;
    ZoneType zoneAt(double x, double y) const;
    bool lineHits(const Bullet& bullet, const Enemy& enemy) const;
    bool closedBolt() const;      // the gun in hand keeps a round in its chamber (not belt-fed, tube or cylinder)
    int magCapacityNow() const;   // its magazine plus a chambered round, if one is in (#138)
    bool roundChambered() const;  // a live round is in the chamber (not a spent case awaiting the bolt)
    Vec2 guessSpot(const Enemy& e, Vec2 guess, Vec2 truth) const;   // a guessed position, snapped to where he can go (#109)
    void updateEnemyCrouch(Enemy& e, double dt);   // ducking behind low cover (#120)
    bool allyInLine(const Enemy& e, Vec2 target) const;   // a squad mate stands in e's line of fire to target (#154)
    // Holds e's fire while a squad mate is in the way, stepping aside if it lasts; true: do not fire now.
    bool holdFireForAlly(Enemy& e, Vec2 target, double dt);
    // `drop`: how many storeys below the player the soldier stands (1: on the ground, seen from an upper floor).
    bool bulletHitsEnemyY(int bulletScreenY, double distance, double drop = 0, double tall = 1.0) const;
    bool headshotY(int bulletScreenY, double distance, double drop = 0, double tall = 1.0) const;
    // ---- an upper floor's windows (GameLevels.cpp) ----
    // On an upper floor the soldiers on the ground outside are seen and shot through broken windows.
    bool groundBelow() const { return levelKind == 1 && curLevel > 0 && !levels.empty(); }
    bool outsideBuilding(double x, double y) const { return !levelFootprint.contains(x, y); }
    // The first ground-floor wall (outside this building) a round crosses between two points at a height above the
    // ground of hGround wall heights: the distance along the segment, or -1.
    double groundWallHit(double x0, double y0, double x1, double y1, double hGround) const;
    // A round strikes a soldier on another floor (level index): the ground seen through a window, or up or down a
    // stairwell.
    void strikeOtherEnemy(int level, size_t idx, double damage, bool head);
    // +1 inside the well over a flight going up from here (no ceiling), -1 inside the well of a flight coming up from
    // below (no floor), 0 elsewhere.
    int wellAt(double x, double y, int* toLevel = nullptr) const;
    // Soldiers keep off stair flights (they change floors by transit): a box round (x, y) touching a flight.
    bool onStairFlight(double x, double y, double margin) const;
    bool enemyFree(double x, double y, double margin) const { return isFree(x, y, margin) && !onStairFlight(x, y, margin); }
    // Where a soldier may walk: as enemyFree, but up and over hills (enemyFree stays strict for helipads and spots).
    bool walkerFree(double x, double y, double margin) const {
        return isFree(x, y, margin, 0.0f, true) && !onStairFlight(x, y, margin);
    }
    bool isSlope(size_t wall) const { return wallMat[wall] == WallMat::Rock && (wallTint[wall] & kTintSlope); }
    double slopeHeightAt(double x, double y) const;   // the hill ground under a point (wall heights; 0 off a hill)
    double slopeHeightOn(int level, double x, double y) const;   // the same on any floor (one stored in levels too)
    // A hill is drawn as one smooth mound over its base ring (#188); its stepped rings stay for collision and standing.
    bool hillBase(size_t wall) const;   // a slope ring no other slope ring contains: the hill's foot
    // The mound's heights (wall heights) at (n + 1) x (n + 1) points over the base ring: the rings' steps blurred
    // into a slope, 0 along the foot.
    std::vector<float> hillField(size_t baseWall, int n) const;
    std::vector<Vec2> hilltops() const;               // the middle of each hill's top ring (a place to watch from)
    // How high a soldier stands on a hill: on the smooth mound the hill is drawn as (hillField), not the top of the
    // stepped ring under him, which floats him over the blurred summit or sinks him at a ring's edge (#32).
    double standZ(const Enemy& e) const { return hillSurfaceAt(e.x, e.y); }
    double hillSurfaceAt(double x, double y) const;
    struct HillCache {
        IRect r{};
        std::vector<float> z;
    };
    mutable std::unordered_map<size_t, HillCache> hillCache_;   // base ring wall -> its mound (hillField)
    mutable std::mutex hillCacheMu_;
    // Where you stand after taking stair s off this floor... and the free spot nearest p (for arrivals).
    Vec2 stairExitHere(const Stair& s) const;
    Vec2 freeSpotNear(Vec2 p, double margin) const;
    // First wall of another floor (not steps or open air) that a round at hGround wall heights over that floor's own
    // floor meets between two points: the distance along the segment, or -1.
    double otherFloorWallHit(int level, double x0, double y0, double x1, double y1, double h) const;
    // A player round flying in the floor up or down the stairwell: false when it stopped.
    bool flyWellRound(Bullet& bullet);
    // soldiers on a flight (only one met within `within` units along the legs: something nearer was hit first)
    bool shootTransits(const Bullet& bullet, const std::vector<BulletLeg>& legs, double hEnd, bool clamped,
                       double within = 1e18);
    // Soldiers on the floor up or down a stairwell who can see you through it shoot at you.
    void updateWellFire(double dt);
    // Whether soldier e on `level` (a storey up, dz +1, or down, -1, through flight s) has a clear line to your eye.
    bool seesThroughWell(const Enemy& e, int level, int dz, const Stair& s) const;
    // A loud noise up here with the windows broken: soldiers outside on the ground who hear it come up the stairs.
    void hearThroughWindows(double x, double y, double db);
    // ---- windows ----
    bool isWindowWall(int wallIdx) const;
    // Coordinate along the wall's long axis at (hx, hy): what the pane lookup uses.
    double windowAlong(int wallIdx, double hx, double hy) const;
    // The whole windows of a window wall (world/Windows.h): centred between its ends, none where a partition meets
    // it. Cached per map; refreshWindowRows() (called at the start of each update and render) rebuilds the cache
    // when the walls change, and a stale cache is bypassed (computed directly) so it is safe from render threads.
    windows::Row windowRow(int wallIdx) const;
    windows::Row computeWindowRow(int wallIdx) const;
    void refreshWindowRows();
    void invalidateWindowRows() { windowRowsKey_ = nullptr; }
    std::vector<windows::Row> windowRows_;
    const void* windowRowsKey_ = nullptr;
    size_t windowRowsSize_ = 0;
    int paneKey(int wallIdx, double hx, double hy) const;   // -1 when not on a pane
    bool paneBroken(int key) const { return !brokenPanes.empty() && brokenPanes.count(key) > 0; }
    void breakPane(int key, double x, double y);
    // A pane's 16 glass shards at (x, y): at height `height` (0..1 of a wall), or each at a random height in the pane.
    void glassShards(double x, double y, const double* height);
    void damageDoor(int doorIdx, double units, double x, double y);
    // 0..1 how much of a breaking pane is still in its frame at `age` seconds: pieces drop out one after another.
    static bool paneHasPiece(int pane, double u, double v, double age);
    // First wall beyond the one `through` hit, for looking out of a broken window.
    RayHit raycastBeyond(const RayHit& through, double angle, double maxDist, LowHits* low, double minHeight = 0.999) const;
    // Sweeps the round from its last position to its current one, punching through
    // walls it has the power for (damage and power drop) and stopping in the rest.
    // h0: the round's height at the start of this step (bullet.px, py); its height where it meets a wall is worked out
    // along the step from there to bullet.height01 (the end). Left out, the round is level.
    void sweepBullet(Bullet& bullet, BulletPath& path, double h0 = -100) const;
    bool holeCovered(const BulletPath& path, double x, double y) const;
    bool insideSolid(double px, double py, int skipWall) const;   // strictly inside a wall or prop: no face there for a decal   // a decal for that struck point is made elsewhere
    bool lineHitsPlayer(const Bullet& bullet) const;
    double cameraHorizon() const;
    // ---- the tilted camera ----
    // With the GPU renderer the camera really pitches (up to PITCH_MAX_TILT); the classic raycaster slides its picture
    // instead (up to PITCH_MAX). Sprites are still worked out in the slid picture (cameraHorizon(), worldToScreen,
    // projectHeight: the same maths for drawing and for hit tests) and then mapped into the tilted one: both pictures
    // are seen from the same eye, so the mapping is exact for every point in front of the eye.
    // The limit does not wait for the first frame: the GPU camera is assumed until it fails or --classic is asked for.
    double pitchMax() const { return options.classicRenderer || gpuFailed ? cfg::PITCH_MAX : cfg::PITCH_MAX_TILT; }
    // The largest projected wall height used for sprites: the slid picture's cap distorts close points, so a tilted
    // view (which maps them exactly) has none.
    double projCap() const { return tiltCam ? 1e7 : cfg::HEIGHT * 2.0; }
    bool tilted() const { return tiltCam; }
    // Slid-picture point -> tilted screen point. False when the point is behind the tilted view. scale: how much
    // smaller a thing there is drawn (1 / its depth along the tilted axis per unit of slid depth).
    bool tiltPoint(double x, double y, double& ox, double& oy, double* scale = nullptr) const;
    // Depth along the slid (level) view axis at a slid-picture point -> depth along the tilted axis (pixDepth).
    double tiltDepth(double x, double y, double depth) const;
    // tiltPoint in place on a pair of ints or doubles; false when behind the tilted view.
    template <class T> bool tiltXY(T& x, T& y) const {
        double ox, oy;
        const bool ok = tiltPoint(x, y, ox, oy);
        x = static_cast<T>(ox);
        y = static_cast<T>(oy);
        return ok;
    }
    double leanReach() const;   // player.lean, cut short where a wall stops the head
    double leanEyeX() const;
    // The head leaning out (#73): where soldiers see and can hit a player peeking past a corner.
    bool headLeansOut() const { return std::fabs(leanReach()) > bal::LEAN_EXPOSED; }
    Vec2 leanHead() const { return {player.x + leanEyeX(), player.y + leanEyeY()}; }
    double leanEyeY() const;
    std::optional<Vec2> sceneEye_;   // shared by projections only while drawing the scene
    Vec2 eye() const;
    double thirdPersonShoulder() const;
    double viewFov() const;
    // The hip view chosen in Settings (FIELD OF VIEW, #90), radians. The default 75 degrees is cfg::FOV exactly.
    double baseFov() const { return cfg::FOV * (settings_.fov / settings::Settings::kFovDefault); }
    double leanRoll() const;
    Vec2 shakeOffset() const;
    double leanZoom() const;
    // Purely presentational camera feel offsets (head bob, directional jolts, suppression tremor, hit kick).
    camfeel::CameraOffset cameraFeelOffset() const;
    void drawDamageIndicators(Canvas& g, bool classic) const;
    void drawSuppressionEdge(Canvas& g) const;
    // How far the picture is shaken: the shake, scaled by the Camera shake comfort setting (cosmetic only: aim
    // punch and recoil are untouched).
    // How far the picture is shaken (pixels) and rolled (radians) now: smooth noise scaled by the square of the trauma
    // and by the Camera shake comfort setting (cosmetic only: aim punch and recoil are untouched).
    double shownShake() const { return trauma * trauma * bal::TRAUMA_PIXELS * settings_.cameraShake; }
    double shakeRoll() const {
        return trauma * trauma * bal::TRAUMA_ROLL * settings_.cameraShake
                * (std::sin(timeNow * 11.3) * 0.6 + std::sin(timeNow * 23.9 + 1.7) * 0.4);
    }
    // ---- scope lens ----
    // Aiming through a scope draws the scene twice: all round at the normal field of view (so you keep
    // your surroundings), then the zoomed picture inside a round window in the middle.
    void applyLeanRoll(Canvas& g) const;   // GameOverlays.cpp
    Vec2 sceneFromScreen(double x, double y) const;
    Projection projectHeight(double dist, double height01) const;
    bool worldToScreen(double x, double y, int& screenX, double& distance) const;
    bool occluded(int screenX, double distance) const;

    // ---- GameSound.cpp: sound events + hearing ----
    void emitSound(double x, double y, double db, sound::Category cat, int source, double life = 0.5);
    void playerNoise(double db, sound::Category cat, const char* label);
    void meterNoise(double db, const char* label);
    void processSoundEvents(double dt);
    void deliverSound(const SoundEvent& ev);
    double perceivedDb(const SoundEvent& ev, double lx, double ly);
    double hearingThreshold(const Enemy& enemy) const;
    void enemyHears(Enemy& enemy, const SoundEvent& ev, double marginDb);
    void updateNoiseMeter(double dt);

    // ---- GameNav.cpp: movement + spatial queries ----
    void buildNav();
    void setGoal(Enemy& enemy, Vec2 goal, int gait);
    void clearGoal(Enemy& enemy);
    double barricadeCost(int cx, int cy) const;
    bool arrived(const Enemy& enemy, double tolerance = 28) const;
    void moveEnemy(Enemy& enemy, double dt);
    bool randomReachableNear(Vec2 center, double rMin, double rMax, Vec2& out, int tries = 24, int stage = -1);
    bool coverSpot(const Enemy& enemy, Vec2 target, double minD, double maxD, Vec2& out);
    bool flankPoint(const Enemy& enemy, Vec2 target, int side, Vec2& out);
    bool ambushSpot(const Enemy& enemy, Vec2 threat, Vec2& out, Vec2& watch);
    void buildSearch(Enemy& enemy, Vec2 center);
    Enemy* enemyById(int id);

    // ---- GameActors.cpp: perception + decisions ----
    void spawnEnemyPatrols();
    void updateEnemies(double dt);
    void simulateEnemies(double dt);
    void simulateOtherFloors(double dt);
    bool levelLive(size_t level) const;   // near enough to the player to run every frame (his building + 40 m)
    // Sends a soldier (on the floor he is stored with) to the foot of a flight, to go to floor `to` by it.
    void headForStairs(Enemy& e, int to, Vec2 entry, Vec2 arrive, double flightLen, Vec2 look, bool chase);
    void stairArrivals();   // soldiers of the floor swapped in who reached their flight start up (or down) it
    // ---- lines between floors (GameFloors.cpp) ----
    struct DoorBox;
    // A read-only look at one floor's walls, whether it is the one swapped in or one stored in levels.
    struct FloorView {
        int level = -1;
        int kind = 0;   // 0 ground, +1 upper floor, -1 basement
        IRect footprint;
        const std::vector<IRect>* walls = nullptr;
        const std::vector<float>* height = nullptr;
        const std::vector<uint8_t>* tint = nullptr;
        const std::vector<WallMat>* mat = nullptr;
        const std::vector<DoorBox>* doors = nullptr;
        const std::vector<int>* gridStart = nullptr;
        const std::vector<int>* gridItems = nullptr;
        const std::unordered_set<int>* broken = nullptr;
        int gridW = 1, gridH = 1;
    };
    FloorView floorView(int level) const;
    // Is a sloped line on that floor (heights over its own floor, in walls) blocked by a wall or a shut door? The
    // facade wall at the window the line goes through is skipped (skipNear: that point, or NaN for none).
    bool viewBlocked(const FloorView& v, double x0, double y0, double h0, double x1, double y1, double h1, bool sight,
                     double skipX, double skipY, double skip2X = std::numeric_limits<double>::quiet_NaN(),
                     double skip2Y = std::numeric_limits<double>::quiet_NaN()) const;
    // The pane of a window in the facade of floor v at (x, y), height h over that floor, or -1.
    int viewPaneAt(const FloorView& v, double x, double y, double h) const;
    // Room for a body of radius r at (x, y) on floor `level` (walls and shut doors; the air round an upper floor and
    // stair treads do not count).
    bool floorFree(int level, double x, double y, double r) const;
    struct CrossPane {
        int level = -1, key = -1;
        double x = 0, y = 0;
    };
    // A line from a point on floor la (height za, in storeys over the ground) to one on floor lb, out of and into
    // buildings by their windows: clear of walls on both floors and on the ground between? For sight glass is
    // clear; for a shot (panes != nullptr) the panes it goes through are listed.
    bool crossFloorLine(int la, double ax, double ay, double za, int lb, double bx, double by, double zb,
                        std::vector<CrossPane>* panes) const;
    int playerLevel_ = 0;   // the floor the player is on (while another floor is swapped in to run)
    // While another floor runs: how many storeys it is over the player's (effects made there are drawn that high).
    double offFloorRise() const {
        if (!offFloorSim || playerLevel_ < 0 || playerLevel_ >= static_cast<int>(levels.size())) {
            return 0.0;
        }
        return levelKind - levels[static_cast<size_t>(playerLevel_)].kind;
    }
    // A pane of a floor that is not swapped in breaks (shards at height z over this floor, in storeys of walls).
    void breakPaneOn(int level, int key, double x, double y, double z);
    // A player round in the street climbing into a building's upper storey: through a window it flies on in that
    // floor (as a round up a stairwell does), into the wall it stops. False when it stopped.
    bool roundIntoUpperFloor(Bullet& bullet, double sky0);   // the floors you are not on keep running (soldiers hear, patrol, search)
    void perceive(Enemy& enemy, double dt);
    void think(Enemy& enemy);
    void thinkCalm(Enemy& enemy);
    void thinkSuspicious(Enemy& enemy);
    void thinkAlert(Enemy& enemy);
    void thinkCombat(Enemy& enemy);
    // A soldier's frag (#95): plan a throw at where he last saw you (an arc that lands near it, clear of his mates),
    // shout and wind up; then let it go.
    bool planEnemyThrow(Enemy& enemy);
    void updateEnemyThrow(Enemy& enemy, double dt);
    bool soundMovingAway(const Enemy& enemy) const;
    bool holdsPosition(const Enemy& enemy) const;
    bool squadActive(const Enemy& self) const;
    int checkRank(const Enemy& enemy, Vec2 target) const;
    int soldiersPushing(const Enemy& enemy) const;
    int soldiersAssaulting(const Enemy& enemy) const;
    void pursueStep(Enemy& enemy);
    // ---- morale, falling back, surrender (GameMorale.cpp) ----
    void moraleHit(Enemy& enemy, double base);         // a scare of that size (a bal::MORALE_ constant), scaled by his personality
    void updateMorale(Enemy& enemy, double dt);        // per frame: drains, recovery, and the switch to and from Tactic::Retreat
    void thinkRetreat(Enemy& enemy);                   // falls back toward a squad mate or away from the player
    bool retreatPoint(const Enemy& enemy, Vec2& out);   // where a man who has lost heart goes
    bool aloneInFight(const Enemy& enemy) const;       // no free, living squad mate within bal::MORALE_ALONE_RADIUS
    bool freeSoldier(const Enemy& enemy) const;        // alive, on his feet, not dormant, not surrendered
    void surrender(Enemy& enemy);
    void standDown(Enemy& enemy);
    void arrest(Enemy& enemy);                         // restrained: paid, and led away (removed)
    void scareWitnesses(const Enemy& victim, double seen, double heard);   // mates who see or hear him fall (or give up)
    void updateArrest(double dt);
    void setTactic(Enemy& enemy, Tactic t);
    void updateFacing(Enemy& enemy, double dt);
    void enemyWeapon(Enemy& enemy, double dt);
    Vec2 leadPoint(const Enemy& e, Vec2 p, double speed, double share) const;   // aim ahead of a moving player (#67)
    double leadShare();
    void fireEnemyShot(Enemy& enemy, Vec2 target, double spread);
    void enemyAudio(Enemy& enemy, double dt);
    void updateSquad(double dt);
    void radioReport(Enemy& reporter);
    void radioCall(Vec2 from, Vec2 around, int fromId, const Enemy* exclude);
    void updateRadio(double dt);
    void countDetection();
    void onEnemyStateRaised(Enemy& enemy, AwareState from);
    static void flinchEnemy(Enemy& e, double damage, double dx, double dy);
    // True when this damage killed him. Callers use that rather than reading `enemy` again afterwards (#524): the
    // reference is into `enemies`, which the kill's knock-on effects must not be trusted to leave untouched.
    bool damageEnemy(Enemy& enemy, double damage, double fromX, double fromY, bool headshot = false);
    void killEnemy(Enemy& enemy, bool headshot = false, bool byCar = false);   // byCar: no reward
    double carMaskDb(double x, double y) const;   // how far passing cars' engines raise the footstep threshold here

    // ---- GameCombat.cpp ----
    void shootMsg(const std::string& text);
    void shootOne();
    void updateReload(double dt);
    void cancelReload();   // every interrupt (swap, swing, throw, medkit, holster) ends a reload here; a seated magazine stays
    loadout::ShellPlan shellPlan() const;
    bool stopShellReload();
    double reloadDip() const;
    double throwDip() const;
    void unequipUtility();
    Grenade makeThrown(int type) const;
    // One fixed step (bal::GRENADE_STEP) of a thrown utility's flight. The ONE simulation behind both the live
    // grenades and the throw preview. It bounces only off walls, floors, ceilings, doors and large solid props; small
    // props, decor, bodies and people never deflect it. glass: the pane key when it flew through an intact window
    // pane (the caller breaks it).
    struct GrenadeStep {
        bool bounced = false;   // hit a wall, prop side, ceiling or (hard enough) the floor this step
        bool hard = false;      // a floor hit loud enough to be heard
        int glass = -1;
    };
    GrenadeStep stepGrenadeBody(Grenade& gr) const;
    bool grenadeSolid(size_t wall) const;                       // a wall or large prop a throw bounces off
    // The solid parts of wall i as drawn, for a throw (a crag's tiers, a car's body and cabin, a desk's top, a tree's
    // trunk): boxes in map units with a height band in wall heights. Returns how many (at most 3).
    struct GrenadePart {
        double x0, y0, x1, y1, z0, z1;
    };
    int grenadeParts(size_t wall, GrenadePart out[3]) const;
    bool grenadeBlocked(double x, double y, double h) const;    // a throw at this spot and height hits something
    double grenadeFloor(double x, double y, double h) const;    // what it lands on: the ground or a large prop's top
    bool grenadeThroughGlass(Grenade& gr, double dt, int* glassKey) const;   // a throw at a window pane: through it
    enum class InteractPress { None, Intel, Pickup };
    InteractPress interactPress() const;
    int nearestItemDrop() const;       // the dropped item within reach of the player, or -1
    void pickUpItem();                 // F: take it back into the backpack
    static std::string itemDropName(const ItemDrop& it);
    void spillDroppedItems(const std::vector<inv::Drop>& items);
    void updateTrajectory();
    void drawTrajectory(Canvas& g) const;
    // Zoom: narrowing the field of view must scale the vertical projection
    // too, or aiming just stretches the picture sideways.
    double zoomK() const { return std::tan(cfg::FOV * 0.5) / std::tan(viewFov() * 0.5); }
    double focal() const { return cfg::focalPx(viewFov()); }
    // Bearing off the view axis of a screen x, and back. A pinhole camera: x goes with tan(angle), not the angle.
    double columnAngle(double sx) const { return std::atan((sx - cfg::WIDTH * 0.5) / focal()); }
    double screenXOfAngle(double rel) const { return cfg::WIDTH * 0.5 + focal() * std::tan(rel); }
    // A variable-power scope (the sniper's) steps through three magnifications with the mouse wheel.
    double scopeFovMul() const {
        static const double kMul[3] = {1.0, 1.6, 2.5};
        if (slotFit[player.weapon][attach::OPTIC] == attach::LPVO) {
            // The LPVO: full power, half way, and no zoom at all (its view as wide as plain sights).
            const double low = 1.0 / std::max(0.05, wdef().adsFov);
            const double mul[3] = {1.0, std::sqrt(low), low};
            return mul[lpvoStep];
        }
        return wdef().scoped && wdef().scopeStyle == 0 ? kMul[scopeStep] : 1.0;
    }
public:
    // The classic raycaster's photo textures (GameScene.cpp). Called by the program after it makes the Game: the
    // simulation loads no images. Without them the procedural material is used.
    void loadVisualAssets();
    // How the compound stands toward the player: raiding once the alert bar has filled, otherwise stealth with the
    // bar's level (0..1) as the suspicion.
    struct CompoundState {
        bool raiding = false;
        double suspicion = 0;
    };
    CompoundState compoundState() const;
    double alertLevel() const { return alertBar_; }
    // Raises the alert bar by `amount` (0..1 of it) and restarts its cool-down; a full bar starts the raid.
    void addAlert(double amount);
    // A shot or blast at (x, y): the bar rises by `amount` scaled by how near the closest awake soldier is (nothing
    // beyond `radius`), and every soldier inside the radius hears it, turns alert and goes to look.
    void alertNoise(double x, double y, double amount, double radius);
    // A fitted magnifier flips in (3x through the sight) or out, while aiming down the sights in first person.
    void toggleMagnifier() {
        const int w = player.weapon;
        if (thirdPerson || ads01 < 0.3 || slotFit[w][attach::MAGNIFIER] == attach::NONE) {
            return;
        }
        magIn[w] = !magIn[w];
        slotDef[w] = attach::effective(player.slotWeapon[w], slotFit[w], magIn[w]);
    }
    bool magnifierFlippedIn() const { return magIn[player.weapon]; }
    void adjustScopeZoom(int dir) {
        if (slotFit[player.weapon][attach::OPTIC] == attach::LPVO && ads01 > 0.5) {
            lpvoStep = std::max(0, std::min(2, lpvoStep - dir));
            return;
        }
        if (wdef().scoped && wdef().scopeStyle == 0 && ads01 > 0.5) {
            scopeStep = std::max(0, std::min(2, scopeStep - dir));
        }
    }
private:
    // Eye height as a fraction of wall height: crouching lowers the eye, so the floor rises up the view and
    // walls tower, instead of the camera just tilting down.
    // Jumping and climbing stairs raise the eye itself (the floor drops away, the horizon stays level), kept clear of
    // the floor and ceiling.
    double standEyeFrac() const { return 0.5 - player.crouchAmount * 0.17; }
    double eyeFrac() const {
        const double e = standEyeFrac() + player.jumpH + eyeStepOffset_ + stairRise - stairDip - landDip_.d;
        // On a flight the eye travels a whole storey: below this floor or above its ceiling, seen through the well.
        if (onStairs) return std::clamp(e, -0.35, 1.35);
        if (e > 0.96 && ceilingOverPlayer()) return 0.96;
        return std::max(0.1, e);
    }
    double projScale() const { return focal() * cfg::WALL_WORLD_HEIGHT; }
    void drawThrowHand(Canvas& g) const;
    Vec2 barrelWorld() const;
    double gunReach() const;   // free room ahead of the gun (0..52)
    Vec2 barrelProbe(double& reach) const;
    // Height (in walls) gained per world unit of flight along the crosshair line: the centre of the view looks
    // tan(pitch) up, and a wall is WALL_WORLD_HEIGHT units tall.
    double aimSlope() const { return std::tan(player.pitch) / cfg::WALL_WORLD_HEIGHT; }
    // 0 level .. 1 looking 50 degrees or more up or down: how far the round's start moves onto the eye's line.
    double steepAim() const { return std::max(0.0, std::min(1.0, (std::fabs(player.pitch) - 0.35) / 0.5)); }
    Vec2 crosshairWorldHit() const;
    void updateProjectiles(double dt);
    void updateEffects(double dt);
    void updateViewmodel(double dt);
    int doorInFront() const;
    void updateDoorInteraction(double dt);
    // Under-door mirror (Z held, crouched, at a closed door): deploys in MIRROR_DEPLOY_TIME, then marks the soldiers in a
    // cone past the door for a few seconds. Silent: it makes no sound event.
    struct MirrorTag {
        double x, y, t;   // where he was seen, and the seconds the mark has left
    };
    void updateMirror(double dt);
    void drawMirror(Canvas& g) const;
    std::vector<MirrorTag> mirrorTags;
    int mirrorDoor = -1;
    double mirrorProgress = 0;   // 0 retracted .. 1 deployed
    double mirrorLook = 0;       // seconds to the next look
    // The gun in hand as it handles with its attachments.
    const loadout::WeaponDef& wdef() const { return slotDef[player.weapon]; }
    int fm() const { return player.fireMode[player.weapon]; }
    bool suppressedNow() const {
        return player.suppressors[player.weapon] && wdef().suppressedDb > 0;
    }
    void applyLoadout();
    void updateMelee(double dt);
    void strikeMelee();
    double meleeProgress() const;   // 0..1 through the swing, or -1 when not swinging
    void drawMelee(Canvas& g) const;
    void flashbangAt(double x, double y);
    void popSmoke(double x, double y);   // a smoke grenade goes off: a cloud starts to spread there
    void updateSmoke(double dt);
    // A soldier's line of sight: los() and not through thick smoke.
    bool sightLos(double x1, double y1, double x2, double y2, double minHeight = 0.45) const {
        return los(x1, y1, x2, y2, minHeight, true) && !smoke::blocks(smokes, x1, y1, x2, y2, curLevel);
    }
    void particlesFlash(double x, double y);
    double blindMax = 1.0;
    void decoyBeep(const Grenade& gr);
    bool placeBreach();                      // stick the charge in hand on the door in front; false when there is none
    void breachBlast(const Grenade& gr);     // the charge goes off: the door is blown off, soldiers behind it stunned
    void updateFlashEffects(double dt);
    void applyAudioSettings();
    double rainLevel() const;   // RAIN AND THUNDER x AMBIENCE
    void drawFlashOverlay(Canvas& g) const;   // GameOverlays.cpp
    void updatePlayerMovement(double moved, double dt);
    void updateGrenades(double dt);
    void explode(double x, double y, const char* cause = "BLOWN UP BY YOUR OWN GRENADE");
    void createHitParticles(double x, double y, double height01 = 0.5);   // a cloth puff where a round hits a body (#123)
    void createWallDebris(double x, double y, double height01, int wall = -1, double back = std::nan(""));   // chips, sparks or dust by material (#121)
    void createGroundSpray(double x, double y, double ground, double back);   // dirt, chips or a splash where a round hits the floor
    // ---- lights ----
    void buildLights();
    // A fitted flashlight that is switched on: a cone of white light along the view (brightens walls, floor and
    // soldiers inside it) that also makes the player easier to spot.
    bool flashlightOn() const { return wdef().light && player.flashOn && !player.holstered && player.health > 0; }
    static double flashlightCone(double relAngle) { return flashlightConeCos(std::cos(relAngle)); }
    static double flashlightConeCos(double c);                    // 0..1 across the beam
    static double flashlightFall(double dist) { return flashlight::fall(dist); }
    // The floor ray in forward-depth units is (1, lateral, slope). invCos is its horizontal
    // length. Use the full length for both the pitched beam angle and distance attenuation.
    static double floorBeam(double forward, double invCos, double slope, double beamDot) {
        if (beamDot <= 0) return 0;
        const double length = std::sqrt(invCos * invCos + slope * slope);
        return flashlightConeCos(beamDot / length) * flashlightFall(forward * length);
    }
    double flashlightBoost(double relAngle, double dist) const {     // extra brightness (0 = none), 0..1.5
        return flashlightOn() ? flashlight::beam(std::cos(relAngle), dist) : 0.0;
    }
    void buildShading();   // bakes sun shadows, corner darkening and room light pools into shadeGrid
    double shadeAt(double x, double y) const;   // 0..1 floor brightness multiplier at a world point
    int shadeW = 0, shadeH = 0;
    std::vector<uint8_t> shadeGrid;             // one byte per SHADE_CELL square: 255 lit, less = shadowed
    double lightCoverAt(int cx, int cy, bool includeBroken) const;
    void recomputeDarkness(double x, double y, double radius);
    double darkness(double x, double y) const;
    // ---- mist (GameLights.cpp): low banks of ground mist in the open country, out at dusk, night and in bad weather ----
    struct MistBank {
        double x, y, r;
    };
    void buildMist();
    bool mistShows() const;   // the banks are out (ground floor, not a clear day)
    // How much of a soldier's chance to pick you out the mist between (ax, ay) and (bx, by) takes away (0..MIST_MAX).
    double mistCover(double ax, double ay, double bx, double by) const;
    double litFactor(double x, double y) const { return 1.0 - 0.4 * darkness(x, y); }
    void breakLight(int index);
    void breakLightsNear(double x, double y, double radius);
    // ---- destructible props ----
    void initWallHp();
    // A bullet (bullet = true) only pocks a prop with holes; blasts and blades wear it down until it breaks.
    void damageWall(int wallIdx, double damage, double x, double y, bool bullet = false);
    // wall: the wall or prop it struck when the caller knows it (-1: a door or nothing on this floor: no hole), or kHoleNearest to
    // put it on the nearest wall face.
    static constexpr int kHoleNearest = -2;
    void addBulletHole(double x, double y, double height01, int wall = kHoleNearest, bool blood = false);
    void splatterWallBehind(double x, double y, double fromX, double fromY, bool headshot);   // gore: blood on a wall close behind a hit man
    void destroyWall(int wallIdx);
    void damageWallsNear(double x, double y, double radius, double damage);
    // Blast damage to everyone with a line of sight to (x, y), and to props around it.
    void blast(double x, double y, double radius, double damage, const char* cause);
    void concussPlayer(double x, double y, double radius);   // #155
    void createMuzzleSmoke(double x, double y);

    // ---- GameScene.cpp ----
    void renderScene(Canvas& g);
    void renderWorldPixels(int horizon);
    // ---- GameWorld3D.cpp: the world as real 3D geometry on the GPU ----
    bool renderWorldGpu();                          // false: no GPU renderer, use the raycaster
    void finishWorldGpu();                          // waits for the frame renderWorldGpu submitted: worldRgba, pixDepth
    void buildBelowMesh();                          // upper floor: the ground level below its windows
    // On the ground: the upper floors of the buildings near you, drawn for real (walls, windows, rooms) a storey up
    // in place of their painted second storey. Cached per floor; returns whether any changed.
    bool refreshUpperMeshes();
    uint64_t levelLookSignature(size_t level) const;   // what changes how a stored floor looks (panes, doors, walls)
    bool upperDrawnOver(double x, double y) const;      // building at (x, y) has its upper floor drawn for real
    struct WallMeshBuilder;
    void appendWorldSurfaces(w3d::MeshData& m, const std::vector<IRect>& floorHoles, const std::vector<IRect>& ceilHoles) const;
    void wallLook(size_t i, w3d::Mat& mat, uint32_t& rgb) const;
    // A doorway's look: the wall over it (the neighbouring wall's, or a steel plate on a sealed gate) and its casing.
    struct DoorwayLook { w3d::Mat mat; uint32_t rgb; w3d::Mat trimMat; uint32_t trim; };
    DoorwayLook doorwayLook(bool sealed, int neighbourWall) const;
    void appendWorldWall(w3d::MeshData& m, size_t i, int hiddenUpper = -1) const;
    // A tree's or hedge's mesh (thousands of leaf cards on a map) depends only on its wall and, for a scanned tree,
    // on how far the player was (its detail band): kept per wall index so a static rebuild (a pane broken) copies
    // it instead of building every leaf card again (#22). Replaced when the wall at that index differs.
    struct FoliageChunk {
        IRect r{};
        uint8_t tint = 0;
        float height = -1;
        int mat = -1, band = -1, hidden = -2;
        std::vector<w3d::Vert> v;
        std::vector<uint32_t> idx;
    };
    mutable std::vector<FoliageChunk> foliageCache_;
    void appendWorldOpenings(w3d::MeshData& m, int hiddenUpper = -1) const;
    void appendDecor(w3d::MeshData& m) const;
    void appendCeilingLights(w3d::MeshData& m, const std::vector<IRect>& ceilHoles) const;
    void appendWarehouseRoofs(w3d::MeshData& m) const;   // trusses, purlins and skylights under a hall's roof (#192)
    void appendAdjacentFloors(w3d::MeshData& m) const;
    void buildWorldMesh(w3d::MeshData& m, int hiddenUpper = -1) const;    // walls, props, floors, ceilings, windows (rebuilt on change)
    void addAtmosphere(w3d::MeshData& m) const;
    void addFacadeDetail(w3d::MeshData& m, size_t wall, uint32_t rgb, float top, bool storey) const;
    int outdoorFace(size_t wall) const;   // which face is out of doors: +1 the high side, -1 the low side, 0 neither or both
    void buildDynamicMesh(w3d::MeshData& m) const;  // doors
    uint64_t worldSignature(bool instanced = false) const;
    void fillWorldCamera(w3d::View& v) const;
    void fillWorldView(w3d::View& v) const;
    void drawWallColumn(int ray, int horizon, double ex, double ey);
    void drawClassicStairwell(int horizon, Vec2 eye);
    void drawDoorColumn(int i, int horizon, double ex, double ey, double rayAngle, const RayHit& hit, const LowHits& low,
                        int clipY0, int clipY1);
    // faceHint >= 0 draws the wall as a lintel over a doorway: 0 when the wall runs along X (its face looks along
    // Y), 1 when it runs along Y; glass panes are skipped.
    void drawWallSlice(int ray, int horizon, double ex, double ey, double rayAngle, const RayHit& hit, int clipY0,
                       int clipY1, int level, const LowHits& low, int faceHint = -1);
    // The wall above each doorless opening the ray passes through before `limit`: without it the opening is a hole
    // to the sky, and the second storey of a building has a gap over every entrance.
    void drawArchLintels(int ray, int horizon, double ex, double ey, double rayAngle, double limit);
    void drawLowCover(int ray, int horizon, double ex, double ey, double rayAngle, const LowHits& low, double limit,
                      int clipY0 = 0, int clipY1 = cfg::HEIGHT);
    int capRgb(int wallIdx, int wx, int wy) const;
    void restoreNearer(Canvas& g, double x0, double y0, double x1, double y1, double depth, bool otherFloor = false);
    void appendWorldEffects(w3d::MeshData& mesh) const;
    void drawParticles(Canvas& g) const;
public:
    // Height on screen a wall-high thing at this depth would have. Grows like the walls do all the way in, so a
    // soldier you walk up to keeps filling more of the screen instead of stopping at a cap (testable).
    static double enemyWallHeight(double projScale, double depth);
    static double enemyCullAngle(double distance);   // margin past the view edge for drawing a soldier (testable)
    // (enemyWallHeight and enemyCullAngle are in GameView.cpp.)
    // Does a soldier's body (middle at screenX, feet at feetY, this tall) reach into the round scope window of radius lensR?
private:
    void drawFireballs(Canvas& g) const;
    void drawSmoke(Canvas& g) const;
    void drawSmokeVeil(Canvas& g) const;
    void drawThirdPersonPlayer(Canvas& g);
    void drawGrenades(Canvas& g) const;
    // How bright a grenade lying or flying at (x, y) is drawn (0.42..1.1): the scene's light there, lifted by the
    // flashlight beam when it is in it, as soldiers are.
    double flashlightAt(double x, double y, double height) const;
    double thrownGrenadeLit(double x, double y, double height = 0.06) const;
    void drawItemDrops(Canvas& g) const;
    void drawDoorHints(Canvas& g) const;
    void drawDoorHintAt(Canvas& g, int idx, int x, int y) const;
    void drawWorldInteractionHints(Canvas& g) const;
    // C09a/C09e (OGRE frame, GameActorRender.cpp): legacy drawOneEnemy's awareness mark over each living soldier on
    // this floor and a sniper's scope glint, placed through the world camera (w3d::project). Only soldiers the walls
    // leave partly in sight (partlyVisible, as drawEnemies), never one on another floor.
    struct WorldActorMark {
        const Enemy* enemy = nullptr;
        double x = 0, top = 0, bodyH = 0;   // screen x over his head, the marker's top, his height on screen (pixels)
        bool glint = false;                 // a sniper taking aim: his scope at (gx, gy)
        double gx = 0, gy = 0, aim = 0;     // aim: how far the aim has built (0..1)
    };
    void worldActorMarks(const w3d::View& view, std::vector<WorldActorMark>& out) const;
    void drawWorldActorMarks(Canvas& g) const;
    // C06a: whether the gun or blade in hand covers this screen pixel (the OGRE HUD draws over the first-person pass,
    // so marks the gun would hide in legacy are skipped). A coverage mask made at most once a frame, on first use.
    bool heldItemCovers(double x, double y) const;
    mutable m3::RasterOut heldCover_;
    mutable double heldCoverStamp_ = -1;
    mutable bool heldCoverAny_ = false;
    // The glint (and the faint laser towards you) of a sniper's scope at (gx, gy); size from his height on screen.
    void drawSniperGlint(Canvas& g, double gx, double gy, double bodyH, double aim) const;

    // ---- GameActorRender.cpp (partlyVisible and glassOnRay: GameView.cpp) ----
    bool partlyVisible(Vec2 from, double x, double y) const;
    // Glass a ray from the eye (world direction, z up) goes through before it has covered maxDist over the ground: a
    // car's cabin with its windows in, or a window pane still in its frame. 0 for none, else the glass colour
    // (0xRRGGBB) with its opacity (0..255) in the top byte. `only`: the walls to look at (all when null).
    uint32_t glassOnRay(double dx, double dy, double dz, double maxDist, const std::vector<int>* only = nullptr) const;
    // The same from a given eye (eye() and its height cost a free-space search each; E06a asks once per effect).
    uint32_t glassOnRayFrom(Vec2 e, double eyeZ, double dx, double dy, double dz, double maxDist,
                            const std::vector<int>* only) const;
    // Tints the pixels of a soldier drawn at (wx, wy) that are seen through such glass (rgba: the rasterised figure).
    void tintBehindGlass(std::vector<uint32_t>& rgba, int x0, int y0, int w, int h, const m3::Camera& cam, double tilt,
                         double wx, double wy) const;
    // A point sprite at slid-picture (x, y) and depth lies behind scenery drawn nearer at that pixel (GPU frames).
    bool pixelHidden(double x, double y, double depth) const;
    void drawEnemies(Canvas& g);
    void drawOneEnemy(Canvas& g, double distance, int screenX, const Enemy& enemy, double drop = 0);
    void drawAlertMarker(Canvas& g, int screenX, int topY, int size, const Enemy& enemy) const;
    void drawOffscreenDetection(Canvas& g) const;   // #860: edge arrows for soldiers noticing you off screen
    void drawSoldierShadow(Canvas& g, const SoldierPose& pose) const;
    // The 3D soldier standing at world point (wx, wy), feet `feetDrop` units below the eye, facing `facing`; place
    // adds a topple (dead) as rotZ and a squash. Hidden by nearer scenery pixel by pixel.
    void drawSoldier3D(Canvas& g, const SoldierPose& pose, const SoldierLook& look, double wx, double wy,
                       double feetDrop, double facing, double topple, double squash, bool otherFloor = false) const;

    // ---- GameGunRender.cpp ----
    void drawTracers(Canvas& g) const;
    // How an enemy tracer looks at a depth (world units): core and glow widths in pixels and their opacities (#167).
    struct TracerLook {
        double core, glow;
        int coreAlpha, glowAlpha;
    };
    static TracerLook tracerLook(double depth) {
        const double d = std::max(1.0, depth);
        TracerLook l;
        l.core = std::clamp(540.0 / d, 0.7, 1.8);
        l.glow = l.core * 2.6;
        l.coreAlpha = static_cast<int>(235 * std::clamp(1.0 - (d - 800.0) / 2400.0, 0.35, 1.0));
        l.glowAlpha = l.coreAlpha * 35 / 100;
        return l;
    }
    // ---- GameViewmodel.cpp ----
    gunmodel::Params viewmodelParams() const;
    void aimBarrelAtCrosshair(gunmodel::Pose& pose, const gunmodel::Result& gun) const;
    m3::Xform viewmodelPose(const gunmodel::Result& gun) const;
    double viewmodelDrop() const;
    // What drawViewmodel draws: the gun built for this moment, its pose, camera and light.
    struct ViewmodelSetup {
        // The cached build, shared: a frame holds it without copying (it was 8.4 MB a frame, #204); a rebuild swaps
        // in a new one, so a worker still rasterising the old frame keeps a whole model.
        std::shared_ptr<const gunmodel::Result> gun;
        m3::Xform xf;
        m3::Camera cam;
        m3::Light light;
    };
    ViewmodelSetup viewmodelSetup() const;
    // The gun in hand (rebuilt when its parts change). The reference is valid until the next heldGun() or
    // viewmodelSetup() call, which may swap in a new build; hold ViewmodelSetup::gun to keep one longer.
    const gunmodel::Result& heldGun() const;
    // ---- GameGunRender.cpp ----
    // The gun in hand rasterised ahead of drawViewmodel, while the GPU draws the world (see prepareViewmodel).
    struct ViewmodelPrep;
    std::shared_ptr<ViewmodelPrep> vmPrep;
    unsigned long renderSerial = 0;   // counts render() calls: a prepared gun belongs to one
    bool hudThisFrame = false;        // render() (with the HUD) is drawing, not the menu backdrop
    void prepareViewmodel();
    bool laserBeamShown() const;
    void drawViewmodel(Canvas& g) const;
    // A held gun, knife or gunsmith model through the depth-buffered rasteriser: per-pixel light, highlights,
    // smooth edges.
    void drawHeldModel(Canvas& g, const m3::Model& model, const m3::Xform& xf, const m3::Camera& cam, m3::Light light) const;
    void drawShell(Canvas& g, const m3::Camera& cam, const m3::Light& light) const;

    // ---- GameHud.cpp ----

    void drawStatusCard(Canvas& g);
    void drawNoiseMeter(Canvas& g);
    void drawMinimap(Canvas& g) const;
    void drawBigMap(Canvas& g) const;

    // ============================================================
    // GAME STATE
    // ============================================================

    Audio& audio;
    std::string assetsDir;
    GameOptions options;
    Rng rand;     // gameplay: everything that changes the simulation (spread, AI choices, map events ...)
    // Presentation only: which sample plays and its pitch, synthesised tones, and visuals that hang on a setting
    // (gore). Sound only draws when samples loaded, so on `rand` a seed played out differently with and without a
    // sound device (#220). Nothing drawn from here may change the simulation. (Particles that always spawn, such as
    // sparks, debris and smoke, still draw from `rand`: they run the same whatever the sound or settings.)
    Rng fxRand;

    Player player;
    int mapW = cfg::MAP_W, mapH = cfg::MAP_H;   // size of this map
    std::vector<IRect> walls;
    std::unordered_set<int> brokenPanes;   // wall index * 64 + pane (see world/Windows.h)
    std::unordered_map<int, double> paneAge;   // seconds since a pane broke, while its pieces are still falling out
    std::vector<WallMat> wallMat;
    // ---- lights (GameLights.cpp) ----
    struct LightFixture {
        double x, y, radius;
        bool street;    // a lamp on a post (lit only after dark); otherwise a ceiling light
        int wall;       // the lamp's wall, or -1
        bool broken;
        bool flood = false;   // a floodlight mast by the compound: further reach, whiter light
    };
    std::vector<LightFixture> lights;
    // ---- security cameras (GameCameras.cpp) ----
    // A camera on an interior wall pans back and forth. Seen by it for long enough, you set off the alarm: the
    // nearest squad gets a rough position, like a radio call. It can be shot out.
    struct SecurityCam {
        double x = 0, y = 0;
        double mount = 0;       // straight out from its wall, into the room
        double phase = 0;       // where it is in its pan
        double aim = 0;         // where it looks now
        double seen = 0;        // 0..1: how close it is to raising the alarm
        double cooldown = 0;    // s until it can raise the alarm again
        bool fixed = false;     // does not pan (tests)
        bool dead = false;
        bool known = false;     // the player has had it in view (the CLASSIC minimap shows it)
        bool sees = false;      // the player is in its view right now
    };
    std::vector<SecurityCam> cams;
    void buildCameras();
    void updateCameras(double dt);
    bool camSees(const SecurityCam& c, double* rate = nullptr) const;   // the player is in its cone with a clear line
    void camAlarm(SecurityCam& c);
    bool shootCamerasAlong(double x0, double y0, double x1, double y1, double height01);
    void breakCamera(SecurityCam& c);
    void breakCamerasNear(double x, double y, double radius);
    std::vector<int> lightCell;         // per wall-grid cell: the ceiling light drawn in it, or -1
    std::vector<uint8_t> lightNominal;  // light on each cell with everything working
    std::vector<uint8_t> darkGrid;      // light lost to broken fixtures, 0..255
    std::vector<int> wallLight;         // per wall: the street lamp's light index, or -1
    std::vector<float> wallHp;   // remaining hit points of destructible props (<= 0: indestructible or gone)
    bool navDirty = false;       // a prop was destroyed: the walkable grid needs rebuilding
    std::vector<uint8_t> wallTint;
    std::vector<float> wallHeight;
    std::vector<uint8_t> paint;  // floor decals (MapLayout::paint)
    std::vector<Door> doors;
    std::vector<IRect> arches;   // doorless openings (see MapLayout::arches)
    std::vector<Decor> decor;    // non-blocking room dressing (see MapLayout::decor)
    std::vector<Zone> zones;
    ZoneType baseZone = ZoneType::Street;
    std::vector<uint8_t> zoneGrid;  // ZoneType per GRID_CELL cell
    std::vector<std::pair<Vec2, double>> clearedSearchSpots;   // spots the squad checked, and when (#180)
    std::vector<Vec2> chokepoints;
    Vec2 levelSpawn;
    // The walled compound inside the open country (MapLayout::compound); empty on a hand-built map.
    IRect compound{};
    std::vector<MistBank> mist;
    std::vector<Enemy> enemies;
    std::vector<Grenade> grenades;
    std::vector<SmokeCloud> smokes;   // every floor's (each knows its level); they run out on their own
    std::vector<ItemDrop> itemDrops;   // things dropped from the backpack, on the floor
    int nextEnemyId = 1;
    std::vector<Ping> pings;
    std::vector<Bullet> bullets;
    std::vector<Bullet> enemyBullets;
    std::vector<SpentStreak> spentStreaks;   // streaks of rounds that have just struck (see effects/Effects.h)
    void leaveStreak(const Bullet& bullet);
    static double streakLength(const Bullet& b, double headX, double headY, bool& fromGun);
    bool drawStreak(Canvas& g, double x, double y, double h, double angle, double len, double tailH, bool fromGun,
                    double alpha, Vec2& barrel, bool& barrelKnown) const;
    std::vector<Particle> particles;
    struct Fireball {
        double x, y, t;
        double size;         // 1 = grenade
        uint32_t seed = 0;   // shapes its puffs (effects/Blast.h)
        double rise = 0;     // storeys over the player's floor (gone off on another floor while it ran, #31)
        bool outside = false;   // source floor zone, captured before restoring the player floor
    };
    std::vector<Fireball> fireballs;   // blasts that are still burning and smoking
    uint32_t blastSeed_ = 0x2545F491u;   // advanced by each blast (addBlastEffect)
    int difficulty_ = difficulty::REGULAR;
    audiomix::Mixer mixer;                  // ducking and the voice limit (#175)
    double trauma = 0;                 // 0..1 camera shake, dying away (#148): the picture's jolt and roll grow as its square
    void addTrauma(double t) { trauma = std::min(1.0, trauma + t); }
    void addBlastEffect(double x, double y, double size);
    void spillBlood(double x, double y, double fromX, double fromY, double amount, bool big);   // gore setting
    // Stain the floor cell at a world point (and sometimes a neighbour). Only cells in sight of `from` along the floor
    // are stained (default: the point itself), so blood never spreads under a wall into the next room.
    void stainBlood(double wx, double wy, int spread, const Vec2* from = nullptr);
    void scorchGround(double x, double y, double size);
    std::vector<Impact> impacts;
    std::string mapName;

    InputState input;

    // Small transient message under the crosshair ("FIRE: BURST", ...).
    std::string hudMsg;
    double hudMsgT = 0;

    // Set on a fresh trigger press and consumed by the update loop. Drives
    // SEMI and BURST fire modes.
    bool triggerEdge = false;
    bool dryClicked = false;   // the empty gun has clicked for this pull (reset on release or a fresh press)

    // When the last round went, in simulation time (timeNow). The next may go the gun-in-hand's fire delay later, so
    // held fire keeps the table rate at any frame rate and a fast gun drawn after a slow one is not held up by it.
    // A round is timed when it fell due (never before the start of the step it fires in, so time off the trigger does
    // not bank rounds); one fired outside a step (a click, between frames) is timed now (#117).
    double lastShotAt = -1e18;
    double stepDt_ = 0;       // the updateGame step being run
    bool inStepFire_ = false; // the trigger block is firing the rounds due inside this step
    double nextShotDue() const { return lastShotAt + wdef().fireDelay; }
    double firedT = -10;  // game time of the player's last shot
    double muzzle = 0;
    double flashRot_ = 0, flashScale_ = 1;   // this shot's own turn and size of the muzzle flash (#162)
    muzzleflash::Shape flashShape() const;   // from the device on the gun in hand
    // The flash's triangles in the viewmodel's view space (empty when no flash shows this frame).
    void muzzleFlashTris(const gunmodel::Result& gun, const m3::Xform& xf, std::vector<muzzleflash::Vert>& out) const;
    double recoil = 0;
    double recoilV = 0;   // its speed on the class spring (loadout::recoilSpring)
    double recoilPitch = 0;
    double recoilYawV = 0;      // sideways kick velocity (rad/s), random with a slow drift across a burst
    double climbed = 0;         // how far the muzzle has climbed since the burst began (partly pulled back after)
    double bloom = 0;           // extra spread built up by a burst, in shares of the gun in hand's base spread (bal::BLOOM_*)
    double climbedYaw = 0;      // how far the sideways kick has turned you, owed back the same way (signed, rad)
    double sinceShot = 9;       // seconds since the last round left the barrel
    int burstShots = 0;         // rounds in the current burst: recoil builds up
    double inspectT = -1;      // seconds into the gun inspection, -1 when not inspecting
    int inspectSlot = -1;
    bool aimLatched = false;   // B pressed: aiming until B again (see toggleAim)
    // TOGGLE modes (#74): setInput turns presses of the held keys into these switches (applyToggles).
    InputState rawInput_;      // the keys as last given, for the press edges
    bool crouchLatch_ = false, sprintLatch_ = false, leanLeftLatch_ = false, leanRightLatch_ = false;
    InputState applyToggles(const InputState& raw);
    struct BulletHole {
        float x, y, z, nx, ny;   // on the face of a wall or prop, facing out
        int wall;
        bool blood = false;      // a blood splatter (gore setting), not a bullet hole
        float born = 0;          // #895: timeNow when it was made (blood darkens as it dries)
        WallMat mat = WallMat::Concrete;   // what it is in: the decal's colours (#126)
    };
    void storeBulletHole(const BulletHole& h);
    void addGroundDivot(double x, double y, double height);
    std::vector<BulletHole> bulletHoles;   // drawn on the 3D world, oldest first (the oldest away from you is dropped)
    // What is left on the floor of a prop that was destroyed (#170): flat and out of collision, sight and bullets.
    struct Wreck {
        IRect r;
        WallMat mat;
        bool steel;       // a steel cabinet (a Desk with kTintCabinet)
        float z;          // the floor under it (world units)
        uint32_t seed;
    };
    std::vector<Wreck> wrecks;
    double gait = 0;   // the third-person body's leg phase (see gaitRate)
    motion::Spring gunBobX, gunBobY, gunRoll, gunKick, gunDrive;
    double bobX = 0;
    double bobY = 0;
    double swayX = 0;
    double swayYaw = 0, swayYawV = 0;       // the held gun trailing a turn: a damped spring on its yaw (rad) (#164)
    double swayPitch = 0, swayPitchV = 0;   // ...and on its pitch
    double gunTuck = 0;                     // 0 free .. 1 pulled back and lowered against a wall (#221)
    double strafeRoll = 0;                  // the gun tilting as you step sideways (rad)
    double swayY = 0;
    double timeNow = 0;
    double backdropYaw_ = 0;
    double slideKick = 0;
    brass::Pool brass_;                      // spent cases in the air, in view space (#152)
    double brassYaw_ = 0, brassPitch_ = 0;   // the view they were last stepped in
    // Throws a case from the held gun's ejection port (none from a revolver); r1, r2 random 0..1.
    void ejectCase(double r1, double r2);

    // ADS state: 0 = hip, 1 = fully aimed. Eased in updateGame().
    double ads01 = 0;
    bool showBigMap = false;
    // Over-the-shoulder camera. Gameplay still belongs to the player
    // position; only the rendering camera moves behind the operator.
    bool thirdPerson = false;
    double orbitYaw = 0, orbitPitch = 0;   // third-person camera swing
    bool orbitHeld = false;                // being dragged this frame

    // ---- door interaction ----
    int pickDoor = -1;
    double pickProgress = 0;
    bool interactLatch = false;
    int arrestId_ = -1;        // the soldier being restrained (Enemy::id), or -1
    double arrestT_ = 0;
    double shoutCd_ = 0;

    // ---- feedback / stats ----
    loadout::Loadout kit;
    env::Setting envChoice;     // what was asked for (-1 = random)
    env::Setting envResolved;   // what this map actually has
    env::Look envLook;
    double flashLevel = 0;      // lightning brightness 0..1
    double reflashT = 0;        // second flicker of a bolt
    double nextBolt = 6;
    double thunderMaskT = 0;    // thunder is rolling: noise is masked
    struct Thunder {
        double delay;
        bool close;
    };
    std::vector<Thunder> thunders;
    // The background noise floor never sits still: a slow wander plus passing events (gusts, aircraft, traffic,
    // downpour surges). It is added to every soldier's hearing threshold (a lull lets them hear more, a roar
    // covers a shot), a third as much indoors. Own tiny generator so the game's random stream is untouched.
    double ambientDb = 0;
    double rainIndoor = 0;   // 0 outside .. 1 under a roof: hides the falling rain and muffles its sound
    bool playerIndoors() const { return !outdoor(zoneAt(eye().x, eye().y)); }
    double rainMuffle() const { return 1.0 - 0.75 * rainIndoor; }
    double ambientClock = 0;
    double ambientEventT = 0, ambientEventLen = 1, ambientEventDb = 0, nextAmbientEvent = 6;
    int ambientEventKind = -1;   // 0 gust, 1 aircraft, 2 traffic, 3 downpour surge
    double ambientBed = 0;       // how loud the event's own sound is asked to be, 0..1 before the volume settings (#102)
    double ambientPan = 0;       // ... and where it is (an aircraft crosses from one side to the other)
    double ambientPanDir = 1;
    static double ambientBedLevel(double u, double eventDb, double muffle);   // swell 0..1 at event share u
    void updateAmbientBeds();
    uint32_t ambientSeed = 12345;
    double ambientRand() {
        ambientSeed = ambientSeed * 1664525u + 1013904223u;
        return (ambientSeed >> 8) / 16777216.0;
    }
    void updateAmbient(double dt);
    void updateMusic(double dt);   // the mission score's level and its stingers (#174; GameSound.cpp)
    music::Intensity music_;
    bool musicDeathPlayed_ = false;
    // Gunshot environment tails (#78): the space round the player and the tails waiting to play.
    shotspace::Space shotSpace() const;
    struct PendingSound {
        SampleId id;
        double t, volume, pitch;
    };
    std::vector<PendingSound> pendingSounds_;
    // Distant fire is heard late (#02): the source is held until its sound has crossed the distance, then playAt runs.
    struct PendingAt {
        SampleId id;
        double t, x, y, volume, range, pitch;
    };
    std::vector<PendingAt> pendingAt_;
    // Footstep room acoustics (#10): the space the player is in, re-read at most every half second of timeNow.
    shotspace::Space stepSpace_ = shotspace::Space::Room;
    double stepSpaceT_ = 0;   // timeNow when the space is next re-read
    void updatePendingSounds(double dt);
    std::array<float, ambient::BED_COUNT> ambientBedLevels() const;   // the ambient beds for here and now (#169)
    const char* ambientEventName() const;
    // Total rise of the noise floor outdoors right now, dB: weather, ambient events and rolling thunder.
    double noiseFloorRise() const { return envLook.hearingDb + ambientDb + (thunderMaskT > 0 ? bal::THUNDER_MASK_DB : 0.0); }
    Profile profile_;
    attach::Fit slotFit[2];   // what each slot wears this mission (taken from the profile at deployment)
    loadout::WeaponDef slotDef[2] = {loadout::def(loadout::M4), loadout::def(loadout::M9)};   // with attachments
    bool magIn[2] = {false, false};   // each slot's magnifier is flipped in (slotDef already includes its zoom)
    settings::Settings settings_;
    bool nvgOn = false;
    double nvgCharge = 1.0;   // night-vision battery 0..1 (core/NvgBattery.h), full at the start of a mission
    bool nvgShader_ = false;
    double lastDt_ = 1.0 / 60;   // the last updateGame step (lens persistence)   // this frame the lens shader draws the night vision (else the old CPU tint and mask)
    double throwT = 0;  // utility throw animation (seconds left)
    // Sniper scope: sway and holding your breath (Shift) to steady it.
    double breathLeft = 3.0;
    bool breathHeld = false;
    bool breathSpent = false;   // #741: ran out holding it: no hold again until the key is released
    double scopeSwayX = 0, scopeSwayY = 0;
    int scopeStep = 0;   // variable scope: 0 highest magnification, 1 and 2 progressively lower
    SmoothGovernor smoothGov_;   // edge smoothing of the GPU world (core/Smoothing.h)
    mutable double closeDetailDist_ = 1e18;
    // The held gun's last build and the parameters it was built from (heldGun, GameViewmodel.cpp).
    mutable std::shared_ptr<const gunmodel::Result> heldGun_ = std::make_shared<const gunmodel::Result>();
    mutable std::vector<uint8_t> heldGunKey_, gunKeyScratch_;
    mutable heldgun::Mesh heldMesh_;          // heldGun_ as GPU triangles (C06c: rebuilt with it)
    mutable bool heldMeshValid_ = false;
    mutable m3::Model meleeModel_;
    mutable heldgun::Mesh meleeMesh_;         // the melee weapon in hand as GPU triangles
    mutable std::vector<uint8_t> meleeMeshKey_;
    bool heldOnGpu_ = false;                  // drawHUD on the OGRE path: the first-person pass draws the 3D items
    mutable bool heldGunValid_ = false;   // drawEnemies: soldiers no further than this get close-up detail
    int lpvoStep = 2;    // the LPVO's power: starts at the low end (2: no zoom), the wheel turns it up
    int throwKind = 0;
    // ---- equipped utility / trajectory preview ----
    bool utilEquipped = false;
    bool gDown = false;
    bool meleeEquipped = false;   // the melee weapon is in hand (click swings)
    bool medEquipped = false;   // a medkit is in hand (click uses it)
    double gDownT = 0;
    static bool cookable(int type) { return type == loadout::UTIL_FRAG || type == loadout::UTIL_FLASH; }
    double cookT() const { return gDown && utilEquipped && cookable(player.utilSel) ? gDownT : 0.0; }   // #166
    double equipAnim = 0;     // 0 gun up .. 1 grenade up
    double sprint01 = 0;      // 0 gun up .. 1 carried low and canted for a sprint (#132)
    double sprintRecoverT = 0;   // seconds until the gun is up out of a sprint and can fire or aim (loadout::sprintToFire)
    bool sprintShotQueued = false;   // the trigger was pulled before the gun was up (sprint or swap): it fires once up,
                                     // if the same trigger is still held on the same gun with nothing else in hand
    bool queuedSpace = false;        // ...pulled with the space bar (a three-round burst)
    int queuedWeapon = -1;           // ...on this gun
    double swapT = 0, swapTotal = 0; // the gun just switched to is still coming up (loadout::drawTime) (#130)
    double swapDip() const { return swapTotal > 0 ? swapT / swapTotal : 0.0; }
    bool sprintPoseHold = false;     // screenshots (--sprint): keep the sprint pose
    struct TrajPt {
        double x, y, h;
    };
    std::vector<TrajPt> traj;
    std::vector<TrajPt> trajBounces;   // where the previewed throw bounces
    Vec2 trajLanding{0, 0};
    double trajLandingH = 0;
    // Run a throw to the end of its fuse (or the preview limits) with stepGrenadeBody; the path every few steps,
    // the bounce points, and where it ends up.
    void simulateThrow(Grenade g, std::vector<TrajPt>& path, std::vector<TrajPt>& bounces, TrajPt& end) const;
    std::string deathCause;
    double pumpT = 0;   // shotgun pump cycle (seconds left)
    bool pumpSoundDone = true;
    // Bolt action: boltOwed[slot] after a shot until the bolt has been worked; boltT seconds into the stroke (counting
    // from -BOLT_DELAY; 0 = not running). A swap or a reload stops the stroke; it starts again with the gun in hand.
    bool boltOwed[2] = {false, false};
    int revolverLive = 0;    // revolver reload: live rounds left in the cylinder when it was opened
    int reloadStage = 0;        // magazine reload: the next ReloadEvent due (#93)
    uint8_t reloadEvents = 0;   // ... and a bit per ReloadEvent played this reload
    int revolverStage = 0;   // revolver reload: 1 swung out, 2 cases out, 3 swung shut (for the clicks)
    double boltT = 0;
    int boltStage = 0;   // sounds and the case already done this stroke
    bool boltAction() const { return loadout::traits(player.slotWeapon[player.weapon]).action == loadout::Action::Bolt; }
    bool boltCycling() const { return boltAction() && boltOwed[player.weapon]; }
    void updateBolt(double dt);
    double boltLift() const;   // handle turned up 0..1
    double boltBack() const;   // cm drawn back
    double hitMarkerT = 0;
    bool hitMarkerKill = false;
    bool hitMarkerHead = false;   // the last hit was to the head (a gold marker with a pip, a higher tick)
    double lastHitPitch = 1.0;
    // Being hurt, shown without a health bar (core/Injury.h): drops on the lens, the look, breathing and heart.
    injury::LensDrops lensDrops;
    double hurtPulse = 0;   // 1 right after a hit, decaying
    double suppressionLevel = 0;   // 0..1, raised by enemy rounds cracking past you, fading over seconds (core/Suppression.h)
    camfeel::State camFeel_;       // purely presentational shake/jolt/head-bob/damage-dir/hit-pulse state
    double strain = 0;      // how hard and how recently you were hurt, decaying over seconds
    double exertion = 0;    // 0..1, builds while sprinting
    double sweatT = 0;      // seconds to the next bead of sweat
    double rainAcc = 0;     // raindrops owed to the visor
    double heartPhase = 0;  // 0..1 through the current beat
    double breathT = 0;     // seconds into the current breath
    bool breathOut = false; // the next breath sound is the exhale
    int breathPick = 0;
    struct FeedItem {
        std::string text;
        double t;
    };
    std::vector<FeedItem> killFeed;
    int kills = 0;
    int shotsFired = 0;
    int shotsHit = 0;
    double aliveTime = 0;
    double fadeIn = 1.0;

    // Seconds left on the yellow "shot fired" crosshair flash.
    double crossFlashT = 0;

    double pendingLook = 0;
    double pendingPitch = 0;
    double filteredLook = 0;
    double filteredPitch = 0;

    double velX = 0;
    double velY = 0;

    // ---- software renderer buffers ----
    std::vector<double> zbuffer;
    double classicEyeHeight_ = 0.5;  // captured once before the parallel wall pass
    std::vector<uint32_t> worldPx;    // 0x00RRGGBB, written by the raycaster
    std::vector<uint32_t> worldRgba;  // RGBA8 copy uploaded to the GPU
    std::vector<float> pixDepth;      // per-pixel depth of walls / cover (sprite clipping)
    std::vector<float> groundDepth;   // depth of the pixels pixDepth leaves open because they show this floor's ground
    mutable std::vector<float> floorDepth;   // pixDepth with the ground in it: hides a soldier on another floor
    mutable std::vector<const Enemy*> gpuSoldierActors; // soldiers (and bodies) already drawn into the GPU world frame
    // The soldiers a GPU world draws this frame (GameWorld3D.cpp): enemies within reach and, in third person, the
    // player. With skins, each is a bone palette in `actors` and its rifle goes into `dynamic`; without, the whole
    // CPU-posed model goes into `dynamic`. Each enemy drawn is listed in gpuSoldierActors.
    // Dead enemies lying in their ragdolls are skinned along it too (C04). bodies (OGRE): also the fading ones and
    // the other floors' soldiers; without it (legacy, #211) only this floor's bodies not yet fading.
    void appendSoldiers(std::vector<w3d::SkinActor>& actors, w3d::MeshData& dynamic, bool skins, double reach = 850.0,
                        bool bodies = false) const;
    // C10: soldiers on another floor (C09d) are drawn only this near; each is a full skinned body, and through the
    // floors and walls between, little of a far one shows.
    static constexpr double kOtherFloorReach = 1500;
    // C10: the ocular's radius on screen while scoped (drawScopeReadouts sets its readouts just outside it); the scope
    // housing hides the world, and so the marks, beyond it.
    static constexpr double kScopeOcularRadius = 170;
    // C10b: every look a soldier of this game can wear (the enemies on all floors, and each type and variant a
    // reinforcement can bring), each also with the brighter hit flash colours; handed to the sink once per level.
    std::vector<w3d::SkinAppearance> soldierLooks() const;
    int soldierWarmLevel_ = -1;
    const void* soldierWarmSink_ = nullptr;
    std::vector<w3d::SkinActor> skinScratch_;   // syncDynamicMesh: the soldiers sent to the sink this frame
    mutable bool floorDepthFresh = false;
    const float* depthFor(bool otherFloor) const;   // pixDepth, or floorDepth for a soldier on another floor
    // A grenade (thrown, or lying where it was dropped) at (x, y), h wall heights up, `depth` its depth in pixDepth's
    // terms: faded into the fog and mist like a soldier there, and (depthTest) hidden where scenery is nearer (#50).
    gunmodel::GrenadeInWorld grenadeInWorld(double x, double y, double h, double depth, bool depthTest) const;
    std::unique_ptr<w3d::WorldRenderer> gpu;
    uint64_t gpuSignature = 0;
    // The static mesh without the upper floors seen from the street, and what it was built for (#31: those come and
    // go without rebuilding it). gpuBasePlaced_: its scanned-model placements, for an instancing renderer.
    w3d::MeshData gpuStaticBase_;
    uint64_t gpuBaseSig_ = 0;
    int gpuBaseBuilds_ = 0;   // (tests: how often the map's own mesh was built)
    std::vector<w3d::ModelPlacement> gpuBasePlaced_;
    w3d::MeshData gpuStatic, gpuDynamic, gpuVeil;
    // Upper floor: the ground level sunk a storey, seen out of the windows (buildBelowMesh). belowLevel is the
    // level it was built for (-1: build it again, e.g. after coming back up).
    w3d::MeshData belowMesh;
    struct UpperMesh {
        int level = -1;
        uint64_t sig = 0;
        IRect footprint;
        w3d::MeshData mesh;
    };
    std::vector<UpperMesh> uppers_;   // (on the ground only; see refreshUpperMeshes)
    // buildBelowMesh's results by (this floor, the other floor): the other floor's look signature and the mesh, so
    // walking up and down a flight does not rebuild it every time.
    std::map<std::pair<int, int>, std::pair<uint64_t, w3d::MeshData>> belowCache_;
    int belowLevel = -1;
    // The other floor drawn with this one (belowMesh): otherLevel (-1 none) a storey above (otherDz +1) or below (-1).
    // An upper floor always has the ground below it (windows and its stairwell); the ground or a basement gets the
    // floor its nearest staircase leads to while you are near one, seen through the stairwell.
    int otherLevel = -1, otherDz = 0;
    std::pair<int, int> wantedOtherFloor() const;
    bool tiltCam = false;         // the camera really tilts this frame (GPU world, not --classic)
    bool gpuFailed = false;       // the GPU renderer could not draw: the raycaster's slid view (and its pitch limit)
    bool canvasGl_ = false;      // the canvas can draw GL textures (renderScene sets it each frame)
    bool worldColourRead_ = true;   // worldRgba holds this frame's GPU picture (it is read back only when used, #205)
    bool gpuWorldFrame = false;   // this frame's world came from the GPU (only it draws the ground below a window)
    bool offFloorSim = false;           // a floor other than the one played is being run: the player is not on it
    std::vector<double> offFloorT, offSquadT;   // per level: time not yet simulated, and its own squad timer
    bool groundSwap = false;
    bool noFloorHearing = false;   // tests: noise does not call soldiers from other floors   // another floor is swapped in for a moment (strikeOtherEnemy)
    // Soldiers on the ground who heard gunfire out of an upper window: their id and the seconds before they set off
    // for the stairs (they look up first, so the one you are aiming at does not vanish mid-shot).
    std::vector<std::pair<int, double>> windowCallers;
    void updateWindowCallers(double dt);
    std::vector<uint32_t> gpuPaint, gpuZones;
    std::vector<uint8_t> gpuPaintKey, gpuZoneKey, gpuKeyScratch;   // the inputs gpuPaint / gpuZones were last built from
    std::vector<uint32_t> overlayBuf;
    std::vector<uint8_t> maskBuf_;   // restoreNearer's mask on the GPU path
    std::vector<double> viewDirX;
    std::vector<double> viewAngle;    // per screen column: absolute bearing of its ray
    std::vector<double> viewInvCos;   // 1 / cos(angle off the view axis): row depth -> distance along the ray
    std::vector<double> viewDirY;
    PixelImage wallTexture;
    PixelImage floorTexture;

    // ---- wall spatial grid (CSR layout) ----
    // Every point / ray-step / collision query touches only the 1-3 walls
    // in its own cell instead of scanning the whole list.
    int gridW = 1;
    int gridH = 1;
    std::vector<int> gridStart;  // gridW * gridH + 1 offsets into gridItems
    std::vector<int> gridItems;
    std::vector<int> wallX0, wallY0, wallX1, wallY1;

    // ---- AI: navigation, sound events, squad radio ----
    NavGrid nav;
    int pathBudget = 0;
    int longPathBudget = 0;   // searches this frame that may run to MAX_PATH_EXPAND (one)
    double longGate_ = 0;     // this frame's long search is for a soldier who has waited at least this long (#32)
    std::vector<SoundEvent> soundEvents;
    std::vector<float> soundField;
    double squadT = 0;
    struct RadioMsg {
        int from = -1;   // the reporter: a call dies with him
        int to;
        double delay;
        Vec2 pos;
        Voice line;
        int duty = 0;   // 0 check the report, 1 hold position
        double age = 0; // seconds since the call was made: how old its news is (#856)
    };
    std::vector<RadioMsg> radioQueue;

    // ---- noise meter (HUD) ----
    double meterDb = bal::NOISE_IDLE;     // displayed (smoothed)
    double meterPeak = bal::NOISE_IDLE;   // decaying target
    std::string meterLabel = "STILL";
    double meterLabelT = 0;
    HudFade slotFade_, scoreFade_, noiseFade_;   // the classic HUD's slot bar, score chip and noise words dim when idle (#127)
    double meterPulse = 0;
    double heardT = 0;      // an enemy registered the player's noise
    double alertedT = 0;    // ... and it made them alert

    // ---- audio ----
    struct Sfx {
        SampleId rifle = -1, pistol = -1, suppressed = -1, rifleFar = -1, explosion = -1;
        SampleId smg = -1, shotgun = -1, sniper = -1, revolver = -1, shotgunPump = -1, shotgunReload = -1, shotgunShell = -1;
        SampleId heartbeat = -1, breathIn[2] = {-1, -1}, breathOut[2] = {-1, -1};
        SampleId flashbang = -1, tinnitus = -1, whoosh = -1, thunderFar = -1, thunderClose = -1;
        SampleId doorOpen = -1, doorKick = -1, doorSlam = -1, magClick = -1, bulletWhiz = -1;
        SampleId ambient[3] = {-1, -1, -1};   // looped beds of the gust, aircraft and traffic events (#102)
        SampleId carEngine = -1;   // a 1.4 s engine run, replayed per driving car
        std::vector<SampleId> reloadStage[kReloadFamilyCount][kReloadEventCount];   // staged magazine reloads (#93)
        SampleId reloadPistol = -1;   // recorded magazine swap for pistols and SMGs (real/reload_pistol); -1 = use the rifle reload
        std::vector<SampleId> steps, playerImpacts, pain, death, enemyReload, radioStatic;
        // Synthesised sets (tools/make_gun_sounds.py, tools/make_step_sounds.py). Empty = fall back to the old samples.
        struct GunSet {
            std::vector<SampleId> in, out, far;   // reverb of a room, of open ground, and heard from a distance
        } guns[kGunClassCount];
        std::vector<SampleId> stepsOn[kSurfaceCount];
        std::vector<SampleId> hit, dryFire, glass, lockClick;
        std::vector<SampleId> impact[kImpactMatCount], ricochet;   // bullet impacts by material (#81)
        SampleId lockOpen = -1;
        SampleId uiClick = -1, nvg = -1, medkit = -1, stageClear = -1;   // recorded UI / feedback tones (-1 = synthesised tone)
        // Multiple takes per voice line to avoid repetition (index by voice set, then take)
        std::vector<std::vector<SampleId>> voice;
        std::vector<std::vector<SampleId>> radio;
    } sfx;
    double stepWindowT = 0;
    int stepsInWindow = 0;
    double impactWindowT = 0;
    int impactsInWindow = 0;
    double voiceGlobalCd = 0;
    VoiceLimiter voiceLimiter{bal::MAX_ENEMY_VOICES};

    // Door footprints refreshed whenever doors move, so raycasts (which run
    // on worker threads) read immutable data.
    struct DoorBox {
        IRect r;
        bool solid;
    };
    std::vector<DoorBox> doorBoxes;
    struct UpperFacadeRow {
        IRect wall;
        windows::Row row;
        int level;
    };
    std::vector<UpperFacadeRow> upperFacadeRows_;
    const windows::Row& upperWindowRowAt(double x, double y, bool xFace) const;
    std::vector<IRect> upperBuildings;   // ground floor: buildings with an upper floor (their doors get a second storey too)

    // ---- levels (GameLevels.cpp) ----
    // Everything that belongs to one floor of the map. The floor being played lives directly in the
    // members above; the others sit in a LevelData until the player takes the stairs.
    struct LevelData {
        // #760: radio calls made by soldiers on this floor while it runs in the background (simulateOtherFloors),
        // kept for its next turn instead of being overwritten by the played floor's queue.
        std::vector<RadioMsg> radio;
        std::string name;
        int kind = 0;                          // 0 ground, +1 upper floor, -1 basement
        IRect footprint;
        std::vector<windows::Row> windowRows;  // its window row cache (kept with it: floors are swapped every frame)
        const void* windowRowsKey = nullptr;
        size_t windowRowsSize = 0;
        std::vector<Stair> stairs;
        std::vector<IRect> walls;
        std::unordered_set<int> brokenPanes;
        std::vector<WallMat> wallMat;
        std::vector<float> wallHp;
        std::vector<uint8_t> wallTint;
        std::vector<float> wallHeight;
        std::vector<uint8_t> paint;
        std::vector<Door> doors;
        std::vector<IRect> arches;
        std::vector<Decor> decor;
        std::vector<Zone> zones;
        ZoneType baseZone = ZoneType::Street;
        std::vector<uint8_t> zoneGrid;
        std::vector<Vec2> chokepoints;
        std::vector<std::pair<Vec2, double>> clearedSearchSpots;   // (#180: each floor keeps its own)
        int gridW = 1, gridH = 1;
        std::vector<int> gridStart, gridItems;
        std::vector<int> wallX0, wallY0, wallX1, wallY1;
        std::vector<DoorBox> doorBoxes;
        std::vector<LightFixture> lights;
        std::vector<SecurityCam> cams;
        std::vector<int> lightCell, wallLight;
        std::vector<uint8_t> lightNominal, darkGrid;
        std::vector<uint8_t> shadeGrid;
        NavGrid nav;
        std::vector<Enemy> enemies;
        std::vector<SoundEvent> soundEvents;
        std::vector<Grenade> grenades;
            std::vector<ItemDrop> itemDrops;
        std::vector<Road> roads;
        std::vector<Car> cars;
        std::vector<BulletHole> bulletHoles;
        std::vector<Wreck> wrecks;
    };
    // A dead soldier's body falls and settles, against the walls and props of the floor it lies on: `level` is that
    // floor's stored data when it is not the one being played (nullptr: this one).
    void stepBody(Enemy& enemy, double dt, const LevelData* level = nullptr);
    template <class L> friend struct BodyWorld;
    std::vector<Road> roads;         // this level's roads (ground floor only)
    std::vector<Car> cars;
    std::vector<LevelData> levels;   // index 0 is the ground floor; the active slot is an empty shell
    int curLevel = 0;
    std::vector<Transit> transits;
    std::vector<Stage> stages;       // sections of a staged map; a standard map is one section (empty: free roam)
    std::vector<uint8_t> stageDone;
    std::vector<int> stageStart;     // soldiers each stage started with
    Vec2 extraction{0, 0};
    // ---- first-run tips (#94, GameStages.cpp) ----
    std::vector<int> hintQueue_;   // hints::Hint ids waiting to be shown, oldest first
    int hintNow_ = -1;             // the tip on screen (-1: none)
    double hintT_ = 0;             // ...seconds it stays
    void queueHint(int hint);      // once ever: skipped when the profile has seen it (marked seen once shown)
    void updateHints(double dt);
    std::vector<Objective> objectives_;   // the optional objectives of this staged map (ground floor)
    uint8_t contract_ = 0;                // objective::Contract of this map (#871)
    int contractPar() const { return bal::CONTRACT_PAR_PER_SECTION * static_cast<int>(stages.size()); }   // seconds
    bool contractOpen() const;            // there is one and it has not been failed
    struct Checkpoint {
        int stage = 0;               // the section it is in (0: none)
        Player player;               // where you stood, your health and your kit
        prog::MissionStats mission;  // the mission so far (its pot unpaid)
        int kills = 0, shotsFired = 0, shotsHit = 0;
        double aliveTime = 0;
        int money = 0, xp = 0;       // the profile's
        double nvgCharge = 1;
        std::vector<Objective> objectives;
    };
    Checkpoint checkpoint_;
    void takeCheckpoint(int stage);
    bool missionDone = false;
    prog::MissionStats mission_;   // this mission's money and experience by source (reset in loadLevel)
    double endT_ = 0;              // seconds since the mission was won or the player died
    int playedLayout_ = 0;
    Rng levelRand_;            // `rand` as it stood when the level in play was built (restartMap builds it again)
    int levelLayoutArg_ = -1;  // the layout asked of that build (-1: random, resolved from levelRand_)
    double bannerT = 0;              // seconds left showing a stage / mission banner
    std::string banner;
    std::string bannerRadio;   // the same news as a radio call (REALISTIC HUD: no money, no markers)
    std::vector<Stair> stairs;       // stairs on the floor being played
    std::string levelName;           // "GROUND FLOOR", "SECOND FLOOR", "BASEMENT"
    int levelKind = 0;
    IRect levelFootprint;
    double stairRise = 0;            // eye height on a staircase, in storeys over this floor (-1..1)
    double stairTread = 0;           // tread depth of the flight underfoot (0 off the stairs): the footstep stride there
    double stairDip = 0;             // the eye's small dip as each foot lands on a tread, in wall heights
    bool onStairs = false;           // standing on a flight (the eye may be below this floor or above its ceiling)
    double stairT = 0;               // time spent standing on a staircase patch
    bool stairLatch = false;         // just arrived: step off the patch before it works again
};
