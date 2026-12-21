#pragma once

#include <limits>

// ============================================================
// STEALTH / AI / COMBAT BALANCE
// ============================================================
//
// Every value that decides how loud the player is, how well enemies hear
// and see, and how they fight lives here. Loudness values are gameplay dB,
// but real-world figures: sound pressure level in dB at about 1 m from the source (a footstep ~50, a
// rifle shot ~158). Propagation below is tuned so those carry gameplay-sized distances.

namespace bal {

// ---- player noise (dB at the reference distance) ----
inline constexpr double NOISE_IDLE = 25;
inline constexpr double NOISE_CROUCH_STEP = 35;
inline constexpr double NOISE_WALK_STEP = 50;
inline constexpr double NOISE_SPRINT_STEP = 84;
inline constexpr double NOISE_RELOAD = 58;
inline constexpr double RELOAD_EMPTY_MUL = 1.25;   // a reload from empty takes this much longer: the action has to be racked (#138)
// Staged magazine-reload sounds (#93), as shares of the reload: the old magazine released (gunmodel::magReload starts
// to drop it at 0.18), the new one pushed home (its click lands RELOAD_MAGIN_LEAD s later, at RELOAD_COMMIT), and,
// from empty only, the bolt or slide let go (gunmodel::reloadRack runs forward at 0.92).
inline constexpr double RELOAD_MAGOUT_AT = 0.18;
inline constexpr double RELOAD_MAGIN_LEAD = 0.12;
inline constexpr double RELOAD_BOLT_AT = 0.9;
inline constexpr double RELOAD_COMMIT = 0.84;   // share of a magazine reload at which the new magazine is seated (matches gunmodel::reloadRack); a cancel after it keeps the ammo
inline constexpr double NOISE_RIFLE = 158;
inline constexpr double NOISE_PISTOL = 155;
inline constexpr double NOISE_RIFLE_SUPPRESSED = 95;    // every suppressed shot, whatever the gun
inline constexpr double NOISE_EXPLOSION = 175;
inline constexpr double NOISE_DOOR_KICK = 88;
inline constexpr double NOISE_DOOR_OPEN = 50;         // enemies barging through
inline constexpr double NOISE_DOOR_OPEN_QUIET = 34;   // player easing a door open
inline constexpr double NOISE_LOCKPICK = 26;          // per pick click
inline constexpr double LOCKPICK_TIME = 2.6;          // seconds of holding X
// Barricaded doors: planks nailed across. No lockpick; kicks (each as loud as any kick), rounds and blasts wear it down.
inline constexpr double BARRICADE_SHARE = 0.14;       // of a map's interior doors
inline constexpr double BARRICADE_SPAWN_CLEAR = 700;  // none this close to where you start
inline constexpr float BARRICADE_HIT_POINTS = 360;    // against a plain door's 150
inline constexpr float BARRICADE_KICK_DAMAGE = 90;    // so four kicks
inline constexpr double BARRICADE_ENEMY_DPS = 60;     // a soldier barging a barricade on his route: six seconds, noisily
inline constexpr double NOISE_GRENADE_BOUNCE = 60;
inline constexpr double GRENADE_BOUNCE_VOLUME = 0.3;      // 0.5 x IMPACT_VOLUME: a heavy body, not a bullet strike
inline constexpr double GRENADE_BOUNCE_RANGE = 900;
inline constexpr double GRENADE_BOUNCE_PITCH_MIN = 0.62;  // lower than a bullet impact
inline constexpr double GRENADE_BOUNCE_PITCH_MAX = 0.75;
inline constexpr double GRENADE_BOUNCE_CLUNK_GAP = 0.12;  // s between clunks of one grenade
inline constexpr double NOISE_FLASHBANG = 172;
inline constexpr double NOISE_DECOY = 100;
inline constexpr double NOISE_BREACH = 178;           // a breaching charge: louder than a grenade

// Unencumbered forward speeds in world units per second.
inline constexpr double WALK_SPEED = 160;
inline constexpr double SPRINT_SPEED = 280;
inline constexpr double CROUCH_SPEED = 80;

// World units walked per footstep (one noise event per step).
inline constexpr double STRIDE_CROUCH = 62;
inline constexpr double STRIDE_WALK = 80;
inline constexpr double STRIDE_SPRINT = 108;
// Step cycle: stopping for STEP_STOP_TIME seconds (below STEP_MOVING_SPEED units/s) scuffs once if a half
// stride was walked since the last step, then resets the cycle to STEP_STOP_PHASE (0..1 of a stride) so the
// next walk's first step comes within a quarter stride.
inline constexpr double STEP_STOP_TIME = 0.15;
inline constexpr double STEP_MOVING_SPEED = 12;
inline constexpr double STEP_STOP_PHASE = 0.78;
inline constexpr double STEP_STOP_MIN_STRIDES = 0.5;
// Spread bloom (#124): each round of a burst widens the next by BLOOM_PER_SHOT of the gun's base spread, up to
// BLOOM_MAX of it; once the trigger rests for BLOOM_HOLD seconds it closes again at BLOOM_DECAY per second.
inline constexpr double BLOOM_PER_SHOT = 0.15;
inline constexpr double BLOOM_PER_SHOT_PISTOL = 0.35;     // #853: handguns open up quicker (loadout::bloomPerShot)
inline constexpr double BLOOM_PER_SHOT_REVOLVER = 0.45;
inline constexpr double BLOOM_MAX = 1.5;
inline constexpr double BLOOM_HOLD = 0.12;
inline constexpr double BLOOM_DECAY = 6.0;
// Squad mates in the line of fire (#154): a soldier holds fire while one is within ALLY_LINE_RADIUS of the line to
// his target, and after ALLY_BLOCK_STEP seconds of it steps ALLY_STEP_DIST to the side. A round that hits a squad
// mate anyway does FRIENDLY_FIRE_MUL of its damage and never kills.
inline constexpr double ALLY_LINE_RADIUS = 34;   // about the reach a round has on a body (lineHits)
inline constexpr double ALLY_BLOCK_STEP = 0.6;
inline constexpr double ALLY_STEP_DIST = 70;
inline constexpr double FRIENDLY_FIRE_MUL = 0.5;
// Placing a heard sound (#109): the guess is off by up to HEAR_ERR_BASE + distance * (HEAR_ERR_MIN + HEAR_ERR_VAGUE *
// vagueness), doubled when the sound came through or round walls. A soldier hit by a shooter he cannot see guesses
// the shooter's spot within HIT_ERR_BASE + distance * HIT_ERR_PER_DIST.
inline constexpr double HEAR_ERR_BASE = 25;
inline constexpr double HEAR_ERR_MIN = 0.08;
inline constexpr double HEAR_ERR_VAGUE = 0.18;
inline constexpr double HEAR_ERR_OCCLUDED = 2.0;
inline constexpr double HIT_ERR_BASE = 60;
inline constexpr double HIT_ERR_PER_DIST = 0.15;
inline constexpr double COVER_FRONT_SCORE = 45;      // cover spot score per blocked neighbour toward the threat (#116)
inline constexpr double COVER_EXPOSED_PENALTY = 120; // ...and off for a spot with nothing between it and the threat
// The gun at a sprint (#132): canted this many radians and carried low. (Pitching it foreshortens the model badly,
// since it turns about a point far from the grip: checked in --sprint captures.)
inline constexpr double SPRINT_GUN_ROLL = 0.35;
inline constexpr int HILL_GRID = 20;           // a hill's smooth mound: this many cells a side (#188)
inline constexpr int HILL_SMOOTH_PASSES = 4;   // ...its ring terraces blurred this many times
// The held gun's weight (#164): it trails a turn by GUN_SWAY_LAG of the look change (capped at GUN_SWAY_MAX rad) and
// springs back (GUN_SWAY_SPRING 1/s^2, damping ratio GUN_SWAY_DAMP), tilts up to GUN_STRAFE_ROLL rad stepping
// sideways, and drifts a little at rest (GUN_IDLE_X / _Y in view units).
inline constexpr double GUN_SWAY_LAG = 0.3;
inline constexpr double GUN_SWAY_MAX = 0.06;
inline constexpr double GUN_SWAY_SPRING = 160;
inline constexpr double GUN_SWAY_DAMP = 0.55;
inline constexpr double GUN_STRAFE_ROLL = 0.05;
inline constexpr double GUN_IDLE_X = 0.0008;
inline constexpr double GUN_IDLE_Y = 0.0006;
inline constexpr double RECOIL_NOISE = 0.1;       // random share riding on each round's patterned kick (#118)
inline constexpr double RECOIL_YAW_SCALE = 1.4;   // sideways kick per unit of pattern, x the gun's vertical kick
inline constexpr double SOUND_PATH_DETOUR = 1.5;   // a sound heard round through a doorway if that way is at most this x the straight line (#178)
inline constexpr double SEARCH_SPREAD = 150;        // search spots closer than this count as the same spot (#180)
inline constexpr double SEARCH_CLEARED_FOR = 60;    // s a checked spot stays checked for the squad
// The gun against a wall (#221): with less than 52 units free ahead it starts to pull back; GUN_TUCK_CLEAR units or less
// and it is fully tucked: GUN_TUCK_BACK and GUN_TUCK_DROP view units back and down, canted GUN_TUCK_ROLL rad.
inline constexpr double GUN_TUCK_CLEAR = 24;   // (the body keeps the eye about 22 units off a wall)
inline constexpr double GUN_TUCK_BACK = 0.09;
inline constexpr double GUN_TUCK_DROP = 0.05;
inline constexpr double GUN_TUCK_ROLL = 0.3;
// A soldier hit and still standing jerks (#137): his upper body twists away from the shot by up to HIT_FLINCH_LEAN (in
// lean units) and his knees dip by up to HIT_FLINCH_DIP (crouch units), both springing back over HIT_FLINCH_TIME s; a
// round of HIT_FLINCH_HEAVY damage or more gives the full dip.
inline constexpr double HIT_FLINCH_TIME = 0.32;
inline constexpr double HIT_FLINCH_LEAN = 0.9;
inline constexpr double HIT_FLINCH_DIP = 0.35;
inline constexpr double HIT_FLINCH_HEAVY = 45;
// Camera shake as trauma (#148): 0..1, falls by TRAUMA_DECAY a second; at 1 the picture moves up to TRAUMA_PIXELS
// and rolls up to TRAUMA_ROLL rad (both go as trauma squared, so small jolts stay small); through a wall a blast gives
// TRAUMA_THROUGH_WALL of it.
inline constexpr double TRAUMA_DECAY = 1.1;
inline constexpr double TRAUMA_PIXELS = 22;
inline constexpr double TRAUMA_ROLL = 0.025;
inline constexpr double TRAUMA_THROUGH_WALL = 0.4;
// Soldiers ducking behind low cover (#120): cover up to DUCK_COVER_REACH ahead toward you, at least DUCK_COVER_MIN
// and at most PERCH_MAX of a wall high; ducked, his eye and muzzle drop DUCK_DROP and he is DUCK_SHORTER shorter to
// your rounds; he rises DUCK_RISE_LEAD s before a burst.
inline constexpr double DUCK_COVER_REACH = 70;
inline constexpr double DUCK_COVER_MIN = 0.25;
inline constexpr double DUCK_DROP = 0.18;
inline constexpr double DUCK_SHORTER = 0.35;
inline constexpr double DUCK_RISE_LEAD = 0.25;
inline constexpr double HOLE_KEEP_NEAR = 600;   // units: with the 400 bullet holes used up, ones nearer you than this go last
inline constexpr double STEP_SCUFF_VOLUME = 0.5;   // of a normal step; the scuff makes no AI noise
// On a flight (#161): one footstep per tread, a small dip of the eye at each, slower going up than down.
inline constexpr int STAIR_TREADS = 8;              // treads in a flight (MapGenerator builds them the same)
inline constexpr double STAIR_TREAD_DIP = 0.015;    // wall heights the eye sinks as each foot lands on a tread
inline constexpr double STAIR_UP_SPEED = 0.65;      // of your pace, climbing
inline constexpr double STAIR_DOWN_SPEED = 0.9;     // of your pace, going down
inline constexpr double STAIR_BOB = 0.4;            // the gun's bob on a flight (short quick steps), of its usual size

// ---- enemy-made noise heard by other enemies ----
inline constexpr double NOISE_ENEMY_GUNFIRE = 156;
inline constexpr double NOISE_ENEMY_SHOUT = 100;
inline constexpr double NOISE_ENEMY_DEATH = 85;
// A soldier who dies this close (about 4 m) to another soldier alerts him at once, wall or no wall.
inline constexpr double DEATH_ALERT_RADIUS = 420;

// ---- propagation ----
// Free field: L(d) = L0 - FALLOFF * log10(d / REF_DIST).
inline constexpr double REF_DIST = 75;
inline constexpr double FALLOFF_DB_PER_DECADE = 75;
// Nothing below this is ever heard; it bounds each event's radius.
inline constexpr double HEARING_FLOOR_DB = 22;
// Straight-through transmission loss.
inline constexpr double WALL_LOSS_DB = 20;
inline constexpr double DOOR_LOSS_DB = 14;
inline constexpr double OCCLUSION_MAX_DB = 50;
// Around-the-corner propagation: a closed door on the path counts as this
// many extra world units of travel.
inline constexpr double CLOSED_DOOR_EXTRA_DIST = 800;
inline constexpr int MAX_SOUND_EVENTS = 48;

// ---- hearing ----
inline constexpr double HEARING_THRESHOLD_DB = 29;
inline constexpr double ALERT_HEARING_BONUS_DB = 8;   // alert enemies listen harder
inline constexpr double EDGE_HEARING_BONUS_DB = 4;    // lingering nerves after an alert
inline constexpr double SUSPICION_PER_DB = 2.6;       // suspicion per dB above threshold
inline constexpr double ALERT_SPREAD_PLAYER = 1800;   // a far listener with no line to the player's shot only turns suspicious
inline constexpr double ALERT_SPREAD_ALLY = 1300;     // same for a squad mate's shot or shout
inline constexpr double FAR_SOUND_MARGIN_CAP_DB = 20; // loudness counted from such a far sound
inline constexpr double ALARM_MARGIN_DB = 8;          // gunfire this far over threshold = alert

// ---- awareness ----
inline constexpr double SUSPICIOUS_AT = 26;
inline constexpr double ALERT_AT = 68;
inline constexpr double SUSPICION_DECAY_UNAWARE = 8;
inline constexpr double SUSPICION_DECAY_SUSPICIOUS = 2.2;
inline constexpr double SUSPICIOUS_HOLD = 14;  // s without stimulus before calming down
inline constexpr double ALERT_HOLD = 34;       // s alert before dropping to suspicious
inline constexpr double ALERT_HOLD_AFTER_FIGHT = 90;   // s, after a firefight: he stays alert longer (#129)
inline constexpr double SUSPICIOUS_HOLD_AFTER_FIGHT = 30;   // then this long on edge before he goes back to his post (#858)
inline constexpr double WARY_HEARING_BONUS_DB = 4;          // ...where, having fought, he still listens harder (#858)
inline constexpr double COMBAT_LOSE_SIGHT = 3.4;
inline constexpr double ENGAGEMENT_QUIET = 30;    // s with nobody fighting you before being spotted counts again (#859)
inline constexpr double EDGE_DECAY = 1.0 / 90.0;

// ---- vision ----
inline constexpr double VIEW_RANGE_UNAWARE = 1450;
inline constexpr double VIEW_RANGE_ALERT = 2200;
inline constexpr double FOV_UNAWARE_DEG = 112;
inline constexpr double FOV_SUSPICIOUS_DEG = 138;
inline constexpr double FOV_ALERT_DEG = 164;
inline constexpr double NEAR_SENSE = 130;       // 360-degree "someone is right here"
inline constexpr double DETECT_TIME_UNAWARE = 0.9;
inline constexpr double DETECT_TIME_SUSPICIOUS = 0.46;
inline constexpr double DETECT_TIME_ALERT = 0.2;
inline constexpr double GLIMPSE_AT = 0.28;      // partial sight that makes them suspicious
inline constexpr double SIGHT_DECAY = 0.32;
inline constexpr double VIS_CROUCH = 0.55;
inline constexpr double VIS_CROUCH_BLADE = 0.25;   // crouched with the gun away (melee ready): a shadow in the corner
inline constexpr double VIS_SPRINT = 1.25;
inline constexpr double VIS_FIRING = 2.0;
inline constexpr double VIS_FIRING_SUPPRESSED = 1.3;
inline constexpr double VIS_PERIPHERAL = 0.72;

// ---- reaction / shooting ----
inline constexpr double REACTION_UNAWARE = 0.6;
inline constexpr double REACTION_ALERT = 0.16;
inline constexpr double REACTION_AMBUSH = 0.12;
// The reaction grows with how hard you are to make out when he first sees you (#85): far off, at the edge of his
// view, in the dark where the lights are out (not with your torch on), at dusk, night or in fog (envLook.detect).
// Each term adds this share of the base at its worst. Never under the floor (scaled by the difficulty like the rest;
// low enough that an ambush and the quick personalities keep their edge).
inline constexpr double REACTION_FAR = 1.5;        // at the end of his sight range
inline constexpr double REACTION_EDGE = 1.2;       // at the edge of his view cone
inline constexpr double REACTION_DARK = 0.6;       // standing where the lights are out
inline constexpr double REACTION_WEATHER = 0.6;    // per unit of lost detection (night 0.4, fog 0.2, dusk 0.15)
inline constexpr double REACTION_FLOOR = 0.12;
inline constexpr double AIM_SPREAD = 0.05;         // radians, 1 sigma-ish
inline constexpr double AIM_SPREAD_MOVING = 1.5;   // multiplier while the shooter moves
inline constexpr double AIM_SPREAD_TARGET_SPEED = 1.0 / 420.0;  // per unit/s of player speed
inline constexpr double AIM_SPREAD_SUPPRESS = 0.14;
// Leaning out past a corner shows your head (#73): soldiers see it (made out more slowly than a whole body) and can hit it.
inline constexpr double LEAN_EXPOSED = 0.15;       // lean beyond this share shows the head out to the side
inline constexpr double VIS_LEAN_ONLY = 0.6;       // detection rate when only the leaning head is in view
inline constexpr double LEAN_HEAD_RADIUS = 12;     // hit circle round the leaning head (the body's is 24)
// Leading a moving target (#67): soldiers aim where you will be when the round arrives (your velocity times its
// flight time), judged roughly: a share between these of the full lead, drawn per shot.
inline constexpr double AIM_LEAD_MIN = 0.6;
inline constexpr double AIM_LEAD_MAX = 1.1;
inline constexpr double ENEMY_ROUND_SPEED = 950;    // an enemy round's speed (Bullet::enemyShot), units/s
inline constexpr double SNIPER_ROUND_SPEED = 2600;  // the sniper's full-power round (fireEnemyShot)
// Aim settles in (#80): a soldier who has just got you in view fires wide (whizzes past: a warning) and tightens over
// AIM_WARMUP_TIME of tracking. Losing sight lets the settle fade at AIM_WARMUP_DECAY of the rate it built.
inline constexpr double AIM_WARMUP_MULT = 1.5;     // extra spread on the first round (spread x 2.5, easing to x 1)
inline constexpr double AIM_WARMUP_TIME = 1.2;     // seconds of tracking to full accuracy
inline constexpr double AIM_WARMUP_DECAY = 0.5;
inline constexpr double AIM_CLOSE_RANGE = 500;     // inside this the spread tightens (point-blank rushes get punished)
inline constexpr double AIM_CLOSE_MULT = 0.72;     // ...to this share at the muzzle, easing back to 1 at AIM_CLOSE_RANGE
inline constexpr int BURST_MIN = 2;
inline constexpr int BURST_MAX = 5;
inline constexpr double SHOT_INTERVAL = 0.11;      // was 0.13
inline constexpr double BURST_PAUSE_MIN = 0.45;    // was 0.55
inline constexpr double BURST_PAUSE_MAX = 1.1;     // was 1.3
inline constexpr int ENEMY_MAG = 24;
inline constexpr double ENEMY_RELOAD_TIME = 2.3;
inline constexpr double ENEMY_DAMAGE_MIN = 10.5;   // twice the old 5.25 to 9.75: running straight at a rifle is no longer a plan
inline constexpr double ENEMY_DAMAGE_MAX = 19.5;
// Tracers (#167): one round in this many from each kind of soldier glows in flight (0: none). Machine gunners load
// a tracer every few rounds; riflemen and snipers fire none, so most rounds are not seen.
inline constexpr int TRACER_EVERY_RIFLEMAN = 0;
inline constexpr int TRACER_EVERY_MACHINE_GUNNER = 4;
inline constexpr int TRACER_EVERY_SNIPER = 0;
inline constexpr double TRACER_MAX_LEN = 90;   // world units of streak behind a tracer's head at most
inline constexpr double ENEMY_RANGE = 1500;
inline constexpr double SUPPRESS_WINDOW = 1.4;     // s after losing sight
inline constexpr double FACING_TOLERANCE = 0.22;   // must face the target this closely to fire

// ---- movement ----
inline constexpr double SPEED_PATROL = 82;
inline constexpr double SPEED_CAUTIOUS = 70;
inline constexpr double SPEED_SNEAK = 78;
inline constexpr double SPEED_RUN = 178;
inline constexpr double TURN_RATE_CALM = 2.4;
inline constexpr double TURN_RATE_ALERT = 7.6;

// ---- AI scheduling / navigation ----
inline constexpr double THINK_INTERVAL = 0.16;
inline constexpr int PATHS_PER_FRAME = 4;
inline constexpr double LIVE_FLOOR_RANGE = 1720;   // 40 m: floors of buildings this near (and yours) run every frame
inline constexpr int PATH_EXPAND_QUICK = 9000;  // every search tries this first (most routes need far less)
inline constexpr int MAX_PATH_EXPAND = 60000;   // one search a frame may go this far: 9000 failed a fifth to a third of
                                                // cross-map routes on the large maps (worst about 4.6 ms, ESTATE's maze)
inline constexpr double REPATH_INTERVAL = 1.0;
inline constexpr double STUCK_CHECK = 0.6;
inline constexpr double STUCK_REPATH = 1.2;
inline constexpr double STUCK_GIVE_UP = 3.6;

// ---- squad / tactics ----
inline constexpr double RADIO_RANGE = 1300;
inline constexpr double RADIO_DELAY_MIN = 0.7;
inline constexpr double RADIO_DELAY_MAX = 1.5;
inline constexpr double RADIO_ERROR = 380;       // reported position error
inline constexpr int RADIO_MAX_RECIPIENTS = 3;
inline constexpr int RADIO_CHECKERS = 2;         // the nearest two go and look (a pair); the rest hold position
inline constexpr double RADIO_CHECK_RANGE = 1000;
inline constexpr int CHECK_PAIR = 2;             // soldiers who go and check one noise or report
inline constexpr int MAX_PUSHERS = 2;            // soldiers closing on a lost target at once; the rest cover
inline constexpr int MAX_ASSAULTERS = 2;         // soldiers in the open pressing a visible target; the rest use cover
inline constexpr double RADIO_COOLDOWN = 9;
inline constexpr double SQUAD_INTERVAL = 1.0;
inline constexpr int MAX_FLANKERS = 2;
inline constexpr int MAX_AMBUSHERS = 2;
inline constexpr double ROLE_MIN_TIME = 4.5;
inline constexpr double FLANK_RADIUS_MIN = 340;
inline constexpr double FLANK_RADIUS_MAX = 580;
inline constexpr double AMBUSH_WAIT = 20;
inline constexpr double HOLD_MAX = 18;            // longest a squad mate holds a lane before searching anyway
inline constexpr int SEARCH_POINTS = 4;
inline constexpr double SEARCH_RADIUS = 560;
inline constexpr double PURSUE_GAP = 240;
inline constexpr double REPOSITION_MIN = 3.0;
inline constexpr double REPOSITION_MAX = 6.0;
inline constexpr double GRENADE_FLEE_RADIUS = 460;
inline constexpr double GRENADE_HEAR_RADIUS = 220;   // a grenade bouncing this near is noticed whichever way he faces
inline constexpr double GRENADE_REACT_MIN = 0.2;     // s from noticing a grenade to running from it...
inline constexpr double GRENADE_REACT_SPREAD = 0.4;  // ...plus up to this

// ---- enemy audio (what the player hears) ----
inline constexpr double STEP_RANGE_RUN = 1300;
inline constexpr double STEP_RANGE_WALK = 760;
inline constexpr double STEP_RANGE_SNEAK = 300;
inline constexpr int MAX_STEP_SOUNDS = 3;        // per STEP_WINDOW
inline constexpr double STEP_WINDOW = 0.25;
// Ambient masking events (#102): the gust, aircraft or traffic you are told about is heard, swelling and fading with the
// same envelope that masks your noise. Full level at AMBIENT_EVENT_FULL_DB of masking, times the weather volume.
inline constexpr double AMBIENT_EVENT_VOLUME = 0.55;
inline constexpr double AMBIENT_EVENT_FULL_DB = 12.0;
inline constexpr double AMBIENT_AIRCRAFT_PAN = 0.8;   // an aircraft crosses the stereo field this far either side
// Bullet impacts (#81): heard this far, at most this many per IMPACT_WINDOW so automatic fire does not flood the mixer.
inline constexpr double IMPACT_SOUND_RANGE = 900;
inline constexpr double IMPACT_VOLUME = 0.6;
inline constexpr int MAX_IMPACT_SOUNDS = 4;
inline constexpr double IMPACT_WINDOW = 0.25;
inline constexpr double RICOCHET_CHANCE = 0.15;   // on concrete and metal
inline constexpr double VOICE_COOLDOWN = 4.0;     // per enemy
inline constexpr double VOICE_GLOBAL_GAP = 0.7;   // between any two callouts
inline constexpr int MAX_ENEMY_VOICES = 3;        // enemy voice lines audible at once
inline constexpr double VOICE_LEN_CALLOUT = 1.3;  // approximate sample lengths, seconds
inline constexpr double VOICE_LEN_RADIO = 1.2;
inline constexpr double VOICE_LEN_PAIN = 0.8;
inline constexpr double VOICE_LEN_DEATH = 1.5;
inline constexpr double GUNFIRE_RANGE = 4200;
inline constexpr double FAR_GUNFIRE_AT = 1300;    // switch to the muffled sample

// ---- suppressor (a muzzle attachment) ----
inline constexpr double SUPPRESSOR_RECOIL = 1.35;   // muzzle weight + gas back-pressure
inline constexpr double SUPPRESSOR_SPREAD = 1.12;
inline constexpr double SUPPRESSOR_DAMAGE = 0.95;   // a slower round hits a little softer

// ---- melee against a soldier who sees it coming (#846) ----
inline constexpr double MELEE_BEHIND_ANGLE = 1.75;   // rad off his facing: from further round than this is from behind
inline constexpr double MELEE_STAGGER = 0.35;        // seconds a frontal hit he survives stops him

// ---- the start of a round ----
inline constexpr double SPAWN_GRACE = 8.0;        // seconds after spawning in which soldiers cannot see you
inline constexpr double SPAWN_CLEAR_DIST = 1600;  // no soldier this close to the start point
inline constexpr double SPAWN_CLEAR_SIGHT = 2200; // and none with a clear line of sight within this range

// ---- sound levels in the speakers ----
// Gunshots played to the player (their own and the soldiers') are scaled by this, so they are not
// deafening. It changes only what you hear; how far a shot carries to the AI is the dB model.
inline constexpr double GUNSHOT_VOLUME = 0.5;

// ---- medkits ----
inline constexpr double MEDKIT_TIME = 2.0;        // seconds to use one
inline constexpr double MEDKIT_HEAL = 75;
inline constexpr double MEDKIT_MOVE = 0.75;       // walking speed while healing
inline constexpr double STRAFE_SPEED_MUL = 0.85;   // pure sideways speed against forward (crouched, aiming and walking alike)
inline constexpr double BACK_SPEED_MUL = 0.65;     // pure backwards speed against forward
// Speed factor for a unit wish direction against the facing: fwd is its component along the facing (-1 back .. 1
// forward), side the size of its sideways component (0..1). Smooth, so diagonals sit between the pure cases.
inline double moveDirectionMul(double fwd, double side) {
    if (side < 0) side = -side;
    if (side > 1) side = 1;
    double m = 1.0 + (STRAFE_SPEED_MUL - 1.0) * side;
    if (fwd < 0) m *= 1.0 + (BACK_SPEED_MUL - 1.0) * (fwd < -1 ? 1.0 : -fwd);
    return m;
}
inline constexpr double STEP_UP = 0.07;           // a step (in walls) you walk up onto without jumping: gentle slopes, low kerbs
inline constexpr int DOOR_JAMB_SLIP = 14;        // units sideways the player slips round a jamb walked into almost head-on (#184)
inline constexpr double FALL_DAMAGE = 30;         // a storey's drop out of an upper window
// ...and 10 more per unit of landing speed (wall heights a second) over this. #750: it was 4.6, which no window
// drop reaches (a storey from floor level lands at about 3.7, from the sill at 1.0 + kLow about 4.4), so every
// fall cost exactly FALL_DAMAGE. At 3.9 a jump out from the floor still costs about 30, a drop from the sill about
// 35, and a storey onto ground lower than the building's floor more.
inline constexpr double FALL_HURT_SPEED = 3.9;
inline constexpr double PERCH_MAX = 0.62;          // tallest prop (in walls) a jump can land on and stand on

// ---- backpack, magazines, ammo boxes and carry weight (core/Pack.h) ----
// Space is counted in slots. A magazine costs magSlots(magSize); an ammo box holds BOX_MAGS magazines' worth
// of loose rounds in BOX_SPACE of the room those magazines would take, but its rounds have to be loaded
// into empty magazines by hand (a manual load, MAG_LOAD_* seconds).
inline constexpr int PACK_SLOTS_NONE = 8;          // pockets and belt only
inline constexpr int PACK_SLOTS_SMALL = 20;
inline constexpr int PACK_SLOTS_LARGE = 36;
inline constexpr double PACK_KG_SMALL = 0.9;       // empty pack
inline constexpr double PACK_KG_LARGE = 1.9;
inline constexpr int MEDKIT_SLOTS = 2;
inline constexpr double MEDKIT_KG = 0.5;
inline constexpr int BOX_MAGS = 3;                 // an ammo box = this many magazines of rounds
inline constexpr double BOX_SPACE = 0.6;           // ... in this share of the space
inline constexpr int MAX_MAGS = 12;                // per gun, in the loadout screen
inline constexpr int MAX_BOXES = 4;
inline constexpr int MAX_MEDKITS = 3;
inline constexpr double ITEM_PICKUP_RANGE = 110;   // how close you stand to take back something you dropped
inline constexpr int MAX_UTILS = 12;               // of each utility type
inline constexpr int UTIL_EQUIP_SLOTS = 3;         // utilities on the belt (free); the rest ride in the backpack, a slot each
inline constexpr double MAG_BODY_KG = 0.1;         // an empty magazine
inline constexpr double BOX_BODY_KG = 0.15;
inline constexpr double ROUND_KG = 0.012;
inline constexpr double WEIGHT_FREE_KG = 4.0;      // carried without penalty
inline constexpr double WEIGHT_SLOW_PER_KG = 0.022; // speed lost per kg above that
inline constexpr double WEIGHT_MIN_SPEED = 0.78;   // never slower than this share of normal
inline constexpr double WEIGHT_SPRINT_EXTRA = 1.5; // the penalty counts this much more while sprinting
inline constexpr double MAG_LOAD_BASE = 0.8;       // seconds to start a manual load
inline constexpr double MAG_LOAD_PER_ROUND = 0.09; // ... plus this per round thumbed in
inline constexpr double LOAD_NOISE_DB = 24;        // quiet, but not silent

// ---- light and shadow ----
inline constexpr double SHADOW_RANGE = 0.08;     // enemy sight range lost standing in a fully darkened spot
inline constexpr double MIST_DENSITY = 0.55;     // share of detection lost looking right through one mist bank's middle
inline constexpr double MIST_MAX = 0.7;          // most a run of mist banks can take away
inline constexpr double MIST_TOP = 0.3;          // the mist lies below this (in walls): from higher up you look down over it
inline constexpr double MIST_FADE = 0.85;        // how far a soldier seen through that mist fades into it
inline constexpr double SHADOW_DETECT = 0.15;    // ... and the share of detection speed lost
// Dust motes in a ceiling lamp's light (core/DustMotes.h, Game::addAtmosphere). Units are world units (43 per metre).
inline constexpr int DUST_MOTES_PER_LAMP = 18;
inline constexpr double DUST_CONE_TOP = 18;      // the beam's radius at the fixture
inline constexpr double DUST_CONE_SPREAD = 0.62; // how much wider it gets per unit below the fixture
inline constexpr double DUST_NEAR_FADE = 45;     // closer to the eye than this a mote is gone (it would be a blob)
inline constexpr double DUST_NEAR_FULL = 110;    // and from here it shows fully
inline constexpr double DUST_FAR_FULL = 170;     // it starts to fade beyond this
inline constexpr double DUST_FAR_FADE = 260;     // and is gone at about 6 m
inline constexpr double DUST_ALPHA = 120;        // cover of a mote at the heart of the beam
inline constexpr double DUST_SIZE = 0.6;         // radius of the soft dot

// ---- night-vision battery (core/NvgBattery.h) ----
inline constexpr double NVG_DRAIN_SECONDS = 240.0;     // full to empty with the goggles down
inline constexpr double NVG_RECHARGE_SECONDS = 600.0;  // empty to full with them up
inline constexpr double NVG_LOW = 0.15;                // below this the picture flickers and "NVG LOW" shows
inline constexpr double NVG_MIN_ON = 0.05;             // charge needed to turn them on

// ---- flashbang / decoy ----
inline constexpr double FLASH_RADIUS = 950;            // blinds anyone with a line of sight inside this
inline constexpr double FLASH_PLAYER_MAX = 6.0;        // white-out at point blank, looking at it
inline constexpr double FLASH_ENEMY_MAX = 7.0;
inline constexpr double FLASH_BEHIND_FACTOR = 0.22;    // looking away still dazzles a little
inline constexpr double DECOY_DURATION = 9.0;
inline constexpr double DECOY_BEEP_INTERVAL = 0.75;

// ---- breach charge ----
inline constexpr double BREACH_FUSE = 3.5;             // seconds from sticking it on the door to the blast
inline constexpr double BREACH_RADIUS = 260;           // from the door: stuns and hurts whoever has a clear line to it
inline constexpr double BREACH_DAMAGE = 60;            // at the door itself, falling off with distance
inline constexpr double BREACH_STUN = 4.0;             // seconds a soldier right behind the door is stunned
inline constexpr double BREACH_BLIND = 3.0;
inline constexpr double BREACH_ALERT_RADIUS = 2600;    // how far the bang pulls soldiers to the door

// ---- money (spent on helmets and night vision) ----
inline constexpr int REWARD_KILL = 30;
inline constexpr int REWARD_HEADSHOT = 10;
inline constexpr int REWARD_UNDETECTED = 5;   // the enemy never saw the player
// How a section was passed (#99, prog::stageStealth): GHOST (nobody went to combat against you, no body found, no raid)
// pays STAGE_GHOST_BONUS on top of the stage's pay, SILENT (no raid) STAGE_SILENT_BONUS, LOUD nothing.
inline constexpr int STAGE_GHOST_BONUS = 300;
inline constexpr int STAGE_SILENT_BONUS = 120;
// A section's sealed gate can be overridden from inside without clearing it (#99): hold X at it this long, only while
// that section's alarm has not been raised. Its soldiers stay behind you, alive.
inline constexpr double GATE_OVERRIDE_TIME = 8.0;
inline constexpr double HIT_HEAD_PITCH = 1.5;     // the hit tick's pitch on a head hit (a body hit is about 0.95-1.1)
inline constexpr double HIT_HEAD_VOLUME = 0.75;   // ...and its volume (a body hit is 0.55)
inline constexpr double HEADSHOT_MULT = 2.0;  // damage multiplier for a hit to the head

// ---- weather ----
inline constexpr double THUNDER_MASK_DB = 10.0;     // extra threshold while thunder rolls
inline constexpr double THUNDER_MASK_TIME = 3.5;
inline constexpr double LIGHTNING_MIN_GAP = 7.0;
inline constexpr double LIGHTNING_MAX_GAP = 17.0;
inline constexpr double LIGHTNING_SIGHT_BOOST = 1.6; // a flash lights the scene for an instant

// ---- level ----
inline constexpr int ENEMY_COUNT = 10;
// ---- traffic ----
inline constexpr double CAR_SPEED = 420;       // units per second on a clear road (the player walks at WALK_SPEED 160, sprints at SPRINT_SPEED 280)
inline constexpr double CAR_TURN_SPEED = 190;  // through a U-turn
inline constexpr double CAR_LEN = 176, CAR_WID = 82;
inline constexpr double BULLET_WHIZ_RANGE = 130;   // a soldier's round that misses by less than this whizzes past you
// Player suppression (core/Suppression.h): rounds cracking past you rattle you.
inline constexpr double SUPPRESS_PER_ROUND = 0.35;    // added by a round that passes at point blank (falls off with distance)
inline constexpr double SUPPRESS_FALLOFF = 1.0;       // exponent of the distance falloff over BULLET_WHIZ_RANGE
inline constexpr double SUPPRESS_SNIPER = 1.5;        // a sniper's supersonic round counts this much more
inline constexpr double SUPPRESS_DECAY_TIME = 4.0;    // seconds for a full value to fade (linear)
inline constexpr double SUPPRESS_SPREAD = 0.8;        // extra shot spread at full suppression (x1.8)
inline constexpr double SUPPRESS_SWAY = 5.0;          // gun jitter at full suppression (viewmodel sway units a frame at 60 fps)
inline constexpr double SUPPRESS_BLUR = 0.5;          // lens softness at full suppression
inline constexpr double SUPPRESS_TUNNEL = 0.4;        // lens vignette closing in at full suppression
inline constexpr double SUPPRESS_DESAT = 0.15;        // colour lost at full suppression
inline constexpr double SUPPRESS_MUFFLE_AT = 0.45;    // above this, sounds from the world come through the low-passed copy
inline constexpr double SUPPRESS_MUFFLE_VOLUME = 0.85; // and a little quieter
// Enemy suppression (core/Suppression.h): your rounds cracking past a soldier rattle him the same way.
inline constexpr double ENEMY_SUPPRESS_SPREAD = 1.2;      // extra spread at full suppression (x2.2)
inline constexpr double ENEMY_SUPPRESS_PAUSE = 1.0;       // longer pause between bursts at full suppression (x2)
inline constexpr double ENEMY_SUPPRESS_REACTION = 0.8;    // longer reaction to a fresh sighting at full suppression
inline constexpr double ENEMY_SUPPRESS_FLINCH = 0.35;     // s added to a running reaction by a full point-blank round
inline constexpr double ENEMY_SUPPRESS_FLINCH_MAX = 0.7;   // s: his reaction is never pushed past this
inline constexpr double ENEMY_SUPPRESS_COVER_AT = 0.5;    // at or above this he ducks into cover (or holds still) and stops advancing
inline constexpr double INSPECT_TIME = 4.2;   // seconds the H gun inspection takes
inline constexpr double AMMO_CHECK_TIME = 2.4;   // seconds the T ammo check takes (magazine out and back, a glance at the pouches)
// Bolt action (the M24): after each shot the bolt is lifted, drawn back (the case flies out), pushed home and turned
// down. BOLT_DELAY after the shot (the recoil settles), then BOLT_CYCLE for the whole stroke; no shot until it is done.
inline constexpr double BOLT_DELAY = 0.12;
inline constexpr double BOLT_CYCLE = 0.78;
inline constexpr double BOLT_TRAVEL = 9.0;    // cm the handle comes back
// Smoke grenade: pops a moment after it lands, a cloud swells to SMOKE_RADIUS (world units, 43 = 1 m) over SMOKE_GROW
// seconds and hangs for SMOKE_DURATION, thinning over the last SMOKE_FADE. Soldiers cannot see through a thick enough
// stretch of it.
inline constexpr double SMOKE_RADIUS = 190;
inline constexpr double SMOKE_GROW = 2.2;
inline constexpr double SMOKE_DURATION = 15.0;
inline constexpr double SMOKE_FADE = 4.0;
inline constexpr double SMOKE_DENSITY = 0.03;     // optical depth per world unit through full-density smoke
inline constexpr double SMOKE_OPAQUE = 0.9;       // opacity at which a line of sight is blocked
// Explosion smoke (SmokeCloud::blast): a thin grey-black cloud that lingers after a blast and never blocks sight.
inline constexpr double BLAST_SMOKE_DURATION = 8.0;   // seconds it hangs around
inline constexpr double BLAST_SMOKE_FADE = 5.0;       // thins out over the last this-many seconds
inline constexpr double BLAST_SMOKE_GROW = 1.2;       // seconds to swell to full size
inline constexpr double BLAST_SMOKE_RADIUS = SMOKE_RADIUS * 0.45;   // at size 1.0 (SmokeCloud::size scales it)
// Spent cases thrown from the gun in hand (effects/Brass.h, #152).
inline constexpr int BRASS_POOL = 10;            // cases in the air at once (the oldest goes first)
inline constexpr double BRASS_SPEED = 3.2;       // m/s out of a rifle's port (pistols, shotguns less)
inline constexpr double BRASS_GRAVITY = 9.8;     // m/s^2
inline constexpr double BRASS_LIFE = 0.9;        // seconds a case is drawn for
inline constexpr double BRASS_BOUNCE = 0.3;      // restitution: share of its downward speed a case bounces back with
inline constexpr double BRASS_SKID = 0.6;        // horizontal speed kept on each bounce (spin is halved)
inline constexpr double BRASS_GROUND_LIFE = 1.6; // extra seconds a case that has landed stays drawn
// The fireball itself (effects/Blast.h, #143): soft puffs of fire, smoke and ground dust, and the flash's light.
inline constexpr int BLAST_FIRE_PUFFS = 12;
inline constexpr int BLAST_SMOKE_PUFFS = 7;
inline constexpr int BLAST_DUST_PUFFS = 10;
inline constexpr double BLAST_FIRE_TIME = 0.9;      // seconds a fire puff burns (each varies a little)
inline constexpr double BLAST_FLASH_TIME = 0.1;     // the white flash at the start
inline constexpr double BLAST_DUST_TIME = 0.7;      // the dust ring runs out along the ground for this long
inline constexpr double BLAST_LIGHT_TIME = 0.3;     // the flash lights walls, floor and soldiers for this long
inline constexpr double BLAST_LIGHT_RADIUS = 480;   // world units it reaches at size 1 (grows with the square root)
inline constexpr double BLAST_LIGHT_STRENGTH = 2.6; // at the first instant (a street lamp is about 1)
inline constexpr double NOISE_SMOKE_POP = 70;
inline constexpr double CAR_HP = 500;          // a car burns out and blows up at zero
inline constexpr double CAR_BLAST_RADIUS = 260, CAR_BLAST_DAMAGE = 80;
inline constexpr double CAR_HIT_DAMAGE = 150;  // at full speed, falling with the square of the speed (a bump at a
                                               // fifth of it does 6): a fast car kills, a slow one knocks you down
inline constexpr double CAR_BRAKE = 900;       // units/s^2 a driver brakes at
inline constexpr double CAR_REACT = 0.25;      // seconds before the brakes bite: someone stepping out late is hit
inline constexpr double CAR_GIVE_UP = 4.0;     // seconds stopped for someone in the lane before the driver turns round
inline constexpr double CAR_MASK_DB = 16;      // a passing car's engine over footsteps, beside it at full speed
inline constexpr double CAR_MASK_NEAR = 250, CAR_MASK_FAR = 1100;   // full masking within, none beyond
inline constexpr double CAR_KNOCK_DECAY = 6;   // how fast a knocked body slides to a stop (per second)
inline constexpr double GRENADE_FUSE = 2.2;
inline constexpr double GRENADE_RADIUS = 370;
inline constexpr double UNDERHAND_POWER = 0.4;   // an underhand toss (aim held as you release) has this share of the throw (#166)
// Concussion from a blast you live through (#155): felt out to CONCUSS_REACH x its radius, strongest close in; through
// a wall only CONCUSS_THROUGH_WALL of it. CONCUSS_TIME seconds at full strength.
inline constexpr double CONCUSS_REACH = 1.5;
inline constexpr double CONCUSS_THROUGH_WALL = 0.3;
inline constexpr double CONCUSS_TIME = 4.0;
// 0..1 strength of the concussion from a blast of this radius at this distance, with or without a clear line.
inline double concussion(double dist, double radius, bool clear) {
    const double k = std::max(0.0, std::min(1.0, 1.0 - dist / (radius * CONCUSS_REACH)));
    return clear ? k : k * CONCUSS_THROUGH_WALL;
}
inline constexpr double GRENADE_DAMAGE = 140;
// Soldiers' frags (#95). A rifleman carries ENEMY_GRENADES. Once you have been out of his sight ENEMY_GRENADE_MIN_HIDDEN
// seconds, behind something his rounds cannot pass, ENEMY_GRENADE_MIN_RANGE..MAX_RANGE from him and seen no longer than
// ENEMY_GRENADE_FRESH seconds ago, he looks for a throw that comes to rest within ENEMY_GRENADE_LAND_TOL of where you
// were and clear of every squad mate (and of himself). He shouts, winds up for ENEMY_GRENADE_WINDUP seconds and lets
// it go; nobody else starts a throw for ENEMY_GRENADE_COOLDOWN seconds. No arc found: he looks again after
// ENEMY_GRENADE_RETRY seconds.
inline constexpr int ENEMY_GRENADES = 1;
inline constexpr double ENEMY_GRENADE_COOLDOWN = 12.0;
inline constexpr double ENEMY_GRENADE_MIN_HIDDEN = 3.0;
inline constexpr double ENEMY_GRENADE_MIN_RANGE = 200;
inline constexpr double ENEMY_GRENADE_MAX_RANGE = 1100;
inline constexpr double ENEMY_GRENADE_FRESH = 10.0;
inline constexpr double ENEMY_GRENADE_LAND_TOL = 150;
inline constexpr double ENEMY_GRENADE_WINDUP = 0.6;
inline constexpr double ENEMY_GRENADE_RETRY = 1.5;
// Thrown utility flight (Game::stepGrenadeBody): one fixed step shared by the live grenade and the throw preview,
// so the preview is exactly the path the real one takes.
inline constexpr double GRENADE_STEP = 1.0 / 60.0;
inline constexpr double GRENADE_GRAVITY = 3.2;        // wall heights per second squared
inline constexpr double GRENADE_SMALL_PROP = 56;      // props narrower than this (both sides) never deflect a throw
inline constexpr double GRENADE_CEILING = 0.94;       // indoors a throw bounces off the ceiling here
inline constexpr double GRENADE_PREVIEW_MAX_T = 6.0;  // longest flight the preview draws (seconds)
inline constexpr double GRENADE_PREVIEW_MAX_LEN = 3200;   // and longest path (units)

// ---- enemy types (Entities.h EnemyType) ----
// Each type scales the shared rifle numbers above. Machine gunners and snipers hold posts (sandbag nests,
// far or high spots) and fight from them instead of manoeuvring.
struct TypeStats {
    const char* name;
    double health;
    double damage;         // multiplier on ENEMY_DAMAGE_MIN..MAX
    double shotInterval;   // multiplier on SHOT_INTERVAL
    int burstMin, burstMax;
    double pauseMin, pauseMax;   // seconds between bursts
    double aim;            // spread multiplier on top of the personality's
    double range;          // firing range
    double turn;           // turn-rate multiplier
    int mag;
    double reload;         // seconds
    double suppressWindow; // seconds after losing sight during which suppressive bursts go on
};

inline const TypeStats& typeStats(int type) {
    static const TypeStats kTypes[] = {
        // name           hp   dmg  int   burst  pause       aim   range turn  mag  reload supp
        {"RIFLEMAN",      60,  1.0, 1.0,  BURST_MIN, BURST_MAX, BURST_PAUSE_MIN, BURST_PAUSE_MAX, 0.9, ENEMY_RANGE, 1.0, ENEMY_MAG, ENEMY_RELOAD_TIME, SUPPRESS_WINDOW},
        {"MACHINE GUNNER", 160, 0.85, 0.6, 7, 13, 0.8, 1.5,   1.25, 1700, 0.35, 100, 5.0,  4.5},
        {"SNIPER",        50,  3.6, 1.0,  1, 1,  0.0, 0.0,  0.18, 3200, 0.7,  5,   3.0,  0.0},
        {"HEAVY",         120, 1.0, 0.85, BURST_MIN, BURST_MAX, BURST_PAUSE_MIN, BURST_PAUSE_MAX, 1.0, ENEMY_RANGE, 0.8, ENEMY_MAG, ENEMY_RELOAD_TIME * 1.2, SUPPRESS_WINDOW},
    };
    return kTypes[type < 0 || type > 3 ? 0 : type];
}
inline constexpr double SNIPER_AIM_TIME = 1.6;     // seconds on target (the glint and laser show) before the shot
inline constexpr double SNIPER_CYCLE = 2.4;        // bolt work between shots
inline constexpr double SNIPER_GLINT_MIN = 0.35;   // the glint shows once the aim has built this far (share of the aim time)
// How a garrison is mixed: chances per soldier, growing with the stage of a staged map.
inline constexpr double MG_CHANCE = 0.07, MG_CHANCE_PER_STAGE = 0.03;
inline constexpr double SNIPER_CHANCE = 0.07, SNIPER_CHANCE_PER_STAGE = 0.03;
inline constexpr double POSTED_TYPE_CAP = 0.2;     // at most this share of each kind, however late the stage
// #855: the armoured Heavy: none in the first stage, then more each stage (capped like the posted kinds), so
// time-to-kill rises through a staged map. His helmet and plate leave the face: head hits do this much more.
inline constexpr double HEAVY_CHANCE = 0.0, HEAVY_CHANCE_PER_STAGE = 0.06;
inline constexpr double HEAVY_HEAD_MULT = 1.5;
// Machine-gun nests (Game::buildNests): a U of sandbags with the gun on the front wall.
inline constexpr int NEST_FRONT = 210, NEST_SIDE = 140, NEST_THICK = 44;
inline constexpr float NEST_HEIGHT = 0.34f;
inline constexpr double NEST_CLEARANCE = 70;       // free ground kept all round a nest (no wall this close: a soldier walks round it)
inline constexpr double NEST_DOOR_CLEAR = 320;     // nor a doorway or stair this close
inline constexpr double NEST_SPAWN_CLEAR = 2200;   // nor the player's start
inline constexpr double NEST_SPACING = 1400;       // between two nests

// ---- the compound's alert bar (Game::addAlert / updateAlert, GameActors.cpp) ----
// One bar (0..1) for the whole garrison. Gunfire, blasts, found bodies and being seen fill it; it drains once
// nothing has happened for a while. Only a FULL bar turns stealth into a raid (and calls the heli).
// A shot or blast adds its amount scaled by how close the nearest awake soldier is: the full amount right on top of
// him, falling off linearly to nothing at the radius. Soldiers inside the radius hear it, turn alert and go to look.
inline constexpr double ALERT_SHOT_LOUD = 0.34;           // an unsuppressed shot right next to a soldier (3 fill the bar)
inline constexpr double ALERT_SHOT_LOUD_RADIUS = 1800;    // ...and how far (about 18 m) one is heard
inline constexpr double ALERT_SHOT_SUPPRESSED = 0.04;     // a suppressed shot right next to a soldier
inline constexpr double ALERT_SHOT_SUPPRESSED_RADIUS = 450;
inline constexpr double ALERT_BLAST = 0.5;                // a grenade or explosion near a soldier
inline constexpr double ALERT_BLAST_RADIUS = 2400;
inline constexpr double ALERT_BODY_FOUND = 0.5;           // a soldier finds a body: two found bodies fill the bar
inline constexpr double ALERT_SEEN_RATE = 0.35;           // per second while any soldier is in combat with you
inline constexpr double ALERT_COOLDOWN = 8;               // seconds of quiet before the bar starts to drain...
inline constexpr double ALERT_DECAY = 0.04;               // ...then this much per second (25 s from full to empty)
// Dead soldiers lie this long (seconds, picked per body) before they are cleared away.
inline constexpr double BODY_DESPAWN_MIN = 90, BODY_DESPAWN_MAX = 120;
inline constexpr double BODY_FADE_TIME = 2;               // ...fading out over their last seconds
// A body's opacity: 1 until the last BODY_FADE_TIME seconds of its life, then down to 0 as it is cleared.
inline double bodyFade(double deathT, double bodyLife) {
    const double left = bodyLife - deathT;
    return left >= BODY_FADE_TIME ? 1.0 : left <= 0 ? 0.0 : left / BODY_FADE_TIME;
}
inline constexpr double BODY_SPOT_RANGE = 1300;           // a soldier sees a body on the floor this far (scaled by the weather's sight)

// ---- the reinforcement helicopter (Game::updateHeli, GameHeli.cpp) ----
// The first time a stage (or an open map) goes from stealth to a raid (the alert bar fills), a transport is called in: it flies over the
// map, hovers over open ground near you and its soldiers fast-rope down one at a time. Shoot it down (bullets,
// grenades) and everyone still aboard dies with it.
inline constexpr double HELI_HEALTH = 1750;
inline constexpr int HELI_CAPACITY = 25;           // soldiers it can carry
inline constexpr int HELI_CARGO_FIRST = 10;        // aboard on the first stage of a staged map...
inline constexpr int HELI_CARGO_PER_STAGE = 7;     // ...and this many more per later stage
inline constexpr int HELI_CARGO_OPEN = 15;         // on a map without stages
inline int heliCargo(int stage) {
    const int n = stage < 0 ? HELI_CARGO_OPEN : HELI_CARGO_FIRST + HELI_CARGO_PER_STAGE * stage;
    return n < 1 ? 1 : n > HELI_CAPACITY ? HELI_CAPACITY : n;
}
inline constexpr double HELI_DELAY_MIN = 8, HELI_DELAY_MAX = 15;   // seconds from the alarm to the heli coming in
inline constexpr double HELI_SCALE = 48;           // world units per metre of the model
inline constexpr double HELI_APPROACH = 4200;      // it starts this far out, beyond the hover point
inline constexpr double HELI_SPEED = 560;          // cruise speed (units/s), slowing into the hover
inline constexpr double HELI_CRUISE_Z = 900;       // flying height of its belly (units; a storey is 170)
inline constexpr double HELI_HOVER_Z = 430;        // hovering height of its belly
inline constexpr double HELI_TURN = 1.1;           // rad/s turning to face you in the hover
inline constexpr double HELI_HOVER_MIN = 350, HELI_HOVER_MAX = 1200;   // hover point distance from you...
inline constexpr double HELI_HOVER_FAR = 2600;     // ...searched out to this before giving up on "near"
inline constexpr double HELI_SPOT_CLEAR = 150;     // no wall or prop this close to the hover point
inline constexpr double HELI_PAD_CLEAR = 330;      // a landing pad: no wall or prop this close (the rotor disc is ~280 wide)
inline constexpr double HELI_PAD_SPACING = 1800;   // helipads lie at least this far apart
inline constexpr int HELI_PAD_MAX = 5;             // helipads per map
inline constexpr double HELI_PAD_MIN_DIST = 1500;  // it lands at the nearest pad at least this far from you
inline constexpr double HELI_LAND_Z = 0;           // belly height on the ground (the model's origin is at wheel height)
inline constexpr double HELI_DESCEND = 150;        // units/s sinking onto the pad
inline constexpr double HELI_DROP_MIN = 0.5, HELI_DROP_MAX = 0.8;   // seconds between two soldiers leaving
inline constexpr double HELI_ROPE_TIME = 1.3;      // seconds sliding down the rope
inline constexpr double HELI_LEAVE_AFTER = 2.0;    // seconds it lingers once empty, then flies off
inline constexpr double HELI_BLAST_MULT = 2.0;     // explosions hurt it this much more than a soldier
inline constexpr double HELI_FALL_G = 420;         // units/s^2 when shot down
inline constexpr double HELI_WRECK_RADIUS = 260;   // the crash only hurts what is this close
inline constexpr double HELI_WRECK_DAMAGE = 120;
// The called extraction helicopter (friendly; the enemy heli's model and flight, but it cannot be shot down).
inline constexpr double EXTRACT_DELAY = 25;         // seconds from the radio call to the bird coming in
inline constexpr double EXTRACT_LZ_RADIUS = 220;    // you must stand this close to the landing zone, with it on the ground
inline constexpr double EXTRACT_WAIT = 50;          // seconds it waits on the ground before it gives up and leaves
// Extracting takes a moment (#89): stay at the extraction (the bird on the ground) this long. Leaving starts it over;
// a hit holds it for EXTRACT_HURT_PAUSE.
inline constexpr double EXTRACT_HOLD = 3.0;
inline constexpr double EXTRACT_HURT_PAUSE = 0.6;
// #865: holding the LZ is not dead air. A called extraction with the map all but cleared sends a last ground wave
// at the landing zone: this many soldiers, this long after the call, from this far round the LZ.
inline constexpr int LZ_WAVE_COUNT = 5;
inline constexpr int LZ_WAVE_IF_FEWER = 3;          // only when fewer hostiles than this are still standing
inline constexpr double LZ_WAVE_DELAY = 10;         // seconds after the call
inline constexpr double LZ_WAVE_MIN_DIST = 900;     // spawn ring round the LZ (world units)
inline constexpr double LZ_WAVE_MAX_DIST = 1500;
inline constexpr double LZ_WAVE_MIN_PLAYER = 700;   // and never this close to the player
inline constexpr double NOISE_EXTRACT_HELI = 122;   // the rotor, heard at the landing zone from the call-in on (dB)
inline constexpr double EXTRACT_NOISE_EVERY = 1.0;  // seconds between the noise events it makes
inline constexpr double HELI_WRECK_BURN = 40;      // seconds the wreck burns
inline constexpr int HELI_REWARD = 250;            // money for shooting it down

// ---- personalities ----
enum class Personality { Aggressive, Cautious, Flanker, Sentry };

struct Profile {
    const char* name;
    double hearingDb;      // added to the hearing threshold (negative = keener)
    double sight;          // detection speed multiplier
    double aim;            // spread multiplier (lower = more accurate)
    double speed;          // movement multiplier
    double preferredRange; // combat distance it tries to hold
    double reaction;       // reaction-time multiplier
    bool flanks;
    bool ambushes;
    bool pursues;
    bool suppresses;
};

inline const Profile& profile(Personality p) {
    static const Profile kProfiles[] = {
        {"AGGRESSIVE", 2, 1.0, 1.15, 1.12, 330, 0.85, false, false, true, true},
        {"CAUTIOUS", -3, 1.15, 0.85, 0.92, 640, 1.1, false, true, false, false},
        {"FLANKER", 0, 1.0, 1.0, 1.08, 420, 1.0, true, false, true, false},
        {"SENTRY", -5, 1.25, 0.8, 0.85, 700, 0.9, false, true, false, true},
    };
    return kProfiles[static_cast<int>(p)];
}

// ---- morale (core/Morale.h): Enemy::morale 0..1, 1 steady, 0 broken ----
// Per personality: fragility scales every drop (Cautious breaks first, a Sentry almost never), recover is the gain per
// second once things are quiet, retreatBelow the morale under which he falls back, yield scales how readily a shout
// makes him give up.
struct MoraleProfile {
    double fragility, recover, retreatBelow, yield;
};

inline const MoraleProfile& moraleProfile(Personality p) {
    static const MoraleProfile kMorale[] = {
        {0.8, 0.035, 0.25, 0.8},    // AGGRESSIVE
        {1.5, 0.020, 0.55, 1.3},    // CAUTIOUS
        {1.0, 0.030, 0.35, 1.0},    // FLANKER
        {0.25, 0.050, 0.10, 0.3},   // SENTRY
    };
    return kMorale[static_cast<int>(p)];
}

inline constexpr double MORALE_MATE_DIED_SEEN = 0.25;     // a mate killed in his sight within MORALE_DEATH_RADIUS
inline constexpr double MORALE_MATE_DIED_HEARD = 0.12;    // ...or close by with no line of sight
inline constexpr double MORALE_DEATH_RADIUS = 900;
inline constexpr double MORALE_DEATH_NEAR = 450;
inline constexpr double MORALE_MATE_SURRENDERED = 0.15;   // a mate throws his hands up in his sight
inline constexpr double MORALE_GRENADE = 0.22;            // a grenade lands near him
inline constexpr double MORALE_FLASHBANG = 0.30;          // caught in a flashbang
inline constexpr double BLOOD_WALL_RANGE = 70;           // a hit man splatters a wall this close behind him (gore setting)
inline constexpr double MORALE_HIT = 0.06;                // being hit, plus MORALE_HIT_PER_HP of his health lost
inline constexpr double MORALE_HIT_PER_HP = 0.30;
inline constexpr double MORALE_ALONE_RADIUS = 1200;       // no living, free squad mate this close = alone
inline constexpr double MORALE_ALONE_DRAIN = 0.03;        // per second while alone and in a fight
inline constexpr double MORALE_ALONE_FLOOR = 0.15;        // being alone on its own never takes him below this
inline constexpr double MORALE_LOW_AMMO = 0.25;           // magazine share under which he is rattled...
inline constexpr double MORALE_LOW_AMMO_DRAIN = 0.02;     // ...per second while in a fight
inline constexpr double MORALE_QUIET_TIME = 6.0;          // seconds with no hit or scare before he recovers
inline constexpr double MORALE_RALLY_RATE = 0.03;         // extra per second beside a steady mate out of the fight
inline constexpr double MORALE_RALLY_RADIUS = 350;
inline constexpr double MORALE_RETREAT_HYST = 0.15;       // he stops falling back once morale is this far above the line
inline constexpr double MORALE_BREAK = 0.10;              // at or under this, cornered, alone or blind: he gives up unasked
inline constexpr double MORALE_BREAK_RANGE = 500;         // ...with the player this close
inline constexpr double SURRENDER_WATCH_DIST = 1200;   // a kneeling man stays down while you are in sight this close...
inline constexpr double SURRENDER_STAND_DOWN = 20.0;   // ...and gets up, armed and alert, after this long unwatched
inline constexpr double RETREAT_MIN_DIST = 500;           // he falls back at least this far from the player
// The shout (Z): 72 dB, to soldiers in front of you in sight within SHOUT_RANGE, once per SHOUT_COOLDOWN.
inline constexpr double NOISE_SHOUT = 72;
inline constexpr double SHOUT_RANGE = 900;
inline constexpr double SHOUT_CONE_DEG = 70;
inline constexpr double SHOUT_COOLDOWN = 3.0;
inline constexpr double SHOUT_BASE = 0.12;                // chance for a steady, aware soldier at point blank
inline constexpr double SHOUT_LOW_MORALE = 0.70;          // plus this times (1 - morale)
inline constexpr double SHOUT_UNAWARE = 0.25;             // caught unaware or not yet seen you
inline constexpr double SHOUT_BLIND = 0.35;               // flashed
inline constexpr double SHOUT_ALONE = 0.20;
inline constexpr double SHOUT_FAR_FACTOR = 0.4;           // chance multiplier at SHOUT_RANGE (1 inside SHOUT_NEAR)
inline constexpr double SHOUT_NEAR = 300;
inline constexpr double SHOUT_POSTED_FACTOR = 0.5;        // gunners and snipers are hard to scare
inline constexpr double SHOUT_MAX = 0.95;
// Arrest: hold the interact key beside a kneeling man.
inline constexpr double ARREST_TIME = 1.6;
inline constexpr double ARREST_RANGE = 130;
inline constexpr double KIA_PAYOUT_FRAC = 0.25;   // killed in action: this share of the mission's earnings is paid (#103)
inline constexpr int REWARD_ARREST = 70;                  // more than a kill with a headshot (30 + 10)
inline constexpr int XP_ARREST = 150;                     // more than XP_KILL
inline constexpr int GRADE_EXECUTION_COST = 12;           // points off the grade per surrendered man you shot

// ---- where an attachment sits on its rail (gunsmith: parts slide freely; position changes handling a little) ----
inline constexpr double OPTIC_RELIEF_FOV_PER_CM = 0.012;   // optic slid forward: eye relief grows, view narrows (per cm)
inline constexpr double OPTIC_ALIGN_SLOW_PER_CM = 0.015;   // sight slower to line up per cm off the eye's best spot
inline constexpr double GRIP_RECOIL_PER_CM = 0.006;        // foregrip further forward: less recoil (leverage), per cm
inline constexpr double GRIP_ADS_SLOW_PER_CM = 0.004;      // ... but slower to bring up
inline constexpr double FRONT_MASS_ADS_PER_CM = 0.003;     // laser or light further forward: slower to bring up, per cm
inline constexpr int SKIN_PRICE = 250;                     // an attachment camo or finish, bought once per attachment type
inline constexpr double MOUNT_EFFECT_REACH = 12;           // the effect stops growing this far (cm) from the default spot
// The gunsmith's stat bars (core/SmithStats.h).
inline constexpr double SMITH_HANDLING_STOCK = 0.5;         // HANDLING bar of a stock gun; doubling the sights-up speed fills it
inline constexpr double SMITH_MOBILITY_FLOOR = 0.75;        // MOBILITY bar: empty at this walking-speed multiplier...
inline constexpr double SMITH_MOBILITY_FULL = 1.12;         // ...and full at this one
inline constexpr double SMITH_STEALTH_DB_PER_BAR = 70;      // STEALTH bar: dB off the report that fill a whole bar

// ---- Ranks and experience (core/Progression.h) ----
// Going from rank r to r + 1 takes RANK_BASE_XP + RANK_STEP_XP * (r - 1) experience, so rank 30 needs 78,300 in all.
inline constexpr int RANK_COUNT = 30;
inline constexpr int RANK_BASE_XP = 600;
inline constexpr int RANK_STEP_XP = 150;
// Experience for each event (it also counts as score).
inline constexpr int XP_KILL = 100;
inline constexpr int XP_HEADSHOT = 25;          // on top of the kill
inline constexpr int XP_UNDETECTED = 50;        // on top of the kill: he never saw you
inline constexpr int XP_DOOR_KICK = 5;
inline constexpr int XP_STAGE = 250;            // times the stage number (1, 2, 3 ...)
inline constexpr int XP_EXTRACT = 1000;         // mission complete
inline constexpr int XP_GHOST = 750;            // mission complete and the raid alarm never went off
inline constexpr int XP_OBJECTIVE = 400;        // an optional stage objective completed
inline constexpr int XP_HELI = 300;             // the reinforcement helicopter shot down
// ---- optional stage objectives (core/Objectives.h) ----
inline constexpr int OBJ_INTEL_REWARD = 125, OBJ_CACHE_REWARD = 150;   // money, paid once; never more than a section pays (#868)
inline constexpr int STAGE_PAY = 150;                                  // times the section's number
inline constexpr int STAGE_HVT_BONUS = 200, STAGE_DATA_BONUS = 250, STAGE_RELAY_BONUS = 300;   // on top, for the section's own goal
inline constexpr int CONTRACT_REWARD = 200;              // money, paid once with the last section (#871)
inline constexpr int CONTRACT_PAR_PER_SECTION = 240;     // seconds: the SWIFT contract's time for each section
inline constexpr double RETRY_MIN_HEALTH = 60;       // a checkpoint retry never starts below these (#842)
inline constexpr int RETRY_MIN_MEDKITS = 1, RETRY_MIN_MAGS = 2;
inline constexpr double OBJ_REACH = 90;           // how close you stand to the briefcase or the cache
inline constexpr double OBJ_PLANT_TIME = 3.0;     // seconds holding interact to plant the charge
inline constexpr double OBJ_FUSE = 6.0;           // seconds from planting to the blast
inline constexpr double OBJ_BLAST_RADIUS = 520, OBJ_BLAST_DAMAGE = 140;
inline constexpr double OBJ_NOISE_PLANT = 30;     // dB: quiet fiddling
// Section goals (#97): the laptop's download is held like the charge, the officer is a little tougher than his men.
inline constexpr double OBJ_DOWNLOAD_TIME = 8.0;  // seconds holding interact at the laptop (kept if you let go)
inline constexpr double HVT_HEALTH_MULT = 1.5;    // the officer's health over a rifleman's
// First-run tips (#94): how long one stays on screen, when the first one comes, how near a sealed gate shows its tip,
// and how long one must stay up before it counts as seen (#876).
inline constexpr double HINT_TIME = 8.0, HINT_FIRST_AT = 4.5, HINT_GATE_RANGE = 260, HINT_SEEN_AFTER = 3.0;
// ---- the mission grade (prog::gradeMission): points out of 100, S to D ----
inline constexpr int GRADE_BASE = 40;              // mission complete (a failed mission is always a D)
inline constexpr int GRADE_STEALTH_MAX = 30;       // never detected; each detection costs GRADE_DETECTION_COST, the raid alarm voids it
inline constexpr int GRADE_DETECTION_COST = 8;
inline constexpr int GRADE_ACCURACY_MAX = 15;      // full marks from GRADE_ACCURACY_GOOD hits per shot; no shots fired is full marks
inline constexpr double GRADE_ACCURACY_GOOD = 0.5;
inline constexpr int GRADE_HEADSHOT_MAX = 5;       // full marks when GRADE_HEADSHOT_GOOD of the kills are headshots
inline constexpr double GRADE_HEADSHOT_GOOD = 0.5;
inline constexpr int GRADE_UNDETECTED_MAX = 5;     // the share of kills the soldier never saw coming
inline constexpr int GRADE_SPEED_MAX = 5;          // full marks at GRADE_PAR_TIME seconds, nothing at three times that
inline constexpr double GRADE_PAR_TIME = 600.0;
inline constexpr int GRADE_MIN_S = 90, GRADE_MIN_A = 75, GRADE_MIN_B = 60, GRADE_MIN_C = 45;
inline constexpr int GRADE_BONUS_S = 400;          // money for an S
inline constexpr int GRADE_BONUS_A = 200;          // money for an A
// ---- under-door mirror (hold Z crouched at a closed door) ----
inline constexpr double MIRROR_DEPLOY_TIME = 1.0;    // seconds to slide it under
inline constexpr double MIRROR_RANGE = 380.0;        // how far past the door it shows (about 9 m)
inline constexpr double MIRROR_COS_HALF = 0.707;     // cone half angle 45 degrees
inline constexpr double MIRROR_TAG_TIME = 4.0;       // a soldier stays marked this long after the mirror last saw him
inline constexpr double MIRROR_REFRESH = 0.25;       // while deployed it looks again this often
// ---- the jump (exact integration, the same at any frame rate) ----
inline constexpr double JUMP_GRAVITY = 7.0;    // wall heights per second squared
inline constexpr double JUMP_SPEED = 1.45;     // apex 0.15 of a wall (about 0.6 m); higher props are climbed (#147)
inline constexpr double MANTLE_MIN_RISE = 0.14; // props this much over your feet or more are climbed, not jumped
inline constexpr double MANTLE_TIME = 0.35;     // s to climb onto a ledge, plus...
inline constexpr double MANTLE_TIME_PER_WALL = 0.6;   // ...this per wall height of rise
inline constexpr double AIR_ACCEL = 70.0;       // units/s^2: in the air the keys only nudge the take-off velocity (#144)
inline constexpr double JUMP_TAKEOFF_PUSH = 160.0; // units/s: the push off adds up to this toward the held keys (no more than walking pace)
inline constexpr double LAND_SLOW_MUL = 0.55;   // just after landing you move at this share of your pace...
inline constexpr double LAND_SLOW_TIME = 0.2;   // ...for this long (s), easing back to full pace...
// ...plus this per unit of landing speed (wall heights a second). #749: a jump on flat ground lands at JUMP_SPEED,
// about 1.45 (not 2.9): about 0.07 s more; a storey's drop lands at about 3.7 to 4.4, about 0.2 s more (under LAND_SLOW_MAX).
inline constexpr double LAND_SLOW_PER_SPEED = 0.05;
inline constexpr double LAND_SLOW_MAX = 0.6;    // s: the longest slowdown (a storey's drop)
inline constexpr double JUMP_COOLDOWN = 0.3;    // s after a landing before the next jump: no bunny hopping
inline constexpr int MAX_SHOTS_PER_STEP = 4;   // held fire: rounds that may come out in one simulation step (#117)
// ---- the classic HUD's quieter pieces (#127; core/HudFade.h) ----
inline constexpr double HUD_IDLE_AFTER = 3.0;   // s without a change before the slot bar, score and noise words dim
inline constexpr double HUD_IDLE_FADE = 0.8;    // s to dim
inline constexpr double HUD_IDLE_ALPHA = 0.3;   // the opacity they settle at
// ---- menu motion and sounds (#115; core/UiEase.h) ----
inline constexpr double UI_HOVER_IN = 0.08;          // s for a hover highlight to come fully on
inline constexpr double UI_HOVER_OUT = 0.16;         // s for it to fade when the pointer leaves
inline constexpr double UI_PRESS_SCALE = 0.975;      // a button held down shrinks to this
inline constexpr double UI_TAB_FADE = 0.18;          // s for a new tab's page to come up out of the dark
inline constexpr double UI_TAB_FADE_PEAK = 0.7;      // how dark it starts (share of black)
inline constexpr double UI_SCREEN_FADE = 0.22;       // s for a new screen (pause, backpack, settings, play) to fade in
inline constexpr double UI_SCREEN_FADE_PEAK = 0.6;   // how dark it starts
inline constexpr double UI_HOVER_VOL = 0.14;         // the tick when the pointer comes onto a button, tab or card
inline constexpr double UI_CLICK_VOL = 0.45;         // a click on one
// ---- controller (#107; core/Gamepad.h) ----
inline constexpr double PAD_LOOK_DEAD = 0.15;        // right stick: share of the throw that does nothing (radial)
inline constexpr double PAD_MOVE_DEAD = 0.22;        // left stick: the same, before it walks
inline constexpr double PAD_LOOK_CURVE = 2.0;        // look rate = (stick past the dead zone) ^ this: fine aim near the centre
inline constexpr double PAD_LOOK_SPEED = 540;        // full right stick at CONTROLLER LOOK SPEED 1x, in mouse counts a second (~200 deg/s)
inline constexpr double PAD_TRIGGER_ON = 0.4;        // share of a trigger's pull that counts as pressed
inline constexpr double PAD_MENU_STICK = 0.55;       // left stick throw that moves a menu focus
inline constexpr double PAD_MENU_REPEAT_DELAY = 0.4; // s a held D-pad or stick waits before it repeats in a menu
inline constexpr double PAD_MENU_REPEAT = 0.12;      // s between repeats after that

// ---- frame time (Game::advance) ----
inline constexpr double MAX_FRAME_TIME = 0.25;     // a longer stall (window drag, level load) is not caught up
inline constexpr double MAX_SIM_STEP = 1.0 / 30;   // a longer frame runs in equal sub-steps no longer than this
inline constexpr int MAX_SUB_STEPS = 8;
static_assert(MAX_FRAME_TIME <= MAX_SIM_STEP * MAX_SUB_STEPS, "a capped frame would need sub-steps longer than MAX_SIM_STEP");
inline constexpr double DEBRIEF_DELAY_WIN = 2.0;    // seconds from MISSION COMPLETE to the debrief
inline constexpr double DEBRIEF_DELAY_DEAD = 2.5;   // seconds from death to the debrief

// ---- security cameras (GameCameras.cpp) ----
inline constexpr double CAM_RANGE = 700;            // how far a camera sees
inline constexpr double CAM_FOV_HALF = 0.42;        // half of its view cone, radians (about 24 degrees)
inline constexpr double CAM_SWEEP_HALF = 0.95;      // it pans this far either side of straight out from its wall
inline constexpr double CAM_SWEEP_SPEED = 0.45;     // radians per second of the pan phase
inline constexpr double CAM_DETECT_TIME = 2.4;      // seconds in plain view, close and well lit, before it raises the alarm
inline constexpr double CAM_DECAY = 0.5;            // detection lost per second once you are out of its view
inline constexpr double CAM_COOLDOWN = 18;          // seconds before a camera that raised the alarm will do it again
inline constexpr double CAM_NEAR_SENSE = 60;        // right under the lens counts as in view whatever the angle
inline constexpr double CAM_HIT_RADIUS = 20;        // a round passing this close to the camera body hits it
inline constexpr double CAM_HIT_MIN_H = 0.55;       // a round hits it only between these heights (fractions of a wall)
inline constexpr double CAM_HIT_MAX_H = 1.0;
inline constexpr double CAM_MOUNT_H = 0.8;          // the camera hangs this high on its wall
inline constexpr double CAM_SPACING = 700;          // no two cameras closer than this
inline constexpr int CAM_MAX = 6;
inline constexpr double CAM_ALERT_BAR = 0.12;       // what a camera raising the alarm adds to the compound's alert bar
inline constexpr double NOISE_CAMERA_BEEP = 62;     // the beep, as a sound event soldiers may hear
inline constexpr double CAM_MAP_SEEN_RANGE = 900;   // the HUD CLASSIC minimap marks a camera you have had in view within this

// Aim punch when the player is hit (core/Flinch.h)
inline constexpr double FLINCH_PER_DMG = 0.0006;    // radians of kick per health point of damage (a 20 point round is 0.7 degrees)
inline constexpr double FLINCH_MAX = 0.035;         // radians: no single hit kicks more than 2 degrees
inline constexpr double FLINCH_MAX_OFFSET = 0.05;   // radians: the view is never pushed further than this by a burst of hits
inline constexpr double FLINCH_YAW_SHARE = 0.7;     // the sideways kick as a share of the upward one, for a hit straight from the side
// Wall heights the eye drops per unit of landing speed. #749: a jump on flat ground lands at about 1.45, so its dip
// is about 0.03 (not 0.06); a storey's drop (3.7 to 4.4) dips about 0.07 to 0.09, just under LAND_DIP_MAX.
inline constexpr double LAND_DIP_PER_SPEED = 0.02;
inline constexpr double LAND_DIP_MAX = 0.1;         // wall heights: the deepest dip (a storey's drop)
inline constexpr double LAND_DIP_RATE = 14.0;       // spring rate (1/s): the eye is back up in about 0.4 s
inline constexpr double LAND_PITCH_PER_SPEED = 0.004; // radians of downward view kick per unit of landing speed (a comfort option: scaled by hit flinch)
inline constexpr double LAND_PITCH_MAX = 0.025;     // radians
inline constexpr double LAND_GUN_DROP = 1.5;        // the gun sinks this many times the eye's dip
inline constexpr double LAND_STEP_VOL = 0.6;        // landing footstep loudness scale at no speed...
inline constexpr double LAND_STEP_VOL_PER_SPEED = 0.4; // ...plus this per unit of landing speed
inline constexpr double LAND_STEP_PITCH = 0.82;     // lower pitched than a stride
inline constexpr double FLINCH_RATE = 16.0;         // spring rate (1/s): back within about half a second

// ---- ambient beds (core/AmbientBeds.h): quiet looping beds under everything, levels 0..1 ----
inline constexpr double AMB_WIND = 0.30;            // wind outdoors on a clear day (storm x2, fog and rain about half)
inline constexpr double AMB_WIND_GUST = 0.25;       // added at the peak of a passing gust (Game::ambientDb)
inline constexpr double AMB_BIRDS = 0.28;           // birdsong on a clear day (dusk less; none at night or in rain)
inline constexpr double AMB_INSECTS = 0.26;         // crickets on a dry night (dusk less)
inline constexpr double AMB_URBAN = 0.24;           // distant traffic and city hum on the town, office and complex maps
inline constexpr double AMB_URBAN_RURAL = 0.10;     // the same far off on the other maps
inline constexpr double AMB_ROOM = 0.30;            // room tone indoors (ventilation, the hum of the lights)
inline constexpr double AMB_INDOOR_OUTSIDE = 0.30;  // indoors, the outdoor beds are heard at this share (through walls)
inline constexpr double AMB_RAMP_S = 1.0;           // seconds a bed takes to reach a new level

// ---- music (#174; core/Music.h, the synthesised layers in audio/Audio.cpp) ----
inline constexpr double MUSIC_FADE_S = 3.0;         // s for a music layer to cross-fade to a new level
inline constexpr double MUSIC_FIGHT_HOLD = 9.0;     // s of calm before the combat layer drops to the tension layer
inline constexpr double MUSIC_SEARCH_HOLD = 12.0;   // s of calm before the tension layer drops to the quiet one
inline constexpr double MUSIC_SHOT_WINDOW = 4.0;    // s after the player fires that soldiers on alert count as a fight
inline constexpr double MUSIC_STING_GAP = 30.0;     // s without a fight before a new one plays the SPOTTED stinger
inline constexpr double MUSIC_MENU_VOL = 0.42;      // layer levels before the MUSIC slider
inline constexpr double MUSIC_EXPLORE_VOL = 0.16;   // (quiet: footsteps and voices must still carry over it)
inline constexpr double MUSIC_TENSION_VOL = 0.24;
inline constexpr double MUSIC_COMBAT_VOL = 0.32;
inline constexpr double MUSIC_PAUSE_DUCK = 0.5;     // the mission score under the pause menu and the backpack
inline constexpr double MUSIC_STING_VOL = 0.5;

// ---- tone mapping (core/ToneMap.h, the GPU world and sky shaders; #190) ----
// Linear light is scaled by the exposure for the time of day, then kept as it is up to the knee and rolled off
// smoothly toward white above it, so sunlit pale concrete keeps its texture instead of clipping flat.
inline constexpr double TONE_KNEE = 0.75;           // linear level where the highlight shoulder starts (0..1)
inline constexpr double EXPOSURE_DAY = 1.0;
inline constexpr double EXPOSURE_DUSK = 1.0;
inline constexpr double EXPOSURE_NIGHT = 1.1;       // a touch more so night does not crush to black

// ---- wounded blood trail (Game::simulateEnemies) ----
inline constexpr double BLEED_DRIP_HEALTH = 0.7;      // below this share of max health a moving soldier drips blood
inline constexpr double BLEED_DRIP_FULL_HEALTH = 0.1; // at or below this share he drips at the shortest interval
inline constexpr double BLEED_DRIP_FAR = 90;          // world units walked between drops at 70% health
inline constexpr double BLEED_DRIP_NEAR = 35;         // world units walked between drops at 10% health or worse
inline constexpr double BLEED_DRIP_JITTER = 6;        // +/- world units a drop lands off his centre
// Distance a wounded soldier walks between blood drops: none at 70% health or better, 35 units at 10% or worse.
inline double bleedInterval(double health01) {
    if (health01 >= BLEED_DRIP_HEALTH) {
        return std::numeric_limits<double>::infinity();
    }
    if (health01 <= BLEED_DRIP_FULL_HEALTH) {
        return BLEED_DRIP_NEAR;
    }
    const double t = (BLEED_DRIP_HEALTH - health01) / (BLEED_DRIP_HEALTH - BLEED_DRIP_FULL_HEALTH);
    return BLEED_DRIP_FAR + (BLEED_DRIP_NEAR - BLEED_DRIP_FAR) * t;
}

} // namespace bal
