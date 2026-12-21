#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

namespace {

double gaitSpeed(int gait) {
    switch (gait) {
        case 1: return bal::SPEED_SNEAK;
        case 2: return bal::SPEED_CAUTIOUS;
        case 3: return bal::SPEED_PATROL;
        case 4: return bal::SPEED_RUN;
        default: return 0;
    }
}

} // namespace

void Game::buildNav() {
    std::vector<IRect> doorRects;
    doorRects.reserve(doors.size());
    for (const Door& d : doors) {
        doorRects.push_back(d.rect());
    }
    nav.build(mapW, mapH, [this](const IRect& r) {
        bool flight = false;
        for (const Stair& st : stairs) {
            flight = flight || st.rect.intersects(r);
        }
        return flight || wallsIntersect(r, 0.0f, true);   // hills are walked over
    }, doorRects);
}

// What a soldier pays, in path length, to go through a nav cell of a barricaded door (#508): the time hacking through
// what is left of the planks, as the distance he would walk in that time. A route round it that is shorter wins; with
// no way round he still goes through.
double Game::barricadeCost(int cx, int cy) const {
    const int d = nav.doorAt(cx, cy);
    if (d < 0 || d >= static_cast<int>(doors.size())) {
        return 0;
    }
    const Door& door = doors[static_cast<size_t>(d)];
    if (door.closed() && (door.sealed || door.manual)) {
        return 1e6;   // a shut stage gate: soldiers never open one (#761), so any other way round wins
    }
    if (!door.barricaded || door.broken || !door.closed()) {
        return 0;
    }
    const double hack = std::max(0.0, static_cast<double>(door.hitPoints() - door.damage)) / bal::BARRICADE_ENEMY_DPS;
    return hack * bal::SPEED_PATROL;
}

Enemy* Game::enemyById(int id) {
    for (Enemy& e : enemies) {
        if (e.id == id && !e.dead) {
            return &e;
        }
    }
    return nullptr;
}

// ============================================================
// GOALS AND PATH FOLLOWING
// ============================================================

void Game::setGoal(Enemy& enemy, Vec2 goal, int gait) {
    enemy.gait = gait;
    if (enemy.hasGoal && dist(enemy.goal, goal) < 30) {
        return;
    }
    enemy.goal = goal;
    enemy.hasGoal = true;
    enemy.needPath = true;
    enemy.needLong = false;   // a new goal: the quick search first
    enemy.longWait = 0;
    enemy.stuckT = 0;
}

void Game::clearGoal(Enemy& enemy) {
    enemy.hasGoal = false;
    enemy.needPath = false;
    enemy.path.clear();
    enemy.pathIdx = 0;
}

bool Game::arrived(const Enemy& enemy, double tolerance) const {
    return !enemy.hasGoal || dist({enemy.x, enemy.y}, enemy.goal) < tolerance;
}

void Game::moveEnemy(Enemy& enemy, double dt) {
    const double margin = enemy.radius + 2;
    double dirX = 0;
    double dirY = 0;
    bool wantMove = false;

    if (enemy.stun > 0) {
        enemy.stun -= dt;
    } else if (enemy.hasGoal) {
        if (enemy.needPath || enemy.path.empty()) {
            // A deferred long search must not consume a quick-search slot.
            // Otherwise early waiters can exhaust the budget before the oldest one.
            if (enemy.needLong && (pathBudget <= 0 || longPathBudget <= 0 || enemy.longWait < longGate_)) {
                enemy.longWait += std::max(dt, 1e-3);

            } else if (pathBudget > 0) {
                pathBudget--;
                enemy.needPath = false;
                enemy.repathT = bal::REPATH_INTERVAL;
                bool ok = false;
                // A quick search first; a long route gets the one long search of the frame (or waits for the next).
                bool waitLong = false;
                for (int pass = enemy.needLong ? 1 : 0; pass < 2; pass++) {
                    const int expand = pass == 0 ? bal::PATH_EXPAND_QUICK : bal::MAX_PATH_EXPAND;
                    if (pass == 1) {
                        if (ok) {
                            break;
                        }
                        if (longPathBudget <= 0 || enemy.longWait < longGate_) {
                            waitLong = true;   // (spent, or kept for a soldier who has waited longer)
                            break;
                        }
                        longPathBudget--;
                        enemy.longWait = 0;
                    }
                    // (#857) Only a threat he knows of: where he last saw you, else where he heard you, else none.
                    if ((enemy.tactic == Tactic::Flank || enemy.tactic == Tactic::Ambush) && (enemy.hasLkp || enemy.hasHeard)) {
                        // Keep out of the player's sight on the way: cells the
                        // last known position can see cost extra.
                        const Vec2 threat = enemy.hasLkp ? enemy.lkp : enemy.heardPos;
                        std::vector<int8_t> memo(static_cast<size_t>(nav.cells()), -1);
                        ok = nav.findPath({enemy.x, enemy.y}, enemy.goal, enemy.path,
                                          [&](int cx, int cy) -> double {
                                              int8_t& m = memo[static_cast<size_t>(nav.index(cx, cy))];
                                              if (m < 0) {
                                                  Vec2 c = nav.center(cx, cy);
                                                  m = dist(c, threat) < 1100 && los(c.x, c.y, threat.x, threat.y) ? 1 : 0;
                                              }
                                              return (m ? 240.0 : 0.0) + barricadeCost(cx, cy);
                                          },
                                          expand);
                    } else {
                        ok = nav.findPath({enemy.x, enemy.y}, enemy.goal, enemy.path,
                                          [this](int cx, int cy) { return barricadeCost(cx, cy); }, expand);
                    }
                }
                enemy.pathIdx = 0;
                enemy.needLong = waitLong;
                if (waitLong) {
                    enemy.needPath = true;   // try again next frame, with the long search (the quick one failed)
                    enemy.longWait += std::max(dt, 1e-3);
                } else if (!ok) {
                    clearGoal(enemy);
                    enemy.thinkT = 0;
                }
            }
        }

        if (enemy.hasGoal && !enemy.path.empty() && enemy.pathIdx >= enemy.path.size()) {
            clearGoal(enemy);   // a route already walked to its end (#525): never index past it
        }
        if (enemy.hasGoal && !enemy.path.empty()) {
            // String-pull: skip the next node when we can walk straight past it.
            while (enemy.pathIdx + 1 < enemy.path.size()) {
                const Vec2& next = enemy.path[enemy.pathIdx + 1];
                if (dist({enemy.x, enemy.y}, next) > 160 || !segmentWalkable(enemy.x, enemy.y, next.x, next.y, margin)) {
                    break;
                }
                int nd = nav.doorAt(nav.cellX(enemy.path[enemy.pathIdx].x), nav.cellY(enemy.path[enemy.pathIdx].y));
                if (nd >= 0) {
                    break;  // walk through doorways node by node
                }
                enemy.pathIdx++;
            }
            Vec2 target = enemy.path[enemy.pathIdx];
            if (enemy.pathIdx + 1 == enemy.path.size()) {
                target = walkerFree(enemy.goal.x, enemy.goal.y, margin) ? enemy.goal : target;
            }

            // Doors on the route: open them (it makes noise), then go through.
            int door = nav.doorAt(nav.cellX(target.x), nav.cellY(target.y));
            bool hacking = false;
            if (door >= 0 && doors[door].closed() && !doors[door].sealed && !doors[door].manual) {
                Door& d = doors[door];
                if (std::hypot(d.centerX() - enemy.x, d.centerY() - enemy.y) < 110) {
                    if (d.barricaded) {
                        // Planks: he hacks through them, loudly, instead of walking in.
                        hacking = true;
                        damageDoor(door, bal::BARRICADE_ENEMY_DPS * dt, d.centerX(), d.centerY());
                        if (std::fmod(enemy.doorWaitT, 1.0) + dt >= 1.0) {
                            emitSound(d.centerX(), d.centerY(), bal::NOISE_DOOR_KICK, sound::Category::Door, enemy.id);
                        }
                    } else if (!d.opening) {
                        d.opening = true;
                        playAt(sfx.doorOpen, d.centerX(), d.centerY(), 0.7, 1300);
                        emitSound(d.centerX(), d.centerY(), bal::NOISE_DOOR_OPEN, sound::Category::Door, enemy.id);
                    }
                    enemy.doorWaitT += dt;
                    target = {enemy.x, enemy.y};
                }
            }

            double tx = target.x - enemy.x;
            double ty = target.y - enemy.y;
            double tl = std::hypot(tx, ty);
            if (hacking) {
                // (stays put at the planks until they break; the route is not advanced)
            } else if (tl < 14) {
                enemy.pathIdx++;
                if (enemy.pathIdx >= enemy.path.size()) {
                    clearGoal(enemy);
                }
            } else {
                dirX = tx / tl;
                dirY = ty / tl;
                wantMove = true;
            }
        }
    }

    // Keep a little personal space so squads do not stack up.
    if (wantMove) {
        for (const Enemy& other : enemies) {
            if (&other == &enemy || other.dead) {
                continue;
            }
            double ox = enemy.x - other.x;
            double oy = enemy.y - other.y;
            double od = std::hypot(ox, oy);
            if (od > 1 && od < 46) {
                dirX += ox / od * 0.6;
                dirY += oy / od * 0.6;
            }
        }
        double l = std::hypot(dirX, dirY);
        if (l > 1e-6) {
            dirX /= l;
            dirY /= l;
        }
    }

    double speed = wantMove ? gaitSpeed(enemy.gait) * enemy.prof().speed : 0;
    bool moved = false;
    if (wantMove && speed > 0) {
        double step = speed * dt;
        double ex = enemy.x + dirX * step;
        double ey = enemy.y + dirY * step;
        if (walkerFree(ex, ey, margin)) {
            enemy.x = ex;
            enemy.y = ey;
            moved = true;
        } else if (walkerFree(ex, enemy.y, margin)) {
            enemy.x = ex;
            moved = true;
        } else if (walkerFree(enemy.x, ey, margin)) {
            enemy.y = ey;
            moved = true;
        }
    }
    enemy.moveSpeed = moved ? speed : 0;

    double vx = moved ? dirX * speed : 0;
    double vy = moved ? dirY * speed : 0;
    enemy.vx += (vx - enemy.vx) * std::min(1.0, dt * 8);
    enemy.vy += (vy - enemy.vy) * std::min(1.0, dt * 8);
    {
        // Backing away, the legs step backwards.
        const double v = std::hypot(enemy.vx, enemy.vy);
        const double ahead = std::cos(enemy.facing) * enemy.vx + std::sin(enemy.facing) * enemy.vy;
        enemy.walk += dt * gaitRate(v, runBlend(v)) * (ahead < -0.3 * v ? -1 : 1);
    }
    if (moved) {
        enemy.stepAccum += speed * dt;
    }

    // Stuck detection: no progress while trying to move -> repath, then
    // give up on the goal and let the AI choose something else.
    enemy.progressT += dt;
    if (enemy.progressT >= bal::STUCK_CHECK) {
        bool noProgress = dist({enemy.x, enemy.y}, enemy.progressPos) < 10;
        if (wantMove && noProgress && enemy.doorWaitT <= 0) {
            enemy.stuckT += enemy.progressT;
        } else {
            enemy.stuckT = 0;
        }
        enemy.doorWaitT = 0;
        enemy.progressPos = {enemy.x, enemy.y};
        enemy.progressT = 0;
        if (enemy.stuckT >= bal::STUCK_GIVE_UP) {
            clearGoal(enemy);
            enemy.stuckT = 0;
            enemy.thinkT = 0;
        } else if (enemy.stuckT >= bal::STUCK_REPATH && enemy.hasGoal) {
            enemy.needPath = true;
        }
    }
    enemy.repathT -= dt;
}

// ============================================================
// SPATIAL QUERIES
// ============================================================

bool Game::randomReachableNear(Vec2 center, double rMin, double rMax, Vec2& out, int tries, int stage) {
    const int main = nav.largestComponent();
    for (int i = 0; i < tries; i++) {
        double a = rand.nextDouble() * kPi * 2;
        double r = rMin + rand.nextDouble() * (rMax - rMin);
        int cx, cy;
        if (!nav.nearestWalkable(center.x + std::cos(a) * r, center.y + std::sin(a) * r, 2, cx, cy)) {
            continue;
        }
        if (nav.component(cx, cy) != main || nav.doorAt(cx, cy) >= 0) {
            continue;
        }
        // #761: a soldier of a staged map keeps to his own section; the shut gate to the next is never his way.
        if (stage >= 0 && !stages.empty()) {
            const Vec2 c = nav.center(cx, cy);
            const int at = stageAt(c.x, c.y);
            if (at >= 0 && at != stage) {
                continue;
            }
        }
        out = nav.center(cx, cy);
        return true;
    }
    return false;
}

// A spot with a line of fire on target, in the preferred distance band, not crowded by squad mates, and with the
// wall or prop it hugs on the target's side (#116): the edge of cover, not the open side of a wall.
bool Game::coverSpot(const Enemy& enemy, Vec2 target, double minD, double maxD, Vec2& out) {
    struct Cand {
        double score;
        Vec2 p;
        int cx, cy, front;
    };
    std::vector<Cand> cands;
    const Vec2 self{enemy.x, enemy.y};
    for (int idx : nav.coverCells()) {
        Vec2 c = nav.centerOf(idx);
        double ds = dist(c, self);
        if (ds > 460) {
            continue;
        }
        double dt = dist(c, target);
        if (dt < minD || dt > maxD) {
            continue;
        }
        const int cx = idx % nav.width(), cy = idx / nav.width();
        // Blocked neighbours toward the target are cover; one behind him is just a wall to lean on.
        const double tl = std::max(1.0, dt);
        const double tx = (target.x - c.x) / tl, ty = (target.y - c.y) / tl;
        int front = 0;
        for (int ox = -1; ox <= 1; ++ox) {
            for (int oy = -1; oy <= 1; ++oy) {
                if ((ox || oy) && !nav.walkable(cx + ox, cy + oy) && (ox * tx + oy * ty) / std::hypot(ox, oy) > 0.35) {
                    ++front;
                }
            }
        }
        double score = front * bal::COVER_FRONT_SCORE + nav.blockedNeighbours(cx, cy) * 8 - ds * 0.25
                + rand.nextDouble() * 25 - (front == 0 ? bal::COVER_EXPOSED_PENALTY : 0.0);
        for (const Enemy& o : enemies) {
            if (&o != &enemy && !o.dead && o.hasGoal && dist(o.goal, c) < 140) {
                score -= 250;
            }
        }
        cands.push_back({score, c, cx, cy, front});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    int checks = 0, peeks = 0;
    for (const Cand& c : cands) {
        if (++checks > 28) {   // (covered cells often have no line: look a little further down the list)
            break;
        }
        if (los(c.p.x, c.p.y, target.x, target.y)) {
            out = c.p;
            return true;
        }
        // Covered but blind: the peek spot is the nearest open cell beside it (round the wall's edge) with a line: on
        // his side of the wall (a clear step from the cover), not in a doorway, not where a squad mate is going.
        if (c.front > 0 && ++peeks <= 8) {
            const int comp = nav.component(c.cx, c.cy);
            Vec2 best{};
            double bestD = 1e18;
            for (int ox = -2; ox <= 2; ++ox) {
                for (int oy = -2; oy <= 2; ++oy) {
                    const int px = c.cx + ox, py = c.cy + oy;
                    if ((!ox && !oy) || !nav.walkable(px, py) || nav.doorAt(px, py) >= 0 || nav.component(px, py) != comp) {
                        continue;
                    }
                    const Vec2 p = nav.center(px, py);
                    const double dp = dist(p, target);
                    if (dp < minD || dp > maxD || dist(p, c.p) >= bestD) {
                        continue;
                    }
                    bool taken = false;
                    for (const Enemy& o : enemies) {
                        taken = taken || (&o != &enemy && !o.dead && o.hasGoal && dist(o.goal, p) < 60);
                    }
                    if (taken || !los(c.p.x, c.p.y, p.x, p.y) || !los(p.x, p.y, target.x, target.y)) {
                        continue;
                    }
                    bestD = dist(p, c.p);
                    best = p;
                }
            }
            if (bestD < 1e18) {
                out = best;
                return true;
            }
        }
    }
    return false;
}

// A point well off to one side of the target with a view of it, so the
// flanker attacks from a different angle than the squad mate in front.
bool Game::flankPoint(const Enemy& enemy, Vec2 target, int side, Vec2& out) {
    const double base = std::atan2(enemy.y - target.y, enemy.x - target.x);
    const double angles[4] = {1.45, 1.8, 1.15, 2.2};
    const double radii[3] = {bal::FLANK_RADIUS_MIN + 110, bal::FLANK_RADIUS_MAX, bal::FLANK_RADIUS_MIN};
    const int main = nav.largestComponent();
    for (int s = 0; s < 2; s++) {
        int sgn = s == 0 ? side : -side;
        for (double ang : angles) {
            for (double r : radii) {
                double a = base + sgn * ang;
                int cx, cy;
                if (!nav.nearestWalkable(target.x + std::cos(a) * r, target.y + std::sin(a) * r, 2, cx, cy)) {
                    continue;
                }
                Vec2 p = nav.center(cx, cy);
                if (nav.component(cx, cy) != main || dist(p, {enemy.x, enemy.y}) < 260) {
                    continue;
                }
                if (los(p.x, p.y, target.x, target.y)) {
                    out = p;
                    return true;
                }
            }
        }
    }
    return false;
}

// Concealed spot covering a doorway / gap the player is likely to come
// through next: has a view of the chokepoint, none of the player now.
bool Game::ambushSpot(const Enemy& enemy, Vec2 threat, Vec2& out, Vec2& watch) {
    const Vec2 heading = enemy.lkpVel;
    const double hl = std::hypot(heading.x, heading.y);
    struct Choke {
        double score;
        Vec2 p;
    };
    std::vector<Choke> chokes;
    for (const Vec2& c : chokepoints) {
        double d = dist(c, threat);
        if (d < 260 || d > 1300) {
            continue;
        }
        double score = -d * 0.4 - dist(c, {enemy.x, enemy.y}) * 0.3;
        if (hl > 30) {
            score += ((c.x - threat.x) * heading.x + (c.y - threat.y) * heading.y) / (d * hl) * 300;
        }
        chokes.push_back({score + rand.nextDouble() * 60, c});
    }
    std::sort(chokes.begin(), chokes.end(), [](const Choke& a, const Choke& b) { return a.score > b.score; });

    int checked = 0;
    for (const Choke& ch : chokes) {
        if (++checked > 5) {
            break;
        }
        double bestD = 1e18;
        bool found = false;
        int losChecks = 0;
        for (int idx : nav.coverCells()) {
            Vec2 c = nav.centerOf(idx);
            double dc = dist(c, ch.p);
            if (dc < 200 || dc > 480 || dist(c, threat) < 380) {
                continue;
            }
            double de = dist(c, {enemy.x, enemy.y});
            if (de >= bestD || ++losChecks > 40) {
                continue;
            }
            if (los(c.x, c.y, ch.p.x, ch.p.y) && !los(c.x, c.y, threat.x, threat.y)) {
                bestD = de;
                out = c;
                found = true;
            }
        }
        if (found) {
            watch = ch.p;
            return true;
        }
    }
    return false;
}

// Search pattern round a last known position: favour spots hidden from it
// (behind corners, in side rooms) because that is where someone would go.
// A spot within bal::SEARCH_SPREAD of where a squad mate is still going to look, or of one checked in the last
// bal::SEARCH_CLEARED_FOR seconds (#180).
bool Game::searchSpotTaken(const Enemy& enemy, Vec2 p) const {
    for (const Enemy& o : enemies) {
        if (&o == &enemy || o.dead || o.tactic != Tactic::Search) {
            continue;   // (only a mate searching now holds his spots)
        }
        for (size_t k = static_cast<size_t>(std::max(0, o.searchIdx - 1)); k < o.searchPts.size(); ++k) {
            if (dist(o.searchPts[k], p) < bal::SEARCH_SPREAD) {
                return true;
            }
        }
    }
    for (const auto& c : clearedSearchSpots) {
        if (timeNow - c.second < bal::SEARCH_CLEARED_FOR && dist(c.first, p) < bal::SEARCH_SPREAD) {
            return true;
        }
    }
    return false;
}

void Game::buildSearch(Enemy& enemy, Vec2 center) {
    // Old checks fall out of the squad's memory.
    clearedSearchSpots.erase(std::remove_if(clearedSearchSpots.begin(), clearedSearchSpots.end(),
                                            [&](const std::pair<Vec2, double>& c) { return timeNow - c.second > bal::SEARCH_CLEARED_FOR; }),
                             clearedSearchSpots.end());
    struct Cand {
        double score;
        Vec2 p;
    };
    std::vector<Cand> cands;
    for (int i = 0; i < 14; i++) {
        Vec2 p;
        if (!randomReachableNear(center, 120, bal::SEARCH_RADIUS, p, 6)) {
            continue;
        }
        double score = rand.nextDouble() * 100;
        if (!los(center.x, center.y, p.x, p.y)) {
            score += 200;
        }
        // The squad shares the search (#180): a spot a mate is already heading for, or checked a moment ago, is
        // left alone.
        if (searchSpotTaken(enemy, p)) {
            score -= 1000;
        }
        cands.push_back({score, p});
    }
    // Now and then a hilltop near the search: a look round from up there.
    for (const Vec2& h : hilltops()) {
        if (dist(h, center) < bal::SEARCH_RADIUS * 1.5 && rand.nextDouble() < 0.35 && nav.componentAt(h.x, h.y) == nav.componentAt(center.x, center.y)) {
            cands.push_back({400.0, h});
            break;
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    enemy.searchPts.clear();
    enemy.searchPts.push_back(center);
    for (size_t i = 0; i < cands.size() && static_cast<int>(enemy.searchPts.size()) < bal::SEARCH_POINTS; i++) {
        bool close = cands[i].score < -500;   // (taken by the squad: only if nothing else is left)
        for (const Vec2& q : enemy.searchPts) {
            close = close || dist(q, cands[i].p) < bal::SEARCH_SPREAD;   // his own spots spread out too
        }
        if (!close) {
            enemy.searchPts.push_back(cands[i].p);
        }
    }
    // Too few free spots: fill up with taken ones (better a second look than standing at the centre).
    for (size_t i = 0; i < cands.size() && static_cast<int>(enemy.searchPts.size()) < bal::SEARCH_POINTS; i++) {
        bool close = false;
        for (const Vec2& q : enemy.searchPts) {
            close = close || dist(q, cands[i].p) < bal::SEARCH_SPREAD;
        }
        if (!close) {
            enemy.searchPts.push_back(cands[i].p);
        }
    }
    // Visit in nearest-neighbour order after the centre.
    for (size_t i = 1; i + 1 < enemy.searchPts.size(); i++) {
        size_t bestJ = i;
        for (size_t j = i + 1; j < enemy.searchPts.size(); j++) {
            if (dist(enemy.searchPts[i - 1], enemy.searchPts[j]) < dist(enemy.searchPts[i - 1], enemy.searchPts[bestJ])) {
                bestJ = j;
            }
        }
        std::swap(enemy.searchPts[i], enemy.searchPts[bestJ]);
    }
    enemy.searchIdx = 0;
}
