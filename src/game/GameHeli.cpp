#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <string>

#include "game/Game.h"
#include "gfx/Canvas.h"
#include "gfx/GltfLoader.h"
#include "gfx/Raster3D.h"

using namespace cfg;

// ============================================================
// THE REINFORCEMENT HELICOPTER
// ============================================================
//
// The first raid of a stage (or of an open map) calls in a transport: after a short delay it flies in over the map,
// hovers over open ground near the player and its soldiers fast-rope down one after another, each becoming an
// ordinary soldier (spawnEnemy) where he lands. It has HELI_HEALTH points: rounds and blasts that reach its hull
// take them off, and once it is shot down everyone still aboard (or on a rope) dies with it. Empty, it flies off.
// The model is generated (tools/modelgen/assets/vehicles/heli.py): a body, a main rotor and a tail rotor.

namespace {

constexpr double kHeliSpotRetry = 0.5;    // seconds between looks for an open hover spot
constexpr double kHeliSpotGiveUp = 8.0;   // ...and how long it keeps looking before it turns back

using Heli = Game::Heli;
using Phase = Game::Heli::Phase;

struct HeliModel {
    m3::Model body, wreck, rotor, tail;
    // From align.txt (millimetres in the file, metres here): the rotor hubs and the fast-rope points, in the model's
    // frame (+x forward, +y left, +z up, the origin under the mast at wheel height).
    double rotorX = 0, rotorZ = 3.45;
    double tailX = -9.65, tailY = -0.33, tailZ = 3.15;
    double ropeX = -0.25, ropeY = 1.7, ropeZ = 2.25;
};

// glTF triangles (metres, +X left, +Y up, +Z forward) into the rasteriser's frame (x right, y up, z forward), in
// world units: x mirrored, so the corners are taken in reverse to keep the faces pointing out.
void addTris(const std::vector<gltf::Tri>& tris, double s, m3::Model& m) {
    for (const gltf::Tri& t : tris) {
        m3::Poly3 q;
        q.n = 3;
        for (int c = 0; c < 3; c++) {
            const m3::V3 p = t.p[2 - c];
            q.p[c] = {-p.x * s, p.y * s, p.z * s};
            q.uv[c] = q.p[c];
        }
        const m3::V3 face = m3::cross(q.p[1] - q.p[0], q.p[2] - q.p[0]);
        if (m3::length(face) < 1e-9) {
            continue;
        }
        if (t.hasNormals) {
            m3::V3 avg{0, 0, 0};
            for (int c = 0; c < 3; c++) {
                const m3::V3 nn = t.n[2 - c];
                q.vn[c] = m3::normalized({-nn.x, nn.y, nn.z});
                avg = avg + q.vn[c];
            }
            q.smooth = true;
            q.normal = m3::dot(avg, face) >= 0 ? m3::normalized(face) : m3::normalized(face) * -1.0;
        } else {
            q.normal = m3::normalized(face);
            q.twoSided = true;
        }
        q.color = t.color;
        q.gloss = 0.12f;
        m.polys.push_back(q);
    }
}

// A plain stand-in (boxes) for when the model files are missing.
void fallbackModel(HeliModel& hm, double s) {
    const RGBA od(70, 78, 56), dark(30, 32, 34);
    hm.body.box({-1.15 * s, 0.6 * s, -2.6 * s}, {1.15 * s, 2.45 * s, 4.8 * s}, od);
    hm.body.box({-0.25 * s, 1.85 * s, -9.6 * s}, {0.25 * s, 2.25 * s, -2.6 * s}, od);
    hm.body.box({-0.1 * s, 2.0 * s, -10.1 * s}, {0.1 * s, 3.9 * s, -9.3 * s}, od);
    for (int k = 0; k < 2; k++) {
        hm.rotor.box({-8.0 * s, -0.05 * s, -0.27 * s}, {8.0 * s, 0.05 * s, 0.27 * s}, dark);
        hm.rotor.box({-0.27 * s, -0.05 * s, -8.0 * s}, {0.27 * s, 0.05 * s, 8.0 * s}, dark);
    }
    hm.tail.box({-0.03 * s, -0.8 * s, -0.11 * s}, {0.03 * s, 0.8 * s, 0.11 * s}, dark);
}

const HeliModel& heliModel(const std::string& assetsDir) {
    static HeliModel hm;
    static bool loaded = false;
    if (loaded) {
        return hm;
    }
    loaded = true;
    const std::string dir = assetsDir + "/models/vehicles/heli/";
    const double s = bal::HELI_SCALE;
    std::vector<gltf::Tri> tris;
    // Triangle budgets for the CPU rasteriser: the hull carries the detail; the rotors are a blur of thin blades
    // (and the tail rotor a few pixels across), so they get far fewer.
    auto part = [&](const char* name, m3::Model& m, size_t budget) {
        tris.clear();
        if (gltf::load(dir + name + ".glb", tris)) {
            gltf::simplify(tris, budget);
            addTris(tris, s, m);
        }
    };
    part("body", hm.body, 9000);
    part("rotor", hm.rotor, 1500);
    part("tail_rotor", hm.tail, 600);
    std::map<std::string, double> al;
    {
        std::ifstream in(dir + "align.txt");
        std::string key;
        double v;
        while (in >> key >> v) {
            al[key] = v / 1000.0;
        }
    }
    auto take = [&](const char* k, double& v) {
        if (al.count(k) > 0) {
            v = al[k];
        }
    };
    take("rotor_x", hm.rotorX);
    take("rotor_z", hm.rotorZ);
    take("tail_x", hm.tailX);
    take("tail_y", hm.tailY);
    take("tail_z", hm.tailZ);
    take("rope_x", hm.ropeX);
    take("rope_y", hm.ropeY);
    take("rope_z", hm.ropeZ);
    if (hm.body.polys.empty()) {
        fallbackModel(hm, s);
    }
    // The burnt-out wreck: the same hull, charred.
    hm.wreck = hm.body;
    for (m3::Poly3& p : hm.wreck.polys) {
        const int k = (p.color.r + p.color.g + p.color.b) / 3;
        p.color = RGBA(18 + k / 8, 17 + k / 9, 16 + k / 10);
        p.gloss = 0;
    }
    return hm;
}

double smoothStep01(double v) {
    v = std::max(0.0, std::min(1.0, v));
    return v * v * (3 - 2 * v);
}

// Closest approach of segment P0-P1 to segment Q0-Q1 (3D): the distance, and where along P (0..1) it is.
double segSegDist(const m3::V3& p0, const m3::V3& p1, const m3::V3& q0, const m3::V3& q1, double& sOut) {
    const m3::V3 d1 = p1 - p0, d2 = q1 - q0, r = p0 - q0;
    const double a = m3::dot(d1, d1), e = m3::dot(d2, d2), f = m3::dot(d2, r);
    double s = 0, t = 0;
    if (a < 1e-9 && e < 1e-9) {
        sOut = 0;
        return m3::length(r);
    }
    if (a < 1e-9) {
        t = std::max(0.0, std::min(1.0, f / e));
    } else {
        const double c = m3::dot(d1, r);
        if (e < 1e-9) {
            s = std::max(0.0, std::min(1.0, -c / a));
        } else {
            const double b = m3::dot(d1, d2), den = a * e - b * b;
            s = den > 1e-12 ? std::max(0.0, std::min(1.0, (b * f - c * e) / den)) : 0.0;
            t = (b * s + f) / e;
            if (t < 0) {
                t = 0;
                s = std::max(0.0, std::min(1.0, -c / a));
            } else if (t > 1) {
                t = 1;
                s = std::max(0.0, std::min(1.0, (b - c) / a));
            }
        }
    }
    sOut = s;
    return m3::length((p0 + d1 * s) - (q0 + d2 * t));
}

// The hull as capsules in the model's frame (metres: forward, height, radius): cabin, tail boom, fin.
struct Capsule {
    double f0, z0, f1, z1, r;
};
constexpr Capsule kHull[] = {
    {4.7, 1.45, -2.4, 1.55, 1.2},
    {-2.4, 2.0, -9.6, 2.05, 0.55},
    {-9.7, 2.2, -9.95, 3.8, 0.4},
};

} // namespace

// ---- state ----

void Game::resetHeli() {
    heli_ = Heli{};
    buildHeliPads();
    heliCalled_.clear();
}

int Game::heliPending(int stage) const {
    return heli_.active() && heli_.stage == stage ? heli_.cargo + static_cast<int>(heli_.ropers.size()) : 0;
}

void Game::callHeli(bool now) {
    const int stage = stages.empty() ? -1 : currentStage();
    if (!stages.empty() && stage >= static_cast<int>(stages.size())) {
        return;   // every stage is clear: nothing left to reinforce
    }
    if (heli_.active() || heli_.phase == Phase::Leaving || heli_.phase == Phase::Falling) {
        return;   // one at a time
    }
    if (std::find(heliCalled_.begin(), heliCalled_.end(), stage) != heliCalled_.end()) {
        return;   // this stage has had its heli
    }
    heliCalled_.push_back(stage);
    heli_ = Heli{};
    heli_.phase = Phase::Waiting;
    heli_.t = now ? 0.0 : bal::HELI_DELAY_MIN + rand.nextDouble() * (bal::HELI_DELAY_MAX - bal::HELI_DELAY_MIN);
    heli_.stage = stage;
    heli_.cargo = bal::heliCargo(stage);
    heli_.health = bal::HELI_HEALTH;
}

Vec2 Game::heliLocal(double fwd, double left) const {
    const double s = bal::HELI_SCALE, c = std::cos(heli_.heading), n = std::sin(heli_.heading);
    // The model's +x (its right) lies at heading + 90 degrees on the map (see drawHeli), so its left at heading - 90.
    return {heli_.x + (fwd * c + left * n) * s, heli_.y + (fwd * n - left * c) * s};
}

// Helipads: open outdoor ground with room for the rotor disc, spread over the map by farthest-point sampling (no
// randomness, so a seed keeps its pads). Built with each round, after the map.
void Game::buildHeliPads() {
    heliPads_.clear();
    if (curLevel != 0) {
        return;
    }
    std::vector<Vec2> cand;
    for (double y = 300; y <= mapH - 300; y += 100) {
        for (double x = 300; x <= mapW - 300; x += 100) {
            if (outdoor(zoneAt(x, y)) && enemyFree(x, y, bal::HELI_PAD_CLEAR)) {
                cand.push_back({x, y});
            }
        }
    }
    if (cand.empty()) {
        return;
    }
    // Start from the candidate nearest the map's centre, then keep taking the one farthest from every pad so far.
    size_t first = 0;
    double bestD = 1e18;
    for (size_t i = 0; i < cand.size(); i++) {
        const double d = std::hypot(cand[i].x - mapW * 0.5, cand[i].y - mapH * 0.5);
        if (d < bestD) {
            bestD = d;
            first = i;
        }
    }
    heliPads_.push_back(cand[first]);
    while (static_cast<int>(heliPads_.size()) < bal::HELI_PAD_MAX) {
        size_t pick = cand.size();
        double far = bal::HELI_PAD_SPACING;
        for (size_t i = 0; i < cand.size(); i++) {
            double nearest = 1e18;
            for (const Vec2& p : heliPads_) {
                nearest = std::min(nearest, std::hypot(cand[i].x - p.x, cand[i].y - p.y));
            }
            if (nearest > far) {
                far = nearest;
                pick = i;
            }
        }
        if (pick == cand.size()) {
            break;
        }
        heliPads_.push_back(cand[pick]);
    }
}

// The pad to land on: reachable on foot from the player and in their stage; the nearest one at least
// HELI_PAD_MIN_DIST away, else the farthest there is.
bool Game::heliPadSpot(Vec2& out) const {
    const int comp = nav.componentAt(player.x, player.y);
    const int stage = stages.empty() ? -1 : stageAt(player.x, player.y);
    double bestNear = 1e18, bestFar = -1;
    bool haveNear = false, haveFar = false;
    Vec2 near{}, far{};
    for (const Vec2& p : heliPads_) {
        if ((comp >= 0 && nav.componentAt(p.x, p.y) != comp) || (stage >= 0 && stageAt(p.x, p.y) != stage)
            || !enemyFree(p.x, p.y, bal::HELI_PAD_CLEAR)) {
            continue;
        }
        const double d = std::hypot(p.x - player.x, p.y - player.y);
        if (d >= bal::HELI_PAD_MIN_DIST && d < bestNear) {
            bestNear = d;
            near = p;
            haveNear = true;
        }
        if (d > bestFar) {
            bestFar = d;
            far = p;
            haveFar = true;
        }
    }
    if (haveNear || haveFar) {
        out = haveNear ? near : far;
        return true;
    }
    return false;
}

// Open ground near the player: out of doors, nothing within HELI_SPOT_CLEAR, reachable on foot from where they
// stand, in their stage; closest to a comfortable distance, and better still in their sight.
bool Game::heliHoverSpot(Vec2& out) const {
    const int comp = nav.componentAt(player.x, player.y);
    const int stage = stages.empty() ? -1 : stageAt(player.x, player.y);
    double bestScore = -1e18;
    bool found = false;
    for (double r = bal::HELI_HOVER_MIN; r <= bal::HELI_HOVER_FAR; r += 75) {
        for (int k = 0; k < 24; k++) {
            const double a = k * kPi / 12 + r * 0.013;
            const double x = player.x + std::cos(a) * r, y = player.y + std::sin(a) * r;
            if (x < 200 || y < 200 || x > mapW - 200 || y > mapH - 200) {
                continue;
            }
            if (!outdoor(zoneAt(x, y)) || !enemyFree(x, y, bal::HELI_SPOT_CLEAR)) {
                continue;
            }
            if (comp >= 0 && nav.componentAt(x, y) != comp) {
                continue;
            }
            if (stage >= 0 && stageAt(x, y) != stage) {
                continue;
            }
            double score = -std::fabs(r - 0.5 * (bal::HELI_HOVER_MIN + bal::HELI_HOVER_MAX));
            if (r > bal::HELI_HOVER_MAX) {
                score -= 2000;
            }
            if (los(x, y, player.x, player.y)) {
                score += 400;
            }
            if (score > bestScore) {
                bestScore = score;
                out = {x, y};
                found = true;
            }
        }
    }
    return found;
}

void Game::heliForShot() {
    heliCalled_.clear();
    heli_ = Heli{};
    callHeli(true);
    Vec2 hv;
    if (heli_.phase != Phase::Waiting || curLevel != 0 || !heliHoverSpot(hv)) {
        return;
    }
    heli_.hover = hv;
    heli_.x = hv.x;
    heli_.y = hv.y;
    heli_.z = bal::HELI_HOVER_Z;
    heli_.heading = std::atan2(player.y - hv.y, player.x - hv.x) + 0.9;   // three-quarters on, a door toward you
    heli_.phase = Phase::Hover;
    heli_.dropT = 0.3;
    player.angle = std::atan2(hv.y - player.y, hv.x - player.x);
    player.pitch = std::min(pitchMax(), std::atan2(bal::HELI_HOVER_Z, std::hypot(hv.x - player.x, hv.y - player.y)) * 0.8);
}

// ---- the flight ----

void Game::updateHeli(double dt) {
    // Called in by the first raid of each stage (of the round, on an open map): only a full alert bar makes one.
    if (options.reinforcements && !heli_.active() && heli_.phase != Phase::Leaving && heli_.phase != Phase::Falling) {
        const int stage = stages.empty() ? -1 : currentStage();
        if (std::find(heliCalled_.begin(), heliCalled_.end(), stage) == heliCalled_.end() && compoundState().raiding) {
            callHeli(false);
        }
    }
    if (heli_.phase == Phase::None || heli_.phase == Phase::Gone) {
        return;
    }
    if (heli_.phase == Phase::Waiting) {
        heli_.t -= dt;
        if (heli_.t > 0 || curLevel != 0) {
            return;   // it comes in over the ground floor's map: wait for the player to be on it
        }
        Vec2 hv;
        // It sets down on a helipad away from the player; with no usable pad it hovers over open ground near them.
        const bool pad = heliPadSpot(hv);
        if (!pad && !heliHoverSpot(hv)) {
            // Nowhere open to unload right now (the player is deep indoors): look again shortly, and give up only
            // after a while, freeing the stage so a later raid can call it again.
            heli_.spotTries++;
            if (heli_.spotTries * kHeliSpotRetry >= kHeliSpotGiveUp) {
                heli_.phase = Phase::Gone;
                heli_.cargo = 0;
                heliCalled_.erase(std::remove(heliCalled_.begin(), heliCalled_.end(), heli_.stage), heliCalled_.end());
            } else {
                heli_.t = kHeliSpotRetry;
            }
            return;
        }
        heli_.hover = hv;
        heli_.landing = pad;
        double dx = hv.x - player.x, dy = hv.y - player.y;
        const double d = std::hypot(dx, dy);
        if (d < 1) {
            dx = 1;
            dy = 0;
        } else {
            dx /= d;
            dy /= d;
        }
        // In from beyond the hover point, flying toward the player.
        heli_.x = hv.x + dx * bal::HELI_APPROACH;
        heli_.y = hv.y + dy * bal::HELI_APPROACH;
        heli_.z = bal::HELI_CRUISE_Z;
        heli_.heading = std::atan2(-dy, -dx);
        heli_.phase = Phase::Inbound;
        heli_.t = 0;
        shootMsg("ENEMY HELICOPTER INBOUND");
        hudMsgT = 3.0;
    }
    if (curLevel != 0) {
        return;   // the map in play is another floor's: everything out there holds still
    }
    heli_.t += dt;
    const bool flying = heli_.flying() || heli_.phase == Phase::Falling;
    if (flying) {
        const double spin = heli_.phase == Phase::Falling ? 0.6 : 1.0;
        heli_.rotor = std::fmod(heli_.rotor + dt * 27.0 * spin, kPi * 2);
        heli_.tailRotor = std::fmod(heli_.tailRotor + dt * 95.0 * spin, kPi * 2);
        // The rotor's thump, louder as it nears (a synthesised beat: no sample needed).
        heli_.beatT -= dt;
        if (heli_.beatT <= 0) {
            heli_.beatT = 0.115;
            const Vec2 e = eye();
            const double d = std::sqrt((heli_.x - e.x) * (heli_.x - e.x) + (heli_.y - e.y) * (heli_.y - e.y)
                                       + heli_.z * heli_.z);
            const double k = std::max(0.0, 1.0 - d / 6500.0);
            if (k > 0.02) {
                audio.playTone(74, 70, 0.32 * k * k);
            }
        }
    }
    auto turnTo = [&](double target, double rate) {
        const double diff = normAng(target - heli_.heading);
        heli_.heading = normAng(heli_.heading + std::max(-rate * dt, std::min(rate * dt, diff)));
        return std::fabs(diff);
    };
    switch (heli_.phase) {
        case Phase::Inbound: {
            const double dx = heli_.hover.x - heli_.x, dy = heli_.hover.y - heli_.y;
            const double d = std::hypot(dx, dy);
            const double speed = std::min(bal::HELI_SPEED, 50.0 + d * 0.8);
            const double step = std::min(d, speed * dt);
            if (d > 1e-6) {
                heli_.x += dx / d * step;
                heli_.y += dy / d * step;
                turnTo(std::atan2(dy, dx), 0.8);
            }
            heli_.z = bal::HELI_HOVER_Z + (bal::HELI_CRUISE_Z - bal::HELI_HOVER_Z) * smoothStep01((d - 150) / 1500.0);
            if (heli_.landing && d < 600) {
                heli_.z = bal::HELI_HOVER_Z * (d / 600.0);   // settles on the pad as it arrives
            }
            if (d - step < 6) {
                heli_.x = heli_.hover.x;
                heli_.y = heli_.hover.y;
                heli_.phase = Phase::Hover;
                heli_.t = 0;
                heli_.dropT = 0.8;
            }
            break;
        }
        case Phase::Hover: {
            double off = 0;
            if (heli_.landing) {
                heli_.z = std::max(bal::HELI_LAND_Z, heli_.z - bal::HELI_DESCEND * dt);
                if (!heli_.landed()) {
                    heli_.t = 0;
                    break;
                }
            } else {
                heli_.z = bal::HELI_HOVER_Z + std::sin(timeNow * 1.4) * 6.0;
                off = turnTo(std::atan2(player.y - heli_.y, player.x - heli_.x), bal::HELI_TURN);
            }
            if (heli_.cargo > 0 && off < 0.35) {
                heli_.dropT -= dt;
                if (heli_.dropT <= 0) {
                    heliDropOne();
                    heli_.dropT = bal::HELI_DROP_MIN + rand.nextDouble() * (bal::HELI_DROP_MAX - bal::HELI_DROP_MIN);
                }
            }
            if (heli_.cargo > 0 || !heli_.ropers.empty()) {
                heli_.t = 0;
            } else if (heli_.t > bal::HELI_LEAVE_AFTER) {
                heli_.phase = Phase::Leaving;
                heli_.t = 0;
                heli_.vx = heli_.vy = heli_.vz = 0;
            }
            // Downwash: dust kicked up off the ground under it.
            if (rand.nextDouble() < dt * 14) {
                const double a = rand.nextDouble() * kPi * 2, r = 30 + rand.nextDouble() * 220;
                Particle p(heli_.x + std::cos(a) * r, heli_.y + std::sin(a) * r, std::cos(a) * 160, std::sin(a) * 160,
                           0.8 + rand.nextDouble() * 0.5, RGBA(150, 140, 120, 120), 6 + rand.nextInt(6));
                p.height01 = 0.02;
                p.vz = 0.1;
                particles.push_back(p);
            }
            break;
        }
        case Phase::Leaving: {
            // Climbs away, on the way it was facing, and is gone once well out.
            const double c = std::cos(heli_.heading), s = std::sin(heli_.heading);
            heli_.vx += c * 260 * dt;
            heli_.vy += s * 260 * dt;
            const double v = std::hypot(heli_.vx, heli_.vy);
            if (v > bal::HELI_SPEED) {
                heli_.vx *= bal::HELI_SPEED / v;
                heli_.vy *= bal::HELI_SPEED / v;
            }
            heli_.vz = std::min(160.0, heli_.vz + 120 * dt);
            heli_.x += heli_.vx * dt;
            heli_.y += heli_.vy * dt;
            heli_.z = std::min(bal::HELI_CRUISE_Z * 1.6, heli_.z + heli_.vz * dt);
            if (std::hypot(heli_.x - heli_.hover.x, heli_.y - heli_.hover.y) > bal::HELI_APPROACH + 500) {
                heli_.phase = Phase::Gone;
            }
            break;
        }
        case Phase::Falling: {
            heli_.vz -= bal::HELI_FALL_G * dt;
            heli_.z += heli_.vz * dt;
            heli_.x = std::max(120.0, std::min(mapW - 120.0, heli_.x + heli_.vx * dt));
            heli_.y = std::max(120.0, std::min(mapH - 120.0, heli_.y + heli_.vy * dt));
            heli_.heading = normAng(heli_.heading + 3.0 * dt);
            // Trailing fire and black smoke.
            for (int i = 0; i < 3; i++) {
                const bool fire = i == 0;
                Particle p(heli_.x + (rand.nextDouble() - 0.5) * 60, heli_.y + (rand.nextDouble() - 0.5) * 60,
                           (rand.nextDouble() - 0.5) * 60, (rand.nextDouble() - 0.5) * 60, fire ? 0.4 : 1.4,
                           fire ? RGBA(255, 150 + rand.nextInt(80), 60) : RGBA(30, 28, 26, 200), fire ? 8 : 12 + rand.nextInt(8));
                p.height01 = (heli_.z + 120) / WALL_WORLD_HEIGHT;
                p.vz = fire ? 0.0 : 0.5;
                particles.push_back(p);
            }
            if (heli_.z <= 0) {
                heliCrash();
            }
            break;
        }
        case Phase::Wreck: {
            if (heli_.burnT > 0) {
                heli_.burnT -= dt;
                if (rand.nextDouble() < dt * 22) {
                    const bool fire = rand.nextDouble() < 0.45;
                    const Vec2 at = heliLocal(-1.0 + (rand.nextDouble() - 0.5) * 6.0, (rand.nextDouble() - 0.5) * 2.0);
                    Particle p(at.x, at.y, (rand.nextDouble() - 0.5) * 30, (rand.nextDouble() - 0.5) * 30,
                               fire ? 0.5 + rand.nextDouble() * 0.4 : 2.0 + rand.nextDouble(),
                               fire ? RGBA(255, 140 + rand.nextInt(90), 50) : RGBA(34, 32, 30, 170), fire ? 7 + rand.nextInt(5) : 14 + rand.nextInt(10));
                    p.height01 = 0.4 + rand.nextDouble() * 0.3;
                    p.vz = fire ? 0.5 : 0.35;
                    particles.push_back(p);
                }
            }
            break;
        }
        default:
            break;
    }
    // Soldiers on the ropes slide down and join the fight at the bottom.
    for (size_t i = 0; i < heli_.ropers.size();) {
        heli_.ropers[i].t += dt;
        if (heli_.ropers[i].t >= heli_.ropers[i].dur) {
            const Heli::Roper r = heli_.ropers[i];
            heli_.ropers.erase(heli_.ropers.begin() + static_cast<std::ptrdiff_t>(i));
            heliLand(r);
        } else {
            i++;
        }
    }
}

void Game::heliDropOne() {
    if (heli_.cargo <= 0) {
        return;
    }
    const HeliModel& hm = heliModel(assetsDir);
    Heli::Roper r;
    r.side = heli_.nextSide;
    heli_.nextSide = -heli_.nextSide;
    // The garrison's mix (mostly riflemen), the gunners and snipers capped at their usual share of the load.
    r.type = rollEnemyType(heli_.stage);
    int same = 0;
    for (const Heli::Roper& o : heli_.ropers) {
        same += o.type == r.type;
    }
    const int total = bal::heliCargo(heli_.stage);
    if (r.type != EnemyType::Rifleman) {
        const int cap = std::max(1, static_cast<int>(total * bal::POSTED_TYPE_CAP));
        int landed = 0;
        for (const Enemy& e : enemies) {
            landed += e.heliborne && e.type == r.type;
        }
        if (same + landed >= cap) {
            r.type = EnemyType::Rifleman;
        }
    }
    r.top = heliLocal(hm.ropeX, r.side * hm.ropeY);
    r.health = bal::typeStats(static_cast<int>(r.type)).health;
    r.topZ = heli_.z + hm.ropeZ * bal::HELI_SCALE;
    {   // from a heli on the ground it is a hop, not a slide
        const double tall = 0.52 * WALL_WORLD_HEIGHT;
        const double fullDrop = bal::HELI_HOVER_Z + hm.ropeZ * bal::HELI_SCALE - tall;
        r.dur = bal::HELI_ROPE_TIME * std::max(0.3, std::min(1.0, (r.topZ - tall) / fullDrop));
    }
    // He lands under the rope, or on the nearest free ground (never inside a prop or on a flight of stairs).
    r.ground = freeSpotNear(r.top, 40);
    if (!enemyFree(r.ground.x, r.ground.y, 40)) {
        r.ground = freeSpotNear(heli_.hover, 40);
    }
    heli_.cargo--;
    heli_.ropers.push_back(r);
}

void Game::heliLand(const Heli::Roper& r) {
    Enemy& e = spawnEnemy(r.type, r.ground, heli_.stage);
    e.heliborne = true;
    e.facing = std::atan2(player.y - e.y, player.x - e.x);
    if (!e.posted()) {
        e.postFacing = e.facing;
    }
    // They come in knowing the fight is on and where it was.
    e.aw.alarm();
    e.hasHeard = true;
    e.heardPos = {player.x, player.y};
    e.heardAge = 0;
    heli_.dropped++;
}

// ---- damage ----

void Game::roperPlace(const Heli::Roper& r, Vec2& at, double& feetZ) const {
    const double k = std::pow(std::min(1.0, r.t / r.dur), 1.4);
    feetZ = std::max(0.0, (r.topZ - 0.52 * WALL_WORLD_HEIGHT) * (1 - k));
    at = {r.top.x + (r.ground.x - r.top.x) * k, r.top.y + (r.ground.y - r.top.y) * k};
}

int Game::roperHitAlong(double x0, double y0, double z0, double x1, double y1, double z1, double& along, double& hitZ) const {
    const double tall = 0.52 * WALL_WORLD_HEIGHT;
    const m3::V3 p0{x0, y0, z0}, p1{x1, y1, z1};
    int best = -1;
    for (size_t i = 0; i < heli_.ropers.size(); i++) {
        Vec2 at;
        double feetZ = 0;
        roperPlace(heli_.ropers[i], at, feetZ);
        double s = 0;
        // The body as an upright capsule: the same width a standing soldier is hit across on the ground.
        const double d = segSegDist(p0, p1, {at.x, at.y, feetZ + 12}, {at.x, at.y, feetZ + tall - 8}, s);
        if (d < 18 && (best < 0 || s < along)) {
            best = static_cast<int>(i);
            along = s;
            hitZ = (z0 + (z1 - z0) * s - feetZ) / tall;   // 0 feet .. 1 top of the head
        }
    }
    return best;
}

bool Game::damageRoper(size_t i, double damage, bool headshot) {
    if (i >= heli_.ropers.size() || damage <= 0) {
        return false;
    }
    Heli::Roper& r = heli_.ropers[i];
    r.health -= damage;
    Vec2 at;
    double feetZ = 0;
    roperPlace(r, at, feetZ);
    spillBlood(at.x, at.y, player.x, player.y, headshot ? 1.7 : 1.0, false);
    if (r.health > 0) {
        return false;
    }
    // He lets go and drops: a body on the ground under the rope, counted, paid and alerting like any kill.
    const Heli::Roper dead = r;
    heli_.ropers.erase(heli_.ropers.begin() + static_cast<std::ptrdiff_t>(i));
    Enemy& e = spawnEnemy(dead.type, dead.ground, heli_.stage);
    e.heliborne = true;
    e.aw.sinceSeen = 0;   // he saw you coming in on the rope: no undetected bonus
    addPoints(100);       // before killEnemy, which saves the profile
    killEnemy(e, headshot);
    return true;
}

double Game::heliHitAlong(double x0, double y0, double z0, double x1, double y1, double z1) const {
    if (!heli_.flying()) {
        return -1;
    }
    const m3::V3 p0{x0, y0, z0}, p1{x1, y1, z1};
    const double s = bal::HELI_SCALE;
    double best = -1;
    for (const Capsule& c : kHull) {
        const Vec2 a = heliLocal(c.f0, 0), b = heliLocal(c.f1, 0);
        const m3::V3 q0{a.x, a.y, heli_.z + c.z0 * s}, q1{b.x, b.y, heli_.z + c.z1 * s};
        double along = 0;
        if (segSegDist(p0, p1, q0, q1, along) < c.r * s && (best < 0 || along < best)) {
            best = along;
        }
    }
    return best;
}

bool Game::damageHeli(double damage) {
    if (!heli_.flying() || damage <= 0) {
        return false;
    }
    heli_.health -= damage;
    if (heli_.health <= 0) {
        heli_.health = 0;
        heliShotDown();
    }
    return true;
}

void Game::heliBlast(double x, double y, double radius, double damage) {
    // Only an outdoor blast on the ground floor's map reaches it (same rule as the bullet path).
    if (!heli_.flying() || curLevel != 0 || !outdoor(zoneAt(x, y))) {
        return;
    }
    const double s = bal::HELI_SCALE;
    double nearest = 1e18;
    for (const Capsule& c : kHull) {
        const Vec2 a = heliLocal(c.f0, 0), b = heliLocal(c.f1, 0);
        double along = 0;
        const double d = segSegDist({x, y, 0}, {x, y, 0}, {a.x, a.y, heli_.z + c.z0 * s}, {b.x, b.y, heli_.z + c.z1 * s}, along);
        nearest = std::min(nearest, std::max(0.0, d - c.r * s));
    }
    if (nearest < radius) {
        damageHeli((damage * (1 - nearest / radius) + 15) * bal::HELI_BLAST_MULT);
    }
    // Men still on the ropes near the ground are caught by it too.
    for (size_t i = heli_.ropers.size(); i-- > 0;) {
        Vec2 at;
        double feetZ = 0;
        roperPlace(heli_.ropers[i], at, feetZ);
        const double d = std::sqrt((at.x - x) * (at.x - x) + (at.y - y) * (at.y - y) + feetZ * feetZ);
        if (d < radius) {
            damageRoper(i, damage * (1 - d / radius), false);
        }
    }
}

// Shot down: everyone still aboard or on a rope dies, it bursts into flame and falls, spinning.
void Game::heliShotDown() {
    const int lost = heli_.cargo + static_cast<int>(heli_.ropers.size());
    kills += lost;   // they count as kills (no money for them: the heli's bounty covers it)
    heli_.cargo = 0;
    heli_.ropers.clear();
    heli_.phase = Phase::Falling;
    heli_.t = 0;
    heli_.vz = 40;
    heli_.vx = std::cos(heli_.heading) * 90;
    heli_.vy = std::sin(heli_.heading) * 90;
    profile_.money += bal::HELI_REWARD;
    lastReward = bal::HELI_REWARD;
    requestProfileSave();
    killFeed.push_back({lost > 0 ? "HELICOPTER DOWN  -  " + std::to_string(lost) + " ABOARD KILLED" : std::string("HELICOPTER DOWN"), 5.0});
    if (killFeed.size() > 4) {
        killFeed.erase(killFeed.begin());
    }
    hitMarkerT = 0.3;
    hitMarkerKill = true;
    explosionSound(heli_.x, heli_.y);
    emitSound(heli_.x, heli_.y, bal::NOISE_EXPLOSION, sound::Category::Explosion, -1, 1.2);
    // A burst of flame and pieces up there.
    const double h01 = (heli_.z + 1.5 * bal::HELI_SCALE) / WALL_WORLD_HEIGHT;
    for (int i = 0; i < 50; i++) {
        const double a = rand.nextDouble() * kPi * 2, sp = 80 + rand.nextDouble() * 360;
        const bool fire = i < 22;
        Particle p(heli_.x, heli_.y, std::cos(a) * sp, std::sin(a) * sp, fire ? 0.5 + rand.nextDouble() * 0.5 : 1.6,
                   fire ? RGBA(255, 170 + rand.nextInt(70), 70) : RGBA(46, 46, 42), fire ? 9 + rand.nextInt(8) : 4 + rand.nextInt(4));
        p.height01 = h01;
        p.vz = (rand.nextDouble() - 0.3) * 2.0;
        p.gravity = fire ? 0.0 : 3.0;
        particles.push_back(p);
    }
    shake = std::max(shake, 8.0);
}

// Hits the ground: one more explosion, which only hurts what is right under it, and the wreck burns.
void Game::heliCrash() {
    heli_.z = 0;
    heli_.vx = heli_.vy = heli_.vz = 0;
    heli_.phase = Phase::Wreck;
    heli_.t = 0;
    heli_.burnT = bal::HELI_WRECK_BURN;
    addBlastEffect(heli_.x, heli_.y, 1.8);
    explosionSound(heli_.x, heli_.y);
    emitSound(heli_.x, heli_.y, bal::NOISE_EXPLOSION, sound::Category::Explosion, -1, 1.2);
    blast(heli_.x, heli_.y, bal::HELI_WRECK_RADIUS, bal::HELI_WRECK_DAMAGE, "CAUGHT UNDER THE FALLING HELICOPTER");
    for (int i = 0; i < 40; i++) {
        const double a = rand.nextDouble() * kPi * 2, sp = 60 + rand.nextDouble() * 260;
        Particle p(heli_.x, heli_.y, std::cos(a) * sp, std::sin(a) * sp, 1.2 + rand.nextDouble(), RGBA(40, 40, 36), 4 + rand.nextInt(5));
        p.height01 = 0.3;
        p.vz = 1.0 + rand.nextDouble() * 2.0;
        p.gravity = 4.0;
        particles.push_back(p);
    }
}

// ---- drawing ----

void Game::drawHeli(Canvas& g) const {
    const bool shown = heli_.flying() || heli_.phase == Phase::Falling || heli_.phase == Phase::Wreck;
    if (!shown || curLevel != 0) {
        return;
    }
    // The raycaster keeps no depth for ceilings: from indoors there it would show through the roof.
    if (!gpuWorldFrame && !outdoor(zoneAt(player.x, player.y))) {
        return;
    }
    const HeliModel& hm = heliModel(assetsDir);
    const double s = bal::HELI_SCALE;
    const bool wreck = heli_.phase == Phase::Wreck;

    const Vec2 e = eye();
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double rx = -sa, ry = ca;
    const double dx = heli_.x - e.x, dy = heli_.y - e.y;
    const double camZ = dx * ca + dy * sa;
    const double reach = 10.5 * s;   // the rotor tips
    if (camZ < -reach && !tiltCam) {
        return;
    }
    // Falling it rolls; the wreck lies on its side a little.
    const double roll = heli_.phase == Phase::Falling ? std::min(0.6, heli_.t * 0.5) : wreck ? 0.22 : 0.0;
    const double pitch = heli_.phase == Phase::Inbound ? 0.08 : heli_.phase == Phase::Leaving ? 0.1 : 0.0;   // nose down under way
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(heli_.heading - player.angle) * m3::Mat3::rotX(-pitch) * m3::Mat3::rotZ(roll);
    const double eyeZ = eyeFrac() * WALL_WORLD_HEIGHT;
    xf.t = {dx * rx + dy * ry, heli_.z - eyeZ, camZ};
    m3::Camera cam;
    cam.f = focal();
    cam.cx = WIDTH / 2.0;
    cam.cy = cameraHorizon();
    const double tp = tiltCam ? player.pitch : 0.0;
    if (tiltCam) {
        const m3::Mat3 tilt = m3::Mat3::rotX(-tp);
        xf.r = tilt * xf.r;
        xf.t = tilt.mul(xf.t);
        cam.cy = HEIGHT / 2.0;
        if (xf.t.z + reach < 4) {
            return;
        }
    }
    cam.nearZ = 2;
    m3::Light light;
    light.ambient = 0.5;
    light.brightness = std::max(0.25, 0.42 + 0.58 * std::min(1.0, ambientNow()));
    if (envLook.sunStrength > 0.05) {
        const double sx = std::cos(envLook.sunAz), sy = std::sin(envLook.sunAz), ce = std::cos(envLook.sunElev);
        light.dir = {(sx * rx + sy * ry) * ce, std::sin(envLook.sunElev), (sx * ca + sy * sa) * ce};
        if (tiltCam) {
            light.dir = m3::Mat3::rotX(-tp).mul(light.dir);
        }
    } else {
        light.dir = {-0.3, 0.85, -0.45};
    }
    // Body, then the rotors turned to this frame's angles (kept in one model, so the depth sorts them together).
    // The buffer lives between frames: the hull is copied in once, and the rotor polygons are rewritten in place
    // (no allocation), and not at all while the angles have not moved (the wreck, a paused game).
    static thread_local m3::Model scene;
    static thread_local const m3::Model* sceneBase = nullptr;
    static thread_local double sceneRotor = -1e9, sceneTail = -1e9;
    const m3::Model& base = wreck ? hm.wreck : hm.body;
    const double rotorA = wreck ? 0.4 : heli_.rotor, tailA = wreck ? 0.3 : heli_.tailRotor;
    const size_t nb = base.polys.size(), nr = hm.rotor.polys.size(), nt = hm.tail.polys.size();
    if (sceneBase != &base || scene.polys.size() != nb + nr + nt) {
        scene.polys = base.polys;
        scene.polys.resize(nb + nr + nt);
        sceneBase = &base;
        sceneRotor = sceneTail = -1e9;
    }
    auto setPart = [&](const m3::Model& part, size_t at, const m3::Mat3& r, m3::V3 t) {
        for (const m3::Poly3& p : part.polys) {
            m3::Poly3& q = scene.polys[at++];
            q = p;
            for (int c = 0; c < q.n; c++) {
                q.p[c] = r.mul(p.p[c]) + t;
                q.vn[c] = r.mul(p.vn[c]);
            }
            q.normal = r.mul(p.normal);
            if (wreck) {
                q.color = RGBA(20, 19, 18);
            }
        }
    };
    if (rotorA != sceneRotor) {
        setPart(hm.rotor, nb, m3::Mat3::rotY(rotorA), {0, hm.rotorZ * s, hm.rotorX * s});
        sceneRotor = rotorA;
    }
    if (tailA != sceneTail) {
        setPart(hm.tail, nb + nr, m3::Mat3::rotX(tailA), {-hm.tailY * s, hm.tailZ * s, hm.tailX * s});
        sceneTail = tailA;
    }
    static thread_local m3::RasterOut out;
    if (m3::rasterize(scene, xf, cam, light, WIDTH, HEIGHT, depthFor(false), 1.0, out, m3::RasterClip{})) {
        const double dz = heli_.z + 1.5 * s - eyeZ;
        m3::fogPixels(out.rgba, envLook.fogAmount(std::sqrt(dx * dx + dy * dy + dz * dz)), envLook.fog.r, envLook.fog.g,
                      envLook.fog.b);
        g.drawPixelsRegion(out.rgba.data(), out.x0, out.y0, out.w, out.h, WIDTH, HEIGHT, leanRoll() != 0);
    }
}

// The fast ropes hanging from both doors while it unloads, and the soldiers sliding down them.
void Game::drawRopes(Canvas& g) const {
    if (curLevel != 0 || heli_.phase != Phase::Hover || heli_.landed()) {
        return;
    }
    if (!gpuWorldFrame && !outdoor(zoneAt(player.x, player.y))) {
        return;
    }
    const HeliModel& hm = heliModel(assetsDir);
    const double s = bal::HELI_SCALE;
    const Vec2 e = eye();
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double rx = -sa, ry = ca;
    const double eyeZ = eyeFrac() * WALL_WORLD_HEIGHT;
    const double tp = tiltCam ? player.pitch : 0.0, tc = std::cos(-tp), ts = std::sin(-tp);
    const float* depth = depthFor(false);
    auto project = [&](double wx, double wy, double wz, double& sx, double& sy, double& z) {
        const double dx = wx - e.x, dy = wy - e.y;
        double X = dx * rx + dy * ry, Y = wz - eyeZ, Z = dx * ca + dy * sa;
        if (tiltCam) {
            const double y2 = Y * tc + Z * ts, z2 = Z * tc - Y * ts;
            Y = y2;
            Z = z2;
        }
        if (Z < 4) {
            return false;
        }
        sx = WIDTH / 2.0 + focal() * X / Z;
        sy = (tiltCam ? HEIGHT / 2.0 : cameraHorizon()) - focal() * Y / Z;
        z = Z;
        return true;
    };
    // A rope in short pieces, each drawn only where nothing nearer stands in front of it.
    auto rope = [&](Vec2 top, double topZ, Vec2 bottom) {
        const int n = 12;
        double px = 0, py = 0, pz = 0;
        bool have = false;
        g.setStroke(2.0);
        g.setColor(RGBA(40, 34, 26, 230));
        for (int i = 0; i <= n; i++) {
            const double k = i / static_cast<double>(n);
            const double sway = std::sin(timeNow * 2.3 + k * 3.0) * 6.0 * k;
            double sx, sy, z;
            if (!project(top.x + (bottom.x - top.x) * k + sway, top.y + (bottom.y - top.y) * k, topZ * (1 - k), sx, sy, z)) {
                have = false;
                continue;
            }
            if (have) {
                const int mx = static_cast<int>((sx + px) / 2), my = static_cast<int>((sy + py) / 2);
                const bool hidden = depth != nullptr && mx >= 0 && my >= 0 && mx < WIDTH && my < HEIGHT
                        && depth[static_cast<size_t>(my) * WIDTH + mx] < (z + pz) / 2;
                if (!hidden) {
                    g.drawLine(px, py, sx, sy);
                }
            }
            px = sx;
            py = sy;
            pz = z;
            have = true;
        }
        g.setStroke(1);
    };
    for (int side : {1, -1}) {
        const Vec2 top = heliLocal(hm.ropeX, side * hm.ropeY);
        rope(top, heli_.z + hm.ropeZ * s, top);
    }
    static const SoldierLook kLook{RGBA(66, 84, 60), RGBA(42, 56, 40), RGBA(56, 66, 50), RGBA(72, 78, 56),
                                   RGBA(70, 78, 58), RGBA(30, 33, 28), RGBA(214, 170, 134)};
    for (const Heli::Roper& r : heli_.ropers) {
        Vec2 at;
        double feetZ = 0;
        roperPlace(r, at, feetZ);
        const double wx = at.x, wy = at.y;
        SoldierPose pose;
        pose.height = 100;
        pose.handsUp = true;   // both hands up on the rope
        pose.armed = false;
        pose.brightness = static_cast<int>(230 * (0.42 + 0.58 * std::min(1.0, ambientNow())));
        pose.idle = timeNow;
        SoldierLook look = kLook;
        look.hostile = true;
        drawSoldier3D(g, pose, look, wx, wy, eyeZ - feetZ, heli_.heading + r.side * kPi / 2, 0, 1, false);
    }
}
