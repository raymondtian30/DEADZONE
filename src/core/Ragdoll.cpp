#include "core/Ragdoll.h"

#include <algorithm>
#include <cmath>

namespace rag {
namespace {

struct Link {
    int a, b;
    double lo, hi;   // allowed length range (lo == hi: a rigid bone)
};

constexpr int kMaxLinks = 48;
// Links are built once from the standing body at start(): rest lengths scale with the soldier.
struct Rig {
    Link links[kMaxLinks];
    int n = 0;
};

double dist(const P3& a, const P3& b) {
    const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

double radius(int i) {
    if (i == HEAD) {
        return 9.0;
    }
    if (i == GUN_BUTT || i == GUN_MUZZLE) {
        return 3.0;
    }
    if (i == CHEST || i == PELVIS) {
        return 11.0;   // the plates, pouches and pack stand off the spine: the torso must not sink into what it lies on
    }
    return 5.0;
}

// The rig is the same for every body of one size; it is rebuilt from the points of a fresh standing body.
Rig makeRig(const P3* p) {
    Rig r;
    auto bone = [&](int a, int b) {
        const double d = dist(p[a], p[b]);
        r.links[r.n++] = {a, b, d, d};
    };
    auto range = [&](int a, int b, double lo, double hi) {
        const double d = dist(p[a], p[b]);
        r.links[r.n++] = {a, b, d * lo, d * hi};
    };
    // Bones.
    bone(HEAD, NECK);
    bone(NECK, CHEST);
    bone(CHEST, PELVIS);
    bone(NECK, L_SHOULDER);
    bone(NECK, R_SHOULDER);
    bone(L_SHOULDER, L_ELBOW);
    bone(L_ELBOW, L_HAND);
    bone(R_SHOULDER, R_ELBOW);
    bone(R_ELBOW, R_HAND);
    bone(PELVIS, L_HIP);
    bone(PELVIS, R_HIP);
    bone(L_HIP, L_KNEE);
    bone(L_KNEE, L_FOOT);
    bone(R_HIP, R_KNEE);
    bone(R_KNEE, R_FOOT);
    bone(GUN_BUTT, GUN_MUZZLE);
    // The torso keeps its shape: shoulders, chest, hips and pelvis braced into one block.
    bone(L_SHOULDER, R_SHOULDER);
    bone(L_HIP, R_HIP);
    bone(L_SHOULDER, CHEST);
    bone(R_SHOULDER, CHEST);
    bone(L_HIP, CHEST);
    bone(R_HIP, CHEST);
    bone(L_SHOULDER, PELVIS);
    bone(R_SHOULDER, PELVIS);
    bone(L_SHOULDER, L_HIP);
    bone(R_SHOULDER, R_HIP);
    bone(L_SHOULDER, R_HIP);
    bone(R_SHOULDER, L_HIP);
    bone(NECK, PELVIS);
    // The neck bends a little; the head never folds into the chest.
    range(HEAD, CHEST, 0.85, 1.03);
    range(HEAD, L_SHOULDER, 0.8, 1.15);
    range(HEAD, R_SHOULDER, 0.8, 1.15);
    // Knees and elbows fold, but a limb never passes through itself.
    range(L_HIP, L_FOOT, 0.25, 1.0);
    range(R_HIP, R_FOOT, 0.25, 1.0);
    range(L_SHOULDER, L_HAND, 0.0, 1.0);
    range(R_SHOULDER, R_HAND, 0.0, 1.0);
    {   // the hand stays at least a forearm's length from the shoulder... loosely
        const double la = dist(p[L_SHOULDER], p[L_ELBOW]) + dist(p[L_ELBOW], p[L_HAND]);
        const double ra = dist(p[R_SHOULDER], p[R_ELBOW]) + dist(p[R_ELBOW], p[R_HAND]);
        r.links[r.n++] = {L_SHOULDER, L_HAND, la * 0.3, la};
        r.links[r.n++] = {R_SHOULDER, R_HAND, ra * 0.3, ra};
    }
    // Thighs do not swing up through the belly.
    range(CHEST, L_KNEE, 0.55, 2.0);
    range(CHEST, R_KNEE, 0.55, 2.0);
    // Feet do not cross through each other.
    range(L_FOOT, R_FOOT, 0.4, 6.0);
    range(L_KNEE, R_KNEE, 0.4, 6.0);
    return r;
}

void satisfy(P3* p, const Link& l) {
    P3& a = p[l.a];
    P3& b = p[l.b];
    const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d < 1e-9) {
        return;
    }
    double want = d;
    if (d < l.lo) {
        want = l.lo;
    } else if (d > l.hi) {
        want = l.hi;
    } else {
        return;
    }
    const double k = (d - want) / d * 0.5;
    a.x += dx * k;
    a.y += dy * k;
    a.z += dz * k;
    b.x -= dx * k;
    b.y -= dy * k;
    b.z -= dz * k;
}

// The standing (or crouched) body, feet at (x, y, z), facing `facing`. The numbers are (right, forward, up) in
// units of `tall` and follow buildSoldierModel's proportions.
void standingPose(P3* p, double x, double y, double z, double facing, double tall, double crouch) {
    const double fx = std::cos(facing), fy = std::sin(facing);   // forward
    const double rx = -fy, ry = fx;                               // his right
    const double drop = 0.2 * crouch;
    auto put = [&](int j, double r, double f, double u) {
        p[j] = {x + (rx * r + fx * f) * tall, y + (ry * r + fy * f) * tall, z + u * tall};
    };
    put(HEAD, 0, 0.01, 0.92 - drop);
    put(NECK, 0, 0.0, 0.84 - drop);
    put(CHEST, 0, 0.0, 0.70 - drop);
    put(PELVIS, 0, 0.0, 0.49 - drop);
    put(L_SHOULDER, -0.13, 0.0, 0.76 - drop);
    put(R_SHOULDER, 0.13, 0.0, 0.76 - drop);
    put(L_ELBOW, -0.17, 0.08, 0.6 - drop);
    put(R_ELBOW, 0.17, 0.0, 0.6 - drop);
    put(L_HAND, -0.06, 0.25, 0.6 - drop);
    put(R_HAND, 0.06, 0.12, 0.58 - drop);
    put(L_HIP, -0.06, 0.0, 0.48 - drop);
    put(R_HIP, 0.06, 0.0, 0.48 - drop);
    put(L_KNEE, -0.07, 0.04 + 0.12 * crouch, 0.26 - drop * 0.5);
    put(R_KNEE, 0.07, 0.04 + 0.12 * crouch, 0.26 - drop * 0.5);
    put(L_FOOT, -0.07, 0.0, 0.045);
    put(R_FOOT, 0.07, 0.0, 0.045);
    put(GUN_BUTT, 0.08, 0.06, 0.66 - drop);
    put(GUN_MUZZLE, -0.02, 0.5, 0.48 - drop);
}

// The links for a body of this height (built from it standing; cached, since every soldier is the same size).
const Rig& rigFor(double tall) {
    static thread_local Rig rig;
    static thread_local double built = -1;
    if (built != tall) {
        P3 ref[POINT_COUNT];
        standingPose(ref, 0, 0, 0, 0, tall, 0);
        rig = makeRig(ref);
        built = tall;
    }
    return rig;
}

} // namespace

void Ragdoll::start(double x, double y, double z, double facing, double tall_, double crouch) {
    crouch = std::max(0.0, std::min(1.0, crouch));
    tall = tall_;
    standingPose(p, x, y, z, facing, tall, crouch);
    const double fx = std::cos(facing), fy = std::sin(facing);
    for (int i = 0; i < POINT_COUNT; i++) {
        prev[i] = p[i];
    }
    active = true;
    asleep = false;
    fresh = true;
    stillT = awakeT = acc = 0;
    // The knees give: the hips drop and the chest tips a little forward, so the body folds instead of standing.
    push(PELVIS, 0, 0, -60);
    push(L_KNEE, fx * 25, fy * 25, 0);
    push(R_KNEE, fx * 25, fy * 25, 0);
    push(CHEST, fx * 12, fy * 12, 0);
    push(HEAD, fx * 12, fy * 12, 0);
}

void Ragdoll::push(int joint, double vx, double vy, double vz) {
    if (!active || joint < 0 || joint >= POINT_COUNT) {
        return;
    }
    prev[joint].x -= vx * kSubstep;
    prev[joint].y -= vy * kSubstep;
    prev[joint].z -= vz * kSubstep;
    asleep = false;
    stillT = 0;
    awakeT = 0;
}

void Ragdoll::pushAll(double vx, double vy, double vz) {
    for (int i = 0; i < POINT_COUNT; i++) {
        push(i, vx, vy, vz);
    }
}

void Ragdoll::step(double dt, const World& w) {
    if (!active || asleep) {
        return;
    }
    const Rig& rig = rigFor(tall);

    if (fresh) {
        // A point that starts inside a wall (a rifle muzzle poking through it) is drawn back toward the pelvis.
        fresh = false;
        const P3 c = p[PELVIS];
        if (!w.solid(c.x, c.y, c.z)) {
            for (int i = 0; i < POINT_COUNT; i++) {
                // March out from the pelvis in short steps and stop before the first solid sample, so a point past
                // the far side of a thin wall is caught too (testing only the end would leave it straddling the wall).
                const double len = dist(p[i], c);
                const int steps = std::max(1, static_cast<int>(std::ceil(len / 3.0)));
                double lo = 0;
                for (int k = 1; k <= steps; k++) {
                    const double m = static_cast<double>(k) / steps;
                    if (w.solid(c.x + (p[i].x - c.x) * m, c.y + (p[i].y - c.y) * m, c.z + (p[i].z - c.z) * m)) {
                        break;
                    }
                    lo = m;
                }
                const P3 vel{p[i].x - prev[i].x, p[i].y - prev[i].y, p[i].z - prev[i].z};
                p[i] = {c.x + (p[i].x - c.x) * lo, c.y + (p[i].y - c.y) * lo, c.z + (p[i].z - c.z) * lo};
                prev[i] = {p[i].x - vel.x, p[i].y - vel.y, p[i].z - vel.z};
            }
        }
    }

    acc = std::min(acc + dt, 8 * kSubstep);
    while (acc >= kSubstep) {
        acc -= kSubstep;
        P3 startPos[POINT_COUNT];
        double moved = 0;
        const double g = kGravity * kSubstep * kSubstep;
        for (int i = 0; i < POINT_COUNT; i++) {
            startPos[i] = p[i];
            const double vx = (p[i].x - prev[i].x) * 0.995;
            const double vy = (p[i].y - prev[i].y) * 0.995;
            const double vz = (p[i].z - prev[i].z) * 0.995;
            prev[i] = p[i];
            p[i].x += vx;
            p[i].y += vy;
            p[i].z += vz - g;
        }
        auto collide = [&]() {
            for (int i = 0; i < POINT_COUNT; i++) {
                const double r = radius(i);
                if (w.solid(p[i].x, p[i].y, p[i].z - r * 0.5)) {
                    // Into a wall or the side of a prop: back to where it was across the ground, stopped there.
                    if (!w.solid(startPos[i].x, p[i].y, p[i].z - r * 0.5)) {
                        p[i].x = startPos[i].x;
                    } else if (!w.solid(p[i].x, startPos[i].y, p[i].z - r * 0.5)) {
                        p[i].y = startPos[i].y;
                    } else {
                        p[i].x = startPos[i].x;
                        p[i].y = startPos[i].y;
                    }
                    if (w.solid(p[i].x, p[i].y, p[i].z - r * 0.5)) {
                        p[i].x = startPos[i].x;
                        p[i].y = startPos[i].y;
                        p[i].z = std::max(p[i].z, startPos[i].z);
                    }
                    prev[i].x = p[i].x;
                    prev[i].y = p[i].y;
                }
                const double f = w.floorAt(p[i].x, p[i].y) + r;
                if (p[i].z < f) {
                    p[i].z = f;
                    prev[i].z = p[i].z;   // no bounce
                    // Friction: lying on the ground takes most of the slide out.
                    prev[i].x += (p[i].x - prev[i].x) * 0.35;
                    prev[i].y += (p[i].y - prev[i].y) * 0.35;
                }
            }
        };
        for (int it = 0; it < 8; it++) {
            for (int k = 0; k < rig.n; k++) {
                satisfy(p, rig.links[k]);
            }
            if (it % 2 == 1) {
                collide();
            }
        }
        for (int i = 0; i < POINT_COUNT; i++) {
            moved = std::max(moved, dist(p[i], startPos[i]));
        }
        awakeT += kSubstep;
        stillT = moved < 0.05 ? stillT + kSubstep : 0;
        if (stillT > 0.5 || awakeT > 8.0) {
            asleep = true;
            for (int i = 0; i < POINT_COUNT; i++) {
                prev[i] = p[i];
            }
            acc = 0;
            break;
        }
    }
}

} // namespace rag
