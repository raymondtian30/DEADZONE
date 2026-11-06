#include <algorithm>
#include <cmath>

#include "core/Cosmetics.h"
#include "game/Game.h"
#include "gfx/GunModels.h"

using m3::Mat3;
using m3::Model;
using m3::V3;

namespace {

constexpr double kPi = 3.14159265358979323846;

RGBA scaled(RGBA c, double k) {
    return RGBA(static_cast<int>(c.r * k), static_cast<int>(c.g * k), static_cast<int>(c.b * k), c.a);
}

RGBA mix(RGBA a, RGBA b, double t) {
    return RGBA(static_cast<int>(a.r + (b.r - a.r) * t), static_cast<int>(a.g + (b.g - a.g) * t),
                static_cast<int>(a.b + (b.b - a.b) * t), a.a);
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }
V3 lerp(V3 a, V3 b, double t) { return a + (b - a) * t; }

// Elbow or knee of a two-bone limb reaching from root toward target, bent toward pole. *end is where the limb
// actually gets to (the target, or as far as it reaches).
V3 bend(V3 root, V3 target, double l1, double l2, V3 pole, V3* end) {
    const V3 d = target - root;
    const double reach = std::max(1e-4, std::min(m3::length(d), (l1 + l2) * 0.999));
    const V3 dir = m3::normalized(d);
    *end = root + dir * reach;
    const double along = (l1 * l1 - l2 * l2 + reach * reach) / (2 * reach);
    const double h = std::sqrt(std::max(0.0, l1 * l1 - along * along));
    const V3 perp = m3::normalized(pole - dir * m3::dot(pole, dir));
    return root + dir * along + perp * h;
}

// Clothing: the pattern goes on every part made while it is set.
void cloth(Model& m, RGBA base, bool camo) {
    m.pattern = camo ? 1 : 0;
    m.patternA = scaled(base, 0.68);
    m.patternB = mix(base, RGBA(178, 160, 120), 0.38);
}

void plain(Model& m) { m.pattern = 0; }

// The first-person M4, every part of it, shrunk into the soldier's rifle frame (built once).
const Model& fullRifle() {
    static const Model m = [] {
        gunmodel::Params gp;
        gp.weapon = loadout::M4;
        gp.firingHand = false;
        gp.fileAttachments = false;   // the built-in red dot: a file model is far too many triangles at this size
        gp.fileModels = false;        // and the built-in rifle, for the same reason (the generated M4 is ~6,000)
        const gunmodel::Result g = gunmodel::build(gp);
        Model parts;
        double zMin = 1e9, zMax = -1e9;
        for (const m3::Poly3& q : g.model.polys) {
            if (q.layer != 0) {
                continue;   // the hands
            }
            parts.polys.push_back(q);
            for (int i = 0; i < q.n; i++) {
                zMin = std::min(zMin, q.p[i].z);
                zMax = std::max(zMax, q.p[i].z);
            }
        }
        const double k = 0.575 / std::max(0.1, zMax - zMin);
        Model out;
        out.appendXf(parts, Mat3::scale(k, k, k), {0, 0, -zMin * k});
        return out;
    }();
    return m;
}

// A muzzle flash at distance z along the barrel.
void muzzleFlash(Model& r, double z) {
    const RGBA outer(255, 176, 60, 200), core(255, 246, 210, 245);
    r.quad({-0.05, 0, z}, {0.05, 0, z}, {0.02, 0, z + 0.105}, {-0.02, 0, z + 0.105}, outer, 0, true, true);
    r.quad({0, -0.05, z}, {0, 0.05, z}, {0, 0.02, z + 0.105}, {0, -0.02, z + 0.105}, outer, 0, true, true);
    r.quad({-0.02, -0.02, z + 0.005}, {0.02, -0.02, z + 0.005}, {0.02, 0.02, z + 0.005}, {-0.02, 0.02, z + 0.005}, core, 0, true, true);
}

// A belt-fed machine gun (the machine gunner's): heavy receiver, ammo box on the left, perforated barrel shroud,
// carry handle and a folded bipod. Same frame as the rifle; grip and handguard where the hands expect them.
Model buildMachineGun(bool muzzle) {
    Model r;
    const RGBA gun(28, 29, 32), gunLight(60, 62, 66), box(70, 78, 52), belt(176, 140, 64);
    r.box({-0.016, -0.046, 0.0}, {0.016, 0.016, 0.13}, gun);                       // stock
    r.box({-0.024, -0.026, 0.12}, {0.024, 0.034, 0.32}, gun);                      // receiver
    r.boxRot({0, -0.05, 0.165}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), gun);     // pistol grip
    r.box({-0.074, -0.082, 0.18}, {-0.026, -0.008, 0.27}, box);                     // ammo box
    r.box({-0.03, -0.012, 0.2}, {-0.022, 0.02, 0.25}, belt);                       // belt into the feed tray
    r.box({-0.02, -0.024, 0.29}, {0.02, 0.022, 0.42}, gunLight);                   // handguard
    r.cylinder({0, 0, 0.42}, {0, 0, 0.62}, 0.014, 0.014, 8, gun);                  // barrel shroud
    r.cylinder({0, 0, 0.62}, {0, 0, 0.7}, 0.009, 0.009, 6, gun);                   // barrel
    r.box({-0.006, 0.034, 0.17}, {0.006, 0.062, 0.3}, gun);                        // carry handle
    r.cylinder({0.0, -0.014, 0.6}, {0.034, -0.03, 0.42}, 0.004, 0.004, 4, gunLight);    // bipod legs, folded
    r.cylinder({0.0, -0.014, 0.6}, {-0.034, -0.03, 0.42}, 0.004, 0.004, 4, gunLight);
    if (muzzle) {
        muzzleFlash(r, 0.7);
    }
    return r;
}

// A bolt-action sniper rifle (the sniper's): long thin barrel, a big scope with a bright objective lens, cheek pad.
Model buildSniperRifle(bool muzzle) {
    Model r;
    const RGBA stock(66, 74, 50), gun(26, 27, 30), scope(16, 17, 19), lens(150, 200, 230);
    r.box({-0.015, -0.05, 0.0}, {0.015, 0.014, 0.16}, stock);                      // stock
    r.box({-0.016, 0.014, 0.04}, {0.016, 0.03, 0.13}, stock);                      // cheek pad
    r.box({-0.017, -0.026, 0.16}, {0.017, 0.022, 0.42}, stock);                    // fore-end
    r.boxRot({0, -0.05, 0.18}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), stock);    // grip
    r.box({-0.012, -0.004, 0.17}, {0.012, 0.026, 0.3}, gun);                       // action
    r.box({0.012, 0.01, 0.22}, {0.034, 0.016, 0.228}, gun);                        // bolt handle
    r.cylinder({0, 0.006, 0.3}, {0, 0.006, 0.76}, 0.007, 0.006, 6, gun);           // barrel
    r.cylinder({0, 0.006, 0.76}, {0, 0.006, 0.8}, 0.011, 0.011, 6, gun);           // muzzle brake
    r.cylinder({0, 0.058, 0.13}, {0, 0.058, 0.36}, 0.016, 0.016, 8, scope);        // scope tube
    r.cylinder({0, 0.058, 0.33}, {0, 0.058, 0.4}, 0.016, 0.024, 8, scope);         // objective bell
    r.cylinder({0, 0.058, 0.4}, {0, 0.058, 0.402}, 0.021, 0.021, 8, lens);         // the lens that glints
    r.box({-0.006, 0.026, 0.2}, {0.006, 0.044, 0.29}, scope);                      // scope mounts
    if (muzzle) {
        muzzleFlash(r, 0.8);
    }
    return r;
}

// The rifle in its own frame: butt at the origin, barrel along +z, top up.
Model buildRifle(bool muzzle, bool detail, int kind = 0) {
    if (kind == 1) {
        return buildMachineGun(muzzle);
    }
    if (kind == 2) {
        return buildSniperRifle(muzzle);
    }
    Model r;
    if (detail) {
        r = fullRifle();
    }
    const RGBA gun(30, 31, 35), gunLight(62, 64, 70), furniture(54, 52, 46), optic(18, 20, 22);
    if (!detail) {
    r.box({-0.014, -0.042, 0.0}, {0.014, 0.012, 0.12}, gun);                      // stock
    r.box({-0.016, -0.02, 0.12}, {0.016, 0.024, 0.29}, gun);                      // receiver
    r.boxRot({0, -0.047, 0.165}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), gun);   // pistol grip
    r.boxRot({0, -0.068, 0.235}, {0.011, 0.046, 0.019}, Mat3::rotX(0.18), gun);   // magazine
    r.box({-0.019, -0.022, 0.29}, {0.019, 0.021, 0.45}, furniture);               // handguard
    r.box({-0.009, 0.021, 0.13}, {0.009, 0.028, 0.44}, gunLight);                 // top rail
    r.box({-0.013, 0.028, 0.165}, {0.013, 0.055, 0.235}, optic);                  // optic
    r.cylinder({0, 0, 0.45}, {0, 0, 0.545}, 0.0075, 0.0075, 6, gun);              // barrel
    r.cylinder({0, 0, 0.535}, {0, 0, 0.575}, 0.011, 0.011, 6, gun);               // flash hider
    }
    if (muzzle) {
        muzzleFlash(r, 0.575);
    }
    return r;
}

// The head in its own frame (origin at the centre of the skull), with face gear and headgear.
Model buildHead(const SoldierLook& lk, bool detail) {
    Model h;
    h.detail = detail ? 2 : 1;
    const RGBA skin = lk.skin;
    const RGBA wrap = lk.face == 1 ? lk.gear : skin;   // balaclava
    h.ellipsoid({0, 0, 0}, {0.056, 0.068, 0.062}, 12, 8, wrap);
    h.ellipsoid({0, -0.034, 0.014}, {0.046, 0.04, 0.05}, 10, 6, wrap);   // jaw and chin
    h.box({-0.008, -0.022, 0.054}, {0.008, 0.01, 0.072}, scaled(skin, 0.94));   // nose
    if (lk.face == 1) {
        h.box({-0.042, 0.0, 0.05}, {0.042, 0.024, 0.063}, skin);   // eye slit
    }
    if (lk.face == 2) {   // scarf pulled up over the nose
        h.ellipsoid({0, -0.03, 0.016}, {0.06, 0.048, 0.064}, 10, 6, scaled(lk.vest, 0.95));
    }
    if (lk.face == 4) {   // face paint
        h.box({-0.05, -0.016, 0.044}, {-0.018, -0.004, 0.06}, RGBA(28, 34, 22));
        h.box({0.018, -0.016, 0.044}, {0.05, -0.004, 0.06}, RGBA(28, 34, 22));
    }
    // Ears, and for ordinary people hair under the hat, eyebrows and a mouth.
    for (int s = -1; s <= 1; s += 2) {
        h.ellipsoid({s * 0.054, -0.004, 0.004}, {0.01, 0.022, 0.016}, 6, 4, scaled(skin, 0.93));
    }
    if (lk.civilian) {
        const RGBA hair = lk.gear;
        h.ellipsoid({0, 0.012, -0.03}, {0.059, 0.062, 0.05}, 10, 6, hair);   // the back and sides of the head
        h.ellipsoid({0, 0.05, 0.004}, {0.056, 0.03, 0.058}, 10, 5, hair);    // fringe
        h.box({-0.04, 0.026, 0.056}, {-0.014, 0.031, 0.064}, scaled(hair, 0.9));   // brows
        h.box({0.014, 0.026, 0.056}, {0.04, 0.031, 0.064}, scaled(hair, 0.9));
        h.box({-0.014, -0.03, 0.054}, {0.014, -0.025, 0.06}, scaled(skin, 0.7));   // mouth
    }
    const bool nvgDown = lk.nvgType > 0 && lk.nvgDown && lk.helmetStyle != 1 && lk.helmetStyle != 5;
    if (!nvgDown) {
        if (lk.civilian && lk.face != 3) {
            h.box({-0.034, 0.008, 0.052}, {-0.016, 0.018, 0.06}, RGBA(30, 24, 22));   // eyes
            h.box({0.016, 0.008, 0.052}, {0.034, 0.018, 0.06}, RGBA(30, 24, 22));
        } else {
            // Shooting glasses (or the darker sunglasses): a wraparound band across the eyes.
            const RGBA lens = lk.face == 3 ? RGBA(6, 6, 9) : RGBA(16, 24, 28);
            h.box({-0.05, 0.0, 0.05}, {0.05, 0.026, 0.066}, lens);
            if (detail) {
                h.box({-0.044, 0.016, 0.0661}, {-0.012, 0.022, 0.0665}, RGBA(90, 128, 136));   // glint
            }
        }
    }
    const bool hat = lk.helmetStyle == 1 || lk.helmetStyle == 5;
    if (!lk.civilian && !hat) {
        // Headset ear cups and the boom microphone.
        for (int s = -1; s <= 1; s += 2) {
            h.ellipsoid({s * 0.062, -0.002, 0.0}, {0.018, 0.032, 0.03}, 8, 5, lk.gear);
        }
        if (detail) {
            h.cylinder({-0.064, -0.016, 0.02}, {-0.026, -0.05, 0.066}, 0.004, 0.004, 4, RGBA(24, 24, 28));
            h.cylinder({-0.058, 0.0, 0.0}, {-0.04, -0.07, 0.03}, 0.003, 0.003, 4, scaled(lk.gear, 0.8));   // chin strap
            h.cylinder({0.058, 0.0, 0.0}, {0.04, -0.07, 0.03}, 0.003, 0.003, 4, scaled(lk.gear, 0.8));
        }
    }

    const RGBA hc = lk.helmet, hd = scaled(lk.helmet, 0.72);
    switch (lk.helmetStyle) {
        case 1: {   // boonie hat: soft crown and a wide brim
            cloth(h, hc, !lk.civilian);
            h.ellipsoid({0, 0.028, 0}, {0.064, 0.052, 0.068}, 12, 5, hc, 0.0, kPi / 2);
            const int n = 14;
            for (int i = 0; i < n; i++) {
                const double a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
                const double y = 0.024 - 0.008;
                h.quad({std::sin(a0) * 0.062, 0.026, std::cos(a0) * 0.066}, {std::sin(a1) * 0.062, 0.026, std::cos(a1) * 0.066},
                       {std::sin(a1) * 0.12, y, std::cos(a1) * 0.124}, {std::sin(a0) * 0.12, y, std::cos(a0) * 0.124},
                       scaled(hc, 0.85), 0, true);
            }
            plain(h);
            break;
        }
        case 5:   // wool beanie with a folded cuff
            h.ellipsoid({0, 0.022, -0.002}, {0.062, 0.07, 0.066}, 12, 6, scaled(lk.uniformDark, 0.9), -0.1, kPi / 2);
            h.cylinder({0, 0.004, -0.002}, {0, 0.028, -0.002}, 0.064, 0.064, 12, scaled(lk.uniformDark, 1.2), 0, false);
            break;
        case 2:   // FAST: high-cut shell with side rails
            cloth(h, hc, true);
            h.ellipsoid({0, 0.018, -0.006}, {0.071, 0.066, 0.077}, 12, 6, hc, 0.18, kPi / 2);
            plain(h);
            h.box({-0.074, 0.02, -0.03}, {-0.066, 0.036, 0.04}, lk.gear);
            h.box({0.066, 0.02, -0.03}, {0.074, 0.036, 0.04}, lk.gear);
            break;
        case 3:   // ballistic: deep shell over the ears
        case 4:   // heavy: the same with a face shield and mandible guard
            cloth(h, hc, true);
            h.ellipsoid({0, 0.008, -0.004}, {0.08, 0.075, 0.085}, 12, 7, hc, -0.45, kPi / 2);
            plain(h);
            h.cylinder({0, -0.026, -0.004}, {0, -0.018, -0.004}, 0.078, 0.078, 12, hd, 0, false);
            if (lk.helmetStyle == 4) {
                h.box({-0.05, -0.078, 0.042}, {0.05, -0.048, 0.078}, lk.gear);
                h.box({-0.064, -0.06, 0.07}, {0.064, 0.034, 0.08}, RGBA(30, 60, 80, 130));
            }
            break;
        default:   // standard helmet with a cover and a brim band
            cloth(h, hc, true);
            h.ellipsoid({0, 0.012, -0.004}, {0.075, 0.07, 0.08}, 12, 6, hc, 0.0, kPi / 2);
            plain(h);
            h.cylinder({0, 0.004, -0.004}, {0, 0.016, -0.004}, 0.077, 0.077, 12, hd, 0, false);
            break;
    }
    if (lk.nvgType > 0 && !hat) {
        const RGBA tube(24, 26, 28);
        const RGBA tint = cosmetics::nvg(lk.nvgType).tint;
        h.box({-0.016, 0.034, 0.068}, {0.016, 0.058, 0.084}, RGBA(40, 42, 46));   // mount
        h.box({-0.026, 0.02, -0.092}, {0.026, 0.05, -0.074}, RGBA(30, 32, 34));   // battery pack at the back
        for (int s = -1; s <= 1; s += 2) {
            if (nvgDown) {
                h.cylinder({s * 0.018, 0.013, 0.066}, {s * 0.018, 0.013, 0.112}, 0.013, 0.012, 8, tube);
                h.quad({s * 0.018 - 0.009, 0.004, 0.1125}, {s * 0.018 + 0.009, 0.004, 0.1125},
                       {s * 0.018 + 0.009, 0.022, 0.1125}, {s * 0.018 - 0.009, 0.022, 0.1125}, tint, 0, true, true);
            } else {
                h.cylinder({s * 0.018, 0.052, 0.082}, {s * 0.018, 0.094, 0.07}, 0.012, 0.011, 8, tube);
            }
        }
    }
    return h;
}

} // namespace

namespace {
constexpr double kStrideWalk = 0.17, kStrideRun = 0.27;   // how far each foot reaches ahead, in soldier heights
}

double runBlend(double speed) { return std::max(0.0, std::min(1.0, (speed - 100.0) / 60.0)); }

double gaitRate(double speed, double run) {
    // A foot on the ground sweeps back twice its reach per step, two steps a cycle; the soldier is about 0.52 of
    // a wall tall, and a little reach is lost where the leg cannot stretch that far.
    const double cycle = 4 * lerp(kStrideWalk, kStrideRun, run) * 0.52 * cfg::WALL_WORLD_HEIGHT * 0.92;
    return 2 * kPi * speed / cycle;
}

Model buildSoldierModel(const SoldierPose& p, const SoldierLook& lk, bool detail) {
    Model body;
    body.detail = detail ? 2 : 1;
    const bool camo = !lk.civilian;
    const double sp = std::max(0.0, std::min(1.0, p.speed01));
    const double crouch = std::max(0.0, std::min(1.0, p.crouch));
    const bool kneel = p.kneel;
    const RGBA gear = lk.gear;

    const double run = std::max(0.0, std::min(1.0, p.run)) * sp;
    const double w = p.walk;
    // Standing still: breathing, a slow sway, and the weight drifting from one leg to the other.
    const double still = (1 - sp) * (1 - crouch) * (kneel ? 0.0 : 1.0);
    const double breath = std::sin(p.idle * 1.7);
    const double weightSide = std::sin(p.idle * 0.13 + 0.8);   // +1: on the right leg
    const double hipTilt = weightSide * 0.011 * still;

    // ---- legs (feet frame) ----
    // Walking the hips ride highest as the legs pass; running they sink into each landing and rise in flight.
    const double passing = std::fabs(std::cos(w)) - 0.5;
    const double bob = lerp(passing * 0.024, -passing * 0.05, run) * sp;
    const double pelvisY = kneel ? 0.31 : 0.49 + bob - 0.2 * crouch - 0.025 * run;
    // The hips carry the weight over the foot on the ground.
    const double shiftX = std::cos(w) * 0.013 * sp * (1 - 0.5 * run) + weightSide * 0.016 * still;
    const double stride = lerp(kStrideWalk, kStrideRun, run) * sp;
    for (int s = -1; s <= 1; s += 2) {   // -1 his left, +1 his right
        const double ph = w + (s > 0 ? kPi : 0.0);
        const double swing = std::sin(ph) * stride;
        const double forward = std::max(0.0, std::cos(ph));   // the foot is travelling forward, off the ground
        double lift = forward * lerp(0.06, 0.13, run) * sp;
        lift += forward * std::max(0.0, -std::sin(ph)) * 0.16 * run;   // running: the heel kicks up behind
        const V3 hip{s * 0.058 + shiftX, pelvisY - 0.01 + s * hipTilt, 0};
        // Standing, the leg that bears no weight relaxes: knee a little bent, foot a touch forward and out.
        const double relaxed = still * std::max(0.0, -s * weightSide);
        V3 ankle{s * (0.07 + 0.012 * relaxed), 0.045 + lift, swing + crouch * 0.05 + 0.035 * relaxed};
        V3 knee, foot;
        if (kneel && s > 0) {   // knee on the ground, shin laid back
            knee = {s * 0.07, 0.04, 0.03};
            foot = {s * 0.07, 0.05, -0.22};
        } else {
            if (kneel) {
                ankle = {s * 0.07, 0.045, 0.2};
            }
            knee = bend(hip, ankle, 0.222, 0.222, V3{0, 0, 1}, &foot);   // standing, the leg is nearly straight
        }
        cloth(body, lk.pants, camo);
        body.cylinder(hip, knee, 0.054, 0.043, 8, lk.pants);
        body.ellipsoid(knee, {0.043, 0.043, 0.043}, 8, 4, lk.pants);
        body.cylinder(knee, foot, 0.041, 0.031, 8, lk.pants);
        plain(body);
        if (!lk.civilian) {
            // Knee pad on the front of the bend (thigh minus shin points out of the knee).
            const V3 f = m3::normalized(knee - hip) - m3::normalized(foot - knee);
            const V3 out = m3::length(f) < 0.2 ? V3{0, 0, 1} : m3::normalized(f + V3{0, 0, 0.3});
            body.ellipsoid(knee + out * 0.034, {0.036, 0.042, 0.026}, 8, 4, gear);
        }
        // Boot: toe forward (laid back on the kneeling leg), tipped toe-down as the foot leaves the ground.
        const double toe = kneel && s > 0 ? -1.0 : 1.0;
        const RGBA boot = lk.civilian ? scaled(gear, 1.1) : mix(gear, RGBA(120, 104, 80), 0.35);
        const double tip = kneel ? 0.0 : (lift > 0.01 ? -0.5 * std::min(1.0, lift / 0.1) * (std::sin(ph) < 0 ? 1.0 : -0.4) : 0.0);
        Model bootM;
        bootM.box({-0.034, -0.048, -(toe > 0 ? 0.045 : 0.09)}, {0.034, 0.03, toe > 0 ? 0.09 : 0.045}, boot);
        if (detail) {
            bootM.box({-0.036, -0.05, -(toe > 0 ? 0.047 : 0.092)}, {0.036, -0.038, toe > 0 ? 0.092 : 0.047}, scaled(boot, 0.45));   // sole
        }
        body.appendXf(bootM, Mat3::rotX(tip), foot);
    }
    cloth(body, lk.pants, camo);
    body.appendXf([&] {
        Model hips;
        hips.box({-0.096, -0.05, -0.062}, {0.096, 0.07, 0.062}, lk.pants);
        return hips;
    }(), Mat3::rotZ(hipTilt * 2.2), {shiftX, pelvisY, 0});   // hips
    plain(body);
    if (lk.civilian && detail) {
        body.box({-0.094, pelvisY - 0.02, 0.066}, {-0.03, pelvisY + 0.04, 0.074}, scaled(lk.pants, 0.82));   // front pockets
        body.box({0.03, pelvisY - 0.02, 0.066}, {0.094, pelvisY + 0.04, 0.074}, scaled(lk.pants, 0.82));
        body.box({-0.008, pelvisY - 0.06, 0.066}, {0.008, pelvisY + 0.05, 0.073}, scaled(lk.pants, 0.7));   // fly seam
    }
    if (!lk.civilian && detail) {
        body.box({0.098 + shiftX, pelvisY - 0.17, -0.03}, {0.13 + shiftX, pelvisY - 0.05, 0.04}, gear);   // thigh holster
        body.box({0.1 + shiftX, pelvisY - 0.12, -0.002}, {0.132 + shiftX, pelvisY - 0.1, 0.042}, scaled(gear, 0.7));
    }

    // ---- upper body (pelvis frame: y up from the hips) ----
    Model up;
    up.detail = detail ? 2 : 1;
    const double raise = std::max(0.0, std::min(1.0, p.raise));
    cloth(up, lk.uniform, camo);
    up.box({-0.088, 0.03, -0.056}, {0.088, 0.135, 0.058}, lk.uniform);    // belly
    up.box({-0.114, 0.12, -0.066}, {0.114, 0.29, 0.07}, lk.uniform);      // chest
    for (int s = -1; s <= 1; s += 2) {
        up.ellipsoid({s * 0.118, 0.272, 0.0}, {0.052, 0.046, 0.058}, 8, 5, lk.uniform);   // shoulders
    }
    plain(up);
    up.box({-0.1, 0.045, -0.067}, {0.1, 0.08, 0.067}, gear);   // belt
    if (detail) {
        up.box({-0.014, 0.05, 0.067}, {0.014, 0.075, 0.072}, RGBA(120, 116, 100));   // buckle
    }
    if (!lk.civilian) {
        // Plate carrier: front and back plates, cummerbund, shoulder straps, mag pouches, radio.
        cloth(up, lk.vest, true);
        up.box({-0.102, 0.12, 0.062}, {0.102, 0.29, 0.094}, lk.vest);
        up.box({-0.102, 0.12, -0.098}, {0.102, 0.29, -0.062}, lk.vest);
        up.box({-0.112, 0.1, -0.078}, {0.112, 0.17, 0.08}, scaled(lk.vest, 0.9));
        for (int s = -1; s <= 1; s += 2) {
            up.box({s * 0.07 - 0.026, 0.288, -0.074}, {s * 0.07 + 0.026, 0.306, 0.078}, lk.vest);
        }
        for (int k = -1; k <= 1; k++) {
            const double cx = k * 0.063;
            up.box({cx - 0.026, 0.124, 0.094}, {cx + 0.026, 0.205, 0.121}, scaled(lk.vest, 0.92));
            up.box({cx - 0.028, 0.19, 0.092}, {cx + 0.028, 0.212, 0.125}, scaled(lk.vest, 0.8));   // flap
        }
        plain(up);
        up.box({-0.098, 0.212, 0.094}, {-0.06, 0.272, 0.114}, scaled(gear, 0.8));   // radio
        if (detail) {
            up.cylinder({-0.08, 0.272, 0.104}, {-0.098, 0.43, 0.08}, 0.004, 0.003, 4, RGBA(26, 26, 28));   // antenna
            up.box({-0.04, 0.255, 0.094}, {0.04, 0.27, 0.098}, scaled(lk.vest, 0.55));                    // name tape
            up.cylinder({0.05, 0.3, 0.07}, {0.04, 0.2, 0.1}, 0.005, 0.005, 4, scaled(lk.vest, 0.5));         // hydration tube
        }
        for (int s = -1; s <= 1; s += 2) {   // belt pouches
            up.box({s * 0.1 - 0.02, 0.0, -0.035}, {s * 0.1 + 0.02, 0.075, 0.04}, scaled(gear, 1.1));
        }
        if (lk.pack != 3) {
            const double pw = lk.pack == 1 ? 0.092 : lk.pack == 2 ? 0.075 : 0.085;
            const double depth = lk.pack == 2 ? 0.035 : 0.055;
            const double bottom = lk.pack == 2 ? 0.16 : 0.09;
            const RGBA pc = lk.pack == 1 ? lk.uniformDark : gear;
            up.box({-pw, bottom, -0.098 - depth}, {pw, 0.31, -0.098}, pc);
            up.box({-pw * 0.85, 0.27, -0.102 - depth}, {pw * 0.85, 0.32, -0.096}, scaled(pc, 1.25));   // lid
            if (lk.pack == 1) {
                up.cylinder({pw * 0.6, 0.31, -0.13}, {pw * 0.75, 0.52, -0.15}, 0.004, 0.003, 4, RGBA(26, 26, 28));
            }
        }
    } else {
        up.cylinder({0, 0.282, 0.0}, {0, 0.31, 0.0}, 0.05, 0.045, 10, scaled(lk.uniform, 0.85));   // collar
        if (detail) {
            const RGBA dk = scaled(lk.uniformDark, 0.9);
            up.box({-0.006, 0.05, 0.05}, {0.006, 0.285, 0.073}, dk);   // zip or placket down the front
            up.box({-0.096, 0.14, 0.066}, {-0.04, 0.2, 0.076}, dk);    // pockets
            up.box({0.04, 0.14, 0.066}, {0.096, 0.2, 0.076}, dk);
            up.box({-0.112, 0.03, -0.062}, {0.112, 0.055, 0.064}, scaled(lk.uniform, 0.8));   // hem
            up.box({-0.04, 0.27, -0.068}, {0.04, 0.29, -0.06}, dk);   // yoke seam at the back
        }
    }
    up.cylinder({0, 0.29, 0.0}, {0, 0.372, 0.008}, 0.033, 0.03, 8, scaled(lk.skin, 0.88));   // neck

    // Head, turned by a refusing shake of the head.
    const Model head = buildHead(lk, detail);
    const double leanFwd = 0.05 + crouch * 0.32 + (kneel ? 0.04 : 0.0) + 0.24 * run + 0.06 * raise * (1 - run)
                         - 0.035 * (1 - raise) * (1 - run) + (breath * 0.008 + std::sin(p.idle * 0.83 + 1.3) * 0.01) * still;
    // The eyes stay level: the head takes back most of the lean.
    up.appendXf(head, Mat3::rotY(p.headShake * 0.45) * Mat3::rotX(-0.06 * raise + leanFwd * 0.6), {0, 0.416, 0.01});

    // ---- arms ----
    const double l1 = 0.185, l2 = 0.185;   // shoulder to wrist plus the hand
    const V3 shoulderL{-0.13, 0.272, 0.07 * raise};   // the shooting stance blades the support shoulder forward
    const V3 shoulderR{0.13, 0.272, -0.02 * raise};
    auto arm = [&](V3 shoulder, V3 target, V3 pole, int side) {
        V3 hand;
        const V3 elbow = bend(shoulder, target, l1, l2, pole, &hand);
        cloth(up, lk.uniform, camo);
        up.cylinder(shoulder, elbow, 0.038, 0.032, 8, lk.uniform);
        up.ellipsoid(elbow, {0.032, 0.032, 0.032}, 6, 4, lk.uniform);
        up.cylinder(elbow, hand, 0.032, 0.026, 8, lk.uniform);
        plain(up);
        if (lk.civilian && detail) {
            up.cylinder(lerp(elbow, hand, 0.8), lerp(elbow, hand, 0.96), 0.031, 0.029, 8, scaled(lk.uniform, 0.78));   // cuff
        }
        up.ellipsoid(hand, {0.024, 0.03, 0.027}, 8, 4, lk.civilian ? lk.skin : gear);   // glove
        if (side < 0 && !lk.civilian && detail) {
            // Shoulder flag patch on the upper arm: yours red, white and blue; the other side black and crimson.
            const RGBA bands[2][3] = {{RGBA(190, 40, 48), RGBA(240, 240, 236), RGBA(40, 70, 160)},
                                      {RGBA(22, 22, 24), RGBA(176, 30, 34), RGBA(22, 22, 24)}};
            const V3 at = lerp(shoulder, elbow, 0.3) + V3{-0.036, 0, 0};
            for (int k = 0; k < 3; k++) {
                up.box({at.x - 0.004, at.y + 0.018 - k * 0.012, at.z - 0.022}, {at.x + 0.002, at.y + 0.03 - k * 0.012, at.z + 0.022},
                       bands[lk.hostile ? 1 : 0][k]);
            }
        }
        return hand;
    };

    if (p.armed) {
        // Low ready (muzzle down and across the body) up to shouldered and pointing where he looks.
        // The rifle weighs: at low ready it sags and rides each step; shouldered, the muzzle never holds dead
        // still. Running, it is carried higher across the chest and bounces.
        const double carry = run * (1 - raise);
        const double hold = std::sin(p.idle * 1.3) * 0.012 + breath * 0.009;
        double down = lerp(lerp(0.6, 0.32, carry), -p.aimPitch, raise) + hold * (0.4 + 0.6 * raise);
        double yaw = lerp(lerp(-0.42, -0.62, carry), -0.05, raise) + std::sin(p.idle * 0.9 + 0.7) * 0.016;
        down += std::cos(2 * w) * lerp(0.025, 0.05, run) * sp * (1 - 0.6 * raise);
        down -= 0.24 * run * raise;   // shouldered, the muzzle stays on target however far he leans into a run
        yaw += std::sin(w) * 0.05 * sp * (1 - 0.7 * raise);
        const Mat3 R = Mat3::rotY(yaw) * Mat3::rotX(-down);   // rotX(+) lifts the muzzle
        V3 butt = lerp(lerp(V3{0.1, 0.18, 0.1}, V3{0.08, 0.23, 0.12}, carry), V3{0.06, 0.25, 0.08}, raise);
        butt.y += passing * 0.014 * sp * (1 + run);
        const V3 gripLocal{0, -0.058, 0.162}, supportLocal{0, -0.03, 0.31};
        // Keep the rifle in both hands: if the support hand cannot reach the handguard, bring the rifle to it.
        V3 reach;
        const V3 support = butt + R.mul(supportLocal);
        bend(shoulderL, support, l1, l2, V3{-0.6, -1, 0}, &reach);
        butt = butt + (reach - support);
        arm(shoulderL, butt + R.mul(supportLocal), V3{-0.6, -1, 0}, -1);
        arm(shoulderR, butt + R.mul(gripLocal), V3{1, -0.7, -0.4}, 1);
        up.appendXf(buildRifle(p.muzzle, detail, p.weapon), R, butt);
    } else {
        for (int s = -1; s <= 1; s += 2) {
            V3 target, pole;
            if (kneel) {   // hands laced on top of the head
                target = {s * 0.035, 0.49, 0.0};
                pole = {s * 1.0, 0.1, 0.3};
            } else if (p.handsUp) {
                target = {s * 0.2, 0.6, 0.04};
                pole = {s * 1.0, -0.4, 0.0};
            } else {   // hanging, swinging against the stride
                const double swing = std::sin(w + (s > 0 ? 0.0 : kPi)) * lerp(0.09, 0.2, run) * sp;
                target = {s * lerp(0.165, 0.14, run), -0.04 + 0.15 * run + std::max(0.0, swing) * 0.15 * run, swing + 0.01 + 0.04 * run};
                pole = {s * 0.2, 0.0, -1.0};
            }
            arm(s < 0 ? shoulderL : shoulderR, target, pole, s);
        }
    }

    // Shoulders turn against the hips with each stride (less with a rifle held on target), and tilt against
    // the hip that carries the weight.
    const double twist = -std::sin(w) * lerp(0.07, 0.12, run) * sp * (p.armed ? 1 - 0.7 * raise : 1.0);
    const double tilt = -hipTilt * 2.6 + std::sin(p.idle * 0.55) * 0.012 * still;
    body.appendXf(up, Mat3::rotZ(-p.lean * 0.22 + tilt) * Mat3::rotX(-leanFwd) * Mat3::rotY(twist),
                  {shiftX * 0.8, pelvisY + breath * 0.003 * still, 0});
    return body;
}
