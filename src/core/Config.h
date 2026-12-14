#pragma once

#include <cmath>

#include "core/Rgba.h"

// ============================================================
// GAME SETTINGS
// ============================================================

namespace cfg {

inline constexpr double kPi = 3.14159265358979323846;

inline constexpr double toRadians(double deg) { return deg * kPi / 180.0; }

inline constexpr int WIDTH = 1200;
inline constexpr int HEIGHT = 800;

inline constexpr int MAP_W = 4800;
inline constexpr int MAP_H = 3600;

// Rays stop here; fog reaches full strength at FOG_DIST.
inline constexpr double VIEW_DIST = 4600;
inline constexpr double FOG_DIST = 3600;

// One ray per screen column. The Java build cast 800 rays (1.5 px strips)
// to save time; the multithreaded C++ raycaster can afford full resolution.
inline constexpr int NUM_RAYS = WIDTH;
inline constexpr double FOV = kPi / 2.4;

// Radians per mouse count at sensitivity 1, for both axes (1:1, as in other shooters; #69). Settings::verticalSens
// scales the vertical axis on its own.
inline constexpr double MOUSE_SENS = 0.0065;
inline constexpr double PITCH_MAX = 0.7;   // about 40 degrees up or down with the classic raycaster: its view is a shifted-lens projection (the horizon slides), so very steep angles stretch the edges of the picture
inline constexpr double PITCH_MAX_TILT = 1.40;   // about 80 degrees with the GPU renderer, whose camera really tilts (walls lean in perspective)
// Height of a full wall in world units (about 4 m at 43 units per metre). The camera is a pinhole: one focal length
// in pixels serves both axes, so a wall is drawn exactly as tall for its distance as it is wide. Walls, doors,
// soldiers, projectiles and sun shadows all use it, or sprites detach from walls.
inline constexpr double WALL_WORLD_HEIGHT = 170.0;
// A doorway's height as a share of a storey (#184): 102 units, about 1.15 times a soldier's height (0.52 of the storey),
// as a 2.05 m door is to a 1.8 m man. The lintel above it is drawn wall; the CPU and GPU renderers both use this.
inline constexpr double DOOR_HEIGHT_FRAC = 0.6;

// Focal length in pixels for a horizontal field of view (rectilinear: straight walls stay straight on screen).
inline double focalPx(double fov) { return WIDTH * 0.5 / std::tan(fov * 0.5); }
// Maximum cone spread around the camera's vanishing point. Kept very
// tight so rounds visibly go where the crosshair points; movement /
// ADS modify it from this small base.
inline constexpr double BULLET_SPREAD = toRadians(0.55);
inline constexpr double BULLET_VERTICAL_SPREAD = toRadians(0.55);
// Very slight bullet drop: a round's height (fraction of wall height) falls by 0.5 * DROP * t^2 over t seconds.
// Rifles are zeroed so the round crosses the crosshair line at ZERO_RANGE and sags only a little beyond it.
inline constexpr double BULLET_DROP = 0.05 * 0.4;   // 60% less than the original 0.05
inline constexpr double BULLET_ZERO_RANGE = 3000;
// Extra hit radius per unit flown (capped), so far-away targets, which are tiny on screen, stay hittable.
inline constexpr double HIT_FORGIVENESS_PER_UNIT = 0.003;
inline constexpr double HIT_FORGIVENESS_MAX = 14;
inline constexpr double PLAYER_BULLET_SPEED = 9600;   // 3x the old 3200; rounds are swept along their whole per-frame segment, so speed cannot tunnel
inline constexpr double PLAYER_BULLET_LIFE = 1.5;

// Sideways camera shift (world units) when leaning with Q/E: about 40 cm, a lean from the hips (#165).
inline constexpr double LEAN_EYE_SHIFT = 18;
// Camera roll (radians) at full lean: about 8 degrees, so a lean reads as a head tilt (#165).
inline constexpr double LEAN_ROLL_MAX = 0.14;
// Moving while fully leaned is this much slower (blended by how far you lean).
inline constexpr double LEAN_MOVE_PENALTY = 0.25;

// Extra spread added while moving / sprinting.
inline constexpr double MOVE_SPREAD_PENALTY = 0.0025;

// Fire modes: 0 = AUTO, 1 = BURST (3-round), 2 = SEMI.
inline constexpr const char* FIRE_MODE_NAMES[3] = {"AUTO", "BURST", "SEMI"};

// Kickable doors (killhouse).
inline constexpr double KICK_RANGE = 200;
inline constexpr double KICK_DAMAGE = 35;
inline constexpr double KICK_STUN = 1.4;

// Enemy gunfire ping on the minimap (seconds shown).
inline constexpr double PING_LIFE = 1.4;

// Walls never move, so they are bucketed into a uniform grid once.
inline constexpr int GRID_CELL = 64;

} // namespace cfg

// ============================================================
// COLORS
// ============================================================

// CamelCase names on purpose: raylib #defines WHITE, RED, YELLOW, ...
namespace pal {

inline constexpr RGBA White{255, 255, 255};
inline constexpr RGBA DarkGray{64, 64, 64};

inline constexpr RGBA ScopeBlack{8, 8, 10};

inline constexpr RGBA DoorWood{178, 132, 78};
inline constexpr RGBA DoorDark{120, 86, 50};
inline constexpr RGBA DoorLight{214, 170, 112};

// Muted wall colors so the screen is easier on the eyes.
inline constexpr RGBA Wall{125, 105, 82};
inline constexpr RGBA WallDark{82, 70, 58};
inline constexpr RGBA WallLight{155, 135, 108};

inline constexpr RGBA Green{0, 235, 100};
inline constexpr RGBA Yellow{255, 225, 70};
inline constexpr RGBA Blue{100, 149, 237};

inline constexpr RGBA Skin{232, 190, 150};
inline constexpr RGBA Wood{140, 85, 45};

inline constexpr RGBA TracerCore{255, 240, 180};
inline constexpr RGBA TracerGlow{255, 170, 30};

} // namespace pal
