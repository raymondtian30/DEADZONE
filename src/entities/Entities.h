#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "ai/Awareness.h"
#include "core/Balance.h"
#include "core/Config.h"
#include "core/MathUtil.h"
#include "core/Ragdoll.h"
#include "core/Random.h"
#include "core/Weapons.h"

// Something the player dropped from the backpack, lying on the floor: F picks it up again.
struct ItemDrop {
    double x, y;
    int kind;    // inv::Kind: Mag, Box, Medkit or Util
    int gun;     // Mag / Box: the weapon id the ammo is for
    int rounds;
    int util;    // Util: loadout::UtilType
};

// A stage objective lying on the ground floor (core/Objectives.h): an optional job, or the section's own goal.
struct Objective {
    int kind = 0;          // objective::Kind
    int stage = 0;         // the section it is in
    bool primary = false;  // the section's goal (#97): finishing it opens the gate; paid as the stage, not as a job
    double x = 0, y = 0;
    bool carried = false;  // intel: picked up (counts only if you extract)
    double plant = 0;      // cache: seconds of charge-planting done; data: seconds of download done (kept if you let go)
    double fuse = -1;      // cache: seconds left once planted (-1: no charge yet)
    bool done = false;     // finished and paid (intel: brought out; cache: destroyed)
};

struct Player {
    double x = 0;
    double y = 0;
    double angle = 0;
    double pitch = 0;
    double speed = bal::WALK_SPEED;
    double health = 100;
    bool crouched = false;
    double crouchAmount = 0;
    bool sprinting = false;
    double lean = 0;
    bool alternateStep = false;   // flips on each footfall for left-right sway
    double stepAccum = 0;     // step cycle as a phase, 0..1 of the current stride
    double stepSince = 0;     // distance walked since the last step
    double stepStopT = 0;     // seconds spent (nearly) stopped
    bool stepStopped = false; // the stop scuff has been handled for this halt
    // Two weapon slots (0 primary, 1 secondary); weapon is the active slot.
    int weapon = 0;
    int slotWeapon[2] = {loadout::M4, loadout::M9};
    int mag[2] = {30, 12};
    int reserve[2] = {240, 72};    // rounds in the spare magazines
    // Backpack (core/Pack.h): magazines carried (full or empty), loose rounds from ammo boxes, boxes carried.
    int backpack = 1;
    int magsHeld[2] = {8, 6};
    int loose[2] = {0, 0};
    int boxes[2] = {0, 0};
    // Manual load: thumbing loose rounds into an empty magazine (or the gun's own when there is none).
    double loadT = 0;             // seconds left (0: not loading)
    double loadTotal = 1;
    int loadRounds = 0;
    int loadSlot = 0;
    bool loadToGun = false;
    int loadLastMag = 0;          // the gun's magazine when loading began: firing interrupts
    double loadLastHp = 100;
    int fireMode[2] = {0, 2};
    int burstLeft = 0;
    int score = 0;
    // Utilities carried, by type (bag and belt together). The belt has three single-item slots (a type each, -1 empty);
    // utilHeld is the belt slot in hand and utilSel its type.
    int util[loadout::UTIL_COUNT] = {0, 0, 0, 0, 0};
    int utilSlot[bal::UTIL_EQUIP_SLOTS] = {-1, -1, -1};
    int utilHeld = -1;
    int utilSel = loadout::UTIL_FRAG;
    // Flashbang aftermath.
    double blindT = 0;      // seconds of white-out left
    double blindTotal = 1;  // the white-out's full length (for the fade)
    double deafT = 0;
    double concussT = 0;      // seconds of concussion left from a blast nearby (#155)
    double concussLen = 0;    // ...out of this many
    bool suppressors[2] = {false, false};   // a can fitted to the primary / the secondary (a muzzle attachment)
    bool reloading = false;
    double reloadT = 0;
    double reloadTotal = 1;       // length of this reload (a shotgun's depends on how many shells go in)
    bool shellReload = false;     // this reload loads shells one at a time (pump shotgun)
    int reloadShells = 0;         // shotgun: shells to load this reload
    int reloadLoaded = 0;         // shotgun: shells pushed in so far
    bool reloadRacks = false;     // shotgun: the gun was empty, so it is racked once the shells are in
    bool reloadEmpty = false;     // magazine gun: reloading from empty (slower, and the action is racked to chamber)
    bool reloadCommitted = false; // magazine gun: the new magazine is already seated this reload (a cancel keeps it)
    bool reloadRackDone = false;  // shotgun: the rack has been worked this reload
    double jumpH = 0;             // how high off the floor (0 = standing)
    double jumpV = 0;
    bool laserOn = true;          // a fitted laser sight is switched on
    bool flashOn = true;          // a fitted flashlight is switched on
    int medkits = 2;
    double healT = 0;             // seconds left using a medkit (0: not healing)
    bool holstered = false;       // hands empty: no gun in hand
    int melee = loadout::KNIFE;   // the blade or bar on your belt
    double meleeT = 0;            // seconds left in the swing
    bool meleeStruck = false;     // this swing has already hit (or missed)
    double knockVX = 0, knockVY = 0;   // thrown sideways by a car (decays)
    bool fallHurts = false;            // out of an upper window: the landing hurts (an ordinary drop does not)
    double carHitT = 0;                // just hit by a car: no second hit until this runs out
};

// What an enemy is currently trying to do. The awareness state says how
// alert it is; the tactic says how it acts on that.
enum class Tactic : uint8_t {
    Patrol,       // walk the patrol route
    Guard,        // sentry: hold a post and scan
    Investigate,  // walk cautiously to where a noise came from
    Pursue,       // quietly follow a moving noise
    Search,       // sweep around the last known position
    Assault,      // push toward the player while shooting
    Cover,        // hold a covered spot with a line of fire
    Flank,        // take a wide route to a side angle
    Ambush,       // wait in concealment covering a chokepoint
    Flee,         // get away from a grenade
    Retreat,      // broken morale: fall back toward a squad mate, away from the player
};

const char* tacticName(Tactic t);

// What kind of soldier (bal::typeStats has the numbers). Machine gunners and snipers hold a post.
enum class EnemyType : uint8_t {
    Rifleman,       // the standard soldier: accurate at mid range, manoeuvres
    MachineGunner,  // long suppressive bursts, slow to turn, tough; fights from a sandbag nest or a fixed post
    Sniper,         // one slow, heavy shot after a visible aim (scope glint, laser); stays in place
    Heavy,          // #855: a rifleman in plate armour and a heavy helmet: 120 HP, but his face takes 1.5x head damage;
                    // more common in later stages
};

// The gun model and pose a soldier of this type carries (0 rifle, 1 machine gun, 2 sniper rifle): a Heavy carries
// the rifle.
inline int enemyGunModel(EnemyType t) { return t == EnemyType::Heavy ? 0 : static_cast<int>(t); }

struct Enemy {
    // ---- identity ----
    int id = 0;
    bal::Personality personality = bal::Personality::Aggressive;
    int variant;
    int stage = -1;            // the section of a staged map this soldier belongs to (-1: none)
    EnemyType type = EnemyType::Rifleman;
    int nest = -1;             // the machine-gun nest (Game::nests) this gunner mans (-1: none)
    double aimT = 0;           // sniper: seconds the aim has been held on the target (the glint / laser grow)
    bool heliborne = false;    // came in on the reinforcement helicopter (Game::heliLand)
    bool hvt = false;          // the officer a Goal::Hvt section is opened by (#97)

    // ---- body ----
    double x, y;
    double vx = 0, vy = 0;
    double facing = 0;         // where the head / weapon points
    double health = 60;
    double maxHealth = 60;
    double radius = 18;
    double walk;               // walk-cycle phase (rendering)
    double flash = 0;
    double coverLean = 0;
    Vec2 peekFrom(double lean) const {
        return {x - std::sin(facing) * radius * lean, y + std::cos(facing) * radius * lean};
    }
    double crouch = 0;        // 0..1 ducked behind low cover (#120)
    double hitT = 0;          // a hit's jerk, counting down from bal::HIT_FLINCH_TIME (#137)
    double hitSide = 0;       // ...the way it twists him (-1..1: away from the side the round came from)
    double hitDip = 0;        // ...how far his knees give (a heavy hit drops him more)
    double muzzleT = 0;
    double wellSeen = 0;    // on another floor: how long the player has been in sight through a stairwell
    double wellShotT = 0;   // ...and the time to the next shot down (or up) it
    double raise = 0;
    double stun = 0;
    double stunCd = 0;         // until a hit can stun him again (#839)
    double blindT = 0;         // flashbanged: cannot see, stumbles, fires blind
    bool dead = false;
    double deathT = 0;
    double bodyLife = bal::BODY_DESPAWN_MIN;   // dead: seconds the body lies before it is cleared (BODY_DESPAWN_MIN..MAX, set on death)
    bool bodyFound = false;    // dead: a soldier has found this body (it raises the alert bar only once)
    rag::Ragdoll rag;          // dead: the body as a physics skeleton (x, y follow its pelvis)
    double knockVX = 0, knockVY = 0;   // thrown sideways by a car (decays)
    double carHitT = 0;                // just hit by a car: no second hit until this runs out
    double bleedDist = 0;              // wounded and moving: distance walked since his last blood drop

    // ---- morale (core/Morale.h) ----
    double morale = 1.0;       // 0..1: low and he falls back (Tactic::Retreat), lower and a shout makes him yield
    double moraleQuietT = 99;  // seconds since the last scare or hit (he recovers only once it is quiet)
    bool surrendered = false;  // kneeling with his hands up, out of the fight until the player arrests him (or shoots him)
    double unwatchedT = 0;     // surrendered and out of the player's sight this long: he gets up (#507)
    bool shotSurrendered = false;   // the player has already fired at him in this state (counted once against the grade)

    // ---- perception ----
    Awareness aw;
    double markerT = 0;
    bool canSee = false;
    double visibleFor = 0;     // continuous time the player has been in view
    bool seesHeadOnly = false; // he sees only the player's head leaning out past cover (aims there; #73)
    double aimSettle = 0;      // 0..AIM_WARMUP_TIME: how settled his aim on the player is (#80)
    double reaction = 0;       // seconds before the first shot after acquiring
    double underFire = 0;      // 0..1 suppression, raised by the player's rounds cracking past him, fading over seconds (core/Suppression.h)
    bool hasHeard = false;
    Vec2 heardPos;             // approximate source of the last noise
    Vec2 prevHeardPos;
    double heardAge = 1e9;
    bool hasLkp = false;       // last known player position (sight or report)
    Vec2 lkp;
    Vec2 lkpVel;
    double lkpAge = 1e9;

    // ---- decisions ----
    Tactic tactic = Tactic::Patrol;
    double tacticT = 0;        // time in the current tactic
    double roleT = 0;          // time since the squad last assigned a role
    double thinkT;
    double waitT = 0;          // pause before the next move
    bool pausing = false;      // stopped to look around
    Vec2 focus;                // what to look at while not moving
    bool hasFocus = false;
    double lookT = 0;          // look-around phase while waiting
    std::vector<Vec2> patrol;
    int patrolIdx = 0;
    Vec2 post;                 // sentry post / spawn point
    double postFacing = 0;
    std::vector<Vec2> searchPts;
    int searchIdx = 0;
    double strafeDir;
    double repositionT = 0;
    int flankSide = 1;
    int duty = 0;              // 1: told by radio to hold and cover a lane rather than go and look

    // ---- movement ----
    bool hasGoal = false;
    Vec2 goal;
    std::vector<Vec2> path;
    size_t pathIdx = 0;
    double repathT = 0;
    bool needPath = false;
    bool needLong = false;     // the quick path search failed: the next try goes straight to the long one
    double longWait = 0;       // seconds waited for the frame's one long search (the longest waiter gets it next)
    // ---- going to another floor: he walks to the foot of the flight on his own floor, then up or down it ----
    int stairTo = -1;          // the floor he is going to, or -1
    Vec2 stairEntry{0, 0};     // the foot of the flight here
    Vec2 stairArrive{0, 0};    // where he steps off over there
    Vec2 stairLook{0, 0};      // what he goes to see (or where the player went)
    double stairLen = 0;       // the flight's length
    bool stairChase = false;
    double moveSpeed = 0;
    int gait = 0;              // 0 still, 1 sneak, 2 cautious, 3 walk, 4 run
    Vec2 progressPos;
    double progressT = 0;
    double stuckT = 0;
    double doorWaitT = 0;

    // ---- weapon ----
    int ammo = bal::ENEMY_MAG;
    int burstLeft = 0;
    int roundsFired = 0;   // counts his rounds: every TRACER_EVERY_* one is a tracer (#167)
    // Counts a round he fires and says whether it is a tracer (the first of every TRACER_EVERY for his kind).
    bool nextRoundIsTracer() {
        const int every = type == EnemyType::MachineGunner ? bal::TRACER_EVERY_MACHINE_GUNNER
                          : type == EnemyType::Sniper      ? bal::TRACER_EVERY_SNIPER
                                                           : bal::TRACER_EVERY_RIFLEMAN;
        const int n = roundsFired++;
        return every > 0 && n % every == 0;
    }
    double shotT = 0;
    double blockedT = 0;    // how long a squad mate has stood in his line of fire
    double grenadeFleeAt = -1;   // he noticed a grenade: he runs from it at this time (a moment to react) (#171)
    Vec2 grenadeAt{0, 0};        // ...the one he noticed, where it was
    int grenades = bal::ENEMY_GRENADES;   // frags he carries (#95; riflemen only throw them)
    double throwT = 0;           // winding up a throw: seconds to the release
    Vec2 throwFrom{0, 0};        // ...where it leaves his hand, and how fast (the arc planEnemyThrow found)
    Vec2 throwVel{0, 0};
    double throwVh = 0;
    double grenadeTryT = 0;      // no arc found: he does not look for one again until this runs out
    double reloadT = 0;
    double lostSightT = 1e9;
    bool suppressed = false;   // already laid suppressive fire this contact

    // ---- audio ----
    double stepAccum = 0;
    double voiceCd = 0;
    double radioCd = 0;

    Enemy(double x_, double y_, Rng& random)
        : x(x_), y(y_), heardPos{x_, y_}, prevHeardPos{x_, y_}, lkp{x_, y_}, focus{x_, y_}, post{x_, y_},
          goal{x_, y_}, progressPos{x_, y_} {
        walk = random.nextDouble() * cfg::kPi * 2;
        variant = random.nextInt(3);
        thinkT = random.nextDouble() * bal::THINK_INTERVAL;
        strafeDir = random.nextBoolean() ? 1 : -1;
        facing = random.nextDouble() * cfg::kPi * 2;
        postFacing = facing;
    }

    const bal::Profile& prof() const { return bal::profile(personality); }
    const bal::TypeStats& stats() const { return bal::typeStats(static_cast<int>(type)); }
    // Machine gunners and snipers hold their post: no flanking, pushing or searching away from it.
    bool posted() const { return type == EnemyType::MachineGunner || type == EnemyType::Sniper; }
};

// #855: the damage multiplier for a player's bullet hitting this soldier: the head counts HEADSHOT_MULT, and a
// Heavy's head (his face, under the helmet and over the plate) HEAVY_HEAD_MULT on top of that.
inline double enemyHitMult(const Enemy& e, bool head) {
    if (!head) return 1.0;
    return bal::HEADSHOT_MULT * (e.type == EnemyType::Heavy ? bal::HEAVY_HEAD_MULT : 1.0);
}

// A car driving a road (world/MapLayout.h Road) up and down: it keeps to the right-hand lane, turns round at
// the end of the road or in front of a road block, brakes behind another car, and throws anyone it runs into
// sideways out of the road.
struct Car {
    int road = 0;
    double along = 0;       // distance from the road's start along its centre line
    int dir = 1;            // +1 toward the road's end, -1 back toward its start
    double speed = 0;
    double turn = -1;       // U-turn progress 0..1 (-1: driving straight)
    int waitFor = -1;       // the car (index) this one is giving way to at a crossing this frame, or -1
    double engineT = 0;     // seconds to the next replay of its engine sound
    double blockedT = 0;    // seconds stopped for someone standing in its lane (it turns round after a while)
    double x = 0, y = 0, heading = 0;   // where it is now (from the above)
    uint8_t paint = 0;
    double hp = bal::CAR_HP;
    bool glassOut = false;  // windows shot out (stays so)
    bool wrecked = false;   // burnt out: stands where it is, dark, as cover
};

struct Bullet {
    // Pellets may land in different frames or on different floors. Single rounds need no allocation.
    struct Feedback {
        bool hit = false;
        bool kill = false;
        bool head = false;
    };
    std::shared_ptr<Feedback> feedback;
    double x, y, px, py;
    double angle;
    double verticalSpread = 0;
    double height01 = 0.52;
    int storey = 0;          // a player round gone up (+1) or down (-1) a stairwell: it flies in the floor there...
    int storeyLevel = -1;    // ...which is this level
    double vVel = 0.0;      // height gained per second from where the crosshair points (looking up / down)
    double vConv = 0.0;     // extra climb per second until the round reaches the crosshair line...
    double convDist = 0.0;  // ...this many units from the muzzle; after that it flies level with that line
    double skyH = -1e9;     // player round: its height without the floor / ceiling clamp (up at a helicopter); unset below -1e8
    double groundH = 0;     // enemy round: the street's height in the frame it flies in (-1 from the street up at an upper floor)
    double age = 0;
    double speed = cfg::PLAYER_BULLET_SPEED;
    double life = cfg::PLAYER_BULLET_LIFE;
    bool enemy = false;
    int shooter = -1;       // the soldier who fired it (an enemy round never hits him)
    bool whizzed = false;   // already made its flyby sound past the player
    bool flashed = false;   // its one impact flash is shown (where it first struck): one shot, one flash
    double damage = 25;
    double power = 70;   // wall penetration left (world/Materials.h)
    double ox = 0, oy = 0, oh = 0.5;   // player round: where it left the gun (its streak never reaches back past this)
    float trail = 1.0f;                // player round: how bright its streak is (a shotgun pellet's is fainter)
    bool tracer = false;               // enemy round: a tracer, the only kind drawn in flight (#167)

    // Player round.
    Bullet(double x_, double y_, double angle_)
        : x(x_), y(y_), px(x_), py(y_), angle(angle_), ox(x_), oy(y_) {}

    static Bullet enemyShot(double x, double y, double angle) {
        Bullet b(x, y, angle);
        b.enemy = true;
        b.speed = bal::ENEMY_ROUND_SPEED;
        b.life = 1.8;
        b.damage = 0;
        b.power = 60;
        return b;
    }

    bool update(double dt) {
        age += dt;
        px = x;
        py = y;
        x += std::cos(angle) * speed * dt;
        y += std::sin(angle) * speed * dt;
        return age < life;
    }
};
