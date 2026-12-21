#pragma once

#include <algorithm>
#include <array>
#include <cmath>

// Purely presentational camera and combat feel: directional jolts from blasts, landings and near misses,
// suppression micro-tremor, hit confirmation pulse, incoming damage direction arcs, and footstep-synced head bob.
// Never modifies player aim (angle/pitch), weapon spread, AI, or weapon sway (owned by anim).
// Platform independent and unit-tested.
namespace camfeel {

inline constexpr double kPi = 3.14159265358979323846;

// Wrap angle delta into [-pi, pi].
inline double wrapAngle(double a) {
    a = std::fmod(a, 2.0 * kPi);
    if (a > kPi) a -= 2.0 * kPi;
    if (a < -kPi) a += 2.0 * kPi;
    return a;
}

inline double clamp01(double v) {
    return std::max(0.0, std::min(1.0, v));
}

// Critically damped scalar spring toward zero, exact for any dt (frame-rate independent).
struct Spring {
    double x = 0.0;
    double v = 0.0;

    void impulse(double dv) { v += dv; }
    void kick(double dx) { x += dx; }

    void step(double dt, double rate, double snapX = 1e-4, double snapV = 1e-3) {
        if (dt <= 0.0 || (x == 0.0 && v == 0.0)) {
            return;
        }
        const double e = std::exp(-rate * dt);
        const double b = v + rate * x;
        x = (x + b * dt) * e;
        v = (v - rate * b * dt) * e;
        if (std::fabs(x) < snapX && std::fabs(v) < snapV) {
            x = 0.0;
            v = 0.0;
        }
    }

    void reset() {
        x = 0.0;
        v = 0.0;
    }

    bool active() const { return x != 0.0 || v != 0.0; }
};

// Tuning constants (world units: 1 wall height = 100 units ~= 2.3 m in map space).
namespace tune {
// Landing camera trauma (non-damaging hops stay subtle; heavy drops hit harder).
inline constexpr double kLandShakeMinSpeed = 0.7;
inline constexpr double kLandTraumaPerSpeed = 0.095;
inline constexpr double kLandTraumaMax = 0.42;
inline constexpr double kLandPitchKick = 0.011;     // rad/speed, presentational nod only
inline constexpr double kLandRollKick = 0.008;      // rad/speed, slight off-balance roll
inline constexpr double kLandDipUnits = 3.2;        // world Z units per speed unit (clamped)
inline constexpr double kLandDipMaxUnits = 11.0;

// Blast directional shockwave impulse (in addition to Game::trauma).
inline constexpr double kBlastPitchKick = 0.032;    // rad at strength 1
inline constexpr double kBlastRollKick = 0.028;     // rad away from blast
inline constexpr double kBlastShiftPx = 10.0;       // screen px punch at strength 1

// Near-miss supersonic crack (enemy round passing inside BULLET_WHIZ_RANGE).
inline constexpr double kNearMissTraumaMax = 0.14;
inline constexpr double kNearMissSniperMul = 1.45;
inline constexpr double kNearMissRollKick = 0.020;  // rad away from passing side
inline constexpr double kNearMissYawKick = 0.010;   // rad away (camera only, never player.angle)
inline constexpr double kNearMissPitchKick = 0.006; // subtle duck flinch
inline constexpr double kNearMissFlashDecay = 5.5;  // 1/s for crack edge pulse

// Suppression tremor (scaled by settings.cameraShake).
inline constexpr double kSuppressShakePx = 3.8;
inline constexpr double kSuppressRollRad = 0.009;

// Outgoing hit confirmation kick (camera only, tiny and crisp).
inline constexpr double kHitPitchBase = 0.0022;
inline constexpr double kHitPitchHead = 0.0042;
inline constexpr double kHitPitchKill = 0.0055;
inline constexpr double kHitRollKill = 0.0045;
inline constexpr double kHitMarkerDur = 0.22;

// Incoming damage direction arc pool.
inline constexpr int kMaxDamageDirs = 6;
inline constexpr double kDmgMergeAngle = 0.32;      // rad: nearby hits refresh/boost one arc
inline constexpr double kDmgDurMin = 0.75;          // s for light graze
inline constexpr double kDmgDurMax = 1.35;          // s for heavy hit

// Footstep-synced head bob (world units & radians; strictly separate from eyeFrac and gun bobX/bobY).
inline constexpr double kBobUpWalk = 1.85;          // world Z units (peak-to-peak ~3.7 u, subtle & grounded)
inline constexpr double kBobRightWalk = 1.10;       // world lateral units
inline constexpr double kBobRollWalk = 0.0055;      // rad gentle horizon sway
inline constexpr double kBobSprintMul = 1.45;
inline constexpr double kBobCrouchMul = 0.55;
inline constexpr double kBobStairMul = 0.65;
inline constexpr double kBobAdsMul = 0.15;          // calm down the sights
inline constexpr double kBobStepImpulseWalk = 0.85; // heel-strike dip impulse (world Z units)
inline constexpr double kBobStepImpulseSprint = 1.55;
inline constexpr double kBobStepImpulseCrouch = 0.4;
inline constexpr double kBobEaseRate = 11.0;        // 1/s blend in/out
inline constexpr double kBobStepRate = 16.0;        // 1/s heel-strike spring
} // namespace tune

// Trauma added for a landing at vertical impact speed (wall heights / second).
inline double landingTrauma(double impactSpeed) {
    if (impactSpeed <= tune::kLandShakeMinSpeed) {
        return 0.0;
    }
    return std::min(tune::kLandTraumaMax, (impactSpeed - tune::kLandShakeMinSpeed) * tune::kLandTraumaPerSpeed);
}

// One active incoming damage direction indicator, anchored in world bearing so turning updates its screen angle.
struct DamageDir {
    double worldBearing = 0.0;   // radians: world angle from player toward the attacker
    double age = 0.0;
    double duration = 0.0;
    double intensity = 0.0;      // 0..1

    bool active() const { return duration > 0.0 && age < duration; }
    double alpha() const {
        if (!active()) return 0.0;
        const double t = age / duration;
        // Quick attack, smooth ease-out fade.
        return intensity * std::pow(1.0 - clamp01(t), 1.5);
    }
};

// Presentational hitmarker envelope for animated pop/tighten feedback.
struct HitPulse {
    double t = 0.0;         // seconds remaining
    double duration = tune::kHitMarkerDur;
    bool head = false;
    bool kill = false;

    bool active() const { return t > 0.0; }
    double norm() const { return duration > 0.0 ? clamp01(t / duration) : 0.0; }
    // 1 at the instant of impact -> 0 as it settles (fast ease-out for crisp pop).
    double pop() const {
        const double k = norm();
        return k * k;
    }
};

// Read-only camera offsets produced by CameraFeel. All fields already include motion-sensitivity scaling.
struct CameraOffset {
    double right = 0.0;    // world lateral shift (screen right)
    double up = 0.0;       // world vertical shift (+up)
    double pitch = 0.0;    // radians (+looks up)
    double yaw = 0.0;      // radians (+turns right)
    double roll = 0.0;     // radians (+clockwise on screen)
    double shiftX = 0.0;   // screen pixel offset
    double shiftY = 0.0;   // screen pixel offset

    double shiftMag() const { return std::hypot(shiftX, shiftY); }
};

struct State {
    // Critically damped springs for purely presentational jolts (never touch player.angle/pitch/eyeFrac).
    Spring pitch;
    Spring yaw;
    Spring roll;
    Spring shiftX;
    Spring shiftY;
    Spring landDip;      // extra presentational landing eye drop (world Z units, positive = down)
    Spring stepDip;      // heel-strike pulse triggered on each footstep sound (world Z units, positive = down)

    // Smoothed head-bob state.
    double bobBlend = 0.0;
    double bobLat = 0.0;     // [-1, 1] lateral stride wave
    double bobVert = 0.0;    // [0, 1] downward dip wave (peaks at footfall)
    double bobRollS = 0.0;   // [-1, 1] gentle footstep roll

    // Suppression crack flash & hit confirmation envelope.
    double nearMissFlash = 0.0;   // 0..1 brief edge pulse when a round cracks past
    double suppressTime = 0.0;    // clock for continuous tremor
    double nearMissSide = 0.0;    // last near-miss side (-1 left .. +1 right)
    HitPulse hitPulse;

    // Fixed ring of incoming damage direction arcs.
    std::array<DamageDir, tune::kMaxDamageDirs> damageDirs{};

    void reset() { *this = State(); }

    // ---- Events ----

    // Directional blast shockwave (strength already includes proximity & wall occlusion).
    void blast(double relBearing, double strength) {
        const double s = std::max(0.0, std::min(1.5, strength));
        if (s <= 0.0) return;
        const double fromRight = std::sin(relBearing);    // +1 threat on right -> head jolts left
        const double fromAhead = std::cos(relBearing);    // +1 ahead, -1 behind
        pitch.kick(-tune::kBlastPitchKick * s * (0.4 + 0.6 * std::fabs(fromAhead)));
        // Head jolting left gives positive camera roll (matches leanRoll sign) and shifts scene right (+shiftX).
        roll.kick(fromRight * tune::kBlastRollKick * s);
        shiftX.kick(fromRight * tune::kBlastShiftPx * s);
        shiftY.kick(tune::kBlastShiftPx * 0.55 * s);
    }

    // Landing impact (fires for normal hops/drops too, not only damaging falls).
    void land(double impactSpeed, bool alternateSide = false) {
        if (impactSpeed <= tune::kLandShakeMinSpeed) return;
        const double over = impactSpeed - tune::kLandShakeMinSpeed;
        const double k = std::min(1.6, over / 3.0);
        pitch.kick(-std::min(0.030, over * tune::kLandPitchKick));
        roll.kick((alternateSide ? 1.0 : -1.0) * std::min(0.022, over * tune::kLandRollKick));
        landDip.kick(std::min(tune::kLandDipMaxUnits, over * tune::kLandDipUnits));
        shiftY.kick(4.5 * k);
    }

    // Enemy bullet cracking past within whiz range. `closeness` is 0 (edge) .. 1 (point blank).
    void nearMiss(double closeness, double relBearing, bool sniper) {
        const double c = clamp01(closeness);
        if (c <= 0.0) return;
        const double w = c * (sniper ? tune::kNearMissSniperMul : 1.0);
        const double fromRight = std::sin(relBearing);    // +1 right -> head flinches left
        const double side = std::fabs(fromRight) < 0.15 ? (std::cos(relBearing) >= 0.0 ? 1.0 : -1.0)
                                                        : (fromRight > 0.0 ? 1.0 : -1.0);
        // Consistent signs: threat on right -> roll > 0 (head tilts left), yaw < 0 (turns left), shiftX > 0 (world shifts right).
        roll.kick(side * tune::kNearMissRollKick * std::min(1.3, w));
        yaw.kick(-fromRight * tune::kNearMissYawKick * std::min(1.3, w));
        pitch.kick(-tune::kNearMissPitchKick * std::min(1.3, w));
        shiftX.kick(fromRight * 4.5 * std::min(1.3, w));
        nearMissFlash = std::max(nearMissFlash, clamp01(0.35 + 0.65 * w));
        nearMissSide = clamp01((fromRight + 1.0) * 0.5) * 2.0 - 1.0;
    }

    // Trauma contributed by a near miss (scaled at read time by settings.cameraShake).
    static double nearMissTrauma(double closeness, bool sniper) {
        const double c = clamp01(closeness);
        return std::min(tune::kNearMissTraumaMax * (sniper ? 1.25 : 1.0),
                        c * c * tune::kNearMissTraumaMax * (sniper ? tune::kNearMissSniperMul : 1.0));
    }

    // Outgoing hit confirmation (headshot/kill slightly punchier, still subtle).
    void confirmHit(bool head, bool kill, double sideHint = 1.0) {
        hitPulse.duration = kill ? 0.28 : tune::kHitMarkerDur;
        hitPulse.t = hitPulse.duration;
        hitPulse.head = head;
        hitPulse.kill = kill;
        const double p = kill ? tune::kHitPitchKill : head ? tune::kHitPitchHead : tune::kHitPitchBase;
        pitch.kick(p);
        if (kill) {
            roll.kick((sideHint >= 0.0 ? 1.0 : -1.0) * tune::kHitRollKill);
        }
    }

    // Record an incoming hit direction in world space. Nearby hits merge so full-auto pulses cleanly.
    void recordDamage(double worldBearing, double dmg) {
        if (dmg <= 0.0) return;
        const double intensity = clamp01(0.35 + dmg / 45.0);
        const double dur = tune::kDmgDurMin + (tune::kDmgDurMax - tune::kDmgDurMin) * clamp01(dmg / 50.0);
        int oldestIdx = 0;
        double oldestRatio = -1.0;
        for (int i = 0; i < tune::kMaxDamageDirs; ++i) {
            DamageDir& d = damageDirs[i];
            if (d.active() && std::fabs(wrapAngle(d.worldBearing - worldBearing)) <= tune::kDmgMergeAngle) {
                d.worldBearing = worldBearing;
                d.intensity = std::max(d.intensity, intensity);
                d.duration = std::max(d.duration, dur);
                d.age = 0.0;
                return;
            }
            if (!d.active()) {
                d = {worldBearing, 0.0, dur, intensity};
                return;
            }
            const double r = d.age / std::max(0.01, d.duration);
            if (r > oldestRatio) {
                oldestRatio = r;
                oldestIdx = i;
            }
        }
        damageDirs[oldestIdx] = {worldBearing, 0.0, dur, intensity};
    }

    // Triggered in lockstep with playerStepSound() so the dip aligns precisely with each footfall.
    void onFootstep(bool crouched, bool sprinting, bool onStairs) {
        double imp = sprinting ? tune::kBobStepImpulseSprint
                   : crouched ? tune::kBobStepImpulseCrouch
                   : tune::kBobStepImpulseWalk;
        if (onStairs) imp *= tune::kBobStairMul;
        stepDip.kick(imp);
    }

    // ---- Per-frame step ----

    void step(double dt, double stepPhase, double speedRatio, bool crouched, bool sprinting,
              bool grounded, bool onStairs, double ads01, double suppressionLevel) {
        if (dt <= 0.0) return;
        suppressTime += dt;
        pitch.step(dt, 18.0);
        yaw.step(dt, 18.0);
        roll.step(dt, 16.0);
        shiftX.step(dt, 19.0, 1e-2, 1e-2);
        shiftY.step(dt, 19.0, 1e-2, 1e-2);
        landDip.step(dt, 14.0, 1e-3, 1e-2);
        stepDip.step(dt, tune::kBobStepRate, 1e-3, 1e-2);

        nearMissFlash = std::max(0.0, nearMissFlash - dt * tune::kNearMissFlashDecay);
        hitPulse.t = std::max(0.0, hitPulse.t - dt);
        for (DamageDir& d : damageDirs) {
            if (d.active()) {
                d.age += dt;
                if (d.age >= d.duration) {
                    d = DamageDir();
                }
            }
        }

        // Smooth footstep-synced head bob: fades smoothly to 0 when stopped or airborne.
        const double pace = grounded ? clamp01(speedRatio) : 0.0;
        const double stance = sprinting ? tune::kBobSprintMul : crouched ? tune::kBobCrouchMul : 1.0;
        const double stair = onStairs ? tune::kBobStairMul : 1.0;
        const double aimCalm = 1.0 - clamp01(ads01) * (1.0 - tune::kBobAdsMul);
        const double targetBlend = pace * stance * stair * aimCalm;
        const double k = 1.0 - std::exp(-tune::kBobEaseRate * dt);
        bobBlend += (targetBlend - bobBlend) * k;
        if (bobBlend < 1e-4 && targetBlend == 0.0) {
            bobBlend = 0.0;
            bobLat = bobVert = bobRollS = 0.0;
        } else {
            const double lat = std::sin(stepPhase);
            const double c = std::cos(stepPhase);
            bobLat = lat;
            bobVert = c * c;   // smooth cos^2 peak at footfall, zero sharp cusps
            bobRollS = lat;
        }

        // Keep tremor clock bounded while inactive.
        if (suppressionLevel <= 0.0 && suppressTime > 1000.0) {
            suppressTime = 0.0;
        }
    }

    // ---- Read-only sampled offsets (with motion-sensitivity scales applied) ----

    CameraOffset sample(double shakeSetting, double bobSetting, double suppressionLevel, double ads01 = 0.0) const {
        const double sk = clamp01(shakeSetting);
        const double bb = clamp01(bobSetting);
        const double aimCalm = 1.0 - clamp01(ads01) * (1.0 - tune::kBobAdsMul);
        CameraOffset out;

        // Footstep-synced head bob (controlled solely by viewBob).
        if (bb > 0.0) {
            out.right = bobLat * tune::kBobRightWalk * bobBlend * bb;
            out.up = -(bobVert * tune::kBobUpWalk * bobBlend + stepDip.x * aimCalm) * bb;
            out.roll += bobRollS * tune::kBobRollWalk * bobBlend * bb;
        }

        // Shakes, directional jolts, landing dip, suppression tremor and hit-confirm kick (controlled solely by cameraShake).
        if (sk > 0.0) {
            out.up -= landDip.x * sk;
            out.pitch += pitch.x * sk;
            out.yaw += yaw.x * sk;
            out.roll += roll.x * sk;
            out.shiftX += shiftX.x * sk;
            out.shiftY += shiftY.x * sk;

            const double sup = clamp01(suppressionLevel);
            if (sup > 0.0) {
                const double s2 = sup * std::sqrt(sup);   // gentle low, tense high
                out.shiftX += (std::sin(suppressTime * 29.3) * 0.6 + std::sin(suppressTime * 47.1 + 1.2) * 0.4)
                              * tune::kSuppressShakePx * s2 * sk;
                out.shiftY += (std::sin(suppressTime * 33.7 + 0.7) * 0.6 + std::sin(suppressTime * 53.9 + 2.1) * 0.4)
                              * tune::kSuppressShakePx * 0.8 * s2 * sk;
                out.roll += std::sin(suppressTime * 19.4 + 0.4) * tune::kSuppressRollRad * s2 * sk;
            }
        }
        return out;
    }

    int activeDamageCount() const {
        int n = 0;
        for (const DamageDir& d : damageDirs) {
            if (d.active()) ++n;
        }
        return n;
    }
};

} // namespace camfeel
