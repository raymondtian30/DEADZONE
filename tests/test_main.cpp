// Headless tests for the stealth / AI / audio systems.
//
//   make test
//
// Unit tests cover the pure modules (sound model, awareness, navigation);
// scenario tests drive the real Game simulation (no window, no audio
// device) on small hand-built maps and on every generated layout.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "ai/Awareness.h"
#include "ai/NavGrid.h"
#include "ai/SoundModel.h"
#include "audio/Audio.h"
#include "core/Balance.h"
#include "game/Game.h"
#include "raylib.h"
#include "world/MapGenerator.h"

// ============================================================
// MINI FRAMEWORK
// ============================================================

namespace {

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

int g_failures = 0;
int g_checks = 0;

struct Register {
    Register(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

#define TEST(name)                                   \
    static void name();                              \
    static Register reg_##name(#name, name);         \
    static void name()

#define CHECK(cond)                                                                 \
    do {                                                                            \
        g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            g_failures++;                                                           \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                           \
    } while (0)

#define CHECK_MSG(cond, ...)                                                        \
    do {                                                                            \
        g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            g_failures++;                                                           \
            std::printf("    FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond);       \
            std::printf(__VA_ARGS__);                                               \
            std::printf("\n");                                                      \
        }                                                                           \
    } while (0)

} // namespace

// ============================================================
// GAME ACCESS (friend of Game)
// ============================================================

struct GameTest {
    Audio audio;  // never initialised: every sound call is a silent no-op
    Game game;

    explicit GameTest(int layout = -1, uint64_t seed = 1, bool enemies = false)
        : game(audio, "assets", GameOptions{layout, seed, enemies}) {}

    // Replace the level with a bordered empty map plus the given walls/doors.
    void setMap(const std::vector<IRect>& extraWalls, const std::vector<Door>& extraDoors = {},
                ZoneType base = ZoneType::Street, const std::vector<float>& heights = {}) {
        Game& g = game;
        g.walls = {{0, 0, cfg::MAP_W, 30}, {0, 0, 30, cfg::MAP_H}, {0, cfg::MAP_H - 30, cfg::MAP_W, 30},
                   {cfg::MAP_W - 30, 0, 30, cfg::MAP_H}};
        g.walls.insert(g.walls.end(), extraWalls.begin(), extraWalls.end());
        g.wallMat.assign(g.walls.size(), WallMat::Concrete);
        g.wallTint.assign(g.walls.size(), 0);
        g.wallHeight.assign(g.walls.size(), 1.0f);
        for (size_t i = 0; i < heights.size(); i++) {
            g.wallHeight[4 + i] = heights[i];
        }
        g.paint.assign(static_cast<size_t>(cfg::MAP_W / PAINT_CELL) * (cfg::MAP_H / PAINT_CELL), 0);
        g.doors = extraDoors;
        g.zones.clear();
        g.baseZone = base;
        g.chokepoints.clear();
        for (const Door& d : g.doors) {
            g.chokepoints.push_back({d.centerX(), d.centerY()});
        }
        g.enemies.clear();
        g.soundEvents.clear();
        g.radioQueue.clear();
        g.enemyBullets.clear();
        g.onMapBuilt();
    }

    Enemy& addEnemy(double x, double y, double facing, bal::Personality p, bool guard = true) {
        Enemy e(x, y, game.rand);
        e.id = game.nextEnemyId++;
        e.personality = p;
        e.facing = facing;
        e.postFacing = facing;
        e.post = {x, y};
        e.tactic = guard ? Tactic::Guard : Tactic::Patrol;
        e.patrol = {{x, y}};
        game.enemies.push_back(e);
        return game.enemies.back();
    }

    Enemy& enemy(size_t i) { return game.enemies[i]; }
    Player& player() { return game.player; }

    void placePlayer(double x, double y, double angle) {
        game.player.x = x;
        game.player.y = y;
        game.player.angle = angle;
        game.velX = game.velY = 0;
    }

    // Run the simulation for `seconds` at 60 Hz with held input.
    void run(double seconds, const InputState& in = {}, const std::function<void()>& perFrame = nullptr) {
        game.setInput(in);
        int frames = static_cast<int>(seconds * 60);
        for (int i = 0; i < frames; i++) {
            game.updateGame(1.0 / 60.0);
            if (perFrame) {
                perFrame();
            }
        }
    }

    double perceived(double sx, double sy, double db, double lx, double ly) {
        SoundEvent ev;
        ev.x = sx;
        ev.y = sy;
        ev.db = db;
        ev.radius = sound::audibleRadius(db, bal::HEARING_FLOOR_DB);
        game.nav.flood({sx, sy}, ev.radius,
                       [this](int d) { return game.doors[d].closed(); }, bal::CLOSED_DOOR_EXTRA_DIST,
                       game.soundField);
        return game.perceivedDb(ev, lx, ly);
    }

    bool suppressed() { return game.suppressedNow(); }
    double recoilPitch() { return game.recoilPitch; }
    void shoot() {
        game.lastShot = -10;
        game.triggerEdge = true;
        game.shootOne();
    }
    void playerFires() {
        game.firedT = game.timeNow;
        game.playerNoise(bal::NOISE_RIFLE, sound::Category::Gunfire, "GUNFIRE");
    }

    bool spatial(double x, double y, float& vol, float& pan, bool* muffledOut = nullptr) {
        float pitch = 1.0f;
        bool muffled = false;
        bool ok = game.spatialize(x, y, 1.0, 2000, vol, pan, pitch, muffled);
        if (muffledOut) {
            *muffledOut = muffled;
        }
        return ok;
    }
    void explodeAt(double x, double y) { game.explode(x, y); }

    void squad() { game.updateSquad(0); }
    void hearPlayerAt(size_t i, double x, double y, double margin) {
        SoundEvent ev;
        ev.x = x;
        ev.y = y;
        ev.db = bal::NOISE_SPRINT_STEP;
        ev.cat = sound::Category::Footstep;
        ev.source = -1;
        game.enemyHears(game.enemies[i], ev, margin);
    }
    NavGrid& nav() { return game.nav; }
    bool isFree(double x, double y, double m) { return game.isFree(x, y, m); }
    bool los(double x1, double y1, double x2, double y2) { return game.los(x1, y1, x2, y2); }
    size_t enemyShots() { return game.enemyBullets.size(); }
    std::vector<Enemy>& enemies() { return game.enemies; }
    std::vector<Door>& doors() { return game.doors; }
    std::vector<IRect>& walls() { return game.walls; }
    double meter() { return game.meterDb; }
    void rebuild() { game.onMapBuilt(); }
    void refreshDoors() { game.rebuildDoorCache(); }
    const std::string& mapName() { return game.mapName; }
    double heardT() { return game.heardT; }
};

namespace {

InputState held(bool forward, bool crouch = false, bool sprint = false) {
    InputState in;
    in.forward = forward;
    in.crouch = crouch;
    in.sprint = sprint;
    return in;
}

double angleBetween(double ax, double ay, double bx, double by) {
    return std::fabs(normAng(std::atan2(ay, ax) - std::atan2(by, bx)));
}

} // namespace

// ============================================================
// SOUND MODEL
// ============================================================

TEST(sound_falls_off_with_distance) {
    CHECK(sound::freeFieldDb(100, 100) > sound::freeFieldDb(100, 400));
    CHECK(sound::freeFieldDb(100, 400) > sound::freeFieldDb(100, 1600));
    CHECK(std::fabs(sound::freeFieldDb(60, 10) - 60) < 1e-9);  // inside the reference distance
}

TEST(louder_actions_carry_further) {
    const double t = bal::HEARING_THRESHOLD_DB;
    double crouch = sound::audibleRadius(bal::NOISE_CROUCH_STEP, t);
    double walk = sound::audibleRadius(bal::NOISE_WALK_STEP, t);
    double sprint = sound::audibleRadius(bal::NOISE_SPRINT_STEP, t);
    double suppressed = sound::audibleRadius(bal::NOISE_RIFLE_SUPPRESSED, t);
    double rifle = sound::audibleRadius(bal::NOISE_RIFLE, t);
    double boom = sound::audibleRadius(bal::NOISE_EXPLOSION, t);
    std::printf("    radii: crouch %.0f walk %.0f sprint %.0f suppressed %.0f rifle %.0f explosion %.0f\n",
                crouch, walk, sprint, suppressed, rifle, boom);
    CHECK(crouch < walk);
    CHECK(walk * 1.8 < sprint);           // sprinting is much louder than walking
    CHECK(suppressed < rifle / 4);        // a suppressor helps a lot ...
    CHECK(suppressed > walk);             // ... but is not silent
    CHECK(rifle > sprint * 5);            // gunfire carries much further than footsteps
    CHECK(boom > rifle);
}

TEST(walls_and_doors_reduce_transmission) {
    double open = sound::directDb(120, 800, 0, 0);
    double oneWall = sound::directDb(120, 800, 1, 0);
    double door = sound::directDb(120, 800, 0, 1);
    double many = sound::directDb(120, 800, 9, 4);
    CHECK(oneWall < open - 10);
    CHECK(door < open && door > oneWall);
    CHECK(many >= open - bal::OCCLUSION_MAX_DB - 1e-9);  // loss is capped
}

// ============================================================
// AWARENESS
// ============================================================

TEST(awareness_ignores_inaudible_and_faint_sounds) {
    Awareness a;
    CHECK(!a.hear(-5, false));
    for (int i = 0; i < 30; i++) {
        a.hear(1.0, false);  // barely audible footsteps ...
        a.update(0.35);      // ... decay faster than they accumulate
    }
    CHECK(a.state == AwareState::Unaware);
}

TEST(awareness_escalates_with_evidence) {
    Awareness a;
    a.hear(16, false);  // a clear footstep
    CHECK(a.state == AwareState::Suspicious);
    a.hear(20, false);
    CHECK(a.state == AwareState::Alert);
    Awareness b;
    b.hear(bal::ALARM_MARGIN_DB + 1, true);  // gunfire
    CHECK(b.state == AwareState::Alert);
}

TEST(awareness_sight_identifies_then_decays_gradually) {
    Awareness a;
    a.see(0.5, 0.8);  // partial glimpse
    CHECK(a.state == AwareState::Suspicious);
    for (int i = 0; i < 20; i++) {
        a.see(1.0, 0.1);
    }
    CHECK(a.state == AwareState::Combat);
    double t = 0;
    while (a.state == AwareState::Combat && t < 30) {
        a.notSeeing(0.1);
        a.update(0.1);
        t += 0.1;
    }
    CHECK(a.state == AwareState::Alert);  // not straight back to patrol
    CHECK(t > 1.0);
    while (a.state == AwareState::Alert && t < 120) {
        a.notSeeing(0.1);
        a.update(0.1);
        t += 0.1;
    }
    CHECK(a.state == AwareState::Suspicious);
    while (a.state == AwareState::Suspicious && t < 200) {
        a.notSeeing(0.1);
        a.update(0.1);
        t += 0.1;
    }
    CHECK(a.state == AwareState::Unaware);
    CHECK(t > bal::ALERT_HOLD);
    CHECK(a.edge > 0);  // still on edge for a while
}

// ============================================================
// NAVIGATION
// ============================================================

namespace {

// 30x20 cell grid with a wall down x = 15 cells, one gap at row 17.
NavGrid makeGapGrid(bool gap, std::vector<IRect>* doorRects = nullptr) {
    NavGrid nav;
    const int c = NavGrid::CELL;
    auto blocked = [&](const IRect& r) {
        IRect wall1{15 * c, 0, c, 17 * c};
        IRect wall2{15 * c, 18 * c, c, 2 * c};
        IRect wall3{15 * c, 17 * c, c, c};
        return wall1.intersects(r) || wall2.intersects(r) || (!gap && wall3.intersects(r));
    };
    nav.build(30 * c, 20 * c, blocked, doorRects ? *doorRects : std::vector<IRect>{});
    return nav;
}

} // namespace

TEST(astar_routes_through_the_only_gap) {
    NavGrid nav = makeGapGrid(true);
    std::vector<Vec2> path;
    CHECK(nav.findPath({100, 100}, {1100, 100}, path));
    bool throughGap = false;
    for (const Vec2& p : path) {
        CHECK(nav.walkableAt(p.x, p.y));
        if (nav.cellX(p.x) == 15) {
            throughGap = nav.cellY(p.y) == 17;
        }
    }
    CHECK(throughGap);
    NavGrid sealed = makeGapGrid(false);
    CHECK(!sealed.findPath({100, 100}, {1100, 100}, path));
}

TEST(sound_flood_goes_around_and_doors_muffle) {
    const int c = NavGrid::CELL;
    std::vector<IRect> door{{15 * c, 17 * c, c, c}};
    NavGrid nav = makeGapGrid(true, &door);
    std::vector<float> open, closed;
    nav.flood({100, 100}, 5000, [](int) { return false; }, 600, open);
    nav.flood({100, 100}, 5000, [](int) { return true; }, 600, closed);
    float dOpen = nav.fieldAt(open, 1100, 100);
    float dClosed = nav.fieldAt(closed, 1100, 100);
    CHECK(dOpen > 1000 + 600);   // around the wall, not straight through
    CHECK(dClosed > dOpen + 500);
}

// ============================================================
// SCENARIOS (real simulation)
// ============================================================

TEST(walking_past_unaware_enemy_is_not_detected) {
    GameTest t;
    t.setMap({});
    // Enemy looks north; the player walks east 260 units behind it.
    t.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Cautious);
    t.placePlayer(1700, 2060, 0);
    t.run(6.0, held(true));
    CHECK(t.player().x > 2900);
    CHECK_MSG(t.enemy(0).aw.state == AwareState::Unaware, "state %s susp %.1f",
              awareName(t.enemy(0).aw.state), t.enemy(0).aw.suspicion);
}

TEST(crouch_walking_close_behind_is_quiet) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Aggressive);
    t.placePlayer(1900, 1950, 0);  // 150 units behind
    t.run(8.0, held(true, true));
    CHECK(t.player().x > 2700);
    CHECK_MSG(t.enemy(0).aw.state == AwareState::Unaware, "state %s", awareName(t.enemy(0).aw.state));
}

TEST(sprinting_close_is_heard_and_investigated_without_exact_position) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Cautious);
    t.placePlayer(1900, 2050, 0);
    t.run(1.4, held(true, false, true));
    Enemy& e = t.enemy(0);
    CHECK_MSG(e.aw.atLeast(AwareState::Suspicious), "state %s", awareName(e.aw.state));
    CHECK(e.hasHeard);
    CHECK(!e.hasLkp);  // heard, not identified
    CHECK(t.heardT() > 0);
    // Player stops behind a wall; the enemy goes to look where it heard it.
    t.walls().push_back({2600, 1950, 400, 30});
    t.rebuild();
    t.placePlayer(2800, 2300, 0);
    Vec2 start{e.x, e.y};
    t.run(5.0);
    Enemy& e2 = t.enemy(0);
    CHECK(e2.tactic == Tactic::Investigate || e2.tactic == Tactic::Pursue || e2.aw.state == AwareState::Combat);
    CHECK(std::hypot(e2.x - start.x, e2.y - start.y) > 40);  // it moved to check
}

TEST(gunfire_alerts_distant_enemies_but_not_with_exact_position) {
    GameTest t;
    t.setMap({});
    t.addEnemy(3800, 1800, cfg::kPi / 2, bal::Personality::Aggressive);  // 1800 away, looking away
    t.placePlayer(2000, 1800, cfg::kPi);
    t.playerFires();
    t.run(0.2);
    Enemy& e = t.enemy(0);
    CHECK_MSG(e.aw.state == AwareState::Alert, "state %s", awareName(e.aw.state));
    CHECK(e.hasLkp);
    CHECK(std::hypot(e.lkp.x - 2000, e.lkp.y - 1800) > 1.0);  // an estimate, not exact
}

TEST(walls_reduce_gunfire_transmission) {
    GameTest t;
    t.setMap({});
    double open = t.perceived(1000, 1800, bal::NOISE_RIFLE, 2200, 1800);
    // Same shot from inside a closed room (four walls, one closed door).
    std::vector<IRect> room{{800, 1600, 400, 30}, {800, 2000, 400, 30}, {800, 1600, 30, 430},
                            {1170, 1600, 30, 170}, {1170, 1880, 30, 150}};
    std::vector<Door> door{Door(1164, 1770, 42, 110, 0, 120)};
    t.setMap(room, door);
    double closed = t.perceived(1000, 1800, bal::NOISE_RIFLE, 2200, 1800);
    t.doors()[0].open01 = 1.0;
    t.refreshDoors();
    double doorOpen = t.perceived(1000, 1800, bal::NOISE_RIFLE, 2200, 1800);
    t.doors()[0].open01 = 0.0;
    t.refreshDoors();
    double wallNorth = t.perceived(1000, 1800, bal::NOISE_RIFLE, 1000, 1200);
    std::printf("    rifle at 1200 units: open %.1f dB, closed room via door %.1f dB, door open %.1f dB\n", open, closed,
                doorOpen);
    std::printf("    rifle at 600 units: open %.1f dB, through a solid wall %.1f dB\n", sound::freeFieldDb(bal::NOISE_RIFLE, 600), wallNorth);
    CHECK(closed < open - 12);
    CHECK(doorOpen > closed + 5);
    CHECK(wallNorth < sound::freeFieldDb(bal::NOISE_RIFLE, 600) - 12);
    // A cautious enemy two walls away in another closed room does not
    // hear a suppressed shot.
    double suppressed = t.perceived(1000, 1800, bal::NOISE_RIFLE_SUPPRESSED, 2200, 1800);
    CHECK(suppressed < bal::HEARING_THRESHOLD_DB);
}

TEST(alert_enemy_engages_after_line_of_sight) {
    GameTest t;
    t.setMap({});
    Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
    e.aw.alarm();
    t.placePlayer(3000, 1800, cfg::kPi);  // in front, 600 away
    size_t shots = 0;
    double firstShot = -1;
    double time = 0;
    t.run(2.0, {}, [&] {
        time += 1.0 / 60;
        if (t.enemyShots() > shots && firstShot < 0) {
            firstShot = time;
        }
        shots = std::max(shots, t.enemyShots());
    });
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    CHECK_MSG(firstShot > 0 && firstShot < 1.0, "first shot at %.2fs", firstShot);
}

TEST(unaware_enemy_reacts_slower_than_alert_one) {
    auto timeToCombat = [](bool alert) {
        GameTest t;
        t.setMap({});
        Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
        if (alert) {
            e.aw.alarm();
        }
        t.placePlayer(3100, 1800, cfg::kPi);
        double time = 0;
        for (int i = 0; i < 600 && t.enemy(0).aw.state != AwareState::Combat; i++) {
            t.run(1.0 / 60);
            time += 1.0 / 60;
        }
        return time;
    };
    double calm = timeToCombat(false);
    double alert = timeToCombat(true);
    std::printf("    time to identify at 700 units: unaware %.2fs, alert %.2fs\n", calm, alert);
    CHECK(alert < calm * 0.5);
}

TEST(no_shooting_through_walls) {
    GameTest t;
    t.setMap({{2600, 1500, 40, 600}});
    Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
    e.aw.alarm();
    e.hasLkp = true;
    e.lkp = {2900, 1800};
    t.placePlayer(2900, 1800, cfg::kPi);
    t.run(2.0);
    CHECK(t.enemy(0).aw.state != AwareState::Combat);
    CHECK(t.enemyShots() == 0);
}

TEST(lost_contact_searches_last_known_position) {
    GameTest t;
    // Long wall the player can duck behind.
    t.setMap({{2700, 1000, 40, 1200}});
    Enemy& e = t.addEnemy(2000, 1800, 0, bal::Personality::Cautious);
    e.aw.alarm();
    t.placePlayer(2600, 1800, cfg::kPi);
    t.run(1.0);
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    // Player slips behind the wall and away.
    t.placePlayer(3300, 1300, 0);
    t.player().health = 100;
    t.run(bal::COMBAT_LOSE_SIGHT + 1.5);
    Enemy& s = t.enemy(0);
    CHECK_MSG(s.aw.state == AwareState::Alert, "state %s", awareName(s.aw.state));
    CHECK_MSG(s.tactic == Tactic::Search, "tactic %s", tacticName(s.tactic));
    CHECK(std::hypot(s.lkp.x - 2600, s.lkp.y - 1800) < 120);  // where it lost the player ...
    CHECK(std::hypot(s.lkp.x - 3300, s.lkp.y - 1300) > 300);  // ... not where the player is now
    Vec2 before{s.x, s.y};
    t.run(3.0);
    CHECK(std::hypot(t.enemy(0).x - 2600, t.enemy(0).y - 1800) < std::hypot(before.x - 2600, before.y - 1800) + 1);
}

TEST(squad_assigns_flankers_from_different_angles) {
    GameTest t;
    t.setMap({{1500, 1200, 60, 300}, {3000, 2200, 60, 300}});
    Enemy& anchor = t.addEnemy(1800, 1800, 0, bal::Personality::Aggressive);
    t.addEnemy(1750, 1950, 0, bal::Personality::Flanker);
    t.addEnemy(1700, 1650, 0, bal::Personality::Flanker);
    (void)anchor;
    t.placePlayer(2600, 1800, cfg::kPi);
    for (Enemy& e : t.enemies()) {
        e.aw.alarm();
        e.hasLkp = true;
        e.lkp = {2600, 1800};
        e.lkpAge = 0;
        e.roleT = 10;
    }
    t.squad();
    int flankers = 0;
    for (Enemy& e : t.enemies()) {
        if (e.tactic != Tactic::Flank) {
            continue;
        }
        flankers++;
        // Flank goal is well off the direct line from the enemy to the player.
        double a = angleBetween(e.goal.x - 2600, e.goal.y - 1800, e.x - 2600, e.y - 1800);
        CHECK_MSG(a > 0.9, "flank angle %.2f rad", a);
        CHECK(t.los(e.goal.x, e.goal.y, 2600, 1800));
    }
    CHECK(flankers >= 1);
    CHECK(flankers <= bal::MAX_FLANKERS);
    if (flankers == 2) {
        double side = 0;
        for (Enemy& e : t.enemies()) {
            if (e.tactic == Tactic::Flank) {
                side += e.flankSide;
            }
        }
        CHECK(side == 0);  // one each side: a pincer
    }
}

TEST(player_passing_by_gets_followed) {
    GameTest t;
    // The player is on the far side of a long wall: never visible. The
    // enemy hears footsteps moving away and quietly follows them.
    t.setMap({{1500, 1900, 1900, 30}});
    t.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Flanker);
    t.placePlayer(3300, 2300, 0);
    bool pursued = false;
    bool sneaking = false;
    for (int k = 0; k < 5; k++) {
        t.hearPlayerAt(0, 2400 + k * 110, 2010, 13);
        t.run(0.3, {}, [&] {
            pursued = pursued || t.enemy(0).tactic == Tactic::Pursue;
            sneaking = sneaking || (t.enemy(0).tactic == Tactic::Pursue && t.enemy(0).gait == 1);
        });
    }
    t.run(5.0, {}, [&] {
        pursued = pursued || t.enemy(0).tactic == Tactic::Pursue;
        sneaking = sneaking || (t.enemy(0).tactic == Tactic::Pursue && t.enemy(0).gait == 1);
    });
    CHECK_MSG(pursued, "state %s tactic %s", awareName(t.enemy(0).aw.state), tacticName(t.enemy(0).tactic));
    CHECK(sneaking);
    CHECK(t.enemy(0).x > 2600);  // it followed east, round the wall
    CHECK(!t.enemy(0).hasLkp);    // ... by ear, never having seen the player
}

TEST(positional_audio_pans_and_attenuates) {
    GameTest t;
    t.setMap({});
    t.placePlayer(2000, 1800, 0);  // facing +x (east)
    float nearVol, nearPan, farVol, farPan, leftVol, leftPan, rightVol, rightPan;
    CHECK(t.spatial(2200, 1800, nearVol, nearPan));
    CHECK(t.spatial(3400, 1800, farVol, farPan));
    CHECK(t.spatial(2000, 1500, leftVol, leftPan));   // -y is to the left
    CHECK(t.spatial(2000, 2100, rightVol, rightPan));
    CHECK(nearVol > farVol);
    CHECK(leftPan < -0.5f);
    CHECK(rightPan > 0.5f);
    CHECK(std::fabs(nearPan) < 0.1f);
    t.setMap({{2400, 1600, 40, 400}});
    t.placePlayer(2000, 1800, 0);
    float wallVol, wallPan;
    bool wallMuffled = false;
    CHECK(t.spatial(2700, 1800, wallVol, wallPan, &wallMuffled));
    float clearVol, clearPan;
    bool clearMuffled = true;
    CHECK(t.spatial(2000, 2500, clearVol, clearPan, &clearMuffled));
    CHECK(wallVol < clearVol);
    CHECK(wallMuffled);    // heard through the wall: low-passed copy
    CHECK(!clearMuffled);
    float outVol, outPan;
    CHECK(!t.spatial(4500, 1800, outVol, outPan));  // beyond range: not played
}

TEST(noise_meter_tracks_actions) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.run(1.0);
    double still = t.meter();
    t.run(2.0, held(true));
    double walking = t.meter();
    t.run(2.0, held(true, false, true));
    double sprinting = t.meter();
    t.playerFires();
    t.run(0.15);
    double firing = t.meter();
    std::printf("    meter: still %.0f, walking %.0f, sprinting %.0f, firing %.0f dB\n", still, walking, sprinting,
                firing);
    CHECK(still < 15);
    CHECK(walking > still + 10);
    CHECK(sprinting > walking + 10);
    CHECK(firing > 95);
    t.run(3.0);
    t.explodeAt(1600, 1800);  // the player's grenade going off
    t.run(0.15);
    std::printf("    meter after own grenade: %.0f dB\n", t.meter());
    CHECK(t.meter() > 120);
}

TEST(being_seen_alerts_the_squad_but_only_roughly) {
    GameTest t;
    t.setMap({{2900, 1200, 40, 1400}});
    // Spotter in the open; two squad mates behind a wall who cannot see.
    t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
    t.addEnemy(3300, 1500, cfg::kPi, bal::Personality::Cautious);
    t.addEnemy(3300, 2200, cfg::kPi, bal::Personality::Flanker);
    t.placePlayer(2700, 1800, cfg::kPi);
    InputState still;
    t.run(3.0, still);
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    for (size_t i = 1; i < 3; i++) {
        Enemy& e = t.enemy(i);
        CHECK_MSG(e.aw.atLeast(AwareState::Alert), "mate %zu state %s", i, awareName(e.aw.state));
        CHECK(e.hasLkp);
        CHECK(!e.canSee);
    }
}

TEST(lockpicking_is_quiet_kicking_is_loud) {
    GameTest t;
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    Door door(2000, 1745, 30, 110, 0, 120);
    door.locked = true;
    t.setMap(wall, {door});
    t.placePlayer(1880, 1800, 0);
    InputState pick;
    pick.interact = true;
    double peak = 0;
    t.run(bal::LOCKPICK_TIME + 0.4, pick, [&] { peak = std::max(peak, t.meter()); });
    CHECK(!t.doors()[0].locked);
    CHECK(t.doors()[0].opening);
    std::printf("    lockpick + quiet open peak meter: %.0f dB\n", peak);
    CHECK(peak < 35);

    GameTest k;
    k.setMap(wall, {door});
    k.placePlayer(1880, 1800, 0);
    k.game.kickDoor();
    k.run(0.1);
    std::printf("    kick: %.0f dB\n", k.meter());
    CHECK(k.doors()[0].opening);
    CHECK(k.meter() > 80);
}

// ============================================================
// LOW COVER / SUPPRESSOR
// ============================================================

TEST(waist_high_cover_hides_and_protects_only_when_crouched) {
    GameTest t;
    // A waist-high crate row between the enemy and the player.
    t.setMap({{2560, 1600, 40, 400}}, {}, ZoneType::Street, {0.3f});
    Enemy& e = t.addEnemy(2000, 1800, 0, bal::Personality::Aggressive);
    e.aw.alarm();
    InputState crouch;
    crouch.crouch = true;
    t.placePlayer(2640, 1800, cfg::kPi);
    t.run(2.0, crouch);
    CHECK_MSG(t.enemy(0).aw.state != AwareState::Combat, "crouched behind cover but spotted");
    CHECK(t.player().health == 100);
    // Stand up (with the enemy back on its post, looking our way): head
    // and chest clear the crate.
    Enemy& again = t.enemy(0);
    again.x = 2000;
    again.y = 1800;
    again.facing = 0;
    t.run(1.5);
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    CHECK(t.enemyShots() > 0 || t.player().health < 100);
}

TEST(low_cover_does_not_block_sound) {
    GameTest t;
    t.setMap({{1500, 1600, 40, 400}}, {}, ZoneType::Street, {0.3f});
    double over = t.perceived(1000, 1800, bal::NOISE_WALK_STEP, 1700, 1800);
    CHECK(std::fabs(over - sound::freeFieldDb(bal::NOISE_WALK_STEP, 700)) < 0.5);
}

TEST(suppressor_is_rifle_only_takes_time_and_kicks_harder) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.game.selectWeapon(1);
    t.game.toggleSuppressor();
    CHECK(!t.player().suppressor && t.player().suppressorT == 0);  // pistol: refused
    t.game.selectWeapon(0);
    t.shoot();
    t.run(0.02);
    double plain = t.recoilPitch();
    t.run(1.0);
    t.game.toggleSuppressor();
    CHECK(t.player().suppressorT > 0);
    int magBefore = t.player().mag;
    t.shoot();  // cannot fire mid-fit
    CHECK(t.player().mag == magBefore);
    t.run(bal::SUPPRESSOR_FIT_TIME + 0.1);
    CHECK(t.suppressed());
    t.run(1.0);
    t.shoot();
    t.run(0.02);
    double suppressedKick = t.recoilPitch();
    std::printf("    recoil pitch: plain %.4f, suppressed %.4f\n", plain, suppressedKick);
    CHECK(suppressedKick > plain * 1.2);
    t.game.selectWeapon(1);
    CHECK(!t.suppressed());  // the can stays on the rifle
}

// ============================================================
// GENERATED MAPS
// ============================================================

TEST(generated_layouts_are_connected_and_navigable) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 4; seed++) {
            GameTest t(layout, seed * 97 + layout, true);
            NavGrid& nav = t.nav();
            int main = nav.largestComponent();
            int mainCells = 0;
            int walkable = 0;
            std::vector<int> mainIdx;
            for (int cy = 0; cy < nav.height(); cy++) {
                for (int cx = 0; cx < nav.width(); cx++) {
                    if (nav.walkable(cx, cy)) {
                        walkable++;
                        if (nav.component(cx, cy) == main) {
                            mainCells++;
                            mainIdx.push_back(nav.index(cx, cy));
                        }
                    }
                }
            }
            // Nearly all open floor is one connected space.
            CHECK_MSG(mainCells > walkable * 0.93, "%s seed %llu: %d of %d cells connected", t.mapName().c_str(),
                      static_cast<unsigned long long>(seed), mainCells, walkable);
            CHECK_MSG(t.walls().size() > 100, "%s: %zu walls", t.mapName().c_str(), t.walls().size());
            CHECK(t.doors().size() >= 4);
            // Random routes across the map all resolve.
            Rng r(seed);
            int ok = 0;
            std::vector<Vec2> path;
            for (int k = 0; k < 30; k++) {
                Vec2 a = nav.centerOf(mainIdx[r.nextInt(static_cast<int>(mainIdx.size()))]);
                Vec2 b = nav.centerOf(mainIdx[r.nextInt(static_cast<int>(mainIdx.size()))]);
                ok += nav.findPath(a, b, path, nullptr, 40000) ? 1 : 0;
            }
            CHECK_MSG(ok == 30, "%s: %d/30 paths", t.mapName().c_str(), ok);
            // Player and every enemy start on that space, enemies away from the player.
            CHECK(nav.componentAt(t.player().x, t.player().y) == main);
            for (Enemy& e : t.enemies()) {
                CHECK(nav.componentAt(e.x, e.y) == main);
                CHECK(t.isFree(e.x, e.y, e.radius));
            }
        }
    }
}

TEST(enemies_navigate_layouts_without_clipping_or_sticking) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 500 + layout, true);
        t.player().health = 1e9;  // keep the simulation going
        // Everyone hears about the player: the whole squad converges.
        for (Enemy& e : t.enemies()) {
            e.aw.alarm();
            e.hasLkp = true;
            e.lkp = {t.player().x, t.player().y};
            e.lkpAge = 0;
        }
        std::vector<Vec2> start;
        for (Enemy& e : t.enemies()) {
            start.push_back({e.x, e.y});
        }
        int clipped = 0;
        const auto t0 = std::chrono::steady_clock::now();
        t.run(40.0, {}, [&] {
            for (Enemy& e : t.enemies()) {
                if (!e.dead && !t.isFree(e.x, e.y, e.radius - 1)) {
                    clipped++;
                }
            }
        });
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 2400.0;
        int moved = 0;
        for (size_t i = 0; i < t.enemies().size(); i++) {
            Enemy& e = t.enemies()[i];
            if (std::hypot(e.x - start[i].x, e.y - start[i].y) > 300) {
                moved++;
            }
        }
        std::printf("    %-9s %zu enemies, %d moved >300 units in 40 s, %d clipping frames, %.2f ms/frame sim\n",
                    t.mapName().c_str(), t.enemies().size(), moved, clipped, ms);
        CHECK(ms < 4.0);  // simulation (AI, hearing, paths) stays cheap
        CHECK(clipped == 0);
        CHECK(moved >= static_cast<int>(t.enemies().size()) * 3 / 4);
    }
}

// ============================================================
// ASSETS
// ============================================================

TEST(all_sound_assets_exist_and_decode) {
    const char* files[] = {
        "gunshot.wav", "gun-reload.wav",
        "sounds/step_1.wav", "sounds/step_2.wav", "sounds/step_3.wav", "sounds/step_4.wav", "sounds/step_5.wav",
        "sounds/step_6.wav", "sounds/pistol_shot.wav", "sounds/suppressed_shot.wav", "sounds/gunshot_far.wav",
        "sounds/enemy_reload_1.wav", "sounds/enemy_reload_2.wav", "sounds/mag_click.wav", "sounds/explosion.wav",
        "sounds/door_open.wav", "sounds/door_kick.wav", "sounds/door_slam.wav", "sounds/pain_1.wav",
        "sounds/pain_2.wav", "sounds/pain_3.wav", "sounds/pain_4.wav", "sounds/death_1.wav", "sounds/death_2.wav",
        "sounds/radio_static_1.wav", "sounds/radio_static_2.wav", "sounds/radio_static_3.wav",
    };
    const char* voices[] = {"target_engaged", "call_for_backup", "cover_me", "go_go_go", "hold", "look_out",
                            "reloading", "suppressing_fire", "watch_my_back", "get_down", "medic", "target_destroyed"};
    std::vector<std::string> all(std::begin(files), std::end(files));
    for (const char* v : voices) {
        all.push_back(std::string("sounds/vo_") + v + ".wav");
        all.push_back(std::string("sounds/radio_") + v + ".wav");
    }
    SetTraceLogLevel(LOG_WARNING);
    int decoded = 0;
    for (const std::string& f : all) {
        std::string path = "assets/" + f;
        Wave w = LoadWave(path.c_str());
        bool ok = IsWaveValid(w) && w.frameCount > 1000;
        CHECK_MSG(ok, "%s", path.c_str());
        decoded += ok;
        UnloadWave(w);
    }
    std::printf("    %d/%zu sound files decoded\n", decoded, all.size());
}

// ============================================================

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const TestCase& tc : registry()) {
        if (filter && std::string(tc.name).find(filter) == std::string::npos) {
            continue;
        }
        int before = g_failures;
        std::printf("[ RUN  ] %s\n", tc.name);
        tc.fn();
        std::printf("[ %s ] %s\n", g_failures == before ? " OK " : "FAIL", tc.name);
        run++;
    }
    std::printf("\n%d tests, %d checks, %d failures\n", run, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
