#include <algorithm>
#include <cmath>

#include "core/Doppler.h"
#include "core/WaitRing.h"
#include "game/Game.h"

using namespace cfg;

// Traffic: a few cars drive the roads of the maps that have them (COMPOUND and TOWN). Each keeps to the
// right-hand lane of one straight road, turns round at its end or in front of a road block, brakes behind
// another car, and throws anyone it runs into sideways, out of the road.

namespace {

double laneOffset(const Road& r) { return std::max(40.0, r.half * 0.45); }

void roadAxis(const Road& r, double& ux, double& uy, double& len) {
    const double dx = r.b.x - r.a.x, dy = r.b.y - r.a.y;
    len = std::max(1.0, std::hypot(dx, dy));
    ux = dx / len;
    uy = dy / len;
}

} // namespace

void Game::carPose(Car& c) const {
    const Road& r = roads[static_cast<size_t>(c.road)];
    double ux, uy, len;
    roadAxis(r, ux, uy, len);
    const double lane = laneOffset(r);
    const double fx = ux * c.dir, fy = uy * c.dir;   // forward
    const double sx = -fy, sy = fx;                  // toward this car's lane
    const double cx = r.a.x + ux * c.along, cy = r.a.y + uy * c.along;
    if (c.turn < 0) {
        c.x = cx + sx * lane;
        c.y = cy + sy * lane;
        c.heading = std::atan2(fy, fx);
        return;
    }
    // Half a circle round the point on the centre line, from this lane into the other.
    const double phi = kPi * c.turn;
    c.x = cx + lane * (std::cos(phi) * sx + std::sin(phi) * fx);
    c.y = cy + lane * (std::cos(phi) * sy + std::sin(phi) * fy);
    c.heading = std::atan2(-std::sin(phi) * sy + std::cos(phi) * fy, -std::sin(phi) * sx + std::cos(phi) * fx);
}

// Something solid in the lane ahead (a road block, a parked car, a wall).
bool Game::carPathBlocked(const Car& c) const {
    const double hx = std::cos(c.heading), hy = std::sin(c.heading);
    for (double d = 120; d <= 270; d += 30) {
        for (double side : {-30.0, 0.0, 30.0}) {
            const double px = c.x + hx * d - hy * side, py = c.y + hy * d + hx * side;
            if (wallAt(px, py) >= 0) {
                return true;
            }
        }
    }
    return false;
}

void Game::spawnCars() {
    cars.clear();
    if (!options.traffic || levelKind != 0 || roads.empty()) {
        return;
    }
    Rng cr(static_cast<uint64_t>(mapW) * 7919u + walls.size() * 131u + options.seed);
    const int want = std::max(2, static_cast<int>(roads.size()) / 2);
    for (int attempt = 0; attempt < want * 30 && static_cast<int>(cars.size()) < want; attempt++) {
        Car c;
        c.road = cr.nextInt(static_cast<int>(roads.size()));
        double ux, uy, len;
        roadAxis(roads[static_cast<size_t>(c.road)], ux, uy, len);
        if (len < 900) {
            continue;
        }
        c.along = 400 + cr.nextDouble() * (len - 800);
        c.dir = cr.nextBoolean() ? 1 : -1;
        c.paint = static_cast<uint8_t>(cr.nextInt(5));
        carPose(c);
        bool ok = std::hypot(c.x - player.x, c.y - player.y) > 700 && !carPathBlocked(c);
        for (double d = -bal::CAR_LEN / 2; d <= bal::CAR_LEN / 2 && ok; d += 22) {
            ok = wallAt(c.x + std::cos(c.heading) * d, c.y + std::sin(c.heading) * d) < 0;
        }
        for (const Car& o : cars) {
            ok = ok && std::hypot(o.x - c.x, o.y - c.y) > 500;
        }
        if (ok) {
            c.speed = bal::CAR_SPEED * 0.6;
            cars.push_back(c);
        }
    }
}

// Anyone in the car's way: a moving car hurts and throws them clear of the road; a standing one just
// pushes them out of its body.
void Game::carHits(Car& c) {
    const Road& r = roads[static_cast<size_t>(c.road)];
    double ux, uy, len;
    roadAxis(r, ux, uy, len);
    const double hx = std::cos(c.heading), hy = std::sin(c.heading);
    const double moving = c.speed / bal::CAR_SPEED;
    auto overlap = [&](double px, double py, double rad, double& lx, double& ly) {
        lx = (px - c.x) * hx + (py - c.y) * hy;
        ly = -(px - c.x) * hy + (py - c.y) * hx;
        return std::fabs(lx) < bal::CAR_LEN / 2 + rad && std::fabs(ly) < bal::CAR_WID / 2 + rad;
    };
    // Out of the road: across it, to whichever side the body is already on.
    auto throwClear = [&](double px, double py, double ly, double& vx, double& vy) {
        const double nx = -uy, ny = ux;
        double off = (px - r.a.x) * nx + (py - r.a.y) * ny;
        double sgn = off >= 0 ? 1.0 : -1.0;
        if (std::fabs(off) < 8) {
            sgn = ((-hy) * nx + hx * ny) * ly >= 0 ? 1.0 : -1.0;   // dead centre: away from the car
        }
        const double need = std::max(70.0, r.half + 55 - std::fabs(off));
        const double v = need * bal::CAR_KNOCK_DECAY;
        vx = nx * sgn * v + hx * c.speed * 0.25;
        vy = ny * sgn * v + hy * c.speed * 0.25;
    };
    double lx, ly;
    if (!offFloorSim && player.health > 0 && player.jumpH < 0.5 && overlap(player.x, player.y, 16, lx, ly)) {
        if (moving > 0.15 && player.carHitT <= 0) {
            throwClear(player.x, player.y, ly, player.knockVX, player.knockVY);
            player.carHitT = 1.0;
            c.speed *= 0.3;   // the driver stands on the brakes
            const double m = std::min(1.0, moving);
            player.health = std::max(0.0, player.health - bal::CAR_HIT_DAMAGE * m * m);
            playerHurt(bal::CAR_HIT_DAMAGE * m * m, c.heading + kPi, true);
            addTrauma(0.5);
            playAt(sfx.doorKick, player.x, player.y, 0.9, 1500, 0.8);
            if (player.health <= 0) {
                deathCause = "HIT BY A CAR";
            }
        } else if (moving <= 0.15 || player.carHitT > 0) {
            const double push = (bal::CAR_WID / 2 + 17 - std::fabs(ly)) * (ly >= 0 ? 1 : -1);
            const double nx = player.x - hy * push, ny = player.y + hx * push;
            if (isFree(nx, ny, 22)) {
                player.x = nx;
                player.y = ny;
            }
        }
    }
    for (Enemy& e : enemies) {
        if (e.dead || !overlap(e.x, e.y, e.radius, lx, ly)) {
            continue;
        }
        if (moving > 0.15 && e.carHitT <= 0) {
            throwClear(e.x, e.y, ly, e.knockVX, e.knockVY);
            e.carHitT = 1.0;
            c.speed *= 0.3;
            // Knocked flat: a slow bump winds him, a fast car can kill him (nobody's kill: nothing is paid).
            const double m = std::min(1.0, moving);
            e.health -= bal::CAR_HIT_DAMAGE * m * m;
            e.flash = 0.12;
            e.stun = std::max(e.stun, 1.4);
            playAt(sfx.doorKick, e.x, e.y, 0.9, 1500, 0.8);
            if (e.health <= 0) {
                killEnemy(e, false, true);
            }
        } else if (moving <= 0.15 || e.carHitT > 0) {
            // A standing or burnt-out car is solid for a soldier too: out of its body the way he is (#770). Only the
            // player used to be pushed out; a guard on the road ended up standing inside a parked car or a wreck.
            const double push = (bal::CAR_WID / 2 + e.radius + 1 - std::fabs(ly)) * (ly >= 0 ? 1 : -1);
            const double nx = e.x - hy * push, ny = e.y + hx * push;
            if (walkerFree(nx, ny, e.radius)) {
                e.x = nx;
                e.y = ny;
            }
        }
    }
}

// A round or blast on a driving car. At zero hit points it blows up: a blast that hurts whoever is near, and the
// shell stays where it stands, dark and smoking, as cover.
void Game::damageCar(size_t i, double damage, double x, double y) {
    Car& c = cars[i];
    if (c.wrecked) {
        return;
    }
    c.hp -= damage;
    for (int k = 0; k < 4; k++) {
        const double a = rand.nextDouble() * kPi * 2;
        Particle p(x, y, std::cos(a) * 90, std::sin(a) * 90, 0.2 + rand.nextDouble() * 0.2, RGBA(255, 210, 120), 2);
        p.vz = 0.3 + rand.nextDouble();
        p.height01 = 0.2;
        particles.push_back(p);
    }
    if (c.hp > 0) {
        return;
    }
    c.hp = 0;
    c.wrecked = true;
    c.speed = 0;
    c.turn = c.turn >= 0 ? c.turn : -1;
    addBlastEffect(c.x, c.y, 1.0);
    smokes.back().burning = true;   // the shell keeps smoking
    explosionSound(c.x, c.y);
    emitSound(c.x, c.y, bal::NOISE_EXPLOSION - 4, sound::Category::Explosion, -1, 1.0);
    for (int k = 0; k < 36; k++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 100 + rand.nextDouble() * 380;
        Particle p(c.x, c.y, std::cos(a) * sp, std::sin(a) * sp, 0.3 + rand.nextDouble() * 0.6,
                   k < 14 ? RGBA(255, 170 + rand.nextInt(60), 70) : RGBA(60, 58, 56, 210), 3 + rand.nextInt(5));
        p.vz = 0.4 + rand.nextDouble() * 1.5;
        p.height01 = 0.2;
        particles.push_back(p);
    }
    blast(c.x, c.y, bal::CAR_BLAST_RADIUS, bal::CAR_BLAST_DAMAGE, "BLOWN UP BY A CAR");
}

// The same for a parked car (a prop in the wall list): the wall stays, flagged by wallHp < 0.
void Game::wreckParkedCar(int wallIdx) {
    const size_t i = static_cast<size_t>(wallIdx);
    const IRect r = walls[i];
    const double cx = r.x + r.width / 2.0, cy = r.y + r.height / 2.0;
    wallHp[i] = -1;
    addBlastEffect(cx, cy, 1.0);
    smokes.back().burning = true;   // the shell keeps smoking
    explosionSound(cx, cy);
    emitSound(cx, cy, bal::NOISE_EXPLOSION - 4, sound::Category::Explosion, -1, 1.0);
    for (int k = 0; k < 36; k++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 100 + rand.nextDouble() * 380;
        Particle p(cx, cy, std::cos(a) * sp, std::sin(a) * sp, 0.3 + rand.nextDouble() * 0.6,
                   k < 14 ? RGBA(255, 170 + rand.nextInt(60), 70) : RGBA(60, 58, 56, 210), 3 + rand.nextInt(5));
        p.vz = 0.4 + rand.nextDouble() * 1.5;
        p.height01 = 0.2;
        particles.push_back(p);
    }
    blast(cx, cy, bal::CAR_BLAST_RADIUS, bal::CAR_BLAST_DAMAGE, "BLOWN UP BY A CAR");
}

void Game::shatterCarGlass(double x, double y) {
    for (int i = 0; i < 18; i++) {
        const double a = rand.nextDouble() * kPi * 2;
        const double sp = 40 + rand.nextDouble() * 170;
        Particle p(x, y, std::cos(a) * sp, std::sin(a) * sp, 0.5 + rand.nextDouble() * 0.5,
                   RGBA(185 + rand.nextInt(50), 220 + rand.nextInt(30), 240, 215), 2 + rand.nextInt(3));
        p.vz = -0.2 + rand.nextDouble() * 1.2;
        p.height01 = 0.2 + rand.nextDouble() * 0.15;
        particles.push_back(p);
    }
    emitSound(x, y, 90, sound::Category::Impact, -1, 0.8);
    if (std::hypot(x - player.x, y - player.y) < 1800) {
        glassSound(x, y);
    }
}

// Did this frame's flight of a player round meet a driving car (a low target: the body is about a third of
// the wall height)? The round is spent on it.
int Game::firstCarHit(const Bullet& bullet, const BulletPath& path, double& hitX, double& hitY, double& along,
                      double hStart) const {
    const double h1 = bullet.height01, h0 = hStart < -50 ? h1 : hStart;
    if (std::min(h0, h1) > 0.38 || std::max(h0, h1) < 0.0) {
        return -1;
    }
    double total = 0;
    for (const BulletLeg& leg : path.legs) {
        total += std::hypot(leg.x1 - leg.x0, leg.y1 - leg.y0);
    }
    double done = 0;
    for (const BulletLeg& leg : path.legs) {
        const double legLen = std::hypot(leg.x1 - leg.x0, leg.y1 - leg.y0);
        int best = -1;
        double bestT = 2;
        for (size_t i = 0; i < cars.size(); i++) {
            const Car& c = cars[i];
            const double hx = std::cos(c.heading), hy = std::sin(c.heading);
            auto local = [&](double px, double py, double& lx, double& ly) {
                lx = (px - c.x) * hx + (py - c.y) * hy;
                ly = -(px - c.x) * hy + (py - c.y) * hx;
            };
            double ax, ay, bx, by;
            local(leg.x0, leg.y0, ax, ay);
            local(leg.x1, leg.y1, bx, by);
            // Slab test of the segment against the car's box.
            double t0 = 0, t1 = 1;
            const double lo[2] = {-bal::CAR_LEN / 2, -bal::CAR_WID / 2}, hi[2] = {bal::CAR_LEN / 2, bal::CAR_WID / 2};
            const double a[2] = {ax, ay}, d[2] = {bx - ax, by - ay};
            bool ok = true;
            for (int k = 0; k < 2 && ok; k++) {
                if (std::fabs(d[k]) < 1e-9) {
                    ok = a[k] >= lo[k] && a[k] <= hi[k];
                } else {
                    double ta = (lo[k] - a[k]) / d[k], tb = (hi[k] - a[k]) / d[k];
                    if (ta > tb) {
                        std::swap(ta, tb);
                    }
                    t0 = std::max(t0, ta);
                    t1 = std::min(t1, tb);
                    ok = t0 <= t1;
                }
            }
            const double hAt = h0 + (h1 - h0) * ((done + legLen * t0) / std::max(1e-9, total));   // its height there
            if (ok && t0 < bestT && hAt <= 0.38 && hAt >= 0.0) {
                bestT = t0;
                best = static_cast<int>(i);
            }
        }
        if (best >= 0) {
            hitX = leg.x0 + (leg.x1 - leg.x0) * bestT;
            hitY = leg.y0 + (leg.y1 - leg.y0) * bestT;
            along = done + legLen * bestT;
            return best;
        }
        done += legLen;
    }
    return -1;
}

bool Game::clipPathAtCar(const Bullet& bullet, BulletPath& path, double hStart) const {
    double hitX = 0, hitY = 0, along = 0;
    if (path.legs.empty() || firstCarHit(bullet, path, hitX, hitY, along, hStart) < 0) {
        return false;
    }
    const double x0 = path.legs[0].x0, y0 = path.legs[0].y0;
    const double ca = std::cos(bullet.angle), sa = std::sin(bullet.angle);
    auto beyond = [&](double x, double y) { return (x - x0) * ca + (y - y0) * sa > along + 0.5; };
    std::vector<BulletLeg> legs;
    double done = 0;
    for (const BulletLeg& leg : path.legs) {
        const double len = std::hypot(leg.x1 - leg.x0, leg.y1 - leg.y0);
        if (done + len <= along) {
            legs.push_back(leg);
        } else {
            if (along > done) {
                legs.push_back({leg.x0, leg.y0, hitX, hitY});
            }
            break;
        }
        done += len;
    }
    if (legs.empty()) {
        legs.push_back({x0, y0, hitX, hitY});
    }
    path.legs = std::move(legs);
    path.holes.erase(std::remove_if(path.holes.begin(), path.holes.end(), [&](const BulletPath::Hole& h) { return beyond(h.x, h.y); }), path.holes.end());
    path.glass.erase(std::remove_if(path.glass.begin(), path.glass.end(), [&](const BulletPath::Glass& g) { return beyond(g.x, g.y); }), path.glass.end());
    path.struck.erase(std::remove_if(path.struck.begin(), path.struck.end(), [&](const BulletPath::Struck& st) { return beyond(st.x, st.y); }), path.struck.end());
    path.doorHits.erase(std::remove_if(path.doorHits.begin(), path.doorHits.end(), [&](const BulletPath::DoorHit& d) { return beyond(d.x, d.y); }), path.doorHits.end());
    path.lamps.clear();   // (a lamp head is up over a car's roof line anyway)
    path.stopped = false;
    return true;
}

bool Game::bulletHitsCar(const Bullet& bullet, const BulletPath& path, double hStart) {
    double hitX = 0, hitY = 0, along = 0;
    const int hit = firstCarHit(bullet, path, hitX, hitY, along, hStart);
    if (hit < 0) {
        return false;
    }
    const size_t i = static_cast<size_t>(hit);
    Impact spark(hitX, hitY);
    spark.height01 = bullet.height01;
    impacts.push_back(spark);
    impactSound(hitX, hitY, ImpactMat::Metal);
    emitSound(hitX, hitY, 70, sound::Category::Impact, -1, 0.3);
    if (!cars[i].glassOut && !cars[i].wrecked && bullet.height01 >= 0.19) {
        cars[i].glassOut = true;   // a round through the cabin: the windows go
        shatterCarGlass(hitX, hitY);
    }
    damageCar(i, bullet.damage, hitX, hitY);
    return true;
}

void Game::updateCars(double dt) {
    for (size_t i = 0; i < cars.size(); i++) {
        Car& c = cars[i];
        if (c.wrecked) {
            carPose(c);
            carHits(c);
            if (rand.nextDouble() < dt * 5) {   // smoke
                Particle p(c.x, c.y, (rand.nextDouble() - 0.5) * 30, (rand.nextDouble() - 0.5) * 30, 0.9 + rand.nextDouble() * 0.7,
                           RGBA(50, 48, 46, 170), 5 + rand.nextInt(4));
                p.vz = 0.5 + rand.nextDouble() * 0.6;
                p.height01 = 0.3;
                particles.push_back(p);
            }
            continue;
        }
        const Road& r = roads[static_cast<size_t>(c.road)];
        double ux, uy, len;
        roadAxis(r, ux, uy, len);
        const double lane = laneOffset(r);
        if (c.turn >= 0) {
            c.speed = bal::CAR_TURN_SPEED;
            c.turn += dt * bal::CAR_TURN_SPEED / (kPi * lane);
            if (c.turn >= 1) {
                c.turn = -1;
                c.dir = -c.dir;
            }
        } else {
            const double left = c.dir > 0 ? len - c.along : c.along;
            double target = bal::CAR_SPEED;
            bool wreckAhead = false;
            // Waiting in a ring at the crossings (A for B for C for A, #32): the lowest-numbered car of it goes.
            const bool ringFirst = waitring::firstInRing(i, cars.size(), [&](size_t k) { return cars[k].waitFor; });
            c.waitFor = -1;
            // In the lane ahead within stopping distance (after a moment to react): the driver brakes for it.
            const double hx = std::cos(c.heading), hy = std::sin(c.heading);
            const double reach = 60 + c.speed * bal::CAR_REACT + c.speed * c.speed / (2 * bal::CAR_BRAKE);
            auto ahead = [&](double px, double py, double extraLen, double halfW) {
                const double lx = (px - c.x) * hx + (py - c.y) * hy, ly = -(px - c.x) * hy + (py - c.y) * hx;
                return lx > bal::CAR_LEN / 2 - 10 && lx < bal::CAR_LEN / 2 + reach + extraLen && std::fabs(ly) < halfW;
            };
            bool person = !offFloorSim && player.health > 0 && player.jumpH < 0.5 && ahead(player.x, player.y, 0, bal::CAR_WID / 2 + 26);
            for (const Enemy& e : enemies) {
                person = person || (!e.dead && ahead(e.x, e.y, 0, bal::CAR_WID / 2 + e.radius + 10));
            }
            if (person) {
                target = 0;
            }
            // Someone standing in the road for good (a guard on his post, you): after a while the driver turns round.
            c.blockedT = person && c.speed < 5 ? c.blockedT + dt : 0.0;
            // A car of another road in the crossing ahead: give way to it (the first one in goes; two at once, the
            // one listed first goes).
            for (size_t j = 0; j < cars.size(); j++) {
                const Car& o = cars[j];
                if (j == i || o.road == c.road || !ahead(o.x, o.y, bal::CAR_LEN / 2, bal::CAR_WID / 2 + bal::CAR_LEN / 2)) {
                    continue;
                }
                if (o.wrecked) {
                    wreckAhead = true;
                    continue;
                }
                if ((o.waitFor == static_cast<int>(i) && i < j) || ringFirst) {
                    continue;   // it is already waiting for me (or a ring of us is, and I go first)
                }
                target = 0;
                c.waitFor = static_cast<int>(j);
            }
            // Another car ahead in this lane: hang back.
            for (size_t j = 0; j < cars.size(); j++) {
                const Car& o = cars[j];
                if (j == i || o.road != c.road) {
                    continue;
                }
                const double ahead = (o.along - c.along) * c.dir;
                if (ahead > 0 && ahead < 330 && (o.dir == c.dir || o.turn >= 0)) {
                    target = 0;
                    wreckAhead = wreckAhead || o.wrecked;   // no waiting behind a burnt-out car: turn round
                }
            }
            if (left < lane + 160 || wreckAhead || (target > 0 && carPathBlocked(c)) || c.blockedT > bal::CAR_GIVE_UP) {
                c.blockedT = 0;
                c.turn = 0;   // the end of the road, or a block across it: turn round
            } else {
                c.speed += std::clamp(target - c.speed, -bal::CAR_BRAKE * dt, 260 * dt);
                c.along += c.dir * c.speed * dt;
            }
        }
        carPose(c);
        carHits(c);
        // The engine: a short run of it replayed under the car, louder and higher as it goes faster.
        c.engineT -= dt;
        if (c.engineT <= 0) {
            // The 1.4 s run fades in and out over 120 ms at each end (equal power): the next copy starts as this
            // one fades out, so the loop has no click and no swell (#32). A little jitter keeps cars out of step.
            const double jitter = rand.nextDouble() * 0.01;
            const double k = std::min(1.0, c.speed / bal::CAR_SPEED);
            // Doppler: higher on the way in, lower on the way out. Close and fast, replay sooner (the fade lets
            // copies overlap) so the pitch is heard as a slide rather than one step.
            const double hx = std::cos(c.heading), hy = std::sin(c.heading);
            const double shift = doppler::factor(c.x, c.y, hx * c.speed, hy * c.speed, player.x, player.y);
            const bool nearFast = std::hypot(c.x - player.x, c.y - player.y) < 900 && c.speed > bal::CAR_SPEED * 0.5;
            c.engineT = (nearFast ? 0.64 : 1.28) + jitter;
            playAt(sfx.carEngine, c.x, c.y, 0.25 + 0.45 * k, 1600, (0.8 + 0.45 * k) * shift);
        }
    }
    // Bodies thrown by a car slide to a stop, and walls stop them.
    const double decay = std::exp(-bal::CAR_KNOCK_DECAY * dt);
    auto slide = [&](double& x, double& y, double& vx, double& vy, double margin, bool soldier) {
        if (vx == 0 && vy == 0) {
            return;
        }
        // (A soldier is thrown over a hill's rings, as he walks over them.)
        auto free = [&](double px, double py) { return soldier ? walkerFree(px, py, margin) : isFree(px, py, margin); };
        if (free(x + vx * dt, y)) {
            x += vx * dt;
        } else {
            vx = 0;
        }
        if (free(x, y + vy * dt)) {
            y += vy * dt;
        } else {
            vy = 0;
        }
        vx *= decay;
        vy *= decay;
        if (std::hypot(vx, vy) < 6) {
            vx = vy = 0;
        }
    };
    if (!offFloorSim) {
        slide(player.x, player.y, player.knockVX, player.knockVY, 22, false);
        player.carHitT = std::max(0.0, player.carHitT - dt);
    }
    for (Enemy& e : enemies) {
        e.carHitT = std::max(0.0, e.carHitT - dt);
        if (!e.dead) {
            slide(e.x, e.y, e.knockVX, e.knockVY, e.radius, true);
        }
    }
}

void Game::standByTraffic() {
    if (cars.empty()) {
        return;
    }
    const Car& c = cars[0];
    const Road& r = roads[static_cast<size_t>(c.road)];
    const double hx = std::cos(c.heading), hy = std::sin(c.heading);
    // On the far edge of the road, a little way ahead of the car, looking back at it.
    for (double ahead : {650.0, 500.0, 800.0, 400.0}) {
        for (double side : {-1.0, 1.0}) {
            const double off = (laneOffset(r) + r.half * 0.9) * side;
            const double px = c.x + hx * ahead - hy * off, py = c.y + hy * ahead + hx * off;
            if (isFree(px, py, 22)) {
                player.x = px;
                player.y = py;
                player.angle = std::atan2(c.y - py, c.x - px);
                return;
            }
        }
    }
}

void Game::standByFieldTruck() {
    for (size_t i = 0; i < walls.size(); ++i) {
        if (wallMat[i] != WallMat::Car || !(wallTint[i] & kTintTruck)) continue;
        const IRect& r = walls[i];
        const double cx = r.x + r.width * 0.5, cy = r.y + r.height * 0.5;
        const bool alongX = r.width > r.height;
        int best = -1;
        double bestX = player.x, bestY = player.y;
        for (double d : {520.0, 650.0, 430.0, 780.0}) {
            for (int j = 0; j < 16; ++j) {
                const double a = j * 3.141592653589793 / 8.0;
                const double px = cx + std::cos(a) * d, py = cy + std::sin(a) * d;
                if (!isFree(px, py, 22)) continue;
                int visible = 0;
                for (double edge : {-170.0, 0.0, 170.0}) {
                    const double tx = cx + (alongX ? edge : 0.0);
                    const double ty = cy + (alongX ? 0.0 : edge);
                    bool blocked = false;
                    for (int step = 1; step <= 12 && !blocked; ++step) {
                        const double t = step / 13.0;
                        const double sx = px + (tx - px) * t, sy = py + (ty - py) * t;
                        for (size_t w = 0; w < walls.size(); ++w) {
                            if (w != i && wallHeight[w] > 0.12f && walls[w].contains(sx, sy)) {
                                blocked = true;
                                break;
                            }
                        }
                    }
                    visible += !blocked;
                }
                const double side = alongX ? std::abs(py - cy) : std::abs(px - cx);
                const double end = alongX ? std::abs(px - cx) : std::abs(py - cy);
                const int score = visible * 100 - static_cast<int>(d / 20.0) +
                                  static_cast<int>((side + end * 0.4) / 5.0);
                if (score > best) {
                    best = score;
                    bestX = px;
                    bestY = py;
                }
            }
        }
        if (best >= 0) {
            player.x = bestX;
            player.y = bestY;
            player.angle = std::atan2(cy - bestY, cx - bestX);
        }
        return;
    }
}
