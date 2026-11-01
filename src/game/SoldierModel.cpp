#include <algorithm>
#include <cmath>

#include "core/Cosmetics.h"
#include "game/Game.h"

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

// The rifle in its own frame: butt at the origin, barrel along +z, top up.
Model buildRifle(bool muzzle, bool detail) {
    Model r;
    const RGBA gun(30, 31, 35), gunLight(62, 64, 70), furniture(54, 52, 46), optic(18, 20, 22);
    r.box({-0.014, -0.042, 0.0}, {0.014, 0.012, 0.12}, gun);                      // stock
    r.box({-0.016, -0.02, 0.12}, {0.016, 0.024, 0.29}, gun);                      // receiver
    r.boxRot({0, -0.047, 0.165}, {0.011, 0.03, 0.013}, Mat3::rotX(-0.35), gun);   // pistol grip
    r.boxRot({0, -0.068, 0.235}, {0.011, 0.046, 0.019}, Mat3::rotX(0.18), gun);   // magazine
    r.box({-0.019, -0.022, 0.29}, {0.019, 0.021, 0.45}, furniture);               // handguard
    r.box({-0.009, 0.021, 0.13}, {0.009, 0.028, 0.44}, gunLight);                 // top rail
    r.box({-0.013, 0.028, 0.165}, {0.013, 0.055, 0.235}, optic);                  // optic
    r.cylinder({0, 0, 0.45}, {0, 0, 0.545}, 0.0075, 0.0075, 6, gun);              // barrel
    r.cylinder({0, 0, 0.535}, {0, 0, 0.575}, 0.011, 0.011, 6, gun);               // flash hider
    if (detail) {
        r.box({-0.0135, 0.033, 0.234}, {0.0135, 0.05, 0.236}, RGBA(90, 150, 170), 0);   // lens glint
    }
    if (muzzle) {
        const RGBA outer(255, 176, 60, 200), core(255, 246, 210, 245);
        r.quad({-0.05, 0, 0.575}, {0.05, 0, 0.575}, {0.02, 0, 0.68}, {-0.02, 0, 0.68}, outer, 0, true, true);
        r.quad({0, -0.05, 0.575}, {0, 0.05, 0.575}, {0, 0.02, 0.68}, {0, -0.02, 0.68}, outer, 0, true, true);
        r.quad({-0.02, -0.02, 0.58}, {0.02, -0.02, 0.58}, {0.02, 0.02, 0.58}, {-0.02, 0.02, 0.58}, core, 0, true, true);
    }
    return r;
}

// The head in its own frame (origin at the centre of the skull), with face gear and headgear.
Model buildHead(const SoldierLook& lk, bool detail) {
    Model h;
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

Model buildSoldierModel(const SoldierPose& p, const SoldierLook& lk, bool detail) {
    Model body;
    const bool camo = !lk.civilian;
    const double sp = std::max(0.0, std::min(1.0, p.speed01));
    const double crouch = std::max(0.0, std::min(1.0, p.crouch));
    const bool kneel = p.kneel;
    const RGBA gear = lk.gear;

    // ---- legs (feet frame) ----
    const double bob = std::fabs(std::cos(p.walk)) * 0.016 * sp;
    const double pelvisY = kneel ? 0.31 : 0.49 - bob - 0.2 * crouch;
    for (int s = -1; s <= 1; s += 2) {   // -1 his left, +1 his right
        const double ph = p.walk + (s > 0 ? kPi : 0.0);
        const double swing = std::sin(ph) * 0.16 * sp;
        const double lift = std::max(0.0, std::cos(ph)) * 0.06 * sp;
        const V3 hip{s * 0.058, pelvisY - 0.01, 0};
        V3 ankle{s * 0.07, 0.045 + lift, swing + crouch * 0.05};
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
        // Boot: toe forward (laid back on the kneeling leg).
        const double toe = kneel && s > 0 ? -1.0 : 1.0;
        const RGBA boot = lk.civilian ? scaled(gear, 1.1) : mix(gear, RGBA(120, 104, 80), 0.35);
        body.box({foot.x - 0.034, foot.y - 0.048, foot.z - (toe > 0 ? 0.045 : 0.09)},
                 {foot.x + 0.034, foot.y + 0.03, foot.z + (toe > 0 ? 0.09 : 0.045)}, boot);
        if (detail) {
            body.box({foot.x - 0.036, foot.y - 0.05, foot.z - (toe > 0 ? 0.047 : 0.092)},
                     {foot.x + 0.036, foot.y - 0.038, foot.z + (toe > 0 ? 0.092 : 0.047)}, scaled(boot, 0.45));   // sole
        }
    }
    cloth(body, lk.pants, camo);
    body.box({-0.096, pelvisY - 0.05, -0.062}, {0.096, pelvisY + 0.07, 0.062}, lk.pants);   // hips
    plain(body);
    if (!lk.civilian && detail) {
        body.box({0.098, pelvisY - 0.17, -0.03}, {0.13, pelvisY - 0.05, 0.04}, gear);   // thigh holster
        body.box({0.1, pelvisY - 0.12, -0.002}, {0.132, pelvisY - 0.1, 0.042}, scaled(gear, 0.7));
    }

    // ---- upper body (pelvis frame: y up from the hips) ----
    Model up;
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
    }
    up.cylinder({0, 0.29, 0.0}, {0, 0.372, 0.008}, 0.033, 0.03, 8, scaled(lk.skin, 0.88));   // neck

    // Head, turned by a refusing shake of the head.
    const Model head = buildHead(lk, detail);
    up.appendXf(head, Mat3::rotY(p.headShake * 0.45) * Mat3::rotX(-0.06 * raise), {0, 0.416, 0.01});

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
        const double down = lerp(0.55, -p.aimPitch, raise);
        const double yaw = lerp(-0.42, -0.05, raise);
        const Mat3 R = Mat3::rotY(yaw) * Mat3::rotX(-down);   // rotX(+) lifts the muzzle
        V3 butt = lerp(V3{0.1, 0.19, 0.1}, V3{0.06, 0.25, 0.08}, raise);
        const V3 gripLocal{0, -0.058, 0.162}, supportLocal{0, -0.03, 0.31};
        // Keep the rifle in both hands: if the support hand cannot reach the handguard, bring the rifle to it.
        V3 reach;
        const V3 support = butt + R.mul(supportLocal);
        bend(shoulderL, support, l1, l2, V3{-0.6, -1, 0}, &reach);
        butt = butt + (reach - support);
        arm(shoulderL, butt + R.mul(supportLocal), V3{-0.6, -1, 0}, -1);
        arm(shoulderR, butt + R.mul(gripLocal), V3{1, -0.7, -0.4}, 1);
        up.appendXf(buildRifle(p.muzzle, detail), R, butt);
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
                const double swing = std::sin(p.walk + (s > 0 ? 0.0 : kPi)) * 0.09 * sp;
                target = {s * 0.165, -0.04, swing + 0.01};
                pole = {s * 0.2, 0.0, -1.0};
            }
            arm(s < 0 ? shoulderL : shoulderR, target, pole, s);
        }
    }

    const double leanFwd = 0.05 + crouch * 0.32 + (kneel ? 0.04 : 0.0);
    body.appendXf(up, Mat3::rotZ(-p.lean * 0.22) * Mat3::rotX(-leanFwd), {0, pelvisY, 0});
    return body;
}
