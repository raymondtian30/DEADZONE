// Headless tests for the stealth / AI / audio systems.
//
//   make test
//
// Unit tests cover the pure modules (sound model, awareness, navigation);
// scenario tests drive the real Game simulation (no window, no audio
// device) on small hand-built maps and on every generated layout.

#include "core/WaitRing.h"
#include "core/Hints.h"
#include "core/Objectives.h"
#include "core/FontFiles.h"
#include "core/ToneMap.h"
#include <iterator>
#include <regex>
#include <algorithm>
#include "gfx/ClassicAtmosphere.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <cstring>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "platform/RendererSelection.h"
#include "platform/ogre/OgreModes.h"
#include "core/VoiceLimiter.h"
#include "core/Parallel.h"
#include "core/MagWords.h"
#include "ai/Awareness.h"
#include "ai/NavGrid.h"
#include "ai/SoundModel.h"
#include "audio/Audio.h"
#include "core/Balance.h"
#include "core/Morale.h"
#include "core/Ragdoll.h"
#include "core/Inventory.h"
#include "core/Pack.h"
#include "core/UiEase.h"
#include "core/SmithStats.h"
#include "core/StatusPalette.h"
#include "core/TextFit.h"
#include "core/Settings.h"
#include "core/WheelSteps.h"
#include "core/Mix.h"
#include "core/Music.h"
#include "core/Mirror.h"
#include "core/HeldInput.h"
#include "core/Gamepad.h"
#include "world/Materials.h"
#include "core/ListScroll.h"
#include "game/Game.h"
#include "game/WorldEffects.h"
#include "game/WorldSprites.h"
#include "game/HeliMesh.h"
#include "gfx/MeleePose.h"
#include "gfx/AttachModels.h"
#include "gfx/GltfLoader.h"
#include "gfx/GunModels.h"
#include "gfx/HeldGunMesh.h"
#include "gfx/HeldGunCases.h"
#include "platform/ogre/OgreSpace.h"
#include "platform/ogre/AxisFixture.h"
#include "platform/ogre/WorldGroups.h"
#include "platform/ogre/FirstPerson.h"
#include "core/DustMotes.h"
#include "gfx/FloorPaint.h"
#include "gfx/ProceduralMaterial.h"
#include "platform/ogre/MaterialImages.h"
#include "platform/ogre/MaterialBoard.h"
#include "platform/ogre/WorldLighting.h"
#include "platform/ogre/WorldFog.h"
#include "platform/ogre/WorldSky.h"
#include "platform/ogre/WorldWet.h"
#include "platform/ogre/ColourRamp.h"
#include "platform/ogre/LensReference.h"
#include "platform/ogre/ShadowPlan.h"
#include "gfx/Model3D.h"
#include "game/RayMath.h"
#include "gfx/WorldModel.h"
#include "gfx/WorldBillboard.h"
#include "gfx/SoldierGpu.h"
#include "gfx/Raster3D.h"
#include "world/MapGenerator.h"

#include "TestRunner.h"
#include "world/WarehouseRoof.h"
#include "GameTest.h"
#include "MeshHash.h"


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

TEST(the_bundled_typeface_loads_before_system_fonts) {
    for (bool bold : {false, true}) {
        std::vector<std::string> c = fontfiles::candidates("assets", bold);
        CHECK(c.size() > 2);
        CHECK(c[0] == std::string(bold ? "assets/fonts/bold.ttf" : "assets/fonts/regular.ttf"));  // player override
        CHECK(c[1] == std::string("assets/") + (bold ? fontfiles::kBundledBold : fontfiles::kBundledRegular));
        for (size_t i = 2; i < c.size(); ++i) {
            CHECK(c[i].rfind("assets/", 0) != 0);  // only system fallbacks after the bundled face
        }
        // The bundled file is in the repo and is a TrueType font.
        std::ifstream f(c[1], std::ios::binary);
        unsigned char magic[4] = {};
        f.read(reinterpret_cast<char*>(magic), 4);
        CHECK(f.good());
        CHECK(magic[0] == 0 && magic[1] == 1 && magic[2] == 0 && magic[3] == 0);
    }
    std::ifstream licence("assets/fonts/OFL.txt");
    std::string first;
    std::getline(licence, first);
    CHECK(first.find("Barlow") != std::string::npos);
}

TEST(dense_fog_blends_the_sky_most_at_the_horizon) {
    w3d::View v;
    worldsky::Params p = worldsky::fromView(v);
    for (int i = 0; i < 3; ++i) {
        p.top[i] = p.horizon[i] = 1;
        p.fog[i] = p.sunCol[i] = 0;
    }
    p.sunDisc = p.stars = 0;
    float horizon[3], overhead[3];
    worldsky::colour(p, {1, 0, 0}, horizon);
    CHECK(horizon[0] > 0.99f);
    p.fogDensity = 0.00057f;
    worldsky::colour(p, {1, 0, 0}, horizon);
    worldsky::colour(p, {0, 1, 0}, overhead);
    CHECK(horizon[0] < 0.1f);
    CHECK(overhead[0] > horizon[0] && overhead[0] < 0.5f);
}

TEST(successive_damage_does_not_restart_the_player_grunt) {
    GameTest t(0, 1, false, true);
    t.hurt(0, 0, false);
    CHECK(t.painCooldown() == 0);
    t.hurt(10, 0, false);
    CHECK(t.painCooldown() == 1.5);
    t.run(0.25);
    const double remaining = t.painCooldown();
    t.hurt(10, 0, false);
    CHECK(remaining > 0 && remaining < 1.5 && t.painCooldown() == remaining);
    t.run(2);
    t.hurt(10, 0, false);
    CHECK(t.painCooldown() == 1.5);
}

TEST(lethal_contacts_add_one_delayed_low_cue_to_the_contact_tick) {
    GameTest t(0, 1, false, true);
    const int before = t.audio.toneRequests();
    t.hitSoundFor(false);
    t.hitSoundFor(true);
    CHECK(t.audio.toneRequests() == before);
    t.hitSoundFor(false, true);
    CHECK(t.audio.toneRequests() == before + 1);
    t.hitSoundFor(true, true);
    CHECK(t.audio.toneRequests() == before + 2);
    CHECK(t.hitMarkerHead());
}

TEST(held_input_uses_current_movement_and_alternate_fire_bindings) {
    settings::Settings settings;
    settings.rebind(settings::ACT_FORWARD, 'Z');
    settings.rebind(settings::ACT_FIRE_ALT, '7');
    auto held = heldInput(settings, [](int key) { return key == 'Z' || key == '7'; });
    CHECK(held.forward && held.spaceHeld);
    CHECK(!held.back && !held.fireHeld && !held.aimHeld);
    held = heldInput(settings, [](int key) { return key == 'W'; });
    CHECK(!held.forward);
}

TEST(mesh_hash_covers_each_field_and_index_order) {
    using V = w3d::Vert;
    w3d::MeshData mesh;
    mesh.v.resize(2);
    mesh.idx = {0, 1};
    const auto reference = meshHash(mesh);
    for (auto field : {&V::x, &V::y, &V::z, &V::nx, &V::ny, &V::nz, &V::mat, &V::glow, &V::u, &V::v, &V::modelTex}) {
        auto changed = mesh;
        ++(changed.v[0].*field);
        CHECK(meshHash(changed) != reference);
    }
    for (auto field : {&V::r, &V::g, &V::b, &V::a}) {
        auto changed = mesh;
        ++(changed.v[0].*field);
        CHECK(meshHash(changed) != reference);
    }
    std::reverse(mesh.idx.begin(), mesh.idx.end());
    CHECK(meshHash(mesh) != reference);
}

// Texture layers are numbered in first-use order, so the hash follows the path a layer names, not its number.
TEST(mesh_hash_names_texture_layers_by_path) {
    w3d::MeshData mesh;
    mesh.v.resize(1);
    mesh.idx = {0};
    const std::vector<std::string> ab{"a.png", "b.png"}, ba{"b.png", "a.png"};
    auto hashAt = [&](float modelTex, const std::vector<std::string>& paths) {
        mesh.v[0].modelTex = modelTex;
        return meshHash(mesh, paths);
    };
    CHECK(hashAt(1, ab) == hashAt(0, ba));     // b.png in either slot
    CHECK(hashAt(-3, ab) == hashAt(-2, ba));   // cutout b.png in either slot
    CHECK(hashAt(0, ab) != hashAt(0, ba));     // a different texture
    CHECK(hashAt(0, ab) != hashAt(-2, ab));    // the same texture, cut out
    CHECK(hashAt(-1, ab) != hashAt(0, ab));    // the world material
    CHECK(hashAt(-1, ab) == hashAt(-1, ba));
    CHECK(hashAt(5, ab) != hashAt(6, ab));     // out of range: the raw value
}

TEST(voice_limiter_caps_concurrent_lines) {
    VoiceLimiter v(3);
    int started = 0;
    for (int i = 0; i < 10; i++) {
        started += v.request(i, VoiceLimiter::Callout, 500 + i * 10, 1.0) ? 1 : 0;
    }
    CHECK(started == 3);
    CHECK(v.active() == 3);
    v.update(1.1);
    CHECK(v.active() == 0);
    CHECK(v.request(20, VoiceLimiter::Callout, 500, 1.0));
}

TEST(voice_limiter_priority_and_distance) {
    VoiceLimiter v(3);
    CHECK(v.request(1, VoiceLimiter::Chatter, 900, 2.0));
    CHECK(v.request(2, VoiceLimiter::Callout, 300, 2.0));
    CHECK(v.request(3, VoiceLimiter::Callout, 700, 2.0));
    CHECK(!v.request(4, VoiceLimiter::Chatter, 800, 2.0));    // not clearly closer than the chatter playing (900)
    CHECK(v.request(5, VoiceLimiter::Callout, 200, 2.0));     // outranks the chatter
    CHECK(!v.request(6, VoiceLimiter::Callout, 650, 2.0));    // not clearly closer than the farthest callout (700)
    CHECK(v.request(7, VoiceLimiter::Callout, 100, 2.0));     // clearly closer: replaces the 700 one
    CHECK(v.request(8, VoiceLimiter::Urgent, 1000, 2.0));     // a death cry beats a callout even far away
    CHECK(v.active() == 3);
}

TEST(voice_limiter_speaker_never_overlaps_itself) {
    VoiceLimiter v(3);
    CHECK(v.request(1, VoiceLimiter::Callout, 300, 1.0));
    CHECK(!v.request(1, VoiceLimiter::Callout, 300, 1.0));
    CHECK(!v.request(1, VoiceLimiter::Chatter, 300, 1.0));
    CHECK(v.request(1, VoiceLimiter::Urgent, 300, 1.0));      // dying cuts off own callout
    CHECK(v.active() == 1);
}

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
    CHECK(suppressed < rifle / 3);        // a suppressor helps a lot ...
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
    CHECK(t > bal::ALERT_HOLD_AFTER_FIGHT);   // after a firefight he stays alert longer than after a noise (#129)
    while (a.state == AwareState::Suspicious && t < 600) {
        a.notSeeing(0.1);
        a.update(0.1);
        t += 0.1;
    }
    CHECK(a.state == AwareState::Suspicious);   // and never goes back to a calm patrol
}

// Taking cover behind a free-standing wall: the spot is on the far side of the wall from the player, at its edge,
// not out in the open on the player's side (#116).
TEST(cover_is_taken_behind_the_wall_not_on_the_players_side) {
    int behind = 0, found = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        GameTest t;
        t.setMap({{1500, 1600, 40, 400}});
        t.seedRand(seed);
        t.addEnemy(1350, 1800, 0, bal::Personality::Cautious);
        t.placePlayer(2200, 1800, cfg::kPi);
        Vec2 spot{};
        if (t.coverSpotFor(0, {2200, 1800}, 300, 1200, spot)) {
            ++found;
            behind += spot.x <= 1520;   // behind the wall or at its edge (the wall's player-side face is x 1540)
        }
    }
    CHECK(found >= 15);
    CHECK_MSG(behind == found, "%d of %d cover spots were on the player's side of the wall", found - behind, found);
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
    t.run(8.5, held(true));
    CHECK(t.player().x > 2900);
    CHECK_MSG(t.enemy(0).aw.state == AwareState::Unaware, "state %s susp %.1f",
              awareName(t.enemy(0).aw.state), t.enemy(0).aw.suspicion);
}

TEST(crouch_walking_close_behind_is_quiet) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Aggressive);
    t.placePlayer(1900, 1950, 0);  // 150 units behind
    t.run(11.0, held(true, true));
    CHECK(t.player().x > 2700);
    CHECK_MSG(t.enemy(0).aw.state == AwareState::Unaware, "state %s", awareName(t.enemy(0).aw.state));
}

TEST(crouching_with_the_gun_away_makes_no_footstep_noise_at_all) {
    // Right behind a soldier who is facing away: crouch-walking with the gun away (blade ready) is silent.
    GameTest quiet;
    quiet.setMap({});
    quiet.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Cautious);
    quiet.placePlayer(2300, 1950, 0);
    quiet.holster();
    quiet.run(1.0, held(false, true));      // settle into the crouch
    quiet.placePlayer(2300, 1950, 0);
    quiet.run(2.0, held(true, true));
    CHECK(quiet.heardT() == 0);
    CHECK(quiet.enemy(0).aw.state == AwareState::Unaware);
    CHECK(!quiet.enemy(0).hasHeard);
    GameTest loud;                          // the same walk as a sprint (gun away too) is heard this close, whatever the wind does
    loud.setMap({});
    loud.addEnemy(2400, 1800, -cfg::kPi / 2, bal::Personality::Cautious);
    loud.placePlayer(2300, 1950, 0);
    loud.holster();
    loud.run(2.0, held(true, false, true));
    CHECK(loud.enemy(0).hasHeard || loud.heardT() > 0);
}

TEST(the_compound_bar_reads_stealth_with_the_alert_bar_until_it_fills) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1800, 0, bal::Personality::Cautious);
    t.placePlayer(1000, 1800, 0);
    CHECK(!t.compound().raiding && t.compound().suspicion < 0.01);
    t.enemy(0).aw.alarm();                                           // one alert soldier is not a raid any more
    CHECK(!t.compound().raiding && t.compound().suspicion < 0.01);
    t.game.addAlert(0.4);
    CHECK(!t.compound().raiding && std::fabs(t.compound().suspicion - 0.4) < 0.01);
    t.game.addAlert(0.7);                                            // full (capped at 1): the raid is on
    CHECK(t.compound().raiding && t.alertBar() == 1.0);
}

TEST(a_shot_raises_the_alert_bar_by_how_close_the_nearest_soldier_is_and_alerts_those_in_range) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1000 + bal::ALERT_SHOT_LOUD_RADIUS * 0.5, 1800, cfg::kPi, bal::Personality::Cautious);   // half the radius off
    t.addEnemy(1000 + bal::ALERT_SHOT_LOUD_RADIUS + 400, 1800, cfg::kPi, bal::Personality::Cautious);   // out of earshot
    t.alertNoise(1000, 1800, bal::ALERT_SHOT_LOUD, bal::ALERT_SHOT_LOUD_RADIUS);
    CHECK_MSG(std::fabs(t.alertBar() - bal::ALERT_SHOT_LOUD * 0.5) < 1e-6, "bar %.3f", t.alertBar());
    CHECK(t.enemy(0).aw.atLeast(AwareState::Alert) && t.enemy(0).hasHeard);   // heard it: alert, off to look
    CHECK(std::hypot(t.enemy(0).heardPos.x - 1000, t.enemy(0).heardPos.y - 1800) < 25 + bal::ALERT_SHOT_LOUD_RADIUS * 0.5 * 0.12 + 1);
    CHECK(t.enemy(1).aw.state == AwareState::Unaware);              // too far: never heard it

    // Closer is worse; nobody in range adds nothing; suppressed adds far less than loud from the same spot.
    GameTest near;
    near.setMap({});
    near.placePlayer(1000, 1800, 0);
    near.addEnemy(1100, 1800, cfg::kPi, bal::Personality::Cautious);
    near.alertNoise(1000, 1800, bal::ALERT_SHOT_LOUD, bal::ALERT_SHOT_LOUD_RADIUS);
    const double loud = near.alertBar();
    CHECK(loud > bal::ALERT_SHOT_LOUD * 0.9 && loud > t.alertBar());
    GameTest quiet;
    quiet.setMap({});
    quiet.placePlayer(1000, 1800, 0);
    quiet.addEnemy(1100, 1800, cfg::kPi, bal::Personality::Cautious);
    quiet.alertNoise(1000, 1800, bal::ALERT_SHOT_SUPPRESSED, bal::ALERT_SHOT_SUPPRESSED_RADIUS);
    CHECK(quiet.alertBar() > 0 && quiet.alertBar() < loud * 0.2);
    quiet.setAlertBar(0);
    quiet.alertNoise(5000, 1800, bal::ALERT_SHOT_SUPPRESSED, bal::ALERT_SHOT_SUPPRESSED_RADIUS);
    CHECK(quiet.alertBar() == 0);

    // Through the real trigger: an unsuppressed shot near a soldier.
    GameTest fire;
    fire.setMap({});
    fire.placePlayer(1000, 1800, 0);
    fire.addEnemy(1600, 1800, cfg::kPi, bal::Personality::Cautious);
    fire.game.pressTrigger();
    fire.run(0.1);
    CHECK_MSG(fire.alertBar() > 0.05, "bar after a shot %.3f", fire.alertBar());
}

// Gunplay (#151): the last round does not start a reload by itself; the next pull clicks and then reloads.
TEST(the_last_round_does_not_start_a_reload_and_the_next_pull_does) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Player& p = t.me();
    p.mag[0] = 1;
    p.reserve[0] = 60;
    t.readyGun();
    t.game.pressTrigger();
    t.run(0.5);
    CHECK(p.mag[0] == 0);
    CHECK_MSG(!p.reloading, "reload started on its own after the last round");
    CHECK(!p.reloading);
    t.readyGun();
    t.game.pressTrigger();
    t.run(0.05);
    CHECK_MSG(p.reloading, "a pull on the empty gun did not start the reload");
    CHECK(p.mag[0] == 0);
}

TEST(an_empty_pull_with_no_spare_ammo_says_no_ammo_and_does_not_reload) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Player& p = t.me();
    p.mag[0] = 0;
    p.reserve[0] = 0;
    t.readyGun();
    t.game.pressTrigger();
    t.run(0.05);
    CHECK(!p.reloading);
    CHECK_MSG(t.hudMsg() == "NO AMMO", "message '%s'", t.hudMsg().c_str());
}

TEST(switching_guns_with_the_trigger_held_lets_the_next_empty_gun_click) {
    GameTest t;
    t.setDryClicked(true);   // the first gun ran dry under a held trigger and has clicked
    t.select(1);
    CHECK(!t.dryClicked());
}

TEST(held_auto_fire_that_empties_a_reloaded_magazine_clicks_and_reloads_again) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Player& p = t.me();
    for (int i = 0; i < 3 && t.mode() != loadout::AUTO; i++) {
        t.cycleMode();
    }
    CHECK(t.mode() == loadout::AUTO);
    p.mag[0] = 1;
    p.reserve[0] = 60;
    t.setDryClicked(true);   // the trigger has been held since it clicked on the last magazine
    t.readyGun();
    InputState held;
    held.fireHeld = true;
    t.run(0.05, held);       // the one round goes
    CHECK(p.mag[0] == 0);
    t.readyGun();            // the fire delay runs on the wall clock; skip it
    t.run(0.05, held);       // the gun runs dry again under the same held trigger
    CHECK_MSG(p.reloading, "mag %d, reserve %d: the empty gun neither clicked nor reloaded", p.mag[0], p.reserve[0]);
}

// A burst with the mouse pulled down against it ends on target and stays there; with no help from the mouse the
// muzzle settles part of the way back (#122).
// Recoil follows each family's pattern (#118): two bursts with different luck trace nearly the same path, and the AK
// swings much wider sideways than the M4.
TEST(each_gun_family_kicks_in_its_own_learnable_pattern) {
    auto burst = [](int weapon, uint64_t seed, std::vector<double>& side) {
        GameTest t;
        t.setMap({});
        loadout::Loadout k;
        k.primary = weapon;
        t.applyKit(k);
        t.select(0);
        t.placePlayer(1000, 1800, 0);
        t.seedRand(seed);
        const double a0 = t.player().angle;
        side.clear();
        for (int i = 0; i < 10; ++i) {
            t.me().mag[0] = 30;
            t.shoot();
            t.run(0.1);
            side.push_back(t.player().angle - a0);
        }
    };
    std::vector<double> ak1, ak2, m4;
    burst(loadout::AK, 3, ak1);
    burst(loadout::AK, 99, ak2);
    burst(loadout::M4, 3, m4);
    double widest = 0, apart = 0, m4widest = 0;
    for (size_t i = 0; i < ak1.size(); ++i) {
        widest = std::max(widest, std::fabs(ak1[i]));
        apart = std::max(apart, std::fabs(ak1[i] - ak2[i]));
        m4widest = std::max(m4widest, std::fabs(m4[i]));
    }
    CHECK_MSG(apart < widest * 0.5, "two AK bursts differ by %.4f of a %.4f swing", apart, widest);
    CHECK_MSG(widest > m4widest * 1.3, "AK swing %.4f, M4 %.4f", widest, m4widest);
}

TEST(recoil_recovery_only_returns_the_climb_you_did_not_pull_down) {
    auto burst = [](bool compensate, double* peakPitch, double* endAngle, double* startAngle) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        for (int i = 0; i < 3 && t.mode() != loadout::AUTO; i++) {
            t.cycleMode();
        }
        t.me().mag[0] = 30;
        t.readyGun();
        t.seedRand(7);
        const double pitch0 = t.player().pitch;
        *startAngle = t.player().angle;
        InputState held;
        held.fireHeld = true;
        t.run(0.6, held);
        t.release();
        t.run(0.2);   // the kick dies away; recovery waits until 0.3 s after the last round
        *peakPitch = t.player().pitch - pitch0;
        if (compensate) {   // pull straight back to where the burst began, both ways
            t.look(-(t.player().angle - *startAngle) / cfg::MOUSE_SENS, (t.player().pitch - pitch0) / (cfg::MOUSE_SENS * t.game.settings().verticalSens));
        }
        t.run(1.5);
        *endAngle = t.player().angle;
        return t.player().pitch - pitch0;
    };
    double peak = 0, endA = 0, startA = 0;
    const double heldDown = burst(true, &peak, &endA, &startA);
    CHECK_MSG(std::fabs(heldDown) < 0.004, "a controlled burst ends %.4f rad off its start", heldDown);
    CHECK(std::fabs(endA - startA) < 0.004);
    const double free = burst(false, &peak, &endA, &startA);
    CHECK_MSG(free > 0.002 && free < peak * 0.9, "climbed %.4f, %.4f left", peak, free);   // settled part way back
}

TEST(a_new_round_owes_no_recoil_from_a_burst_cut_short) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    for (int i = 0; i < 3 && t.mode() != loadout::AUTO; i++) {
        t.cycleMode();
    }
    t.me().mag[0] = 30;
    t.readyGun();
    InputState held;
    held.fireHeld = true;
    t.run(0.4, held);
    t.release();
    t.resetRoundForTest();
    const double a0 = t.player().angle, p0 = t.player().pitch;
    t.run(1.5);
    CHECK(std::fabs(t.player().angle - a0) < 1e-6);
    CHECK(std::fabs(t.player().pitch - p0) < 1e-6);
}

// A burst widens the cone round by round and resting the trigger closes it; single rounds cluster toward the middle
// of the cone (#124).
TEST(spread_blooms_through_a_burst_and_rounds_cluster_in_the_middle) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.seedRand(11);
    const double base = t.wdef().spread;
    CHECK(base > 0);
    // Deviation of each round from the middle of the sample (the muzzle sits off the eye line by a fixed angle).
    auto sample = [&](double bloomEach, std::vector<double>& out) {
        out.clear();
        for (int i = 0; i < 400; ++i) {
            t.me().mag[0] = 30;
            t.bloomRef() = bloomEach;
            t.bullets().clear();
            t.shoot();
            if (!t.bullets().empty()) out.push_back(t.bullets().back().angle);
        }
        double mean = 0;
        for (double a : out) mean += a / out.size();
        for (double& a : out) a = std::fabs(a - mean);
    };
    std::vector<double> rest, tail;
    sample(0.0, rest);
    sample(bal::BLOOM_MAX, tail);
    CHECK(rest.size() == 400 && tail.size() == 400);
    double mRest = 0, mTail = 0;
    int inner = 0;
    for (double d : rest) {
        mRest += d / rest.size();
        inner += d < base * 0.5;
    }
    for (double d : tail) mTail += d / tail.size();
    CHECK_MSG(mTail > mRest * 1.8, "rest %.5f, burst tail %.5f", mRest, mTail);
    CHECK_MSG(inner > 260, "%d of 400 in the inner half of the cone", inner);   // uniform would be about 200
    // A burst builds it up to the cap; a rest closes it.
    t.bloomRef() = 0;
    for (int i = 0; i < 20; ++i) {
        t.me().mag[0] = 30;
        t.shoot();
    }
    CHECK(std::fabs(t.bloomRef() - bal::BLOOM_MAX) < 1e-12);
    t.run(0.6);
    CHECK(t.bloomRef() < 0.1);
}

// #162: the muzzle flash takes its shape from the muzzle device, is built in 3D at the muzzle (smaller on screen when
// the muzzle is further from the eye), turns and sizes itself per shot, and lights the gun for its frame.
TEST(muzzle_flash_follows_the_muzzle_device_and_is_sized_in_3d) {
    using muzzleflash::Shape;
    CHECK(muzzleflash::shapeFor(loadout::M4, attach::NONE, false) == Shape::Star);       // stock hider
    CHECK(muzzleflash::shapeFor(loadout::AK, attach::NONE, false) == Shape::SideJets);   // AK brake
    CHECK(muzzleflash::shapeFor(loadout::SHOTGUN, attach::NONE, false) == Shape::Round);
    CHECK(muzzleflash::shapeFor(loadout::LMG, attach::NONE, false) == Shape::Long);
    CHECK(muzzleflash::shapeFor(loadout::M4, attach::MUZZLE_BRAKE, false) == Shape::SideJets);
    CHECK(muzzleflash::shapeFor(loadout::M4, attach::COMPENSATOR, false) == Shape::Vented);
    CHECK(muzzleflash::shapeFor(loadout::M4, attach::LINEAR_COMP, false) == Shape::Forward);
    CHECK(muzzleflash::shapeFor(loadout::AK, attach::FLASH_HIDER, false) == Shape::Star);
    CHECK(muzzleflash::shapeFor(loadout::M4, attach::FLASH_HIDER, true) == Shape::Puff);
    CHECK(muzzleflash::lightBoost(Shape::Puff) == 0 && muzzleflash::lightBoost(Shape::Round) > muzzleflash::lightBoost(Shape::Star));

    // The shapes differ: a brake's flash reaches out sideways, a linear comp's forward, a suppressor's barely at all.
    auto extent = [](Shape s, m3::V3 axis) {
        std::vector<muzzleflash::Vert> v;
        muzzleflash::build(s, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, 0, 1, 1, v);
        double e = 0;
        for (const auto& p : v) e = std::max(e, std::fabs(m3::dot(p.p - m3::V3{0, 0, 1}, axis)));
        return e;
    };
    const m3::V3 side{1, 0, 0}, ahead{0, 0, 1};
    CHECK(extent(Shape::SideJets, side) > extent(Shape::Star, side) * 1.5);
    CHECK(extent(Shape::Forward, ahead) > extent(Shape::SideJets, ahead) * 1.5);
    CHECK(extent(Shape::Puff, side) < extent(Shape::Round, side) * 0.6);
    // A shot's own turn and scale change it.
    std::vector<muzzleflash::Vert> a, b;
    muzzleflash::build(Shape::Star, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, 0, 1, 1, a);
    muzzleflash::build(Shape::Star, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, 0.7, 1.15, 1, b);
    CHECK(a.size() == b.size() && std::fabs(a[1].p.x - b[1].p.x) > 1e-4);

    // In the game: built at the muzzle, so its on-screen size follows the muzzle's distance from the eye.
    GameTest t(0, 1);
    t.me().slotWeapon[t.me().weapon] = loadout::M4;
    t.fitMuzzle(attach::NONE);
    t.setSuppressed(false);
    CHECK(t.flashShape() == Shape::Star);
    auto pixelSpan = [&](double ads) {
        const auto tris = t.flashTris(ads);
        const m3::Camera cam = t.viewCam();
        double lo = 1e9, hi = -1e9, z = 0;
        for (const auto& v : tris) {
            const m3::V3 p = m3::project(v.p, cam);
            lo = std::min(lo, p.x);
            hi = std::max(hi, p.x);
            z += v.p.z / tris.size();
        }
        return std::make_pair(hi - lo, z);
    };
    const auto hip = pixelSpan(0), aimed = pixelSpan(1);
    CHECK(hip.first > 4 && aimed.first > 2);
    CHECK((hip.second < aimed.second) == (hip.first > aimed.first));   // nearer the eye, bigger on screen
    t.fitMuzzle(attach::MUZZLE_BRAKE);
    CHECK(t.flashShape() == Shape::SideJets);
    // The flash lights the gun for its frame.
    t.setMuzzle(0);
    const double dark = t.flashKeyLight();
    t.setMuzzle(0.045);
    CHECK(t.flashKeyLight() > dark + 0.2);
    t.setMuzzle(0);
}

// #152: spent cases come from the held gun's ejection port, several in the air at once in automatic fire, thrown
// each gun's own way; a revolver keeps its cases; the pump throws the shotgun's shell; the cases stay put in the
// world when the camera turns.
TEST(spent_cases_fly_from_the_ejection_port_several_at_once) {
    GameTest t(0, 1);
    auto fire = [&](int weapon, int shots) {
        t.brass().clear();
        t.me().slotWeapon[t.me().weapon] = weapon;
        for (int i = 0; i < shots; ++i) {
            t.me().mag[t.me().weapon] = 20;
            t.shoot();
        }
    };
    t.setAds(0);
    fire(loadout::M4, 5);
    CHECK(t.brass().alive() == 5);
    const brass::Case hip = t.brass().cases[0];
    CHECK(hip.kind == brass::Kind::Rifle && hip.x > 0 && hip.z > 0.1);   // right of the eye, in front of it
    CHECK(hip.vx > 1 && hip.vy > 0);                                       // out to the right and up
    t.setAds(1);
    fire(loadout::M4, 1);
    const brass::Case aimed = t.brass().cases[0];
    CHECK(std::hypot(aimed.x - hip.x, aimed.y - hip.y) > 0.03);   // the port moves with the gun
    t.setAds(0);
    fire(loadout::P90, 1);
    CHECK(t.brass().alive() == 1 && t.brass().cases[0].kind == brass::Kind::Pistol && t.brass().cases[0].vy < -0.5);
    fire(loadout::AUG, 1);
    CHECK(t.brass().cases[0].z < hip.z);   // a bullpup's port is back by the cheek
    fire(loadout::REVOLVER, 3);
    CHECK(t.brass().alive() == 0);
    fire(loadout::SHOTGUN, 1);
    CHECK(t.brass().alive() == 0);   // the shell stays in until the pump
    t.run(0.5);
    CHECK(t.brass().alive() == 1 && t.brass().cases[0].kind == brass::Kind::Shell);

    // In flight: they fall, and a turn of the view to the right swings them left.
    brass::Pool pool;
    pool.spawn(brass::Kind::Rifle, 0, 0, 1, 0, 0, 1, 0.0001, 0.5, 0.5, 0.5);
    pool.step(0.1, 0, 0, 0);
    CHECK(pool.cases[0].vy < -0.5 && std::fabs(pool.cases[0].x) < 0.05);
    pool.step(0.01, 0, 0.2, 0);
    CHECK(pool.cases[0].x < -0.15);
    pool.step(bal::BRASS_LIFE, 0, 0, 0);
    CHECK(pool.alive() == 0);
    for (int i = 0; i < bal::BRASS_POOL + 3; ++i) pool.spawn(brass::Kind::Rifle, 0, 0, 1, 1, 0, 0, 3, 0.5, 0.5, 0.5);
    CHECK(pool.alive() == bal::BRASS_POOL);   // full: the oldest makes way
}

// A tactical reload keeps the chambered round (30+1) and is quicker; from empty it is slower and ends at 30; an
// open-bolt belt gun never goes over its belt (#138).
TEST(magazine_reload_sounds_follow_the_reload_and_only_an_empty_one_releases_the_bolt) {
    constexpr int kOut = 1 << static_cast<int>(ReloadEvent::MagOut), kIn = 1 << static_cast<int>(ReloadEvent::MagIn);
    constexpr int kBolt = 1 << static_cast<int>(ReloadEvent::BoltRelease);
    // Steps the reload in fixed frames; returns the events played and checks they come in order, each at its share.
    auto run = [](int weapon, int startMag, int& events, double& total) {
        GameTest t(-1, 1, false, true);   // with sound: the recorded steps play
        t.setMap({});
        loadout::Loadout k;
        k.primary = weapon;
        t.applyKit(k);
        t.select(0);
        t.placePlayer(1000, 1800, 0);
        t.me().mag[0] = startMag;
        t.me().reserve[0] = 300;
        t.reloadKey();
        total = t.me().reloadTotal;
        CHECK(t.reloadStage() == 0 && t.reloadEvents() == 0);
        const double dt = 1.0 / 60;
        bool ordered = true;
        int last = 0;
        while (t.me().reloading) {
            const double share = (t.me().reloadT + dt) / total;
            t.stepReload(dt);
            const int now = t.reloadEvents();
            if (now != last) {
                // Mag out at about 0.18, mag in just before the seat at 0.84, the bolt at about 0.9.
                if ((now & kOut) && !(last & kOut)) ordered = ordered && share >= bal::RELOAD_MAGOUT_AT && share < 0.3;
                if ((now & kIn) && !(last & kIn)) ordered = ordered && (last & kOut) && share < bal::RELOAD_COMMIT && share > 0.6;
                if ((now & kBolt) && !(last & kBolt)) ordered = ordered && (last & kIn) && share >= bal::RELOAD_BOLT_AT;
                last = now;
            }
        }
        CHECK(ordered);
        events = last;
    };
    int tactical = 0, empty = 0, lmg = 0;
    double tTac = 0, tEmpty = 0, tLmg = 0;
    run(loadout::M4, 10, tactical, tTac);
    run(loadout::M4, 0, empty, tEmpty);
    run(loadout::LMG, 0, lmg, tLmg);
    CHECK(tactical == (kOut | kIn));           // a round still chambered: no bolt release
    CHECK(empty == (kOut | kIn | kBolt));      // from empty the bolt is let go
    CHECK(lmg == (kOut | kIn | kBolt));
    CHECK(tLmg > tTac);                        // the steps follow the longer reload, not a fixed clip
    // The families and the sets they borrow.
    CHECK(reloadFamilyFor(loadout::GunStyle::Carbine) == ReloadFamily::Rifle);
    CHECK(reloadFamilyFor(loadout::GunStyle::Lmg) == ReloadFamily::Lmg);
    CHECK(reloadFamilyFor(loadout::GunStyle::MachinePistol) == ReloadFamily::Pistol);
    CHECK(reloadFamilyBase(ReloadFamily::Lmg) == ReloadFamily::Rifle);
    CHECK(reloadFamilyBase(ReloadFamily::Smg) == ReloadFamily::Pistol);
    CHECK(reloadFamilyPitch(ReloadFamily::Lmg) < 1.0);
}

TEST(a_tactical_reload_keeps_a_round_chambered_and_is_quicker_than_from_empty) {
    auto reload = [](int weapon, int startMag, double* took) {
        GameTest t;
        t.setMap({});
        loadout::Loadout k;
        k.primary = weapon;
        t.applyKit(k);
        t.select(0);
        t.placePlayer(1000, 1800, 0);
        t.me().mag[0] = startMag;
        t.me().reserve[0] = 300;
        t.reloadKey();
        double time = 0;
        while (t.me().reloading && time < 20) {
            t.run(1.0 / 60);
            time += 1.0 / 60;
        }
        *took = time;
        return t.me().mag[0];
    };
    const int m4 = loadout::M4;
    const int saw = loadout::LMG;
    const int ms = loadout::def(m4).magSize;
    double tactical = 0, empty = 0, belt = 0;
    CHECK(reload(m4, 10, &tactical) == ms + 1);
    CHECK(reload(m4, 0, &empty) == ms);
    CHECK_MSG(empty > tactical * 1.15, "empty %.2f s, tactical %.2f s", empty, tactical);
    CHECK(reload(saw, 20, &belt) == loadout::def(saw).magSize);
    // A bolt gun fired and not yet cycled has a spent case in the chamber: no extra round, and the bolt is worked.
    GameTest b;
    b.setMap({});
    loadout::Loadout k;
    k.primary = loadout::SNIPER;
    b.applyKit(k);
    b.select(0);
    b.placePlayer(1000, 1800, 0);
    const int bms = loadout::def(loadout::SNIPER).magSize;
    b.me().mag[0] = bms - 1;
    b.me().reserve[0] = 30;
    b.setBoltOwed(true);
    b.reloadKey();
    CHECK(b.me().reloadEmpty);
    for (int i = 0; i < 600 && b.me().reloading; ++i) b.run(1.0 / 60);
    CHECK(b.me().mag[0] == bms);
}

// Each gun raises its sights in its own time: a pistol quickest, a carbine next, the M82 slowest (#125).
TEST(each_gun_raises_its_sights_in_its_own_time) {
    auto timeUp = [](int weapon, double* expected) {
        GameTest t;
        t.setMap({});
        loadout::Loadout k;
        k.primary = weapon;
        t.applyKit(k);
        t.select(0);
        t.placePlayer(1000, 1800, 0);
        *expected = loadout::adsTime(weapon) / t.wdef().adsSpeed;
        InputState aim;
        aim.aimHeld = true;
        double time = 0, half = -1;
        while (t.adsNow() < 0.999 && time < 3) {
            t.run(1.0 / 60, aim);
            time += 1.0 / 60;
            if (half < 0 && t.adsNow() >= 0.5) half = time;
        }
        CHECK_MSG(half > *expected * 0.4 && half < *expected * 0.6 + 1.0 / 60, "half way at %.3f of %.3f s", half, *expected);
        return time;
    };
    double ePistol = 0, eCarbine = 0, eM82 = 0;
    const double pistol = timeUp(loadout::M9, &ePistol), carbine = timeUp(loadout::M4, &eCarbine), m82 = timeUp(loadout::M82, &eM82);
    CHECK_MSG(std::fabs(pistol - ePistol) < 2.0 / 60, "pistol %.3f, expected %.3f", pistol, ePistol);
    CHECK_MSG(std::fabs(carbine - eCarbine) < 2.0 / 60, "carbine %.3f, expected %.3f", carbine, eCarbine);
    CHECK_MSG(std::fabs(m82 - eM82) < 2.0 / 60, "M82 %.3f, expected %.3f", m82, eM82);
    CHECK(pistol < carbine && carbine < m82);
}

// Out of a sprint the gun takes its sprint-to-fire time to come up: a click mid-sprint fires once it is up, not
// before; aiming waits too (#132).
TEST(a_shot_out_of_a_sprint_waits_for_the_gun_to_come_up) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.me().mag[0] = 30;
    t.readyGun();
    InputState run;
    run.forward = true;
    run.sprint = true;
    t.run(1.0, run);
    CHECK(t.player().sprinting);
    const double delay = loadout::sprintToFire(t.player().slotWeapon[0]);
    const int before = t.shotsFired();
    InputState fire = run;
    fire.fireHeld = true;
    t.game.setInput(fire);
    t.click();   // the trigger pulled at a full run
    double time = 0;
    while (t.shotsFired() == before && time < 1.0) {
        t.run(1.0 / 60, fire);
        time += 1.0 / 60;
        CHECK(!t.player().sprinting);   // the pull ends the sprint
    }
    CHECK_MSG(t.shotsFired() == before + 1, "no round came out of the sprint");
    CHECK_MSG(time >= delay - 1.0 / 60 && time <= delay + 2.0 / 60, "fired %.3f s after the pull, delay %.3f", time, delay);
    // Aiming out of a sprint waits as well.
    GameTest a;
    a.setMap({});
    a.placePlayer(1000, 1800, 0);
    a.run(1.0, run);
    InputState aim;
    aim.forward = true;
    aim.aimHeld = true;
    a.run(delay * 0.5, aim);
    CHECK(a.adsNow() == 0.0);
}

// Switching guns takes the new gun's draw time: no round and no sights until it is up (#130).
// A pull that never became a shot is not kept for later: tap fire at a run and keep running, and nothing goes off
// when you stop; a pull queued while a gun comes up does not use the medkit taken out meanwhile (#132/#130 review).
TEST(a_queued_pull_is_dropped_when_it_no_longer_applies) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.me().mag[0] = 30;
    t.readyGun();
    InputState run;
    run.forward = true;
    run.sprint = true;
    t.run(1.0, run);
    const int before = t.shotsFired();
    InputState tap = run;
    tap.fireHeld = true;
    t.game.setInput(tap);
    t.click();
    t.run(1.0 / 60, tap);
    t.release();
    t.run(3.0, run);      // let go and kept sprinting
    t.run(1.0);           // then stopped
    CHECK_MSG(t.shotsFired() == before, "%d phantom rounds", t.shotsFired() - before);
    // A pull during a swap, then the medkit taken out: the medkit is not used.
    GameTest m;
    m.setMap({});
    m.placePlayer(1000, 1800, 0);
    m.player().health = 50;
    const int kits = m.player().medkits;
    m.selectKey(1);
    InputState fire;
    fire.fireHeld = true;
    m.game.setInput(fire);
    m.click();
    m.medkitKey();
    m.run(1.5, fire);
    CHECK(m.player().medkits == kits);
    // Out of the holster the gun is drawn, not instantly ready.
    GameTest h;
    h.setMap({});
    h.placePlayer(1000, 1800, 0);
    h.game.toggleHolster();
    h.game.toggleHolster();
    CHECK(h.swapLeft() > 0.0);
}

TEST(a_gun_switched_to_fires_only_once_it_is_drawn) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.me().mag[1] = 15;
    t.readyGun();
    t.selectKey(1);
    CHECK(t.player().weapon == 1);
    const double draw = loadout::drawTime(t.player().slotWeapon[1]);
    const int before = t.shotsFired();
    InputState fire;
    fire.fireHeld = true;
    fire.aimHeld = true;
    double time = 0;
    while (t.shotsFired() == before && time < 2.0) {
        t.game.setInput(fire);
        t.click();
        CHECK(time >= draw || t.adsNow() == 0.0);
        t.run(1.0 / 60, fire);
        time += 1.0 / 60;
        t.release();
    }
    CHECK(t.shotsFired() == before + 1);
    CHECK_MSG(time >= draw - 1.0 / 60 && time <= draw + 2.0 / 60, "first round %.3f s after the switch, draw %.3f", time, draw);
    // Pressing the key of the gun already in hand costs nothing.
    t.selectKey(1);
    CHECK(t.swapLeft() == 0.0);
}

// Soldiers react to a frag only when they notice it, each after his own moment, and get away even from a corner
// (#171).
// A frag cooks from the moment the pin is pulled, held too long it goes off in hand, and an underhand toss lands
// well short of an overhand throw (#166).
TEST(a_frag_cooks_in_hand_and_an_underhand_toss_lands_short) {
    auto hold = [](double seconds, bool under, double* fuseLeft, double* hp, double* landedAt) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        t.clearAllSoldiers();
        t.player().util[loadout::UTIL_FRAG] = 1;
        t.holdUtility(loadout::UTIL_FRAG);
        InputState in;
        in.aimHeld = under;
        in.fireHeld = true;
        t.game.setInput(in);
        t.click();
        t.run(seconds, in);
        t.release();
        *fuseLeft = t.grenades().empty() ? -1 : t.grenades()[0].fuse;
        *landedAt = 0;
        for (int i = 0; i < 60 && !t.grenades().empty(); ++i) {
            *landedAt = t.grenades()[0].x - 1000;
            t.run(1.0 / 60);
        }
        t.run(1.0);
        *hp = t.player().health;
    };
    double fuse = 0, hp = 0, far = 0, near = 0, x = 0;
    hold(1.5, false, &fuse, &hp, &far);
    CHECK_MSG(fuse > 0.5 && fuse < 0.9, "%.2f s of fuse left after a 1.5 s cook", fuse);
    hold(2.4, false, &fuse, &hp, &x);
    CHECK(hp < 100);   // went off in hand
    hold(0.3, true, &fuse, &hp, &near);
    hold(0.3, false, &fuse, &hp, &far);
    CHECK_MSG(near < far * 0.7, "underhand %.0f, overhand %.0f", near, far);
}

TEST(soldiers_run_from_a_grenade_they_notice_and_escape_corners) {
    auto fled = [](double facing, bool blind) {
        GameTest t;
        t.setMap({});
        t.clearAllSoldiers();
        t.addEnemy(1500, 1500, facing, bal::Personality::Cautious);
        t.enemy(0).blindT = blind ? 10 : 0;
        t.placePlayer(3000, 3000, 0);
        t.addGrenade(loadout::UTIL_FRAG, 1800, 1500, 2.0);   // 300 units to his east, lying still (no bounce)
        bool any = false;
        for (int i = 0; i < 90; ++i) {
            t.run(1.0 / 60);
            any = any || t.enemy(0).tactic == Tactic::Flee;
        }
        return any;
    };
    CHECK(fled(0.0, false));             // facing it
    CHECK(!fled(cfg::kPi, false));       // his back to it, and it made no sound
    CHECK(!fled(0.0, true));             // blinded
    // In a room corner with the grenade between him and the way out: he never runs past it toward the door.
    GameTest c;
    c.setMap({{1000, 1000, 600, 20}, {1000, 1000, 20, 600}, {1580, 1000, 20, 400}, {1000, 1580, 400, 20}});
    c.clearAllSoldiers();
    c.addEnemy(1060, 1060, cfg::kPi / 4, bal::Personality::Cautious);
    c.placePlayer(3000, 3000, 0);
    c.addGrenade(loadout::UTIL_FRAG, 1200, 1200, 2.0);
    const double d0 = std::hypot(1060 - 1200, 1060 - 1200);
    for (int i = 0; i < 110; ++i) c.run(1.0 / 60);
    const Enemy& e = c.enemy(0);
    const double d1 = std::hypot(e.x - 1200, e.y - 1200);
    CHECK_MSG(d1 >= d0 - 15 || !c.sightClear(e.x, e.y, 1200, 1200), "%.0f units from it (was %.0f)", d1, d0);
    // In the open he gets well away.
    GameTest o;
    o.setMap({});
    o.clearAllSoldiers();
    o.addEnemy(1500, 1500, 0, bal::Personality::Cautious);
    o.placePlayer(3000, 3000, 0);
    o.addGrenade(loadout::UTIL_FRAG, 1650, 1500, 2.0);
    for (int i = 0; i < 110; ++i) o.run(1.0 / 60);
    CHECK(std::hypot(o.enemy(0).x - 1650, o.enemy(0).y - 1500) > 250);
}

// A rifleman who has lost you behind a wall his rounds cannot pass (chest-high, so a lob clears it) throws a frag at where he last saw you, after
// the hidden time, landing near that spot; a second soldier does not throw within the squad cooldown; nobody throws
// at a spot he can just shoot at, or with a squad mate near it (#95).
TEST(a_soldier_throws_a_frag_at_a_player_hidden_behind_a_wall) {
    struct Result {
        int thrown = 0;
        double landErr = 1e9;
    };
    auto scenario = [](bool wall, bool mateNear, bool second) {
        GameTest t;
        std::vector<IRect> walls;
        if (wall) {
            walls.push_back({1400, 1250, 20, 500});
        }
        t.setMap(walls, {}, ZoneType::Street, {0.7f});   // chest-high: he cannot shoot past it, but can lob over
        t.clearAllSoldiers();
        t.placePlayer(1700, 1500, cfg::kPi);
        auto hunter = [&](double x, double y) {
            Enemy& e = t.addEnemy(x, y, 0, bal::Personality::Cautious);
            e.aw.alarm();
            e.aw.state = AwareState::Combat;
            e.tactic = Tactic::Assault;
            e.hasLkp = true;
            e.lkp = {1700, 1500};
            e.lkpAge = 0;
            e.lostSightT = bal::ENEMY_GRENADE_MIN_HIDDEN + 0.1;
        };
        hunter(1000, 1500);
        if (second) {
            hunter(1000, 1200);
        }
        if (mateNear) {
            Enemy& m = t.addEnemy(1700, 1350, cfg::kPi, bal::Personality::Sentry);
            m.blindT = 30;   // (he must not shoot the player dead before the others decide)
        }
        Result r;
        Vec2 last{0, 0};
        for (int i = 0; i < 60 * 4; ++i) {
            t.player().health = 100;
            t.run(1.0 / 60);
            bool live = false;
            for (const Grenade& g : t.grenades()) {
                if (g.enemy) {
                    live = true;
                    last = {g.x, g.y};
                }
            }
            if (!live && last.x != 0 && r.landErr > 1e8) {
                r.landErr = std::hypot(last.x - 1700, last.y - 1500);
            }
        }
        for (size_t i = 0; i < t.enemyCount(); ++i) {
            r.thrown += bal::ENEMY_GRENADES - t.enemy(i).grenades;
        }
        return r;
    };
    const Result hidden = scenario(true, false, true);
    CHECK_MSG(hidden.thrown == 1, "%d frags thrown (one, the cooldown holding the second man)", hidden.thrown);
    CHECK_MSG(hidden.landErr < bal::ENEMY_GRENADE_LAND_TOL + 40, "went off %.0f units from where he saw you", hidden.landErr);
    CHECK(scenario(false, false, false).thrown == 0);   // in the open he shoots, not throws
    CHECK(scenario(true, true, false).thrown == 0);     // his mate is by the spot
}

TEST(held_auto_fire_on_an_empty_gun_clicks_once_until_the_trigger_is_released) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Player& p = t.me();
    p.mag[0] = 0;
    p.reserve[0] = 0;
    t.setDryClicked(false);
    InputState held;
    held.fireHeld = true;
    t.run(0.05, held);
    CHECK(t.dryClicked());
    t.clearHudMsg();
    t.run(0.3, held);
    CHECK_MSG(t.hudMsg().empty(), "held fire kept clicking: '%s'", t.hudMsg().c_str());
    t.run(0.05);   // let go
    CHECK(!t.dryClicked());
    t.readyGun();
    t.game.pressTrigger();
    CHECK(t.hudMsg() == "NO AMMO");
}

TEST(the_alert_bar_waits_out_its_cooldown_then_drains_and_a_raid_holds_it_full) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.game.addAlert(0.5);
    t.run(bal::ALERT_COOLDOWN - 1.0);
    CHECK_MSG(std::fabs(t.alertBar() - 0.5) < 1e-6, "still in the cooldown %.3f", t.alertBar());
    t.run(6.0);
    CHECK(t.alertBar() < 0.5 - bal::ALERT_DECAY * 3 && t.alertBar() > 0);
    t.run(30.0);
    CHECK(t.alertBar() == 0);
    t.game.addAlert(1.0);
    t.run(60.0);
    CHECK(t.alertBar() == 1.0 && t.compound().raiding);             // once full, the raid stays on
}

TEST(a_dead_body_lies_ninety_to_a_hundred_and_twenty_seconds) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    double lo = 1e9, hi = 0;
    for (int i = 0; i < 40; i++) {
        Enemy& e = t.addEnemy(4000, 300 + i * 10.0, 0, bal::Personality::Cautious);
        t.kill(e);
        lo = std::min(lo, e.bodyLife);
        hi = std::max(hi, e.bodyLife);
    }
    CHECK_MSG(lo >= bal::BODY_DESPAWN_MIN && hi <= bal::BODY_DESPAWN_MAX && hi - lo > 5, "life %.1f..%.1f", lo, hi);
    t.soldiers().clear();
    Enemy& e = t.addEnemy(4000, 3000, 0, bal::Personality::Cautious);
    t.kill(e);
    const double life = t.enemy(0).bodyLife;
    t.run(life - 2.0);
    CHECK(t.soldiers().size() == 1 && t.enemy(0).dead);           // still lying there
    t.run(3.0);
    CHECK(t.soldiers().empty());                                   // cleared away
}

TEST(a_patrol_that_sees_a_body_turns_alert_goes_to_it_and_raises_the_bar_once) {
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 500, 0);
    t.addEnemy(2000, 1800, 0, bal::Personality::Cautious);           // faces +x, toward the body
    t.addEnemy(2700, 1800, 0, bal::Personality::Cautious);           // the one who will lie there
    t.addEnemy(2000, 3000, cfg::kPi, bal::Personality::Cautious);    // faces away from it
    t.kill(t.enemy(1));
    t.setAlertBar(0);
    t.run(0.2);
    CHECK(t.enemy(1).bodyFound);
    CHECK(t.enemy(0).aw.atLeast(AwareState::Alert));
    CHECK(std::hypot(t.enemy(0).heardPos.x - t.enemy(1).x, t.enemy(0).heardPos.y - t.enemy(1).y) < 30.0);   // off to the body
    CHECK_MSG(std::fabs(t.alertBar() - bal::ALERT_BODY_FOUND) < 0.02, "bar %.3f", t.alertBar());
    t.run(1.0);
    CHECK(t.alertBar() <= bal::ALERT_BODY_FOUND + 0.001);            // found once: no second rise
    CHECK(!t.compound().raiding);
    // A second body found fills the bar: the raid is on.
    t.addEnemy(2600, 1500, cfg::kPi / 2, bal::Personality::Cautious);   // in front of the same man
    t.kill(t.enemy(3));
    t.run(0.2);
    CHECK(t.compound().raiding);

    // A body behind a wall, or behind his back, is not found.
    GameTest hid;
    hid.setMap({{2300, 1600, 30, 400}});
    hid.placePlayer(500, 500, 0);
    hid.addEnemy(2000, 1800, 0, bal::Personality::Cautious);
    hid.addEnemy(2700, 1800, 0, bal::Personality::Cautious);
    hid.addEnemy(1700, 1800, cfg::kPi, bal::Personality::Cautious);   // faces away, west
    hid.kill(hid.enemy(1));
    hid.setAlertBar(0);
    hid.run(1.0);
    CHECK(!hid.enemy(1).bodyFound && hid.alertBar() < 0.01);
}

TEST(leaning_into_a_wall_stops_at_the_wall_instead_of_snapping_back) {
    GameTest t;
    t.setMap({{900, 1830, 300, 30}});                               // a wall just to the player's right (east-facing: right is +y)
    t.placePlayer(1000, 1800, 0);
    t.setLean(1.0);
    const double reach = t.leanReach();
    CHECK(reach > 0.05 && reach < 0.95);                             // some lean, but not the full one
    const Vec2 e = t.eyePos();
    CHECK(e.y > 1800 + 4 && e.y < 1830);                             // the head is out toward the wall, not back in the middle
    // With nothing in the way the full lean is available.
    GameTest open;
    open.setMap({});
    open.placePlayer(1000, 1800, 0);
    open.setLean(1.0);
    CHECK(std::fabs(open.leanReach() - 1.0) < 1e-9);
    // A wall hard against the body leaves no lean at all (and no jump either).
    GameTest tight;
    tight.setMap({{900, 1823, 300, 30}});
    tight.placePlayer(1000, 1800, 0);
    tight.setLean(1.0);
    CHECK(tight.leanReach() < 0.15);
}

TEST(the_background_noise_floor_keeps_changing_and_covers_sound_in_a_gust) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1800, 0, bal::Personality::Cautious);
    double lo = 1e9, hi = -1e9;
    for (int i = 0; i < 400; i++) {                                  // 80 seconds of weather
        t.run(0.2);
        lo = std::min(lo, t.ambient());
        hi = std::max(hi, t.ambient());
    }
    CHECK(hi - lo > 8.0);                                            // never the same for long: lulls and gusts
    CHECK(lo > -12.0 && hi < 24.0);                                  // but bounded
    // A louder floor makes the same man harder of hearing: threshold rises with it (indoors by a third).
    t.setAmbient(0.0);
    const double calm = t.threshold(0);
    t.setAmbient(10.0);
    CHECK(t.threshold(0) > calm + 3.0);
}

// A shot heard far off through a wall gives its rough area, not the shooter's spot; one close by in the open is
// placed well (#109).
TEST(a_far_shot_through_a_wall_is_placed_only_roughly) {
    auto meanError = [](bool far) {
        double sum = 0;
        int n = 0;
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            GameTest t;
            t.setMap(far ? std::vector<IRect>{{1700, 1500, 30, 600}} : std::vector<IRect>{});
            t.seedRand(seed);
            t.addEnemy(far ? 1000 : 2000, 1800, 0, bal::Personality::Cautious);
            t.placePlayer(2200, 1800, cfg::kPi);
            t.playerFires();
            t.run(1.0 / 60);
            const Enemy& e = t.enemy(0);
            if (e.hasHeard) {
                sum += std::hypot(e.heardPos.x - 2200, e.heardPos.y - 1800);
                ++n;
            }
        }
        CHECK(n >= 25);
        return n ? sum / n : 0.0;
    };
    const double far = meanError(true), close = meanError(false);
    CHECK_MSG(far > 100, "a shot 1200 units off through a wall placed within %.0f units on average", far);
    CHECK_MSG(close < 40, "a shot 200 units off in the open placed %.0f units out on average", close);
}

// After a firefight a soldier never goes back to a calm patrol; in a raid he stays alert (#129).
TEST(a_soldier_who_has_fought_stays_wary_and_a_raid_keeps_him_alert) {
    auto after = [](bool raid) {
        GameTest t;
        t.setMap({});
        Enemy& e = t.addEnemy(1000, 1800, 0, bal::Personality::Cautious);
        e.aw.alarm();
        e.aw.state = AwareState::Combat;
        e.aw.sinceSeen = 0;
        t.placePlayer(3400, 3400, 0);   // out of sight and earshot
        t.setRaid(raid);
        double moved = 0;
        double lx = t.enemy(0).x, ly = t.enemy(0).y;
        for (int i = 0; i < 120; ++i) {
            t.run(1.0);
            moved += std::hypot(t.enemy(0).x - lx, t.enemy(0).y - ly);
            lx = t.enemy(0).x;
            ly = t.enemy(0).y;
            if (i == 119) {
                CHECK_MSG(moved > 600, "he stood still (%.0f units in two minutes)", moved);   // he keeps checking
            }
        }
        return t.enemy(0).aw.state;
    };
    const AwareState calm = after(false), raid = after(true);
    CHECK_MSG(calm >= AwareState::Suspicious, "after a fight he calmed to %s", awareName(calm));
    CHECK_MSG(raid >= AwareState::Alert, "in a raid he calmed to %s", awareName(raid));
    // A mere noise still lets him calm down in the end.
    Awareness a;
    a.hear(20, false);
    for (int i = 0; i < 6000; ++i) a.update(0.05);
    CHECK(a.state == AwareState::Unaware);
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
    t.addWall({2600, 1950, 400, 30});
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

// A head leaning out past a corner can be seen and hit (#73); without the lean the corner hides the player.
TEST(soldiers_see_and_hit_a_player_leaning_out_past_a_corner) {
    auto play = [](bool lean, bool& saw, bool& headOnly, double& hurt) {
        GameTest t;
        t.setMap({{2000, 1000, 40, 900}});   // a wall ending at y 1900
        Enemy& e = t.addEnemy(2600, 1920, cfg::kPi, bal::Personality::Aggressive);
        e.aw.alarm();
        t.placePlayer(1955, 1885, 0);         // facing east, behind the wall's end; leaning right puts the head 18 past it
        InputState in;
        in.leanRight = lean;
        saw = headOnly = false;
        hurt = 0;
        t.run(4.0, in, [&]() {
            saw = saw || t.enemy(0).canSee;
            headOnly = headOnly || t.enemy(0).seesHeadOnly;
            hurt += 100 - t.player().health;
            t.player().health = 100;
        });
    };
    bool saw, headOnly;
    double hurt;
    play(false, saw, headOnly, hurt);
    CHECK(!saw && hurt == 0);
    play(true, saw, headOnly, hurt);
    CHECK(saw && headOnly);
    CHECK_MSG(hurt > 0, "the leaning head was never hit");
}

// Soldiers lead a moving target (#67): walking straight across a rifleman's view no longer makes you unhittable.
TEST(enemies_lead_a_player_walking_across_their_view) {
  auto hitRate = [](bool moving, int& hits, int& rounds) {
    hits = rounds = 0;
    for (uint64_t seed = 1; seed <= 6; seed++) {
        GameTest t(-1, seed, false);
        t.setMap({});
        Enemy& e = t.addEnemy(2400, 1000, cfg::kPi / 2, bal::Personality::Cautious);
        e.aw.alarm();
        e.aw.alarm();
        const int id = e.id;
        t.placePlayer(2000, 1700, 0);   // 800 units off, walking along x: straight across his line
        InputState walk;
        walk.forward = moving;
        t.run(4.0, walk, [&]() {
            if (t.player().health < 100) {
                ++hits;
                t.player().health = 100;
            }
            for (const Bullet& b : t.enemyRounds()) {
                if (b.shooter == id && b.age <= 1.0 / 60 + 1e-9) ++rounds;
            }
        });
    }
  };
    int hits, rounds, stillHits, stillRounds;
    hitRate(true, hits, rounds);
    hitRate(false, stillHits, stillRounds);
    std::printf("    at ~800 units: walking across %d hits from %d rounds, standing %d from %d\n", hits, rounds, stillHits,
                stillRounds);
    CHECK(rounds >= 20 && stillRounds >= 20);
    CHECK(hits >= 3);   // (without a lead: none)
    CHECK(double(hits) / rounds < double(stillHits) / stillRounds);   // moving still makes you harder to hit
}

// Reaction time follows how hard the player is to make out (#85): far and at the edge of his view takes longer
// than close and dead ahead, and nobody reacts under the floor.
TEST(reaction_time_grows_with_distance_and_angle_and_has_a_floor) {
    auto firstReaction = [](double dist, double bearing, uint64_t seed) {
        GameTest t(-1, seed, false);
        t.setMap({});
        Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
        e.aw.alarm();
        t.placePlayer(2400 + std::cos(bearing) * dist, 1800 + std::sin(bearing) * dist, cfg::kPi);
        double r = -1;
        for (int i = 0; i < 30 && r < 0; i++) {
            t.run(1.0 / 60);
            if (t.enemy(0).canSee) r = t.enemy(0).reaction + t.enemy(0).visibleFor;   // as set on first sight
        }
        return r;
    };
    double nearAhead = 0, farEdge = 0, minimum = 1e9;
    for (uint64_t seed = 1; seed <= 8; seed++) {
        const double a = firstReaction(300, 0.0, seed);
        const double b = firstReaction(1200, cfg::toRadians(bal::FOV_ALERT_DEG) * 0.45, seed);
        CHECK(a > 0 && b > 0);
        nearAhead += a;
        farEdge += b;
        minimum = std::min({minimum, a, b});
    }
    std::printf("    first reaction: 300 u ahead %.3f s, 1200 u at the edge %.3f s\n", nearAhead / 8, farEdge / 8);
    CHECK(farEdge > nearAhead * 1.5);
    CHECK(minimum >= bal::REACTION_FLOOR - 1e-9);
    CHECK(GameTest::reactionNotice(0, 0, 0, 1) == 1.0);
    CHECK(GameTest::reactionNotice(1, 1, 1, 0) > 4.5);
}

// The aim settles in (#80): the first rounds after a soldier gets you in view go wider than those after he has
// tracked you for a while, and breaking sight unsettles it again.
TEST(enemy_aim_settles_in_over_the_first_second_of_tracking) {
    double early = 0, late = 0;
    int nEarly = 0, nLate = 0;
    for (uint64_t seed = 1; seed <= 12; seed++) {
        GameTest t(-1, seed, false);
        t.setMap({});
        Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Cautious);
        e.aw.alarm();
        e.aw.alarm();
        t.placePlayer(3000, 1800, cfg::kPi);
        const int id = e.id;
        double since = -1;
        t.run(3.0, {}, [&]() {
            t.player().health = 100;
            const Enemy& me = t.enemy(0);
            if (me.canSee && since < 0) since = 0;
            if (since >= 0) since += 1.0 / 60;
            for (const Bullet& b : t.enemyRounds()) {
                if (b.shooter != id || b.age > 1.0 / 60 + 1e-9) continue;   // (each round is counted once, while new)
                const double err = std::fabs(normAng(b.angle - std::atan2(1800 - me.y, 3000 - me.x)));
                if (since < 0.9) { early += err; nEarly++; }
                else if (since > 2.0) { late += err; nLate++; }
            }
        });
    }
    CHECK(nEarly >= 8 && nLate >= 8);
    early /= std::max(1, nEarly);
    late /= std::max(1, nLate);
    std::printf("    mean aim error: first second %.4f rad (%d rounds), after 2 s %.4f rad (%d rounds)\n", early, nEarly, late, nLate);
    CHECK(early > late * 1.6);
    // The settle builds while he sees you, and fades (more slowly) when he does not.
    GameTest u;
    u.setMap({});
    Enemy& probe = u.addEnemy(2400, 1800, 0, bal::Personality::Cautious);
    probe.aimSettle = 0;
    CHECK(std::fabs(GameTest::aimWarmup(probe) - (1.0 + bal::AIM_WARMUP_MULT)) < 1e-9);
    probe.aimSettle = bal::AIM_WARMUP_TIME;
    CHECK(GameTest::aimWarmup(probe) == 1.0);
}

// CI splits the suite with TEST_SHARD=i/N: every test lands in exactly one shard, and bad specs are refused.
TEST(test_shards_cover_every_test_once) {
    int i, n;
    CHECK(test::parseShard(nullptr, i, n) && i == 0 && n == 1);
    CHECK(test::parseShard("3/16", i, n) && i == 3 && n == 16);
    CHECK(!test::parseShard("16/16", i, n) && !test::parseShard("x", i, n) && !test::parseShard("1/0", i, n));
    const int total = static_cast<int>(test::registry().size());
    for (int shards : {1, 4, 16}) {
        int covered = 0;
        for (int s = 0; s < shards; s++) {
            for (int k = 0; k < total; k++) covered += k % shards == s;
        }
        CHECK(covered == total);
    }
}

// Hills are smooth mounds, not terraces (#188): the drawn surface meets the ground at the foot, rises without a
// step anywhere, and stays near the ground the rings give you to stand on.
TEST(hills_are_drawn_as_smooth_mounds_that_follow_the_ground_you_stand_on) {
    int hills = 0;
    for (const auto& ls : {std::pair<int, int>{2, 3}, {2, 1}, {8, 1}, {4, 2}}) {
        GameTest t(ls.first, static_cast<uint64_t>(ls.second));
        for (size_t i = 0; i < t.walls().size(); i++) {
            if (!t.hillBase(i)) continue;
            hills++;
            const IRect r = t.walls()[i];
            const int n = bal::HILL_GRID;
            const std::vector<float> z = t.hillField(i, n);
            float peak = 0, worstStep = 0, worstOff = 0;
            for (int j = 0; j <= n; j++) {
                for (int k = 0; k <= n; k++) {
                    const float h = z[static_cast<size_t>(j) * (n + 1) + k];
                    peak = std::max(peak, h);
                    if (j == 0 || k == 0 || j == n || k == n) CHECK(h == 0.0f);
                    // Curvature (the change of slope from one cell to the next): a terrace edge is a sharp kink.
                    if (k > 0 && k < n) worstStep = std::max(worstStep, std::fabs(z[static_cast<size_t>(j) * (n + 1) + k + 1] - 2 * h + z[static_cast<size_t>(j) * (n + 1) + k - 1]));
                    if (j > 0 && j < n) worstStep = std::max(worstStep, std::fabs(z[static_cast<size_t>(j + 1) * (n + 1) + k] - 2 * h + z[static_cast<size_t>(j - 1) * (n + 1) + k]));
                    const double x = r.x + 0.5 + (r.width - 1.0) * k / n, y = r.y + 0.5 + (r.height - 1.0) * j / n;
                    if (j > 1 && k > 1 && j < n - 1 && k < n - 1)
                        worstOff = std::max(worstOff, static_cast<float>(std::fabs(h - t.slopeHeightAt(x, y))));
                }
            }
            // The rings rise 0.06 a step: smoothed, the slope bends gently (no kink of a ring step from one cell to the
            // next), and the surface is never more than two ring steps from where you stand on it.
            CHECK_MSG(peak > 0.2f, "layout %d seed %d: hill peak %.3f", ls.first, ls.second, peak);
            CHECK_MSG(worstStep < 0.05f, "layout %d seed %d: a kink of %.3f", ls.first, ls.second, worstStep);
            CHECK_MSG(worstOff < 0.12f, "layout %d seed %d: %.3f off the standing height", ls.first, ls.second, worstOff);
            // Exactly one foot ring per hill draws.
            int bases = 0;
            for (size_t j = 0; j < t.walls().size(); j++) {
                const IRect o = t.walls()[j];
                if (t.isSlope(j) && r.contains(o.x + o.width / 2, o.y + o.height / 2)) bases += t.hillBase(j);
            }
            CHECK(bases == 1);
        }
    }
    CHECK(hills >= 1);
}

// A warehouse hall shows its roof structure (#192): trusses evenly across the long side, purlins across them, and
// skylights between every other pair; small rooms get none.
TEST(warehouse_halls_get_trusses_purlins_and_skylights) {
    for (const IRect hall : {IRect{1000, 1000, 1800, 900}, IRect{500, 400, 700, 1600}}) {
        const roof::Layout L = roof::layout(hall);
        const bool alongX = hall.width >= hall.height;
        CHECK(L.alongX == alongX);
        const int longLen = alongX ? hall.width : hall.height, long0 = alongX ? hall.x : hall.y;
        CHECK(L.trusses.size() >= 1);
        int prev = long0;
        for (int t : L.trusses) {
            CHECK(t > long0 + roof::kTrussEvery / 3 && t < long0 + longLen - roof::kTrussEvery / 3);
            if (prev != long0) CHECK(std::abs((t - prev) - roof::kTrussEvery) <= roof::kTrussEvery / 2);
            prev = t;
        }
        CHECK(L.purlins.size() >= 2);
        for (const roof::Span& sp : L.skylights) {
            CHECK(sp.a1 - sp.a0 == roof::kSkylightWidth);
            bool between = false;
            for (size_t k = 0; k + 1 < L.trusses.size(); k++) between = between || (sp.a0 > L.trusses[k] && sp.a1 < L.trusses[k + 1]);
            CHECK(between);
        }
    }
    CHECK(roof::layout({0, 0, 300, 900}).trusses.empty());   // an office-sized room has a plain ceiling
    // On a warehouse map the world mesh carries the structure (and the level still meets the triangle budget, see
    // mesh_reference).
    GameTest t(1, 4);
    bool hall = false;
    for (const Zone& z : t.zones()) hall = hall || (z.type == ZoneType::Warehouse && !roof::layout(z.r).trusses.empty());
    CHECK(hall);
}

// Every wing of an L, T or U building opens into its main block (#412): through the wide opening cut in the
// shared wall, or through a door of the main block on that wall inside the wing's span.
TEST(every_building_wing_opens_into_its_main_block) {
    int wings = 0, shut = 0;
    for (int layout : {0, 3, 7}) {
        for (uint64_t seed = 1; seed <= 8; seed++) {
            Rng rng(seed);
            const MapLayout m = MapGenerator::generate(rng, layout);
            for (size_t b = 0; b < m.buildings.size(); b++) {
                if (b >= m.buildingWing.size() || !m.buildingWing[b]) continue;
                wings++;
                const IRect& w = m.buildings[b];
                // An opening cut through the shared wall, or a door of the main block on it, inside the wing's span.
                bool open = false;
                for (const IRect& a : m.arches) open = open || a.intersects(w);
                for (const Door& d : m.doors) open = open || d.rect().intersects(w);
                if (!open) {
                    shut++;
                    std::printf("    layout %d seed %d: wing %d,%d %dx%d has no way into its main block\n", layout,
                                static_cast<int>(seed), w.x, w.y, w.width, w.height);
                }
            }
        }
    }
    CHECK(wings > 0);
    CHECK_MSG(shut == 0, "%d of %d wings shut off", shut, wings);
}

// buildWorldMesh is a dispatcher over named passes (#208): run one at a time they produce exactly the whole mesh, in
// order, each pass that every map has (floors, walls, openings) draws something, and all but the floors (which
// carry the ground beyond the map edge) stay within the map.
TEST(world_mesh_passes_add_up_to_the_whole_world_mesh) {
    for (int layout : {0, 3, 5}) {
        GameTest t(layout, 1);
        const w3d::MeshData whole = t.worldMesh();
        w3d::MeshData joined;
        for (const auto& [name, part] : t.worldMeshPasses()) {
            const uint32_t base = static_cast<uint32_t>(joined.v.size());
            joined.v.insert(joined.v.end(), part.v.begin(), part.v.end());
            for (uint32_t k : part.idx) {
                CHECK_MSG(k < part.v.size(), "layout %d, %s: index past its own vertices", layout, name);
                joined.idx.push_back(base + k);
            }
            const std::string n = name;
            if (n == "surfaces" || n == "walls" || n == "openings") {
                CHECK_MSG(!part.idx.empty(), "layout %d: the %s pass drew nothing", layout, name);
            }
            if (n == "surfaces") {
                continue;   // it carries the ground beyond the map edge on purpose
            }
            int outside = 0;
            for (const w3d::Vert& v : part.v) {
                outside += v.x < -400 || v.y < -400 || v.x > t.mapWidth() + 400 || v.y > t.mapHeight() + 400;
            }
            CHECK_MSG(outside == 0, "layout %d, %s: %d vertices far outside the map", layout, name, outside);
        }
        CHECK(joined.v.size() == whole.v.size());
        CHECK(joined.idx == whole.idx);
        CHECK(meshHash(joined) == meshHash(whole));   // every vertex field, as the mesh manifest hashes it
    }
}

// The panel over a door in an outside wall is plastered on the room side, like the rest of that wall's inside, not
// left in facade brick (#412).
TEST(the_wall_over_a_door_is_plastered_on_the_room_side) {
    int checked = 0;
    for (uint64_t seed : {1, 2}) {
        GameTest t(3, seed);   // the town: brick buildings with rooms
        const w3d::MeshData m = t.worldMesh();
        for (const Door& d : t.doors()) {
            const bool alongX = d.w > d.h;
            const int cx = static_cast<int>(d.x + d.w / 2), cy = static_cast<int>(d.y + d.h / 2);
            const int nb = t.wallAtForTest(alongX ? static_cast<int>(d.x) - 6 : cx, alongX ? cy : static_cast<int>(d.y) - 6);
            if (nb < 0 || t.wallMatAt(nb) != WallMat::Brick) continue;
            const int face = t.outdoorFace(static_cast<size_t>(nb));
            if (face == 0) continue;
            const double c0 = alongX ? d.y : d.x, c1 = alongX ? d.y + d.h : d.x + d.w;
            const double room = face > 0 ? c0 - 24 : c1 + 24;
            const ZoneType z = t.zoneAt(alongX ? cx : room, alongX ? room : cy);
            if (outdoor(z) || z == ZoneType::Warehouse) continue;
            const double face0 = face > 0 ? c0 - 0.31 : c1 + 0.29;   // the skin's room-side face, a hair either way
            bool plaster = false;
            for (const w3d::Vert& v : m.v) {
                // The patch's lower edge at the door head: the neighbouring wall's own skin runs floor to ceiling and
                // has no corner there.
                if (static_cast<int>(v.mat + 0.5f) != w3d::kPlaster || std::fabs(v.z - cfg::WALL_WORLD_HEIGHT * cfg::DOOR_HEIGHT_FRAC) > 0.5) continue;
                const double along = alongX ? v.x : v.y, across = alongX ? v.y : v.x;
                const double a0 = alongX ? d.x : d.y, a1 = alongX ? d.x + d.w : d.y + d.h;
                if (along >= a0 - 0.5 && along <= a1 + 0.5 && std::fabs(across - face0) < 0.35) {
                    plaster = true;
                    break;
                }
            }
            CHECK_MSG(plaster, "seed %d: door at %.0f,%.0f has facade brick over it indoors", static_cast<int>(seed), d.x, d.y);
            checked++;
        }
    }
    CHECK(checked > 0);
}

// A shot answers from the space round you (#78): the eight-ray classifier, and the tail the player's own shot queues.
TEST(a_shot_gets_the_environment_tail_of_the_space_round_you) {
    using namespace shotspace;
    CHECK(classify({150, 160, 170, 180, 190, 200, 210, 220}, false) == Space::Tight);
    CHECK(classify({300, 350, 400, 450, 500, 520, 560, 590}, false) == Space::Room);
    CHECK(classify({700, 900, 1100, 1300, 1500, 1600, 1600, 1600}, false) == Space::Hall);
    CHECK(classify({1600, 1600, 1600, 1600, 1600, 1600, 1600, 1600}, true) == Space::Open);
    CHECK(classify({120, 130, 1600, 1600, 140, 150, 1600, 900}, true) == Space::Canyon);
    CHECK(tail(Space::Tight).volume == 0);
    CHECK(tail(Space::Hall).volume > tail(Space::Room).volume && tail(Space::Hall).delay > tail(Space::Room).delay);
    // In the game: a closet gets no tail, a hall one that plays a moment after the report.
    auto shoot = [](const std::vector<IRect>& walls, ZoneType z, size_t& queued, double& delay, Space& space) {
        GameTest t(-1, 1, false, true);
        t.setMap(walls, {}, z);
        t.placePlayer(2000, 2000, 0);
        t.fakeGunTails();
        space = t.shotSpace();
        t.gunSoundForTest();
        queued = t.pendingSounds();
        delay = t.pendingTailDelay();
        t.run(0.2);
        CHECK(t.pendingSounds() == 0);   // played and gone
    };
    size_t q;
    double d;
    Space sp;
    // A 300 x 300 closet round the player.
    shoot({{1840, 1840, 320, 10}, {1840, 2150, 320, 10}, {1840, 1840, 10, 320}, {2150, 1840, 10, 320}}, ZoneType::Interior, q, d, sp);
    CHECK(sp == Space::Tight && q == 0);
    // A 2000 x 1600 hall.
    shoot({{1000, 1200, 2000, 10}, {1000, 2800, 2000, 10}, {1000, 1200, 10, 1600}, {3000, 1200, 10, 1600}}, ZoneType::Warehouse, q, d, sp);
    CHECK(sp == Space::Hall && q == 1 && std::fabs(d - tail(Space::Hall).delay) < 1e-9);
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
    CHECK(still < 30);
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
    // (The radio call goes out on the dice: give it time, and note whether each mate was handed a spot.
    // The spotter is shooting all the while: keep the player standing, or the round ends before the call lands.)
    bool gotLkp[3] = {false, false, false};
    for (int step = 0; step < 45; step++) {
        t.setHealth(100);
        t.run(0.1, still);
        for (size_t i = 1; i < 3; i++) gotLkp[i] = gotLkp[i] || t.enemy(i).hasLkp;
    }
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    for (size_t i = 1; i < 3; i++) {
        Enemy& e = t.enemy(i);
        CHECK_MSG(e.aw.atLeast(AwareState::Alert), "mate %zu state %s", i, awareName(e.aw.state));
        CHECK(gotLkp[i]);
        CHECK(!e.canSee);
    }
}

// ---- trigger discipline: noises and radio calls send a few to look, never everyone, and nobody fires blind ----

TEST(a_heard_shot_sends_a_pair_to_look_and_the_rest_hold) {
    GameTest t;
    t.setMap({{2700, 1000, 40, 1600}});
    const bal::Personality kinds[6] = {bal::Personality::Aggressive, bal::Personality::Cautious,
                                       bal::Personality::Flanker, bal::Personality::Aggressive,
                                       bal::Personality::Sentry, bal::Personality::Cautious};
    for (int i = 0; i < 6; i++) {
        t.addEnemy(1000 + i * 300, 1500 + (i % 3) * 300, cfg::kPi, kinds[i]);
    }
    t.placePlayer(3100, 1800, 0);
    t.player().health = 1e9;
    for (size_t i = 0; i < 6; i++) {
        t.hearGunshotAt(i, 3100, 1800, 45);
    }
    size_t shots = 0;
    t.run(3.0, {}, [&] { shots = std::max(shots, t.enemyShots()); });
    int looking = 0;
    int holding = 0;
    for (Enemy& e : t.enemies()) {
        CHECK_MSG(e.aw.state != AwareState::Combat, "a heard shot is not a sighting (state %s)", awareName(e.aw.state));
        if (!e.aw.atLeast(AwareState::Alert)) {
            continue;   // far listeners behind the wall only investigate (see the far-shot test)
        }
        looking += e.tactic == Tactic::Search || e.tactic == Tactic::Investigate || e.tactic == Tactic::Pursue
                || e.tactic == Tactic::Flank;
        holding += e.tactic == Tactic::Ambush;
    }
    CHECK_MSG(looking <= 3, "%d of 6 went to look", looking);
    CHECK_MSG(holding >= 1, "%d of 6 held a lane", holding);
    CHECK(shots == 0);   // nobody fires at a noise
    // The sentry (index 4) is still on its post, not charging the sound.
    CHECK(std::hypot(t.enemy(4).x - t.enemy(4).post.x, t.enemy(4).y - t.enemy(4).post.y) < 120);
}

TEST(a_far_shot_with_no_line_only_makes_a_soldier_suspicious) {
    GameTest t;
    t.setMap({{2700, 1000, 40, 1600}});
    t.addEnemy(1000, 1800, cfg::kPi, bal::Personality::Aggressive);   // 2100 away, behind the wall
    t.addEnemy(2500, 1800, cfg::kPi, bal::Personality::Aggressive);   // close, but also behind the wall
    t.placePlayer(3100, 1800, 0);
    t.hearGunshotAt(0, 3100, 1800, 45);
    t.hearGunshotAt(1, 3100, 1800, 45);
    CHECK_MSG(t.enemy(0).aw.state < AwareState::Alert, "far listener went %s", awareName(t.enemy(0).aw.state));
    CHECK(t.enemy(0).aw.state >= AwareState::Suspicious);
    CHECK(!t.enemy(0).hasLkp);
    CHECK(t.enemy(0).hasHeard);               // it still goes to investigate the noise
    CHECK(t.enemy(1).aw.state >= AwareState::Alert);   // a nearby listener is still alerted
}

TEST(a_radio_call_wakes_a_few_nearby_and_most_of_them_hold) {
    GameTest t;
    t.setMap({{2700, 1000, 40, 1600}});
    Enemy& spotter = t.addEnemy(2300, 1800, cfg::kPi, bal::Personality::Aggressive);
    const int spotterId = spotter.id;
    t.addEnemy(1900, 1600, cfg::kPi, bal::Personality::Cautious);
    t.addEnemy(1700, 2000, cfg::kPi, bal::Personality::Flanker);
    t.addEnemy(1500, 1800, cfg::kPi, bal::Personality::Aggressive);
    t.addEnemy(300, 300, cfg::kPi, bal::Personality::Aggressive);   // far across the map: never hears it
    t.placePlayer(3100, 1800, 0);
    t.player().health = 1e9;
    t.radio(t.enemy(0));
    t.run(2.5);
    int checkers = 0;
    int holders = 0;
    for (Enemy& e : t.enemies()) {
        if (e.id == spotterId || e.aw.state == AwareState::Unaware) {
            continue;
        }
        checkers += e.duty == 0;
        holders += e.duty == 1;
    }
    CHECK_MSG(checkers <= bal::RADIO_CHECKERS, "%d checkers", checkers);
    CHECK_MSG(holders >= 1, "%d holders", holders);
    CHECK(t.enemy(4).aw.state == AwareState::Unaware);
}

TEST(a_radio_call_dies_with_the_spotter_who_made_it) {
    GameTest t;
    t.setMap({{2700, 1000, 40, 1600}});
    t.addEnemy(2300, 1800, cfg::kPi, bal::Personality::Aggressive);
    t.addEnemy(1500, 1600, cfg::kPi, bal::Personality::Cautious);   // 800 away: outside DEATH_ALERT_RADIUS
    t.addEnemy(1400, 2000, cfg::kPi, bal::Personality::Flanker);
    t.placePlayer(3100, 1800, 0);
    t.player().health = 1e9;
    t.radio(t.enemy(0));
    t.kill(t.enemy(0));   // silenced before the shortest delay (RADIO_DELAY_MIN) runs out
    t.run(3.0);
    CHECK(t.enemy(1).aw.state == AwareState::Unaware);
    CHECK(t.enemy(2).aw.state == AwareState::Unaware);
}

TEST(a_radio_call_is_cut_off_when_the_spotter_is_stunned_before_it_lands) {
    GameTest t;
    t.setMap({{2700, 1000, 40, 1600}});
    t.addEnemy(2300, 1800, cfg::kPi, bal::Personality::Aggressive);
    t.addEnemy(1500, 1600, cfg::kPi, bal::Personality::Cautious);
    t.placePlayer(3100, 1800, 0);
    t.player().health = 1e9;
    t.radio(t.enemy(0));
    t.enemy(0).stun = 10;
    t.run(3.0);
    CHECK(t.enemy(1).aw.state == AwareState::Unaware);
}

TEST(a_holder_is_sent_to_search_when_nobody_else_is_going_after_the_alarm) {
    GameTest t;
    t.setMap({});
    t.placePlayer(3300, 1800, 0);
    Enemy& h = t.addEnemy(1800, 1800, 0, bal::Personality::Cautious);
    h.aw.alarm();
    h.aw.alarm();
    h.duty = 1;                                   // told to hold a lane while a pair went to look...
    h.tactic = Tactic::Ambush;
    h.hasLkp = true;
    h.lkp = {2600, 1800};
    h.lkpAge = 0;
    t.run(4.0);                                   // ...but the pair is gone (there is nobody else)
    CHECK(t.enemy(0).duty == 0);
    CHECK(t.enemy(0).tactic != Tactic::Ambush);   // he searches instead of sitting there for the whole alarm
}

TEST(nobody_fires_at_a_position_they_only_heard_about) {
    const bal::Personality kinds[4] = {bal::Personality::Aggressive, bal::Personality::Cautious,
                                       bal::Personality::Flanker, bal::Personality::Sentry};
    for (bal::Personality k : kinds) {
        GameTest t;
        t.setMap({{2700, 1000, 40, 1600}});
        Enemy& e = t.addEnemy(1800, 1800, 0, k);
        e.aw.alarm();
        e.hasLkp = true;
        e.lkp = {2400, 1800};   // open ground in front of him, with a clear line to it
        e.lkpAge = 0;
        e.lostSightT = 0.5;             // he lost sight half a second ago... but this position came from a sound
        e.aw.sinceSeen = 0.5;
        t.placePlayer(3100, 1800, 0);   // the player is behind the wall
        t.player().health = 1e9;
        size_t shots = 0;
        t.run(4.0, {}, [&] { shots = std::max(shots, t.enemyShots()); });
        CHECK_MSG(shots == 0, "personality %d fired blind", static_cast<int>(k));
    }
}

TEST(a_soldier_who_sees_the_player_still_opens_fire) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2000, 1800, 0, bal::Personality::Aggressive);
    t.placePlayer(2600, 1800, cfg::kPi);
    t.player().health = 1e9;
    size_t shots = 0;
    t.run(5.0, {}, [&] { shots = std::max(shots, t.enemyShots()); });
    CHECK(t.enemy(0).aw.state == AwareState::Combat);
    CHECK_MSG(shots > 0, "no shots fired by a soldier with a clear sight");
}

// A soldier does not fire through the squad mate in front of him: he holds, then steps off the line (#154).
TEST(a_soldier_holds_fire_while_a_squad_mate_is_in_his_line) {
    GameTest t;
    t.setMap({});
    Enemy& shooter = t.addEnemy(2000, 1800, 0, bal::Personality::Aggressive);
    const int shooterId = shooter.id;
    Enemy& mate = t.addEnemy(2150, 1800, 0, bal::Personality::Aggressive);
    mate.stun = 1e9;   // he stays put and holds his fire
    t.placePlayer(2600, 1800, cfg::kPi);
    t.player().health = 1e9;
    const double mateHp = t.enemy(1).health;
    bool blocked = t.allyInLine(t.enemy(0), {2600, 1800});
    CHECK(blocked);
    int throughMate = 0, fired = 0;
    t.run(6.0, {}, [&] {
        for (const Bullet& b : t.enemyRounds()) {
            if (b.shooter == shooterId && b.age <= 1.0 / 60 + 1e-9) {
                ++fired;
                throughMate += blocked;
            }
        }
        blocked = t.allyInLine(t.enemy(0), {t.player().x, t.player().y});
    });
    CHECK_MSG(throughMate == 0, "%d rounds fired through the squad mate", throughMate);
    CHECK_MSG(fired > 0, "he never stepped off the line to fire");
    CHECK(t.enemy(1).health >= mateHp * 0.5);   // stray rounds from the new spot may clip him, never kill him
    CHECK(!t.enemy(1).dead);
}

// A round fired anyway stops in the squad mate who is in the way, hurts him (never fatally) and spares the player.
TEST(an_enemy_round_through_a_squad_mate_stops_in_him) {
    GameTest t;
    t.setMap({});
    Enemy& shooter = t.addEnemy(1800, 1800, 0, bal::Personality::Cautious);
    shooter.stun = 1e9;
    Enemy& mate = t.addEnemy(2100, 1800, 0, bal::Personality::Cautious);
    mate.stun = 1e9;
    t.placePlayer(2600, 1800, cfg::kPi);
    const double hp = t.player().health, mateHp = t.enemy(1).health;
    Bullet b = Bullet::enemyShot(1830, 1800, 0);
    b.shooter = t.enemy(0).id;
    b.damage = 1000;
    b.height01 = 0.45;
    t.enemyRounds().push_back(b);
    t.run(1.0);
    CHECK(t.player().health == hp);
    CHECK(t.enemy(1).health < mateHp);
    CHECK(!t.enemy(1).dead && t.enemy(1).health >= 1.0);
    CHECK(t.enemy(0).health == t.enemy(0).maxHealth);   // never his own round
}

// Through a thin wall and into the squad mate beyond it: the wall still gets its hole (#154 review).
TEST(an_enemy_round_through_a_wall_into_a_squad_mate_still_marks_the_wall) {
    GameTest t;
    t.setMap({{1950, 1600, 6, 400}});
    t.setProp(4, WallMat::Plaster);
    Enemy& shooter = t.addEnemy(1800, 1800, 0, bal::Personality::Cautious);
    shooter.stun = 1e9;
    Enemy& mate = t.addEnemy(2000, 1800, 0, bal::Personality::Cautious);
    mate.stun = 1e9;
    t.placePlayer(2600, 1800, cfg::kPi);
    const double mateHp = t.enemy(1).health;
    const size_t h0 = t.holeCount();
    Bullet b = Bullet::enemyShot(1830, 1800, 0);
    b.shooter = t.enemy(0).id;
    b.damage = 20;
    b.height01 = 0.45;
    t.enemyRounds().push_back(b);
    t.run(0.5);
    CHECK_MSG(t.enemy(1).health < mateHp, "the round did not reach the mate through the plaster");
    CHECK(t.holeCount() > h0);
}

// Two soldiers searching the same spot split it up: none of the second man's spots repeat the first man's, and a
// spot the squad checked a moment ago is not searched again (#180).
TEST(a_squad_shares_its_search_instead_of_doubling_up) {
    int overlaps = 0, runs = 0;
    for (uint64_t seed = 1; seed <= 10; ++seed) {
        GameTest t;
        t.setMap({{1400, 1200, 30, 600}, {2000, 1500, 30, 700}, {1600, 2200, 500, 30}});
        t.seedRand(seed);
        t.addEnemy(1000, 1600, 0, bal::Personality::Cautious);
        t.addEnemy(1040, 1700, 0, bal::Personality::Cautious);
        t.placePlayer(3600, 3600, 0);
        t.buildSearchFor(0, {1800, 1800});
        t.enemy(0).tactic = Tactic::Search;   // (only a mate searching now holds his spots)
        t.buildSearchFor(1, {1800, 1800});
        const auto& a = t.enemy(0).searchPts;
        const auto& b = t.enemy(1).searchPts;
        ++runs;
        for (size_t i = 1; i < a.size(); ++i) {
            for (size_t j = 1; j < b.size(); ++j) {
                overlaps += std::hypot(a[i].x - b[j].x, a[i].y - b[j].y) < bal::SEARCH_SPREAD;
            }
        }
    }
    CHECK_MSG(overlaps == 0, "%d shared search spots in %d searches", overlaps, runs);
}

TEST(only_two_soldiers_close_in_on_a_lost_target_at_once) {
    GameTest t;
    t.setMap({});
    for (int i = 0; i < 5; i++) {
        Enemy& e = t.addEnemy(1000 + i * 40, 1500 + i * 150, 0, bal::Personality::Aggressive);
        e.aw.alarm();
        e.aw.see(10, 1.0);   // identified the player
        e.hasLkp = true;
        e.lkp = {3000, 1800};
        e.lkpAge = 0;
        e.lostSightT = 5;
    }
    t.placePlayer(5200, 3000, 0);
    t.player().health = 1e9;
    for (Enemy& e : t.enemies()) {
        t.thinkCombat(e);   // one decision each, in turn
    }
    int pushing = 0;
    for (Enemy& e : t.enemies()) {
        pushing += e.hasGoal && std::hypot(e.goal.x - 3000, e.goal.y - 1800) < 150;
    }
    CHECK_MSG(pushing <= bal::MAX_PUSHERS, "%d pushing", pushing);
    CHECK(pushing >= 1);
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
    CHECK(k.meter() > 70);
}

// A closed door at x=2000 with the player crouched at it, facing east.
static void mirrorSetup(GameTest& t) {
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    t.setMap(wall, {Door(2000, 1745, 30, 110, 0, 120)});
    t.placePlayer(1880, 1800, 0);
}

TEST(mirror_needs_crouch_and_a_closed_door) {
    InputState in;
    in.mirror = true;
    GameTest standing;
    mirrorSetup(standing);
    standing.addEnemy(2200, 1800, cfg::kPi, bal::Personality::Cautious);
    standing.run(bal::MIRROR_DEPLOY_TIME + 0.6, in);
    CHECK(standing.mirrorProgress() == 0 && standing.mirrorTags().empty());

    in.crouch = true;
    GameTest away;   // crouched but nowhere near a door
    mirrorSetup(away);
    away.placePlayer(1000, 1800, 0);
    away.run(bal::MIRROR_DEPLOY_TIME + 0.6, in);
    CHECK(away.mirrorProgress() == 0 && away.mirrorTags().empty());

    GameTest open;   // door already open
    mirrorSetup(open);
    open.door(0).open01 = 1;
    open.run(bal::MIRROR_DEPLOY_TIME + 0.6, in);
    CHECK(open.mirrorProgress() == 0);

    GameTest t;
    mirrorSetup(t);
    t.addEnemy(2200, 1800, cfg::kPi, bal::Personality::Cautious);
    t.run(bal::MIRROR_DEPLOY_TIME * 0.5, in);
    CHECK(t.mirrorProgress() > 0.3 && t.mirrorProgress() < 0.7 && t.mirrorTags().empty());   // still sliding under
    t.run(bal::MIRROR_DEPLOY_TIME * 0.7, in);
    CHECK(t.mirrorProgress() >= 1.0 && t.mirrorTags().size() == 1);
    InputState let;   // letting go pulls it back; the mark fades on its own
    let.crouch = true;
    t.run(0.1, let);
    CHECK(t.mirrorProgress() == 0 && t.mirrorTags().size() == 1);
    t.run(bal::MIRROR_TAG_TIME + 0.5, let);
    CHECK(t.mirrorTags().empty());
}

TEST(mirror_tags_only_soldiers_in_the_cone) {
    GameTest t;
    mirrorSetup(t);
    t.addEnemy(2200, 1800, cfg::kPi, bal::Personality::Cautious);   // straight past the door
    t.addEnemy(2100, 1500, cfg::kPi, bal::Personality::Cautious);   // far off to the side: outside the cone
    t.addEnemy(2800, 1800, cfg::kPi, bal::Personality::Cautious);   // beyond the range
    t.addEnemy(2250, 1820, cfg::kPi, bal::Personality::Cautious);   // dead soldiers are not marked
    t.kill(t.enemy(3));
    t.addEnemy(1700, 1800, 0, bal::Personality::Cautious);          // behind the player
    InputState in;
    in.mirror = true;
    in.crouch = true;
    t.run(bal::MIRROR_DEPLOY_TIME + 0.5, in);
    CHECK(t.mirrorTags().size() == 1);
    CHECK(std::hypot(t.mirrorTags()[0].x - 2200, t.mirrorTags()[0].y - 1800) < 80);
    CHECK(mirror::inCone(0, 0, 1, 0, 100, 10, 200, bal::MIRROR_COS_HALF));
    CHECK(!mirror::inCone(0, 0, 1, 0, 100, 150, 200, bal::MIRROR_COS_HALF));
    CHECK(!mirror::inCone(0, 0, 1, 0, -50, 0, 200, bal::MIRROR_COS_HALF));
}

TEST(mirror_keeps_two_close_soldiers_and_clears_on_a_round_reset) {
    GameTest t;
    mirrorSetup(t);
    t.addEnemy(2200, 1790, cfg::kPi, bal::Personality::Cautious);
    t.addEnemy(2230, 1820, cfg::kPi, bal::Personality::Cautious);
    InputState in;
    in.mirror = true;
    in.crouch = true;
    t.run(bal::MIRROR_DEPLOY_TIME + 0.8, in);   // several looks
    CHECK(t.mirrorTags().size() == 2);
    t.resetRoundForTest();
    CHECK(t.mirrorTags().empty() && t.mirrorProgress() == 0);
}

TEST(mirror_is_silent_and_leaves_the_door_shut) {
    GameTest t;
    mirrorSetup(t);
    t.addEnemy(2200, 1800, cfg::kPi, bal::Personality::Cautious);
    t.sounds().clear();
    InputState in;
    in.mirror = true;
    in.crouch = true;
    double peak = 0;
    t.run(bal::MIRROR_DEPLOY_TIME + 1.0, in, [&] { peak = std::max(peak, t.meter()); });
    CHECK(t.mirrorTags().size() == 1);
    CHECK(t.sounds().empty());
    CHECK(peak < 35);
    CHECK(!t.doors()[0].opening && t.doors()[0].closed());
}

// ============================================================
// WEAPONS / LOADOUTS
// ============================================================

TEST(weapon_table_is_sane) {
    using namespace loadout;
    int primaries = 0;
    int secondaries = 0;
    for (int i = 0; i < WEAPON_COUNT; i++) {
        const WeaponDef& w = def(i);
        (w.primary ? primaries : secondaries)++;
        CHECK_MSG(w.damage > 0 && w.magSize > 0 && w.fireDelay > 0 && w.modes != 0 && w.reserve >= w.magSize,
                  "%s", w.name);
        CHECK(w.sDamage >= 0 && w.sDamage <= 1 && w.sQuiet >= 0 && w.sQuiet <= 1);
        if (w.suppressedDb > 0) {
            CHECK_MSG(w.suppressedDb < w.noiseDb - 30, "%s suppressor must really help", w.name);
        }
        CHECK(w.noiseDb > bal::NOISE_WALK_STEP * 2);  // every gun is far louder than footsteps
    }
    CHECK(primaries >= 5);
    CHECK(secondaries >= 3);
    CHECK(def(SNIPER).damage > def(M4).damage * 3);
    CHECK(def(SNIPER).adsFov < def(M4).adsFov * 0.5);   // real zoom
    CHECK(def(SMG).fireDelay < def(M4).fireDelay);
    CHECK(def(REVOLVER).damage > def(M9).damage);
    CHECK(def(SHOTGUN).pellets > 5 && def(SHOTGUN).suppressedDb > 0);  // loud, but a shotgun can wear a can
    CHECK(def(REVOLVER).suppressedDb == 0);                              // a revolver cannot
    CHECK(def(M9).suppressedDb > 0 && def(LMG).suppressedDb > 0);
    {   // the can and the muzzle device share one slot, so a gun never wears both
        attach::Fit f;
        f[attach::MUZZLE] = attach::COMPENSATOR;
        CHECK(attach::effective(AK, f).recoil < def(AK).recoil);
        CHECK(!attach::suppressorFitted(AK, f));
        f[attach::MUZZLE] = attach::SUPPRESSOR;
        CHECK(attach::suppressorFitted(AK, f));
        CHECK(attach::effective(AK, f).recoil == def(AK).recoil);   // the compensator is off the barrel
        CHECK(attach::def(attach::SUPPRESSOR).slot == attach::MUZZLE);
        CHECK(attach::fits(SHOTGUN, attach::SUPPRESSOR) && !attach::fits(REVOLVER, attach::SUPPRESSOR));
    }
    CHECK(def(LMG).magSize >= 100 && def(LMG).moveSpeed < 1.0);          // heavy
    CHECK(def(SMG).noiseDb < def(M4).noiseDb);                           // 9mm is quieter
}

TEST(loadout_is_applied_to_ammo_fire_modes_and_utilities) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.primary = loadout::SHOTGUN;
    k.secondary = loadout::REVOLVER;
    k.utils[loadout::UTIL_FRAG] = 0;
    k.utils[loadout::UTIL_FLASH] = 3;
    k.utils[loadout::UTIL_DECOY] = 2;
    t.applyKit(k);
    Player& p = t.player();
    CHECK(p.mag[0] == 6 && p.reserve[0] == 24);   // default kit: 4 spare magazines of 6
    CHECK(p.mag[1] == 6 && p.reserve[1] == 12);
    CHECK(p.util[loadout::UTIL_FLASH] == 3 && p.util[loadout::UTIL_DECOY] == 2 && p.util[loadout::UTIL_FRAG] == 0);
    CHECK(p.utilSel == loadout::UTIL_FLASH);
    // The first three go on the belt (grenades first): three flashbangs here; the decoys ride in the bag.
    CHECK(p.utilSlot[0] == loadout::UTIL_FLASH && p.utilSlot[1] == loadout::UTIL_FLASH && p.utilSlot[2] == loadout::UTIL_FLASH);
    CHECK(t.mode() == loadout::SEMI);  // the shotgun only allows semi
    t.cycleMode();
    CHECK(t.mode() == loadout::SEMI);

    k.primary = loadout::M4;
    t.applyKit(k);
    CHECK(t.mode() == loadout::AUTO);
    t.cycleMode();
    CHECK(t.mode() == loadout::BURST);
    t.cycleMode();
    CHECK(t.mode() == loadout::SEMI);
    t.cycleMode();
    CHECK(t.mode() == loadout::AUTO);
}

TEST(every_gun_fires_uses_ammo_and_makes_its_own_noise) {
    using namespace loadout;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        GameTest t;
        t.setMap({});
        Loadout k;
        if (def(w).primary) {
            k.primary = w;
        } else {
            k.secondary = w;
        }
        t.applyKit(k);
        t.select(def(w).primary ? 0 : 1);
        t.placePlayer(1000, 1800, 0);
        const int slot = def(w).primary ? 0 : 1;
        const int before = t.player().mag[slot];
        t.sounds().clear();
        t.shoot();
        CHECK_MSG(t.player().mag[slot] == before - 1, "%s did not use a round", def(w).name);
        CHECK_MSG(!t.bullets().empty(), "%s fired nothing", def(w).name);
        CHECK_MSG(static_cast<int>(t.bullets().size()) == def(w).pellets, "%s fired %zu projectiles", def(w).name,
                  t.bullets().size());
        double loudest = 0;
        for (const SoundEvent& e : t.sounds()) {
            loudest = std::max(loudest, e.db);
        }
        CHECK_MSG(std::fabs(loudest - def(w).noiseDb) < 0.01, "%s noise %.0f vs %.0f", def(w).name, loudest, def(w).noiseDb);
        t.run(def(w).fireDelay + 0.1);
    }
}

TEST(suppressor_only_on_guns_that_allow_it) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    // A can is a muzzle part: buy it once and screw it onto any gun it suits.
    t.profile().money = 5000;
    CHECK(t.profile().buyOrFit(SHOTGUN, attach::SUPPRESSOR));   // the pump shotgun takes one
    CHECK(!t.profile().buyOrFit(REVOLVER, attach::SUPPRESSOR)); // the revolver's cylinder gap leaks the blast
    Loadout k;
    k.primary = SHOTGUN;
    k.secondary = REVOLVER;
    t.applyKit(k);
    CHECK(t.player().suppressors[0] && !t.player().suppressors[1]);
    CHECK(t.profile().buyOrFit(SMG, attach::SUPPRESSOR));
    k.primary = SMG;
    t.applyKit(k);
    CHECK(t.suppressed());
    t.sounds().clear();
    t.shoot();
    double loudest = 0;
    for (const SoundEvent& e : t.sounds()) {
        loudest = std::max(loudest, e.db);
    }
    CHECK(std::fabs(loudest - def(SMG).suppressedDb) < 0.01);
    // Taking it off again leaves the muzzle bare.
    CHECK(t.profile().buyOrFit(SMG, attach::SUPPRESSOR));
    t.applyKit(k);
    CHECK(!t.suppressed());
}

// ============================================================
// 3D GUN MODELS
// ============================================================

TEST(rounded_viewmodel_parts_keep_their_hand_layer) {
    m3::Model model;
    model.ellipsoid({0, 0, 0}, {0.03, 0.02, 0.04}, 12, 8, RGBA(80, 85, 90),
                    -1.5707963267948966, 1.5707963267948966, 1);
    CHECK(!model.polys.empty());
    for (const m3::Poly3& poly : model.polys) CHECK(poly.layer == 1);
}

TEST(iron_sights_line_up_on_the_aim_line) {
    using namespace loadout;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        if (traits(w).stockOptic != 0) {
            continue;  // a red dot or a scope as standard: their own sight pictures
        }
        gunmodel::Params p;
        p.weapon = w;
        gunmodel::Result gun = gunmodel::build(p);
        // Aimed, the gun is lowered by sightHeight, so the highest thing out front (the
        // front post / bead tip) must be exactly on the view axis, and nothing out front
        // may stand above it and hide the target.
        double top = -1;
        for (const m3::Poly3& q : gun.model.polys) {
            if (q.layer != 0) {
                continue;
            }
            for (int i = 0; i < q.n; i++) {
                if (q.p[i].z > 0.10) {
                    top = std::max(top, q.p[i].y);
                }
            }
        }
        CHECK_MSG(std::fabs(top - gun.sightHeight) < 0.0005, "%s: front sight tip %.4f, aim line %.4f", def(w).name,
                  top, gun.sightHeight);
        CHECK_MSG(std::fabs(gun.sight.y - gun.sightHeight) < 1e-6, "%s: sight point off the aim line", def(w).name);
    }
}

// A bevelled box is closed and every face points outward.
TEST(bevel_box_is_closed_and_faces_out) {
    m3::Model m;
    m.bevelBox({-1, -2, -3}, {1, 2, 3}, 0.2, RGBA(1, 2, 3));
    CHECK(m.polys.size() == 26);   // 6 faces, 12 edge chamfers, 8 corners
    for (const m3::Poly3& q : m.polys) {
        m3::V3 c{0, 0, 0};
        for (int i = 0; i < q.n; i++) {
            c = c + q.p[i];
        }
        c = c * (1.0 / q.n);
        CHECK(m3::dot(q.normal, c) > 0);
        // Counter-clockwise from outside, agreeing with the normal.
        CHECK(m3::dot(m3::cross(q.p[1] - q.p[0], q.p[2] - q.p[0]), q.normal) > 0);
    }
    // The model's bevel setting turns plain boxes into bevelled ones, but not ones too thin to carry it.
    m3::Model b;
    b.bevel = 0.1;
    b.box({0, 0, 0}, {1, 1, 1}, RGBA(1, 2, 3));
    CHECK(b.polys.size() == 26);
    m3::Model thin;
    thin.bevel = 0.1;
    thin.box({0, 0, 0}, {1, 1, 0.01}, RGBA(1, 2, 3));
    CHECK(thin.polys.size() == 6);
}

// A concave outline (an L) extruded into a slab: the end faces cover exactly the outline's area.
TEST(prism_triangulates_a_concave_outline) {
    m3::Model m;
    const std::vector<std::pair<double, double>> L{{0, 0}, {0, 3}, {1, 3}, {1, 1}, {2, 1}, {2, 0}};   // (y, z)
    m.prism(L, -0.5, 0.5, RGBA(1, 2, 3));
    double right = 0, left = 0;
    int sides = 0;
    for (const m3::Poly3& q : m.polys) {
        if (q.n == 3) {
            const double a = 0.5 * m3::length(m3::cross(q.p[1] - q.p[0], q.p[2] - q.p[0]));
            (q.normal.x > 0 ? right : left) += a;
            CHECK(std::fabs(q.p[0].x) > 0.49);
        } else {
            sides++;
        }
    }
    CHECK(sides == 6);
    CHECK(std::fabs(right - 4.0) < 1e-9 && std::fabs(left - 4.0) < 1e-9);   // area of the L
}

// Reloading turns the gun so the magazine well is on screen; at rest the pose is untouched.
TEST(reload_turns_the_magazine_well_into_view) {
    using namespace loadout;
    CHECK(gunmodel::magReloadDip(-1) == 0 && gunmodel::magReloadDip(0) == 0 && gunmodel::magReloadDip(0.5) == 1);
    CHECK(gunmodel::magReloadDip(1.0) == 0);
    m3::Camera cam;
    cam.f = 600.0 / std::tan(cfg::toRadians(75.0) * 0.5);
    cam.cx = 600;
    cam.cy = 400;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        const gunmodel::Pose hp = gunmodel::hipPose(w);
        const m3::Xform rest = gunmodel::tiltedPose(hp.pitch, hp.yaw, 0, hp.pos, gunmodel::reloadTilt(w, 0));
        const m3::Xform plain = gunmodel::tiltedPose(hp.pitch, hp.yaw, 0, hp.pos, gunmodel::ReloadTilt{});
        CHECK(m3::length(rest.t - plain.t) < 1e-12);
        if (def(w).style == GunStyle::Shotgun || def(w).style == GunStyle::Revolver) {
            continue;   // loaded through a port / the cylinder, not a magazine well
        }
        const bool handgun = def(w).style == GunStyle::Pistol || def(w).style == GunStyle::MachinePistol;
        const m3::V3 well = handgun ? m3::V3{0, -0.145, -0.05} : m3::V3{0, -0.105, 0.055};   // bottom of the well
        const m3::Xform mid = gunmodel::tiltedPose(hp.pitch, hp.yaw, 0, hp.pos, gunmodel::reloadTilt(w, 1));
        bool vis = false;
        const m3::V3 sp = m3::project(mid.apply(well), cam, &vis);
        CHECK_MSG(vis && sp.x > 0 && sp.x < 1200 && sp.y > 0 && sp.y < 800, "%s: well at %.0f,%.0f", def(w).name, sp.x, sp.y);
        bool before = false;
        const m3::V3 sp0 = m3::project(rest.apply(well), cam, &before);
        CHECK_MSG(sp.y < sp0.y, "%s: the well rises into view", def(w).name);
    }
}

// Night-sight dots are not buried in their posts: aimed down the iron sights, the depth-buffered render shows them.
TEST(iron_sight_dots_show_when_aiming) {
    m3::Camera cam;
    cam.f = 600.0 / std::tan(cfg::toRadians(75.0) * 0.5);
    cam.cx = 600;
    cam.cy = 400;
    for (int w : {loadout::AK, loadout::M9}) {
        gunmodel::Params p;
        p.weapon = w;
        const gunmodel::Result gun = gunmodel::build(p);
        const gunmodel::Pose ap = gunmodel::adsPose(w, gun);
        m3::Xform xf;
        xf.t = ap.pos;
        m3::Light light;
        light.perPixel = true;
        m3::RasterOut out;
        CHECK(m3::rasterize(gun.model, xf, cam, light, 1200, 800, nullptr, 1.0, out));
        int dots = 0;
        for (uint32_t c : out.rgba) {
            const int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
            dots += (c >> 24) > 200 && g > 200 && g > r + 30 && g > b + 30;
        }
        CHECK_MSG(dots > 0, "%s: no sight dot on screen", loadout::def(w).name);
    }
}

// The fresh magazine carries rounds you can see at its top until it is seated.
TEST(fresh_magazine_shows_its_rounds) {
    auto brass = [](double t) {
        gunmodel::Params p;
        p.weapon = loadout::M4;
        p.reload = t;
        int n = 0;
        for (const m3::Poly3& q : gunmodel::build(p).model.polys) {
            n += q.color.r == 201 && q.color.g == 158 && q.color.b == 74;
        }
        return n;
    };
    CHECK(brass(-1) == 0);
    CHECK(brass(0.3) == 0);    // the old magazine on its way out
    CHECK(brass(0.72) > 0);    // the new one on its way in
    CHECK(brass(0.95) == 0);   // seated: the rounds are inside the gun
}

TEST(every_gun_model_is_3d_points_forward_and_stays_on_screen) {
    using namespace loadout;
    m3::Camera cam;
    cam.f = 600.0 / std::tan(cfg::toRadians(75.0) * 0.5);
    m3::Light light;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        gunmodel::Params p;
        p.weapon = w;
        gunmodel::Result gun = gunmodel::build(p);
        // The carbine's own red dot comes from a model file when there is one.
        const attachmodel::Part* dot = def(w).style == GunStyle::Carbine ? attachmodel::get(attach::RED_DOT) : nullptr;
        const size_t ownSight = dot ? dot->model.polys.size() : 0;
        CHECK_MSG(gun.model.polys.size() > 150 && gun.model.polys.size() < (gunmodel::hasModelFiles(w) ? 20000u : 7000u) + ownSight,
                  "%s: %zu polys", def(w).name, gun.model.polys.size());
        const GunStyle st = def(w).style;
        const bool handgun = st == GunStyle::Pistol || st == GunStyle::Revolver || st == GunStyle::MachinePistol;
        CHECK_MSG(gun.muzzle.z > (handgun ? 0.15 : 0.20), "%s: muzzle at %.3f m", def(w).name, gun.muzzle.z);  // the barrel is in front of the receiver
        gunmodel::Pose hp = gunmodel::hipPose(w);
        m3::Xform xf;
        xf.r = m3::Mat3::rotY(hp.yaw) * m3::Mat3::rotX(hp.pitch);
        xf.t = hp.pos;
        m3::V3 tip = xf.apply(gun.muzzle);
        m3::V3 s = m3::project(tip, cam);
        // The muzzle is farther from the eye than the receiver (foreshortened, pointing away) ...
        CHECK_MSG(tip.z > hp.pos.z + 0.15, "%s muzzle z %.2f", def(w).name, tip.z);
        // ... and lands in the lower right of the screen, near the crosshair.
        CHECK_MSG(s.x > 600 && s.x < 900 && s.y > 400 && s.y < 700, "%s muzzle at %.0f,%.0f", def(w).name, s.x, s.y);
        std::vector<m3::Poly2> polys;
        m3::render(gun.model, xf, cam, light, polys);
        CHECK(polys.size() > 60);
        // Depth sorted back to front within a layer, nothing non-finite.
        bool ok = true;
        for (size_t i = 0; i < polys.size(); i++) {
            for (int k = 0; k < polys[i].n; k++) {
                ok = ok && std::isfinite(polys[i].x[k]) && std::isfinite(polys[i].y[k]);
            }
            if (i > 0 && polys[i].layer == polys[i - 1].layer) {
                ok = ok && polys[i].depth <= polys[i - 1].depth + 1e-9;
            }
        }
        CHECK_MSG(ok, "%s render order", def(w).name);
        // Aimed: the sight sits on the view axis.
        gunmodel::Pose ap = gunmodel::adsPose(w, gun);
        m3::Xform ax;
        ax.t = ap.pos;
        m3::V3 sight = m3::project(ax.apply(gun.sight), cam);
        CHECK_MSG(std::fabs(sight.x - 600) < 3 && std::fabs(sight.y - 400) < 14, "%s sight at %.0f,%.0f", def(w).name,
                  sight.x, sight.y);
    }
    // A suppressor extends the muzzle; hiding the firing hand removes polygons.
    gunmodel::Params a;
    a.weapon = M4;
    gunmodel::Params b = a;
    b.suppressor = true;
    CHECK(gunmodel::build(b).muzzle.z > gunmodel::build(a).muzzle.z + 0.05);
    gunmodel::Params c = a;
    c.firingHand = false;
    CHECK(gunmodel::build(c).model.polys.size() < gunmodel::build(a).model.polys.size());
    // Fitting a pistol can: the support hand (layer 1 polys) reaches out along the barrel.
    auto handFront = [](const gunmodel::Params& pp) {
        double zmax = -1e9;
        for (const m3::Poly3& q : gunmodel::build(pp).model.polys) {
            if (q.layer == 1) {
                for (int i = 0; i < q.n; i++) {
                    zmax = std::max(zmax, q.p[i].z);
                }
            }
        }
        return zmax;
    };
    gunmodel::Params pa;
    pa.weapon = M9;
    pa.suppressor = true;
    gunmodel::Params pb = pa;
    pb.supportBlend = 1.0;
    CHECK(handFront(pb) > handFront(pa) + 0.08);
}

TEST(reload_animation_moves_the_hand_and_the_magazine) {
    using namespace loadout;
    for (int w : {M4, AK, SMG, SHOTGUN, SNIPER, LMG, M9, REVOLVER, MACHINE_PISTOL}) {
        gunmodel::Params idle;
        idle.weapon = w;
        const gunmodel::Result base = gunmodel::build(idle);
        auto lowestOf = [](const gunmodel::Result& r, bool gunOnly) {
            double y = 1e9;
            for (const m3::Poly3& q : r.model.polys) {
                if (gunOnly && q.layer != 0) {
                    continue;   // the gun itself, not the hands
                }
                for (int i = 0; i < q.n; i++) {
                    y = std::min(y, q.p[i].y);
                }
            }
            return y;
        };
        auto lowest = [&](const gunmodel::Result& r) { return lowestOf(r, false); };
        bool moved = false;
        for (double t : {0.3, 0.45, 0.62, 0.75}) {
            gunmodel::Params rl = idle;
            rl.reload = t;
            const gunmodel::Result r = gunmodel::build(rl);
            moved = moved || lowest(r) < lowest(base) - 0.03 || r.model.polys.size() != base.model.polys.size()
                    || lowestOf(r, true) < lowestOf(base, true) - 0.03;   // a model magazine dropping out
        }
        CHECK_MSG(moved, "weapon %d shows no reload animation", w);
        gunmodel::Params done = idle;
        done.reload = 1.0;
        CHECK(gunmodel::build(done).model.polys.size() == base.model.polys.size());
    }
}

TEST(shotgun_reload_time_depends_on_the_shells_it_takes) {
    using namespace loadout;
    const double rt = def(SHOTGUN).reloadTime;
    const ShellPlan one = loadout::shellPlan(rt, 5, 6, 30);
    const ShellPlan four = loadout::shellPlan(rt, 2, 6, 30);
    const ShellPlan empty = loadout::shellPlan(rt, 0, 6, 30);
    CHECK(one.shells == 1 && four.shells == 4 && empty.shells == 6);
    CHECK(!one.racks && !four.racks && empty.racks);           // only an empty gun is racked
    CHECK(one.total() < four.total() && four.total() < empty.total());
    CHECK(one.total() < rt && empty.total() > rt);              // topping up is quick, a dry tube slow
    CHECK(loadout::shellPlan(rt, 2, 6, 2).shells == 2);         // never more than are carried
}

TEST(shotgun_loads_shell_by_shell_and_firing_stops_the_reload) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.primary = loadout::SHOTGUN;
    t.applyKit(k);
    Player& p = t.player();
    const double rt = loadout::def(loadout::SHOTGUN).reloadTime;
    // Two shells fired: two go back in, one at a time.
    p.mag[0] = 4;
    const int spare = p.reserve[0];
    t.game.startReload();
    CHECK(p.reloading && p.shellReload && p.reloadShells == 2);
    const loadout::ShellPlan sp = loadout::shellPlan(rt, 4, 6, spare);
    CHECK(std::fabs(p.reloadTotal - sp.total()) < 1e-9);
    t.run(sp.start + sp.each * 0.5);
    CHECK(p.mag[0] == 4);
    t.run(sp.each);
    CHECK(p.mag[0] == 5 && p.reserve[0] == spare - 1);          // first shell in
    t.run(sp.each);
    CHECK(p.mag[0] == 6 && p.reserve[0] == spare - 2);
    t.run(sp.end + 0.1);
    CHECK(!p.reloading);
    // From empty: shells, then a rack. Pulling the trigger after two shells cuts to the rack.
    p.mag[0] = 0;
    const loadout::ShellPlan dry = loadout::shellPlan(rt, 0, 6, p.reserve[0]);
    t.game.startReload();
    CHECK(p.reloadRacks && std::fabs(p.reloadTotal - dry.total()) < 1e-9);
    t.run(dry.start + dry.each * 2 + 0.05);
    CHECK(p.mag[0] == 2);
    t.shoot();
    CHECK(p.mag[0] == 2 && p.reloading && p.reloadShells == 2);   // no shot yet: the gun is racked first
    t.run(dry.rack + dry.end + 0.1);
    CHECK(!p.reloading && p.mag[0] == 2);
    // Not empty: pulling the trigger between shells fires straight away.
    t.game.startReload();
    t.run(sp.start + sp.each + 0.05);
    CHECK(p.mag[0] == 3);
    t.shoot();
    CHECK(!p.reloading && p.mag[0] == 2);
    // Nothing in yet: the press is ignored and loading goes on.
    t.game.startReload();
    t.run(0.05);
    t.shoot();
    CHECK(p.reloading && p.mag[0] == 2);
    t.run(rt * 3);
    // Shells dropped from the pack mid-reload: the reload ends after the ones already in.
    p.mag[0] = 0;
    p.reserve[0] = 10;
    t.game.startReload();
    t.run(dry.start + dry.each + 0.05);
    CHECK(p.mag[0] == 1);
    p.reserve[0] = 0;
    t.run(0.05);
    CHECK(p.reloadShells == 1 && p.reloadTotal < dry.total());
    t.run(dry.rack + dry.end + 0.1);
    CHECK(!p.reloading && p.mag[0] == 1);
    // Switching guns mid-reload keeps the shells already in.
    p.mag[0] = 2;
    p.reserve[0] = 10;
    t.game.startReload();
    t.run(sp.start + sp.each + 0.05);
    t.select(1);
    CHECK(!p.reloading && p.mag[0] == 3 && p.reserve[0] == 9);
}

TEST(reload_rack_comes_after_the_magazine_is_seated) {
    CHECK(gunmodel::reloadRack(-1) == 0 && gunmodel::reloadRack(0.5) == 0 && gunmodel::reloadRack(0.84) == 0);
    CHECK(gunmodel::reloadRack(0.92) > 0.99);
    CHECK(gunmodel::reloadRack(1.0) < 0.01);
    CHECK(gunmodel::reloadRack(0.89) > 0 && gunmodel::reloadRack(0.89) < 1);
}

TEST(a_cancelled_reload_stops_its_sound_and_a_finished_one_does_not) {
    auto setup = [](GameTest& t) {
        t.setMap({});
        t.fakePistolReloadClip();
        loadout::Loadout k;
        k.primary = loadout::M4;
        k.secondary = loadout::DEAGLE;
        k.backpack = pack::LARGE;
        k.mags[1] = 3;
        t.applyKit(k);
        t.game.selectWeapon(1);
        t.run(1.5);   // drawn
        t.player().mag[1] = 2;
    };
    for (int cancel = 0; cancel < 4; cancel++) {
        GameTest t(-1, 1, false, true);   // every sample counts as loaded: the pistol reload clip plays
        setup(t);
        Player& p = t.player();
        const int before = t.audio.stopRequests();
        t.game.startReload();
        CHECK(p.reloading);
        t.run(0.1);
        CHECK(t.audio.stopRequests() == before);
        if (cancel == 0) {
            t.game.selectWeapon(0);
        } else if (cancel == 1) {
            t.game.meleeKey();
        } else if (cancel == 2) {
            t.game.toggleHolster();
        } else {
            t.setHealth(0);
            t.run(0.05);
        }
        CHECK(!p.reloading);
        CHECK(t.audio.stopRequests() == before + 1);
    }
    // A reload that runs to the end leaves its clip alone, and so does a later weapon change.
    GameTest t(-1, 1, false, true);
    setup(t);
    Player& p = t.player();
    const int before = t.audio.stopRequests();
    t.game.startReload();
    t.run(p.reloadTotal + 0.2);
    CHECK(!p.reloading);
    CHECK(p.mag[1] > 2);
    t.game.selectWeapon(0);
    CHECK(t.audio.stopRequests() == before);
}

TEST(cancelling_a_reload_after_the_magazine_is_seated_keeps_the_full_magazine) {
    for (int cancel = 0; cancel < 3; cancel++) {
        GameTest t;
        t.setMap({});
        loadout::Loadout k;
        k.primary = loadout::M4;
        k.backpack = pack::LARGE;
        k.mags[0] = 3;
        t.applyKit(k);
        Player& p = t.player();
        const int ms = loadout::def(k.primary).magSize + 1;   // the round in the chamber stays (a tactical reload)
        p.mag[0] = 5;
        const int reserve0 = p.reserve[0];
        t.game.startReload();
        CHECK(p.reloading);
        // Not yet seated: a cancel leaves the old magazine.
        p.reloadT = 0.5 * p.reloadTotal;
        t.run(0.05);
        CHECK(p.mag[0] == 5 && p.reserve[0] == reserve0);
        // Seated: the swap is done, and a cancel keeps it.
        p.reloadT = 0.9 * p.reloadTotal;
        t.run(0.05);
        CHECK(p.mag[0] == std::min(ms, 5 + reserve0));
        CHECK(p.reserve[0] == 5 + reserve0 - p.mag[0]);
        const int reserveAfter = p.reserve[0];
        if (cancel == 0) {
            t.game.selectWeapon(1);
            t.game.selectWeapon(0);
        } else if (cancel == 1) {
            t.game.meleeKey();
        } else {
            t.game.toggleHolster();
        }
        CHECK(!p.reloading && p.reloadT == 0);
        t.run(1.0);
        CHECK(p.mag[0] == std::min(ms, 5 + reserve0) && p.reserve[0] == reserveAfter);   // not swapped twice
    }
    // A cancel at 50% leaves 5 rounds.
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.primary = loadout::M4;
    t.applyKit(k);
    Player& p = t.player();
    p.mag[0] = 5;
    t.game.startReload();
    p.reloadT = 0.5 * p.reloadTotal;
    t.run(0.05);
    t.game.selectWeapon(1);
    t.game.selectWeapon(0);
    CHECK(p.mag[0] == 5);
}

TEST(the_game_uses_the_model_for_the_tracer_origin) {
    GameTest t;
    t.setMap({});
    Vec2 hip = t.barrelToScreen();
    CHECK(hip.x > 600 && hip.x < 900 && hip.y > 400 && hip.y < 700);
    t.setAds(1.0);
    Vec2 ads = t.barrelToScreen();
    CHECK(std::hypot(ads.x - 600, ads.y - 400) < std::hypot(hip.x - 600, hip.y - 400));   // aimed: muzzle nearer the crosshair
}

// ============================================================
// GRENADE HANDLING
// ============================================================

TEST(frag_blast_kills_the_thrower_up_close_but_not_from_range_or_behind_cover) {
    auto healthAfter = [](double distance, bool wall) {
        GameTest t;
        if (wall) {
            t.setMap({{1100, 1500, 40, 600}});
        } else {
            t.setMap({});
        }
        t.placePlayer(1000, 1800, 0);
        t.explodeAt(1000 + distance, 1800);
        return t.player().health;
    };
    CHECK(healthAfter(60, false) <= 0);             // at your feet: lethal
    CHECK(healthAfter(150, false) < 40);            // very close: nearly lethal
    CHECK(healthAfter(300, false) > 40 && healthAfter(300, false) < 100);
    CHECK(healthAfter(400, false) == 100);          // outside the blast
    CHECK(healthAfter(150, true) == 100);           // cover protects
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.explodeAt(1050, 1800);
    CHECK(t.player().health <= 0 && t.deathCause().find("GRENADE") != std::string::npos);
}

TEST(a_lean_is_a_head_tilt_slows_you_and_a_sprint_straightens_you) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    InputState lean;
    lean.leanRight = true;
    t.run(1.0, lean);
    const Vec2 e = t.eyePos();
    CHECK(std::abs(std::hypot(e.x - 1000, e.y - 1800) - cfg::LEAN_EYE_SHIFT) < 0.5);
    CHECK(cfg::LEAN_EYE_SHIFT < 20);                       // under half a metre, not a sidestep
    CHECK(std::abs(t.leanRollNow()) > 0.12);           // and the head really tilts
    // Walking leaned out is slower than walking upright.
    InputState walk;
    walk.forward = true;
    GameTest u;
    u.setMap({});
    u.placePlayer(1000, 1800, 0);
    u.run(1.0, walk);
    InputState walkLean = walk;
    walkLean.leanRight = true;
    t.run(1.0, walkLean);
    CHECK(t.moveSpeedNow() < u.moveSpeedNow() * 0.8);
    // Sprinting with a lean key held: you run upright.
    GameTest s;
    s.setMap({});
    s.placePlayer(1000, 1800, 0);
    InputState run;
    run.forward = true;
    run.sprint = true;
    run.leanLeft = true;
    s.run(1.0, run);
    CHECK(std::abs(s.player().lean) < 0.05);
}

TEST(leaning_round_a_corner_lets_the_bullets_through) {
    // A wall ends just ahead; the enemy stands beyond its end, off to the side.
    // Leaning right moves the head (and the gun) past the wall's end.
    auto fireFromLean = [](double lean) {
        GameTest t;
        t.setMap({{1450, 0, 30, 1030}});
        t.placePlayer(1400, 1020, 0);
        t.addEnemy(2000, 1048, cfg::kPi, bal::Personality::Cautious);
        InputState in;
        in.leanRight = lean > 0;
        t.run(0.6, in);
        t.shoot();
        t.run(0.6, in);
        return t.enemy(0).health < 60 || t.enemy(0).dead;
    };
    CHECK(!fireFromLean(0));   // from behind the wall the wall takes the round
    CHECK(fireFromLean(1));    // leaning out, the round leaves the gun and finds the enemy
}

// Face to a wall the gun pulls back and drops (no sights), and stepping away brings it back smoothly (#221).
TEST(the_gun_tucks_back_against_a_wall_and_returns_when_clear) {
    GameTest t;
    t.setMap({{1440, 0, 40, 3600}});
    t.placePlayer(1300, 1800, 0);   // well back from the wall
    t.run(0.5);
    CHECK(t.gunTuckNow() < 0.05);
    const m3::Xform free = t.heldPoseNow();
    t.placePlayer(1415, 1800, 0);   // face to it
    InputState aim;
    aim.aimHeld = true;
    t.run(0.6, aim);
    CHECK(t.gunTuckNow() > 0.8);
    CHECK(t.adsNow() == 0.0);
    CHECK(t.heldPoseNow().t.z < free.t.z - 0.05);   // drawn back toward you
    t.placePlayer(1300, 1800, 0);
    double prev = t.gunTuckNow();
    bool smooth = true;
    for (int i = 0; i < 60; ++i) {
        t.run(1.0 / 60);
        smooth = smooth && prev - t.gunTuckNow() < 0.3;   // no snap back
        prev = t.gunTuckNow();
    }
    CHECK(smooth && t.gunTuckNow() < 0.05);
}

TEST(gun_never_starts_a_round_beyond_a_wall_it_is_pressed_against) {
    GameTest t;
    t.setMap({{1440, 0, 40, 3600}});                   // a wall right in front of the gun
    t.placePlayer(1400, 1800, 0);
    Vec2 b = t.barrelWorld();
    CHECK(b.x < 1440);
}

// A bullet fired straight at an enemy standing behind a wall of the given material.
// Returns the damage the enemy took (0 = the wall stopped it).
static double damageThroughWall(WallMat mat, int thickness, int weapon) {
    GameTest t;
    t.setMap({{1700, 800, thickness, 800}});
    t.setMaterial(mat);
    loadout::Loadout k;
    k.primary = weapon;
    t.applyKit(k);
    t.select(0);
    t.placePlayer(1200, 1200, 0);
    t.addEnemy(2200, 1200, loadout::def(weapon).style == loadout::GunStyle::Sniper ? 0 : cfg::kPi,
               bal::Personality::Cautious);
    t.enemy(0).health = 1000;
    t.enemy(0).stun = 1000;   // keep the target where it is
    for (int i = 0; i < 3 && t.enemy(0).health >= 1000; i++) {
        t.shoot();
        t.run(0.5);
    }
    return 1000 - t.enemy(0).health;
}

TEST(rounds_punch_through_thin_walls_and_lose_damage) {
    using namespace loadout;
    const double open = damageThroughWall(WallMat::Plaster, 1, M4);       // a 1 unit sliver: effectively open
    const double drywall = damageThroughWall(WallMat::Plaster, 22, M4);
    const double brick = damageThroughWall(WallMat::Brick, 30, M4);
    const double concrete = damageThroughWall(WallMat::Concrete, 30, M4);
    CHECK(open > 0);
    CHECK(drywall > 0 && drywall < open);       // goes through, weaker
    CHECK(brick > 0 && brick < drywall);        // thicker and harder: weaker still
    CHECK(concrete == 0);                       // a rifle does not get through concrete
    CHECK(damageThroughWall(WallMat::Concrete, 30, SNIPER) > 0);   // a sniper rifle does
    CHECK(damageThroughWall(WallMat::Brick, 30, SMG) == 0);        // a submachine gun does not
    CHECK(damageThroughWall(WallMat::Sandbag, 80, AK) == 0);
}

TEST(a_fast_round_cannot_skip_over_a_thin_wall) {
    // Walls are thinner than one frame of bullet travel (53 units at 60 fps, 160 at a lag spike).
    auto healthAfter = [](bool withWall) {
        GameTest t;
        t.setMap(withWall ? std::vector<IRect>{{1700, 800, 30, 800}} : std::vector<IRect>{});
        t.setMaterial(WallMat::Concrete);
        t.placePlayer(1200, 1200, 0);
        t.addEnemy(2200, 1200, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        t.shoot();
        for (int i = 0; i < 12; i++) {
            t.game.updateGame(0.05);               // a bad frame rate: 160 units per step
        }
        return t.enemy(0).health;
    };
    CHECK(healthAfter(false) < 1000);              // control: the shot does connect
    CHECK(healthAfter(true) == 1000);              // concrete stopped it even though a step jumped across it
}

TEST(window_panes_match_the_geometry) {
    const windows::Row row = windows::rowFor(100, 1100);
    CHECK(row.count == 4);
    for (int pane = 0; pane < row.count * 2; pane++) {
        CHECK_MSG(windows::paneAt(row, windows::paneCentre(row, pane)) == pane, "pane %d", pane);
    }
    CHECK(windows::paneAt(row, windows::paneCentre(row, 3) + windows::kWidth / 2.0 - 2) == -1);  // the frame
    CHECK(windows::paneAt(row, row.windowStart(1) - 5) == -1);                                     // bare wall between windows
    CHECK(windows::paneAt(row, 110) == -1 && windows::paneAt(row, 1090) == -1);                   // bare wall at the ends
    CHECK(windows::kLow < 0.5 && windows::kHigh > 0.5);                                 // eye height is at glass height
}

TEST(a_bullet_breaks_a_window_pane_and_keeps_going) {
    auto build = [](GameTest& t) {
        t.setMap({{1700, 650, 30, 800}});
        t.makeWindowWall();
        t.placePlayer(1200, 1010, 0);
        t.addEnemy(2200, 1010, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
    };
    GameTest t;
    build(t);
    const int key = t.paneKey(4, 1700, 1010);
    CHECK(key >= 0);
    CHECK(!t.paneBroken(key));
    CHECK(!t.los(1200, 1010, 2200, 1010));               // intact glass is dark and opaque, like the wall around it
    t.shoot();
    t.run(0.6);
    CHECK(t.paneBroken(key));                            // the pane is gone
    CHECK(t.enemy(0).health < 1000);                     // and the round carried on to the enemy
    const double firstHit = 1000 - t.enemy(0).health;
    CHECK(firstHit > 20);                                // glass barely slows it (M4: 25 x 0.92)
    // Now the gap is open: no glass to break, sight goes through, a second shot loses nothing more.
    CHECK(t.los(1200, 1010, 2200, 1010));
    t.enemy(0).health = 1000;
    t.shoot();
    t.run(0.6);
    CHECK(1000 - t.enemy(0).health > firstHit - 0.01);
}

TEST(a_thrown_grenade_breaks_a_window_and_flies_through) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1200, 1010, 0);
    const int key = t.paneKey(4, 1700, 1010);
    CHECK(key >= 0 && !t.paneBroken(key));
    Grenade& g = t.addGrenade(loadout::UTIL_FRAG, 1500, 1010, 30);
    g.h = 0.5;
    g.vh = 0;
    g.vx = 1500;
    t.run(1.0);
    CHECK(t.paneBroken(key));                  // the pane went
    CHECK(t.grenades()[0].x > 1730);           // and the grenade is outside
    // A second one through the open gap: no more glass, still through.
    Grenade& h = t.addGrenade(loadout::UTIL_FRAG, 1500, 1010, 30);
    h.h = 0.5;
    h.vh = 0;
    h.vx = 1500;
    t.run(1.0);
    CHECK(t.grenades()[1].x > 1730);
}

// The thrown utility's flight (Game::stepGrenadeBody) is the one simulation behind the live grenade and the preview.
TEST(a_thrown_grenade_bounces_straight_back_off_a_wall) {
    GameTest t;
    t.setMap({{2000, 1000, 30, 800}});
    t.placePlayer(1000, 1400, 0);
    Grenade g(1800, 1400, 900, 0, 3);
    g.h = 0.5;
    g.vh = 0;
    bool bounced = false;
    double maxX = 0;
    for (int i = 0; i < 60; i++) {
        bounced = t.stepGrenade(g) && g.vx < 0 ? true : bounced;
        maxX = std::max(maxX, g.x);
    }
    CHECK(bounced);
    CHECK(g.vx < 0);              // coming back
    CHECK(maxX < 2000 - 4);       // never inside the wall
    CHECK(std::fabs(g.y - 1400) < 1e-6);   // straight back: no sideways kick
    Vec2 end;
    CHECK(t.previewThrow(Grenade(1800, 1400, 900, 0, 3), end) >= 1);
    CHECK(end.x < 2000);
}

TEST(a_thrown_grenade_bounces_off_the_floor_lower_each_time) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1400, 0);
    Grenade g(1500, 1400, 0, 0, 3);
    g.h = 0.8;
    g.vh = 0;
    int bounces = 0;
    double lowest = 1;
    for (int i = 0; i < 120; i++) {
        const double vhBefore = g.vh;
        if (t.stepGrenade(g)) {
            bounces++;
            CHECK(vhBefore < 0 && g.vh > 0);   // it was coming down and goes back up
        }
        lowest = std::min(lowest, g.h);
    }
    CHECK(bounces >= 1);
    CHECK(lowest >= 0.04 - 1e-9);   // never through the floor
    CHECK(g.h < 0.06);              // and it settles on it
}

TEST(a_thrown_grenade_ignores_small_props_but_bounces_off_large_ones) {
    GameTest t;
    // A barrel in the lane (small prop), a crate wall further on (large prop), both lower than the throw's top.
    t.setMap({{1700, 1380, 40, 40}, {1900, 1300, 80, 200}}, {}, ZoneType::Street, {0.3f, 0.6f});
    t.setWallMat(4, WallMat::Barrel);
    t.setWallMat(5, WallMat::Crate);
    t.placePlayer(1000, 1400, 0);
    Grenade g(1500, 1400, 900, 0, 3);
    g.h = 0.2;   // low: below both tops all the way
    g.vh = 0.5;
    double topAtBarrel = 0;
    for (int i = 0; i < 30; i++) {
        t.stepGrenade(g);
        if (g.x > 1690 && g.x < 1750) topAtBarrel = std::max(topAtBarrel, g.h);
    }
    CHECK(topAtBarrel > 0 && topAtBarrel < 0.3);   // it went by the barrel below the barrel's top
    CHECK(g.x > 1760);                             // straight past it
    for (int i = 0; i < 60; i++) {
        t.stepGrenade(g);
    }
    CHECK(g.x < 1900 && g.vx < 0);   // but the crate sends it back
    // High over the top of a large but low prop: no bounce at all.
    Grenade hi(1800, 1400, 900, 0, 3);
    hi.h = 0.9;
    hi.vh = 0.6;
    for (int i = 0; i < 40; i++) {
        t.stepGrenade(hi);
    }
    CHECK(hi.x > 2000 && hi.vx > 0);
}

TEST(the_throw_preview_ends_where_the_live_grenade_does) {
    GameTest t;
    t.setMap({{2000, 1000, 30, 800}, {1600, 1450, 80, 80}}, {}, ZoneType::Street, {1.0f, 0.5f});
    t.setWallMat(5, WallMat::Crate);
    t.placePlayer(1000, 1400, 0);
    Grenade g(1300, 1400, 1100, 160, 2.0);
    g.h = 0.45;
    g.vh = 1.2;
    Vec2 predicted;
    t.previewThrow(g, predicted);
    t.grenades().push_back(g);
    Vec2 last{0, 0};
    t.run(2.5, {}, [&] {
        if (!t.grenades().empty()) {
            last = {t.grenades()[0].x, t.grenades()[0].y};
        }
    });
    std::printf("    preview %.1f,%.1f  live %.1f,%.1f\n", predicted.x, predicted.y, last.x, last.y);
    CHECK(std::hypot(predicted.x - last.x, predicted.y - last.y) < 3);
}

TEST(a_grenade_low_on_the_floor_bounces_off_a_window_wall) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1200, 1010, 0);
    const int key = t.paneKey(4, 1700, 1010);
    Grenade& g = t.addGrenade(loadout::UTIL_FRAG, 1500, 1010, 30);   // below the sill: h 0.04
    g.vx = 500;
    t.run(1.0);
    CHECK(!t.paneBroken(key) && t.grenades()[0].x < 1700);
}

TEST(dropped_backpack_items_land_on_the_floor_and_can_be_picked_up) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    Player& p = t.player();
    p.medkits = 2;
    p.magsHeld[0] = 4;
    p.reserve[0] = 4 * t.game.backpackBag().s[0].magSize;
    inv::Bag b = t.game.backpackBag();
    inv::dropItem(b, {inv::Kind::Medkit, 0, 0});
    inv::dropItem(b, {inv::Kind::Mag, 0, 0});
    CHECK(b.dropped.size() == 2 && b.dropped[1].rounds == b.s[0].magSize);
    t.game.setBackpackBag(b);
    CHECK(b.dropped.empty());                      // handed to the world once
    CHECK(t.itemDrops().size() == 2 && p.medkits == 1 && p.magsHeld[0] == 3);
    t.game.setBackpackBag(b);
    CHECK(t.itemDrops().size() == 2);              // not again on the next update
    t.interact();                                  // F with them at your feet
    t.interact();
    CHECK(t.itemDrops().empty() && p.medkits == 2 && p.magsHeld[0] == 4);
    t.interact();                                  // nothing left to pick up
    CHECK(t.itemDrops().empty());
}

TEST(a_dropped_item_out_of_reach_or_without_a_gun_stays_put) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.itemDrops().push_back({1000 + bal::ITEM_PICKUP_RANGE + 40, 1000, static_cast<int>(inv::Kind::Medkit), 0, 0, 0});
    t.player().medkits = 0;
    t.interact();
    CHECK(t.itemDrops().size() == 1 && t.player().medkits == 0);   // too far
    t.itemDrops()[0] = {1000, 1000, static_cast<int>(inv::Kind::Mag), loadout::SHOTGUN, 8, 0};
    t.interact();
    CHECK(t.itemDrops().size() == 1);   // no 12-gauge gun carried
}

TEST(inventory_pickup_rules) {
    inv::Bag b;
    b.s[0] = inv::makeStock(loadout::M4, 30, 60, 2, 0, 0);
    b.s[1] = inv::makeStock(loadout::M9, 12, 24, 2, 0, 0);
    inv::Drop box;
    box.kind = static_cast<int>(inv::Kind::Box);
    box.gun = loadout::M4;
    box.rounds = 90;
    CHECK(inv::pickUp(b, box) && b.s[0].loose == 90 && b.s[0].boxes >= 1);
    CHECK(inv::ammoSlotFor(b, loadout::M9) == 1);
    inv::Drop med;
    med.kind = static_cast<int>(inv::Kind::Medkit);
    b.medkits = bal::MAX_MEDKITS;
    CHECK(!inv::pickUp(b, med));
}

TEST(a_melee_swing_breaks_a_window_in_reach) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1660, 1010, 0);
    const int key = t.paneKey(4, 1700, 1010);
    CHECK(key >= 0);
    t.melee();
    t.run(1.0);
    CHECK(t.paneBroken(key));
}

// A door has 150 hit points and every round takes its damage off them: six M4 rounds (25), two shotgun shells
// (9 pellets x 13).
TEST(doors_have_150_hit_points_and_break_from_damage) {
    using namespace loadout;
    CHECK(Door::kHitPoints == 150);
    for (int weapon : {SHOTGUN, M4}) {
        GameTest t;
        t.setMap({}, {Door(1700, 940, 30, 140, 0, 140)});
        Loadout k;
        k.primary = weapon;
        t.applyKit(k);
        t.select(0);
        t.placePlayer(1560, 1010, 0);   // close: every pellet lands on the door
        const int need = static_cast<int>(std::ceil(Door::kHitPoints / (def(weapon).damage * def(weapon).pellets) - 1e-9));
        CHECK(need == (weapon == SHOTGUN ? 2 : 6));
        for (int i = 0; i < need; i++) {
            CHECK_MSG(!t.door(0).broken, "weapon %d broke early at shot %d dmg %.2f", weapon, i, t.door(0).damage);
            t.shoot();
            t.run(0.9);
        }
        CHECK_MSG(t.door(0).broken, "weapon %d: door damage %.2f", weapon, t.door(0).damage);
        CHECK(!t.door(0).closed() || t.door(0).open01 < 1);
        t.run(1.0);
        CHECK(!t.door(0).closed());   // it has swung out of the way
    }
}

// Melee swings and explosions damage doors too.
TEST(melee_and_blasts_break_doors) {
    using namespace loadout;
    GameTest t;
    t.setMap({}, {Door(1700, 940, 30, 140, 0, 140)});
    t.setMelee(TOMAHAWK);
    t.placePlayer(1655, 1010, 0);
    int swings = 0;
    while (!t.door(0).broken && swings < 20) {
        const float before = t.door(0).damage;
        t.melee();
        t.run(1.0);
        CHECK(t.door(0).broken || t.door(0).damage > before);   // every swing takes hit points off
        swings++;
    }
    CHECK(t.door(0).broken);
    CHECK(swings == static_cast<int>(std::ceil(Door::kHitPoints / (melee(TOMAHAWK).damage * 2.0) - 1e-9)));
    GameTest g;
    g.setMap({}, {Door(1700, 940, 30, 140, 0, 140)});
    g.placePlayer(800, 1010, 0);
    g.blastAt(1650, 1010, 260, 120);
    CHECK(g.door(0).damage > 0);
    // Not through a wall: the same blast behind a wall leaves the door alone.
    GameTest w;
    w.setMap({{1600, 700, 30, 700}}, {Door(1700, 940, 30, 140, 0, 140)});
    w.placePlayer(800, 1010, 0);
    w.blastAt(1560, 1010, 260, 120);
    CHECK(w.door(0).damage == 0);
}

TEST(aimed_rounds_hit_far_away_enemies_despite_the_slight_drop) {
    using namespace loadout;
    for (int weapon : {M4, SMG, M9}) {
        for (double dist : {1500.0, 3000.0, 4300.0}) {
            // At 100 m the dice matter, so it is judged over three runs (about 92% hit there over seeds 1 to 12).
            const uint64_t runs = dist > 4000 ? 3 : 1;
            int hits = 0;
            for (uint64_t seed = 1; seed <= runs; seed++) {
                GameTest t(-1, seed);
                t.setMap({});
                Loadout k;
                k.primary = weapon == M9 ? M4 : weapon;
                k.secondary = weapon == M9 ? M9 : k.secondary;
                t.applyKit(k);
                t.select(weapon == M9 ? 1 : 0);
                t.placePlayer(200, 1800, 0);
                t.addEnemy(200 + dist, 1800, cfg::kPi, bal::Personality::Cautious);
                t.enemy(0).health = 100000;
                t.enemy(0).stun = 100000;
                for (int i = 0; i < 10; i++) {
                    const double h0 = t.enemy(0).health;
                    t.shoot();
                    t.run(1.6, {}, [&] { t.setAds(1.0); });
                    hits += t.enemy(0).health < h0 ? 1 : 0;
                }
            }
            // Nearly all up to 70 m; at 100 m (4300 units) the spread lets a few go wide.
            CHECK_MSG(hits >= (dist > 4000 ? 18 : 9), "weapon %d at %.0f units: %d/%d hits", weapon, dist, hits,
                      static_cast<int>(runs) * 10);
        }
    }
}

TEST(bullets_drop_slightly_and_are_zeroed_at_the_zero_range) {
    const double v = cfg::PLAYER_BULLET_SPEED;
    auto height = [&](double range) {
        const double t = range / v;
        const double vz0 = cfg::BULLET_DROP * 0.5 * (cfg::BULLET_ZERO_RANGE / v);
        return vz0 * t - 0.5 * cfg::BULLET_DROP * t * t;
    };
    CHECK(std::fabs(height(cfg::BULLET_ZERO_RANGE)) < 1e-9);
    CHECK(height(4800) > -0.06 && height(4800) < 0);   // slight: well under a body height
    CHECK(height(1500) > 0 && height(1500) < 0.02);
}

TEST(bullets_are_fast_and_drop_sixty_percent_less) {
    CHECK(cfg::PLAYER_BULLET_SPEED >= 9000);
    CHECK(std::fabs(cfg::BULLET_DROP - 0.05 * 0.4) < 1e-12);
}

TEST(a_fast_bullet_does_not_tunnel_through_a_thick_wall_or_an_enemy) {
    auto lost = [](bool wall, int wallW) {
        GameTest t;
        if (wall) {
            t.setMap({{1500, 800, wallW, 600}});
        } else {
            t.setMap({});
        }
        t.placePlayer(1000, 1010, 0);
        t.addEnemy(2200, 1010, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        t.shoot();
        t.run(0.5);
        return 1000.0 - t.enemy(0).health;
    };
    const double open = lost(false, 0);
    CHECK(open > 0);                      // a round at 9600 u/s still hits a target 1200 units away
    CHECK(lost(true, 400) == 0);          // a very thick wall stops it
    CHECK(lost(true, 8) < open);          // a thin wall is not skipped over: it still costs the round damage
}

TEST(you_can_kill_someone_through_a_window_you_are_standing_right_at) {
    // Close to the glass the crosshair is on the wall (125 units away); rounds must not converge on that
    // point and fly off at an angle - they have to go through the window and hit what is behind it.
    for (double standoff : {60.0, 110.0, 180.0}) {
        GameTest t;
        t.setMap({{1700, 650, 30, 800}});
        t.makeWindowWall();
        t.placePlayer(1700 - standoff, 1010, 0);
        t.addEnemy(2300, 1010, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        for (int i = 0; i < 4; i++) {
            t.shoot();
            t.run(0.5);
        }
        CHECK_MSG(t.enemy(0).health < 1000 - 40, "standing %.0f units from the window: enemy took only %.1f", standoff,
                  1000 - t.enemy(0).health);
    }
}

TEST(right_at_a_window_a_round_aimed_a_little_up_or_down_still_breaks_the_glass) {
    // A frame's step is 160 units: judged at the end of it, a round aimed slightly down was already under the sill
    // when it reached the glass a few units away (and one aimed up over the top of it), so nothing broke.
    for (int ads = 0; ads < 2; ads++) {
        for (double pitch : {-0.3, -0.15, 0.15, 0.3}) {
            for (double ang : {0.0, 0.8}) {
                for (double standoff : {22.5, 30.0}) {
                    GameTest t;
                    t.setMap({{1700, 650, 30, 800}});
                    t.makeWindowWall();
                    t.placePlayer(1700 - standoff, 1010, ang);
                    InputState in;
                    in.aimHeld = ads != 0;
                    t.run(0.6, in);
                    t.setPitchRaw(pitch);
                    t.shoot();
                    t.run(0.3, in);
                    int broken = 0;
                    for (int p = 0; p < 64; p++) {
                        broken += t.paneBroken(4 * 64 + p);
                    }
                    CHECK_MSG(broken == 1, "ads %d pitch %.2f angle %.1f standoff %.1f: %d panes broken", ads, pitch, ang,
                              standoff, broken);
                }
            }
        }
    }
    // The height is taken where the round meets the wall: level at the glass, under the sill by the end of the step.
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    Bullet b(1690, 1010, 0);
    b.x = 1850;
    b.height01 = 0.2;   // the end of the step
    BulletPath path;
    t.sweepFrom(b, path, 0.5);
    CHECK(path.glass.size() == 1);
}

TEST(you_can_shoot_out_of_a_window_and_be_shot_through_one) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1700 - 24, 1010, 0);
    t.addEnemy(2130, 1010, cfg::kPi, bal::Personality::Cautious);
    t.enemy(0).health = 1000;
    t.enemy(0).stun = 1000;
    InputState in;
    in.aimHeld = true;
    t.run(0.5, in);
    // Up against the glass, aimed down a little at his chest.
    t.setPitchRaw(std::atan((0.42 - t.eyeFrac()) * cfg::WALL_WORLD_HEIGHT / 430.0));
    for (int i = 0; i < 3; i++) {
        t.shoot();
        t.run(0.4, in);
    }
    CHECK(t.paneBroken(t.paneKey(4, 1700, 1010)));
    CHECK_MSG(t.enemy(0).health < 1000 - 40, "enemy took %.1f", 1000 - t.enemy(0).health);
    // His rounds come in through the gap.
    const double before = t.player().health;
    Bullet shot = Bullet::enemyShot(2100, 1010, cfg::kPi);
    shot.damage = 10;
    t.enemyBullets().push_back(shot);
    t.run(0.6, in);
    CHECK(t.player().health < before);
}

TEST(one_round_makes_one_impact_flash) {
    // Through two overlapping thin partitions into the far wall: one flash, and one entry and one exit hole for the
    // pair (the faces inside the overlap are hidden), plus the hole where it stops in the far wall.
    GameTest t;
    t.setMap({{1500, 600, 16, 800}, {1508, 600, 16, 800}});
    t.setWallMat(4, WallMat::Plaster);
    t.setWallMat(5, WallMat::Plaster);
    Bullet probe(1300, 1010, 0);
    probe.x = 1700;
    BulletPath path;
    t.sweep(probe, path);
    CHECK_MSG(path.holes.size() == 2, "%zu holes", path.holes.size());   // used to be four, at the hidden faces too
    CHECK(path.holes[0].x < 1501 && path.holes[1].x > 1523);
    const size_t decals0 = t.holeCount();
    t.placePlayer(1300, 1010, 0);
    t.run(0.2);
    t.impacts().clear();
    t.shoot();
    size_t flashes = 0;
    for (int f = 0; f < 40; f++) {
        const size_t n0 = t.impacts().size();
        t.run(1.0 / 60);
        flashes += t.impacts().size() > n0 ? t.impacts().size() - n0 : 0;
    }
    CHECK_MSG(flashes == 1, "%zu flashes", flashes);
    CHECK_MSG(t.holeCount() - decals0 == 3, "%zu decals", t.holeCount() - decals0);   // in, out, and the far wall
}

TEST(a_bullet_hole_goes_on_the_wall_the_round_struck) {
    // Two walls meeting at a point: the round's own wall gets the hole, not whichever is listed first.
    GameTest t;
    t.setMap({{1500, 600, 30, 800}, {1530, 1000, 200, 30}});
    const size_t h0 = t.holeCount();
    t.addHole(1530, 1010, 0.5, 5);
    CHECK(t.holesOn(5) == 1 && t.holesOn(4) == 0);
    CHECK(t.holes().back().nx < 0);   // on the face the round came at (B's left face)
    // A door, or a wall that is not on this floor: no hole at all (it used to go on the wall beside it).
    t.addHole(1530, 1010, 0.5, -1);
    CHECK(t.holeCount() == h0 + 1);
    // A wall named but not where the point is (or broken by this round): no hole, and not on a neighbour either.
    t.addHole(1530, 1010, 0.5, 4 + 0 * 1);   // on wall 4's face: fine
    t.addHole(1700, 1010, 0.5, 4);           // 170 units off wall 4
    CHECK(t.holeCount() == h0 + 2 && t.holesOn(5) == 1);
}

// Debris by material (#121): metal sparks and raises no dust, stone chips and leaves a dust puff, and it sprays back
// toward the shooter, not into the wall.
// A round into a soldier throws a cloth puff, never sparks, and leaves no wall-style flash (#123).
// A blast you live through concusses you: worse close in than further off, much less through a wall, and it fades
// (#155).
// A sound in the next room with the door open is heard clearly from the doorway; shut the door and it is muffled
// through the wall again (#178).
// The mix (#175): your gunfire dips the rain, a callout dips the guns, both let go within a second or so, and a burst
// of many voices starting together is turned down past the first few.
TEST(the_mix_ducks_ambience_and_guns_and_limits_a_pile_up_of_voices) {
    audiomix::Mixer m;
    CHECK(m.ambienceGain() == 1.0 && m.weaponsGain() == 1.0);
    m.duckAmbience(0.5);
    m.duckWeapons(0.6);
    CHECK(m.ambienceGain() < 0.8 && m.weaponsGain() < 0.8);
    for (int i = 0; i < 90; ++i) m.update(1.0 / 60);
    CHECK(m.ambienceGain() == 1.0 && m.weaponsGain() == 1.0);
    double last = 1.0;
    for (int i = 0; i < 12; ++i) last = m.admit(10.0 + i * 0.001);
    CHECK(last < 0.8);
    CHECK(m.admit(11.0) == 1.0);   // a new moment: full level again
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.shoot();
    CHECK(t.ambienceDuck() > 0);
}

TEST(a_sound_through_an_open_doorway_is_clear_and_comes_from_the_door) {
    GameTest t;
    t.setMap({{1700, 700, 30, 240}, {1700, 1080, 30, 700}}, {Door(1700, 940, 30, 140, 0, 140)});
    t.clearAllSoldiers();
    t.placePlayer(1550, 1150, 0);
    t.door(0).open01 = 1.0;
    t.refreshDoors();
    float vol = 0, pan = 0;
    bool muffled = true;
    CHECK(t.spatial(1880, 1150, vol, pan, &muffled));
    CHECK(!muffled);
    CHECK_MSG(pan < -0.1, "pan %.2f: not from the doorway up ahead to the left", pan);
    const float openVol = vol;
    t.door(0).open01 = 0.0;
    t.refreshDoors();
    CHECK(t.spatial(1880, 1150, vol, pan, &muffled));
    CHECK(muffled && vol < openVol);
}

TEST(a_nearby_blast_concusses_more_than_a_distant_or_walled_one) {
    auto concussed = [](double dist, bool wall) {
        GameTest t;
        t.setMap(wall ? std::vector<IRect>{{1000 + static_cast<int>(dist / 2), 1700, 20, 200}} : std::vector<IRect>{});
        t.placePlayer(1000, 1800, 0);
        t.player().health = 1e9;
        t.blastAt(1000 + dist, 1800, bal::GRENADE_RADIUS, bal::GRENADE_DAMAGE);
        return t.player().concussT;
    };
    const double near = concussed(86, false), far = concussed(258, false), walled = concussed(86, true);
    CHECK(near > far && far > 0);
    CHECK(walled < near * 0.5);
    CHECK(concussed(bal::GRENADE_RADIUS * 2, false) == 0.0);
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.player().health = 1e9;
    t.blastAt(1086, 1800, bal::GRENADE_RADIUS, bal::GRENADE_DAMAGE);
    CHECK(t.player().deafT > 0);
    t.run(bal::CONCUSS_TIME + 0.5);
    CHECK(t.player().concussT == 0.0);
}

// A soldier hit and still standing jerks away from the shot, his knees give (more for a heavy round), and he springs
// back within a third of a second (#137).
// A soldier in cover behind something waist-high ducks while he reloads (lower, smaller, and he cannot see over it),
// and rises to fire; behind nothing he stays up (#120).
TEST(a_soldier_ducks_behind_low_cover_and_rises_to_fire) {
    GameTest t;
    t.setMap({{1440, 1700, 30, 200}}, {}, ZoneType::Street, {0.4f});
    t.clearAllSoldiers();
    t.placePlayer(2200, 1800, cfg::kPi);
    Enemy& e = t.addEnemy(1400, 1800, 0, bal::Personality::Cautious);
    e.aw.alarm();
    e.aw.state = AwareState::Combat;
    e.tactic = Tactic::Cover;
    e.reloadT = 2.0;
    e.stun = 0;
    for (int i = 0; i < 30; ++i) {
        t.enemy(0).tactic = Tactic::Cover;
        t.stepCrouch(0, 1.0 / 60);
    }
    CHECK(t.enemy(0).crouch > 0.8);
    CHECK(t.flinchPose(0).crouch > 0.8);
    t.enemy(0).reloadT = 0;
    t.enemy(0).burstLeft = 0;
    t.enemy(0).shotT = 0;      // a burst falls due: he comes up even though, ducked, he cannot see you
    t.enemy(0).canSee = false;
    t.enemy(0).underFire = 0;
    for (int i = 0; i < 30; ++i) t.stepCrouch(0, 1.0 / 60);
    CHECK(t.enemy(0).crouch < 0.2);   // up to fire
    GameTest o;
    o.setMap({});
    o.clearAllSoldiers();
    o.placePlayer(2200, 1800, cfg::kPi);
    Enemy& f = o.addEnemy(1400, 1800, 0, bal::Personality::Cautious);
    f.aw.alarm();
    f.tactic = Tactic::Cover;
    f.reloadT = 2.0;
    for (int i = 0; i < 30; ++i) o.stepCrouch(0, 1.0 / 60);
    CHECK(o.enemy(0).crouch < 0.05);   // nothing to duck behind
}

TEST(a_hit_soldier_twists_away_from_the_shot_and_recovers) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1400, 1800, -cfg::kPi / 2, bal::Personality::Cautious);   // facing north: the shot comes from his left
    t.enemy(0).health = 1000;
    t.damage(t.enemy(0), 20);
    const SoldierPose light = t.flinchPose(0);
    CHECK(std::fabs(light.lean) > 0.3);
    CHECK(light.crouch > 0.0);
    t.enemy(0).facing = cfg::kPi / 2;   // facing south: the same shot now comes from his right
    t.damage(t.enemy(0), 80);
    const SoldierPose heavy = t.flinchPose(0);
    CHECK(heavy.lean * light.lean < 0);           // the other way
    CHECK(heavy.crouch > light.crouch);           // a heavy round drops him more
    t.run(0.4);
    const SoldierPose after = t.flinchPose(0);
    CHECK(after.lean == 0.0 && after.crouch == 0.0);
}

TEST(a_round_into_a_body_makes_no_sparks_or_wall_flash) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1200, 1000, 0);
    t.addEnemy(1700, 1000, cfg::kPi, bal::Personality::Cautious);
    t.enemy(0).health = 1000;
    t.enemy(0).stun = 1000;
    t.particles().clear();
    t.impacts().clear();
    t.shoot();
    t.run(0.2);
    CHECK(t.enemy(0).health < 1000);
    for (const Particle& p : t.particles()) {
        CHECK(!(p.color.r > 220 && p.color.g > 150 && p.color.b < 170));   // nothing yellow-orange
    }
    CHECK(t.impacts().empty());
}

TEST(impacts_throw_sparks_from_metal_and_dust_from_stone) {
    GameTest t;
    t.setMap({{1500, 600, 60, 800}, {1700, 600, 60, 800}});
    t.setProp(5, WallMat::Barrel);
    t.particles().clear();
    t.wallDebris(1500, 1000, 0.5, 4, cfg::kPi);   // concrete, struck from the west
    bool dust = false, backward = true;
    for (const Particle& p : t.particles()) {
        dust = dust || p.dust;
        backward = backward && p.vx <= 1e-9;
    }
    CHECK(dust && backward);
    t.particles().clear();
    t.wallDebris(1700, 1000, 0.5, 5, cfg::kPi);
    bool sparks = false;
    dust = false;
    for (const Particle& p : t.particles()) {
        dust = dust || p.dust;
        sparks = sparks || (p.color.r > 240 && p.color.g > 210);
    }
    CHECK(sparks && !dust);
}

TEST(enemy_rounds_that_stop_in_a_wall_leave_a_hole_and_chips) {
    GameTest t;
    t.setMap({{1500, 600, 60, 800}});
    t.setMaterial(WallMat::Concrete);
    t.placePlayer(2200, 2600, 0);   // well out of the line of fire
    t.enemies().clear();
    t.particles().clear();
    const size_t h0 = t.holeCount();
    Bullet b = Bullet::enemyShot(1200, 1000, 0);
    b.height01 = 0.5;
    t.enemyRounds().push_back(b);
    bool chips = false;
    for (int i = 0; i < 30 && t.holeCount() == h0; ++i) {
        t.run(1.0 / 60);
        chips = chips || !t.particles().empty();
    }
    CHECK(t.holeCount() == h0 + 1);
    CHECK(chips);
    CHECK(std::fabs(t.holes().back().x - 1500) < 2);   // on the face it came at
}

TEST(an_enemy_round_stopping_in_a_crate_leaves_one_decal_not_two) {
    GameTest t;
    t.setMap({{1500, 600, 160, 800}});
    t.setProp(4, WallMat::Crate);
    t.placePlayer(2600, 2600, 0);
    t.enemies().clear();
    const size_t h0 = t.holeCount();
    for (int k = 0; k < 6; ++k) {
        Bullet b = Bullet::enemyShot(1200, 700 + k * 100, 0);
        b.height01 = 0.3;
        t.enemyRounds().push_back(b);
    }
    t.run(0.5);
    CHECK(t.holeCount() > h0);
    for (size_t i = h0; i < t.holeCount(); ++i) {
        for (size_t j = i + 1; j < t.holeCount(); ++j) {
            const auto& a = t.holes()[i];
            const auto& b = t.holes()[j];
            CHECK(std::hypot(a.x - b.x, a.y - b.y) + std::fabs(a.z - b.z) > 1.0);   // no stacked twin decals
        }
    }
}

TEST(a_full_hole_list_drops_the_oldest_hole_away_from_you) {
    GameTest t;
    t.setMap({{1500, 600, 60, 800}, {3000, 600, 60, 800}});
    t.placePlayer(1400, 1000, 0);
    t.holesMut().clear();
    t.addHole(3000, 700, 0.5, 5);            // far, oldest
    for (int i = 0; i < 398; ++i) {
        t.addHole(1500, 700 + i, 0.5, 4);    // near: your cover
    }
    t.addHole(3000, 900, 0.5, 5);            // far, newer
    CHECK(t.holeCount() == 400);
    t.addHole(3000, 1100, 0.5, 5);           // one more far shot
    CHECK(t.holeCount() == 400);
    CHECK(t.holesOn(4) == 398);              // the cover keeps every mark
    CHECK(t.holesOn(5) == 2);                // the oldest far one went; the newer two stay
    CHECK(t.holes().front().wall == 4);
}

// A bullet hole remembers what it is in, and each material has its own look (#126).
TEST(a_downward_round_stops_at_the_floor_and_leaves_a_divot) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 900, 0);
    Bullet b(1000, 1000, 0);
    b.height01 = 0.1;
    b.vVel = -2;
    t.bullets().push_back(b);
    t.run(0.2);
    CHECK(t.bullets().empty());
    CHECK(t.holes().size() == 1);
    if (t.holes().size() == 1) {
        const auto& h = t.holes().front();
        CHECK(h.wall == -1 && h.z > 0 && h.z < 1);
        CHECK(h.x > 1000 && h.x <= 1000 + b.speed * 0.051);
    }
}

TEST(bullet_holes_take_the_look_of_what_they_are_in) {
    GameTest t;
    t.setMap({{1500, 600, 60, 800}, {1700, 600, 60, 800}});
    t.setProp(5, WallMat::Barrel);
    t.holesMut().clear();
    t.addHole(1500, 1000, 0.5, 4);
    t.addHole(1700, 1000, 0.5, 5);
    CHECK(t.holes().size() == 2);
    if (t.holes().size() != 2) return;
    CHECK(t.holes()[0].mat == WallMat::Concrete && t.holes()[1].mat == WallMat::Barrel);
    const auto concrete = GameTest::holeLook(WallMat::Concrete), metal = GameTest::holeLook(WallMat::Barrel),
               wood = GameTest::holeLook(WallMat::Crate), brick = GameTest::holeLook(WallMat::Brick);
    CHECK(concrete.rim != metal.rim && concrete.rim != wood.rim && concrete.rim != brick.rim && wood.rim != metal.rim);
    CHECK(wood.surface == w3d::kPlanks && brick.surface == w3d::kBrick);
}

static size_t bloodDecals(const GameTest& t) {
    size_t n = 0;
    for (const auto& h : t.holes()) n += h.blood;
    return n;
}

TEST(a_hit_man_splatters_a_wall_close_behind_him_with_gore_on_only) {
    // Shooter at x 1360, man at 1460, wall (index 4) spans x 1500..1530: 40 units behind him.
    auto shoot = [](GameTest& t, bool gore, double wallX) {
        t.setMap({{static_cast<int>(wallX), 1000, 30, 200}});
        t.setGore(gore);
        t.placePlayer(1360, 1100, 0);
        Enemy& e = t.addEnemy(1460, 1100, 0, bal::Personality::Cautious);
        t.damage(e, 1);
    };
    GameTest near;
    shoot(near, true, 1500);
    CHECK_MSG(bloodDecals(near) == 1 && near.holesOn(4) == 1, "%zu", bloodDecals(near));
    CHECK(near.holes().back().nx < 0);   // on the face toward the man
    GameTest far;
    shoot(far, true, 1700);   // 240 behind him: out of reach
    CHECK(bloodDecals(far) == 0);
    GameTest off;
    shoot(off, false, 1500);
    CHECK(bloodDecals(off) == 0);
}

TEST(field_scrub_is_rooted_in_the_ground_with_stems) {
    // A field bush (a hedge with tint 1), alone on open ground.
    GameTest t;
    t.setMap({{1000, 1000, 60, 60}}, {}, ZoneType::Field, {0.5f});
    t.setWallMat(4, WallMat::Hedge);
    t.setTint(4, 1);
    const w3d::MeshData m = t.worldMesh();
    float lowestLeaf = 1e9f;
    int bark = 0, cards = 0;
    for (const w3d::Vert& v : m.v) {
        if (v.x < 960 || v.x > 1100 || v.y < 960 || v.y > 1100) continue;
        const int mat = static_cast<int>(v.mat + 0.5f);
        if (mat == w3d::kLeaves) lowestLeaf = std::min(lowestLeaf, v.z);
        bark += mat == w3d::kBark;
        cards += mat == w3d::kFoliage;
    }
    CHECK_MSG(lowestLeaf <= 0.5f, "the bush's foliage starts %.1f above the ground", lowestLeaf);
    CHECK(bark > 0 && cards > 0);   // stems under the crowns, leaf cards round them
}

TEST(bullet_holes_sit_on_props_as_they_are_drawn) {
    // A barrel (4), a parked car (5) and a hedge (6).
    GameTest t;
    t.setMap({{1000, 1000, 40, 40}, {1400, 1000, 176, 82}, {1800, 1000, 200, 30}}, {}, ZoneType::Street, {0.5f, 0.6f, 0.9f});
    t.setWallMat(4, WallMat::Barrel);
    t.setWallMat(5, WallMat::Car);
    t.setWallMat(6, WallMat::Hedge);
    // The barrel's corner: the hole goes on the drum, facing out from its middle, not on the box corner.
    t.addHole(1001, 1001, 0.3, 4);
    CHECK(t.holesOn(4) == 1);
    const auto& b = t.holes().back();
    CHECK(std::fabs(std::hypot(b.x - 1020.0, b.y - 1020.0) - 20.0) < 0.01);
    CHECK(b.nx < -0.6 && b.ny < -0.6);
    // The car: on the door below the waist, yes; in the air over the bonnet, no.
    t.addHole(1410, 1000, 0.2, 5);
    t.addHole(1410, 1000, 0.45, 5);
    CHECK(t.holesOn(5) == 1);
    // The hedge: leaves take no decal.
    t.addHole(1900, 1000, 0.4, 6);
    CHECK(t.holesOn(6) == 0);
}

TEST(a_round_from_beside_a_door_frame_lands_under_the_crosshair) {
    // From the hip the muzzle is off to the right of the eye. A wall edge just right of the crosshair line blocks
    // the muzzle's line to the far wall but not the eye's: the round still goes where the crosshair points.
    GameTest t;
    t.setMap({{1020, 1005, 40, 100}, {1600, 600, 30, 800}});
    t.placePlayer(1000, 1000, 0);
    t.run(0.2);
    for (int i = 0; i < 6; i++) {
        t.shoot();
        t.run(0.5);
    }
    CHECK_MSG(t.holesOn(4) == 0, "%zu holes on the frame", t.holesOn(4));
    CHECK_MSG(t.holesOn(5) >= 5, "%zu holes on the far wall", t.holesOn(5));
}

TEST(vertical_spread_moves_the_round_and_its_hole) {
    // Spread is a real tilt of the flight: holes scatter in height around the crosshair, and each wall flash is at
    // its hole's height (they used to be drawn 300 px apart at most).
    GameTest t;
    t.setMap({{1600, 400, 30, 1200}});
    t.placePlayer(1000, 1000, 0);
    t.run(0.2);
    std::vector<double> zs;
    for (int i = 0; i < 24; i++) {
        t.impacts().clear();
        const size_t n0 = t.holeCount();
        t.shoot();
        std::vector<double> flashes;
        for (int f = 0; f < 36; f++) {
            t.run(1.0 / 60);
            for (const Impact& im : t.impacts()) {
                flashes.push_back(im.height01 * cfg::WALL_WORLD_HEIGHT);
            }
        }
        if (t.holeCount() == n0 + 1) {
            const double z = t.holes().back().z;
            zs.push_back(z);
            bool flashAtHole = false;
            for (double fz : flashes) {
                flashAtHole = flashAtHole || std::fabs(fz - z) < 0.01;
            }
            CHECK(flashAtHole);
        }
    }
    CHECK(zs.size() >= 20);
    const auto mm = std::minmax_element(zs.begin(), zs.end());
    CHECK_MSG(*mm.second - *mm.first > 0.3, "heights %.2f..%.2f", *mm.first, *mm.second);
    for (double z : zs) {
        CHECK_MSG(std::fabs(z / cfg::WALL_WORLD_HEIGHT - 0.52) < 0.15, "hole at %.2f", z / cfg::WALL_WORLD_HEIGHT);
    }
}

TEST(a_throw_meets_props_as_they_are_drawn) {
    // A parked car (4), a desk (5), a crag (6) and a hill's two lowest rings (7, 8).
    GameTest t;
    t.setMap({{1000, 1000, 176, 82}, {1400, 1000, 120, 60}, {1800, 1000, 300, 300}, {1000, 2000, 600, 600}, {1030, 2030, 540, 540}},
             {}, ZoneType::Street, {0.6f, 0.45f, 1.5f, 0.06f, 0.12f});
    t.setWallMat(4, WallMat::Car);
    t.setWallMat(5, WallMat::Desk);
    t.setWallMat(6, WallMat::Rock);
    t.setWallMat(7, WallMat::Rock);
    t.setWallMat(8, WallMat::Rock);
    t.setTint(7, 7);
    t.setTint(8, 7);
    // Car: over the bonnet, above the waist, is open air; the cabin there is solid.
    CHECK(t.grenadeBlockedAt(1010, 1041, 0.2));     // the body
    CHECK(!t.grenadeBlockedAt(1010, 1041, 0.45));   // over the bonnet
    CHECK(t.grenadeBlockedAt(1088, 1041, 0.45));    // the cabin
    CHECK(std::fabs(t.grenadeFloorAt(1010, 1041, 0.45) - 0.6 * 0.52) < 1e-4);   // lands on the bonnet
    // Desk: rolls under it, its top turns a throw back, and one coming down lands on it.
    CHECK(!t.grenadeBlockedAt(1460, 1030, 0.05));
    CHECK(t.grenadeBlockedAt(1460, 1030, 0.43));
    CHECK(std::fabs(t.grenadeFloorAt(1460, 1030, 0.46) - 0.45) < 1e-4);
    CHECK(t.grenadeFloorAt(1460, 1030, 0.3) == 0);
    // A car's waist and a low wall do not let a throw skim up onto them.
    CHECK(t.grenadeBlockedAt(1010, 1041, 0.29));
    // Crag: its top tier is stepped in, so the air beside it is open.
    CHECK(t.grenadeBlockedAt(1805, 1150, 0.2));
    CHECK(!t.grenadeBlockedAt(1805, 1150, 1.3));
    CHECK(t.grenadeBlockedAt(1950, 1150, 1.3));
    // Hill: rolling on the first ring it rides up onto the second instead of bouncing off its edge.
    const double onFirst = t.grenadeFloorAt(1010, 2300, 0.2) + 0.04;
    CHECK(!t.grenadeBlockedAt(1030, 2300, onFirst));
    CHECK(std::fabs(t.grenadeFloorAt(1100, 2300, onFirst) - 0.12) < 1e-4);
    // A wall is still a wall.
    CHECK(t.grenadeBlockedAt(15, 1500, 3.0));
}

TEST(blood_does_not_fly_through_a_wall) {
    // A wound a hand from a wall, shot from the far side of the room: the spray goes toward the wall, and none of it
    // may stain the floor of the room beyond.
    GameTest t;
    t.setMap({{1500, 600, 30, 900}});
    t.setGore(true);
    for (int k = 0; k < 8; k++) {
        t.spill(1490, 1000 + k * 40, true);
        t.run(1.5);
    }
    CHECK(t.bloodCells() > 0);
    CHECK_MSG(t.bloodCellsRightOf(1530) == 0, "%d stained cells past the wall", t.bloodCellsRightOf(1530));
}

// A hill as the generator makes it: ten rings, each 0.06 higher and stepped in, tagged as a slope.
static void addHill(GameTest& t, int x, int y, int size) {
    std::vector<IRect> rings;
    std::vector<float> heights;
    const int step = size * 3 / 80;
    for (int k = 0; k < 10; k++) {
        rings.push_back({x + k * step, y + k * step, size - 2 * k * step, size - 2 * k * step});
        heights.push_back(static_cast<float>(0.06 * (k + 1)));
    }
    t.setMap(rings, {}, ZoneType::Street, heights);
    for (size_t i = 4; i < 14; i++) {
        t.setWallMat(i, WallMat::Rock);
        t.setTint(i, static_cast<uint8_t>((i == 13 ? 6 : 7) | kTintSlope));
    }
    t.rebuildMap();   // the nav grid again, with the rings tagged
}

TEST(soldiers_walk_up_a_hill_and_stand_on_it) {
    GameTest t;
    addHill(t, 1000, 1000, 800);
    const Vec2 top{1400, 1400};
    Enemy& e = t.addEnemy(700, 1400, 0, bal::Personality::Cautious, false);
    t.placePlayer(3000, 3000, 0);
    t.setGrace(0);
    t.run(14.0, {}, [&]() {
        Enemy& s = t.enemy(0);
        s.aw.state = AwareState::Unaware;
        t.goTo(s, top, 3);
    });
    const Enemy& up = t.enemy(0);
    CHECK_MSG(std::hypot(up.x - top.x, up.y - top.y) < 60, "stopped at %.0f,%.0f", up.x, up.y);
    // On the top of the mound the hill is drawn as (#32): the terraces are blurred, so the summit is a little under
    // the top ring's 0.6 step, but well up the hill, and he stands exactly on the drawn surface.
    const double z = t.standZ(up);
    CHECK_MSG(z > 0.4 && z < 0.6, "stands at %.3f", z);
    CHECK(std::fabs(z - t.hillSurfaceAt(up.x, up.y)) < 1e-12);
    (void)e;
}

TEST(a_soldier_on_a_hill_stands_on_the_smooth_mound_that_is_drawn) {
    // #32: the drawn hill is one smooth mound over its foot ring (hillField), not ten 0.06 terraces. Standing height
    // follows it: nothing at the foot, rising steadily to the summit, under the top ring there, and within a step
    // or two of the ring underfoot everywhere.
    GameTest t;
    addHill(t, 1000, 1000, 800);
    CHECK(t.hillSurfaceAt(900, 1400) == 0.0);    // off the hill
    CHECK(t.hillSurfaceAt(1002, 1400) < 0.02);   // just inside the foot
    double prev = -1;
    for (int x = 1010; x <= 1400; x += 10) {
        const double z = t.hillSurfaceAt(x, 1400);
        CHECK_MSG(z >= prev - 1e-9, "dips at x %d: %.4f after %.4f", x, z, prev);
        CHECK_MSG(std::fabs(z - t.slopeHeightAt(x, 1400)) < 0.15, "x %d: mound %.3f, ring %.3f", x, z, t.slopeHeightAt(x, 1400));
        prev = z;
    }
    CHECK_MSG(prev > 0.4 && prev < 0.6, "summit at %.3f", prev);
}

TEST(sprinting_up_a_small_hill_at_a_low_frame_rate_does_not_stall) {
    // A small hill's rings are 11 units deep: at 20 fps a sprint step crosses two at once.
    GameTest t;
    addHill(t, 1000, 1000, 300);
    t.placePlayer(900, 1150, 0);
    InputState go;
    go.forward = true;
    go.sprint = true;
    t.runAt(1.0, 20, go);
    CHECK_MSG(t.player().x > 1150, "stuck at x %.0f", t.player().x);   // past the middle, over the top
}

TEST(a_round_from_a_hilltop_comes_down_to_the_chest_at_any_speed) {
    // Rifleman and sniper (a faster round) on the top ring: both arrive at the player's chest height, 0.38.
    for (int sniper = 0; sniper < 2; sniper++) {
        GameTest t;
        addHill(t, 1000, 1000, 800);
        Enemy& e = t.addEnemy(1400, 1400, 0, bal::Personality::Cautious);
        if (sniper) {
            e.type = EnemyType::Sniper;
        }
        t.placePlayer(2600, 1400, cfg::kPi);
        t.enemyBullets().clear();
        t.fireAt(0, 2600, 1400, 0.0);
        CHECK(t.enemyBullets().size() == 1);
        Bullet b = t.enemyBullets()[0];
        const double ground = t.standZ(t.enemy(0));   // the mound's top under him (#32), a little under 0.6
        CHECK(ground > 0.4);
        CHECK(std::fabs(b.height01 - (ground + 0.38)) < 1e-6);   // from his gun, up on the hill
        const double secs = (2600 - b.x) / b.speed;
        CHECK_MSG(std::fabs(b.height01 + b.vVel * secs - 0.38) < 0.02, "type %d arrives at %.2f", sniper, b.height01 + b.vVel * secs);
    }
}

TEST(a_car_stopped_for_someone_in_the_road_turns_round_after_a_while) {
    GameTest t;
    t.setMap({});
    const size_t ci = t.addCar({600, 1800}, {4200, 1800}, 1000, 1, bal::CAR_SPEED);
    const Car& c = t.car(ci);
    t.placePlayer(c.x + 400, c.y + 40, cfg::kPi);   // standing in its lane
    const int dir0 = c.dir;
    t.run(bal::CAR_GIVE_UP + 4.0);
    CHECK(t.car(ci).dir == -dir0);   // gave up and went back the way it came
    CHECK(t.me().health == 100);
}

TEST(a_sniper_takes_the_hilltop) {
    GameTest t;
    addHill(t, 1000, 1000, 800);
    t.placePlayer(4000, 3000, 0);
    Vec2 s;
    CHECK(t.sniperSpot({900, 1400}, s));
    CHECK_MSG(std::hypot(s.x - 1400, s.y - 1400) < 1, "picked %.0f,%.0f", s.x, s.y);
}

TEST(a_soldier_on_a_hilltop_is_hit_up_there) {
    GameTest t;
    addHill(t, 1000, 1000, 800);
    Enemy& e = t.addEnemy(1400, 1400, cfg::kPi, bal::Personality::Cautious);
    e.health = 1e6;
    t.placePlayer(2600, 1400, cfg::kPi);
    t.setGrace(0);
    t.run(0.1);
    const double h0 = t.enemy(0).health;
    // Aimed at his chest, 0.6 up: the round climbs from the eye, clears the rings in front, and hits him.
    const double d = 1200;
    t.player().pitch = std::atan2((0.6 + 0.4) * cfg::WALL_WORLD_HEIGHT - t.eyeFrac() * cfg::WALL_WORLD_HEIGHT, d);
    for (int i = 0; i < 6; i++) {
        t.shoot();
        t.run(0.4, {}, [&]() { t.player().health = 100; });
    }
    CHECK_MSG(t.enemy(0).health < h0, "health %.0f of %.0f", t.enemy(0).health, h0);
}

TEST(glass_between_the_eye_and_a_soldier_is_found_for_tinting) {
    GameTest t;
    // A parked car side-on across the line of sight, and a window wall further on.
    t.setMap({{1500, 970, 82, 176}, {1900, 650, 30, 800}}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.setWallMat(4, WallMat::Car);
    t.setWallMat(5, WallMat::Brick);
    t.setTint(5, kTintWindows);
    t.placePlayer(1300, 1058, 0);
    t.run(0.1);
    // Level through the cabin: the car's dark glass.
    CHECK((t.glassOnRay(1, 0, 0, 400) & 0xFFFFFF) == 0x24303c);
    // Low through the doors: no glass. Short of the car: nothing.
    CHECK(t.glassOnRay(1, 0, -0.3, 400) == 0);
    CHECK(t.glassOnRay(1, 0, 0, 150) == 0);
    // Windows shot out: clear.
    t.setTint(4, kTintCarGlassOut);
    const uint32_t past = t.glassOnRay(1, 0, 0, 400);
    CHECK(past == 0);
    // On to the window wall: an intact pane tints, a broken one does not.
    const int key = t.paneKey(5, 1900, 1058);
    CHECK(key >= 0);
    CHECK(t.glassOnRay(1, 0, 0, 900) != 0);
    t.breakPane(key);
    CHECK(t.glassOnRay(1, 0, 0, 900) == 0);
}

TEST(ogre_effects_beyond_glass_are_flagged_to_draw_before_the_panes) {
    // E06a: the same car and window wall as the tinting test. Particles at eye height straight ahead.
    GameTest t;
    t.setMap({{1500, 970, 82, 176}, {1900, 650, 30, 800}}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.setWallMat(4, WallMat::Car);
    t.setWallMat(5, WallMat::Brick);
    t.setTint(5, kTintWindows);
    t.placePlayer(1300, 1058, 0);
    t.run(0.1);
    auto flags = [&](double x, double height01 = -1) {   // the behind-glass flag of each effect vertex of one particle
        t.particles().clear();
        t.particles().emplace_back(x, 1058, 0, 0, 5, RGBA(250, 80, 10), 6);
        t.particles().back().height01 = height01 < 0 ? t.eyeFrac() : height01;
        w3d::MeshData mesh;
        t.syncDynamicMeshInto(mesh, true);
        int behind = 0, front = 0;
        for (const auto& v : mesh.v)
            if (v.mat == w3d::kEffect) ++(worldeffects::Draw::behindGlass(v) ? behind : front);
        return std::make_pair(behind, front);
    };
    const auto near = flags(1400);   // short of the car
    CHECK(near.first == 0 && near.second > 0);
    const auto beyondCar = flags(1700);   // through the cabin glass
    CHECK(beyondCar.first > 0 && beyondCar.second == 0);
    // Low behind the car, the line of sight passes the doors, below the windows: no glass.
    const auto low = flags(1700, 0.05);
    CHECK(low.first == 0 && low.second > 0);
    // The flag picks the OGRE group, and never reaches the GPU as emission.
    w3d::MeshData one;
    worldeffects::Draw fx(one, w3d::View{});
    fx.setBehindGlass(true);
    fx.puff({0, 0, 0}, 2, RGBA(255, 255, 255), 1);
    fx.setBehindGlass(false);
    fx.puff({0, 0, 0}, 2, RGBA(255, 255, 255), 1);
    CHECK(worldgroups::key(one.v.front()) == "world/effects-behind-glass");
    CHECK(worldgroups::key(one.v.back()) == "world/effects");
    CHECK(worldgroups::gpuVert(one.v.front()).glow == 0);
    t.setTint(4, kTintCarGlassOut);   // shot out: nothing in front of it any more
    CHECK(flags(1700).first == 0);
    const auto beyondPane = flags(2000);   // through the window wall's intact pane
    CHECK(beyondPane.first > 0 && beyondPane.second == 0);
    t.breakPane(t.paneKey(5, 1900, 1058));
    CHECK(flags(2000).first == 0);
}

// A line through a window wall passes only where the opening goes right through the wall: in at the pane on one
// face and out of the pane on the other. A slanting line that is in the pane on the soldier's face but meets brick
// on yours was a sight (and shot) one way only: he saw and fired at you while you saw him behind the frame (#46).
TEST(a_line_through_a_broken_pane_is_clear_both_ways_or_neither) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1200, 1010, 0);
    // A pane, and the edge of it that has brick (not the window's other pane) beyond it.
    int key = -1;
    double edge = 0;
    int dir = 0;
    for (double y = 700; y < 1400 && key < 0; y += 2) {
        const int k = t.paneKey(4, 1700, y);
        if (k < 0) continue;
        double lo = y, hi = y;
        while (t.paneKey(4, 1700, lo - 1) == k) lo -= 1;
        while (t.paneKey(4, 1700, hi + 1) == k) hi += 1;
        if (t.paneKey(4, 1700, lo - 12) < 0) { key = k; edge = lo; dir = -1; }
        else if (t.paneKey(4, 1700, hi + 12) < 0) { key = k; edge = hi; dir = 1; }
        y = hi + 1;
    }
    CHECK(key >= 0);
    t.breakPane(key);
    // In the pane on the near face (x 1700) 2 units short of the edge, out on the far face (x 1730) 10 units past it.
    const double yIn = edge - dir * 2, yOut = edge + dir * 10, k = (yOut - yIn) / 30.0;
    const double ax = 1400, ay = yIn - k * 300, bx = 2000, by = yOut + k * 270;
    CHECK(t.los(ax, ay, bx, by) == t.los(bx, by, ax, ay));
    CHECK(!t.los(ax, ay, bx, by));
    CHECK(t.sightClear(ax, ay, bx, by) == t.sightClear(bx, by, ax, ay));
    // Square through the middle of the empty pane: clear both ways.
    const double mid = edge - dir * 20;
    CHECK(t.los(1400, mid, 2000, mid) && t.los(2000, mid, 1400, mid));
    CHECK(t.sightClear(1400, mid, 2000, mid) && t.sightClear(2000, mid, 1400, mid));
}

TEST(windows_only_break_at_window_height_and_not_on_the_frame) {
    GameTest t;
    t.setMap({{1700, 650, 30, 800}});
    t.makeWindowWall();
    t.placePlayer(1200, 1010, 0);
    const int key = t.paneKey(4, 1700, 1010);
    CHECK(key >= 0);
    // Crouching and firing low at the wall under the sill: the brick takes it.
    Bullet low(1600, 1010, 0);
    low.height01 = 0.2;
    low.px = 1600;
    low.x = 1760;
    BulletPath lowPath;
    t.sweep(low, lowPath);
    CHECK(lowPath.glass.empty());
    // At window height it hits the glass.
    Bullet mid(1600, 1010, 0);
    mid.height01 = 0.55;
    mid.x = 1760;
    BulletPath midPath;
    t.sweep(mid, midPath);
    CHECK(midPath.glass.size() == 1 && midPath.glass[0].key == key);
    CHECK(!midPath.stopped && midPath.holes.empty());   // glass leaves no bullet holes, it just breaks
}

TEST(utility_key_cycles_the_belt_hold_click_aims_and_release_throws) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    int before = t.player().util[loadout::UTIL_FRAG];
    CHECK(before > 0);
    // The default kit puts frag, frag, flash on the belt. Key 4: the first one is in hand and the gun cannot fire.
    CHECK(t.player().utilSlot[0] == loadout::UTIL_FRAG && t.player().utilSlot[2] == loadout::UTIL_FLASH);
    t.utilKey(1);
    CHECK(t.equipped() && t.player().utilHeld == 0 && t.player().utilSel == loadout::UTIL_FRAG);
    int mag = t.player().mag[0];
    t.shoot();
    CHECK(t.player().mag[0] == mag);
    // The key again goes on to the next, then the third, and past the last it puts the utility away.
    t.utilKey(1);
    CHECK(t.equipped() && t.player().utilHeld == 1);
    t.utilKey(1);
    CHECK(t.equipped() && t.player().utilHeld == 2 && t.player().utilSel == loadout::UTIL_FLASH);
    t.utilKey(1);
    CHECK(!t.equipped());
    // Equip, then click and release: throws it and the gun comes back. A bare press does not throw yet.
    t.utilKey(1);
    t.click();
    CHECK(t.equipped() && t.grenades().empty());
    t.release();
    CHECK(!t.equipped() && t.grenades().size() == 1);
    CHECK(t.player().util[loadout::UTIL_FRAG] == before - 1);
    CHECK(t.player().utilSlot[0] == -1);            // one item a slot: nothing refills it
    t.run(0.6);
    t.shoot();
    CHECK(t.player().mag[0] == mag - 1);            // shooting works again
    // The cycle skips the empty slot; the back key goes the other way round.
    t.run(0.3);
    t.utilKey(1);
    CHECK(t.equipped() && t.player().utilHeld == 1);
    t.utilKey(-1);
    CHECK(!t.equipped());                           // back past the first one: put away
    t.utilKey(-1);
    CHECK(t.equipped() && t.player().utilHeld == 2);
    t.selectKey(0);
    CHECK(!t.equipped());
    const size_t thrown = t.grenades().size();
    t.release();
    CHECK(t.grenades().size() == thrown);
}

TEST(key_3_takes_out_the_melee_weapon_and_a_click_swings_it) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    CHECK(!t.meleeOut());
    t.equipMelee();
    CHECK(t.meleeOut());
    int mag = t.player().mag[0];
    t.shoot();
    CHECK(t.player().mag[0] == mag);                // the gun is lowered
    CHECK(t.player().meleeT <= 0);
    t.click();
    CHECK(t.player().meleeT > 0 && t.meleeOut());   // a click swings and the blade stays out
    t.run(1.2);
    CHECK(t.player().meleeT <= 0 && t.meleeOut());
    t.equipMelee();
    CHECK(!t.meleeOut());                           // the key again puts it away
    t.equipMelee();
    t.utilKey(1);
    CHECK(!t.meleeOut() && t.equipped());           // taking out a utility lowers it
    settings::Settings s;
    CHECK(s.keys[settings::ACT_MELEE] == '3' && s.keys[settings::ACT_UTIL1] == '4');
    CHECK(s.keys[settings::ACT_MIRROR] == 'Z');     // Z is the door mirror, not a melee key
}

TEST(utilities_in_the_loadout_take_a_pack_slot_each_beyond_the_three_on_the_belt) {
    loadout::Loadout k;
    k.medkits = 0;
    k.mags[0] = k.mags[1] = 0;
    k.boxes[0] = k.boxes[1] = 0;
    k.backpack = pack::NONE;
    k.utils[0] = 3;
    k.utils[1] = 0;
    k.utils[2] = 0;
    CHECK(pack::slotsUsed(k) == 0);                 // the belt is free
    k.utils[1] = 4;
    CHECK(pack::slotsUsed(k) == 4);                 // seven in all: four in the pack
    k.utils[1] = 40;
    pack::sanitize(k);
    CHECK(k.utils[1] <= bal::MAX_UTILS && pack::fits(k));
    CHECK(pack::slotsUsed(k) == pack::capacity(k.backpack));   // as many as the pack takes, no more
}

TEST(backpack_belt_slots_take_equip_unequip_swap_and_drop) {
    inv::Bag b;
    b.util[loadout::UTIL_FRAG] = 2;
    b.util[loadout::UTIL_FLASH] = 1;
    CHECK(inv::utilInBag(b) == 3);
    CHECK(inv::utilTypeAt(b, 0) == loadout::UTIL_FRAG && inv::utilTypeAt(b, 2) == loadout::UTIL_FLASH);
    CHECK(inv::equipUtil(b, {inv::Kind::Util, 0, 2}, 1));      // the flashbang onto belt slot 1
    CHECK(b.equipped[1] == loadout::UTIL_FLASH && inv::utilInBag(b) == 2);
    CHECK(inv::equipUtil(b, {inv::Kind::Util, 0, 0}, 1));      // a grenade over it: the flashbang goes back in the bag
    CHECK(b.equipped[1] == loadout::UTIL_FRAG && b.util[loadout::UTIL_FLASH] == 1);
    CHECK(inv::swapEquip(b, 1, 0) && b.equipped[0] == loadout::UTIL_FRAG && b.equipped[1] == -1);
    CHECK(inv::unequipUtil(b, 0) && b.equipped[0] == -1 && b.util[loadout::UTIL_FRAG] == 2);
    CHECK(!inv::unequipUtil(b, 0));                            // nothing there
    CHECK(inv::equipUtil(b, {inv::Kind::Util, 0, 0}, 2));
    CHECK(inv::dropItem(b, {inv::Kind::Equip, 0, 2}) && b.equipped[2] == -1);   // dropped off the belt for good
    CHECK(inv::dropItem(b, {inv::Kind::Util, 0, 0}) && inv::utilInBag(b) == 1);
}

// Shift-click in the backpack: a utility goes onto the first empty belt slot; with the belt full nothing moves.
TEST(shift_click_puts_a_utility_on_the_first_empty_belt_slot) {
    inv::Bag b;
    b.util[loadout::UTIL_FRAG] = 1;
    b.util[loadout::UTIL_SMOKE] = 3;
    b.equipped[0] = loadout::UTIL_FLASH;   // slot 0 taken, 1 and 2 empty
    const int smokeIdx = 1;                // the bag lists frags first, then the smokes
    CHECK(inv::utilTypeAt(b, smokeIdx) == loadout::UTIL_SMOKE);
    CHECK(inv::quickEquipUtil(b, {inv::Kind::Util, 0, smokeIdx}) == 1);
    CHECK(b.equipped[1] == loadout::UTIL_SMOKE && b.util[loadout::UTIL_SMOKE] == 2 && b.equipped[0] == loadout::UTIL_FLASH);
    CHECK(inv::quickEquipUtil(b, {inv::Kind::Util, 0, 0}) == 2 && b.equipped[2] == loadout::UTIL_FRAG);
    CHECK(inv::quickEquipUtil(b, {inv::Kind::Util, 0, 0}) == -1);                   // belt full
    CHECK(b.util[loadout::UTIL_SMOKE] == 2 && b.equipped[0] == loadout::UTIL_FLASH);  // nothing swapped out
    CHECK(inv::quickEquipUtil(b, {inv::Kind::Equip, 0, 1}) == -1);                  // only bag utilities
}

TEST(an_old_profile_with_two_utility_types_keeps_them_and_the_kit_round_trips) {
    const std::string path = "build/test_profile_utils.txt";
    {
        std::ofstream out(path);
        out << "money 100\nkit_pack 2\nkit_util0 1\nkit_util1 2\n";
    }
    Profile p;
    CHECK(p.load(path));
    CHECK(p.kit.utils[loadout::UTIL_FRAG] == 0 && p.kit.utils[loadout::UTIL_FLASH] == loadout::utilDef(loadout::UTIL_FLASH).count
          && p.kit.utils[loadout::UTIL_DECOY] == loadout::utilDef(loadout::UTIL_DECOY).count);
    p.kit.backpack = pack::LARGE;
    p.kit.utils[0] = 7;
    p.kit.utils[1] = 0;
    p.kit.utils[2] = 5;
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    CHECK(q.kit.utils[0] == 7 && q.kit.utils[1] == 0 && q.kit.utils[2] == 5);
    std::remove(path.c_str());
}

TEST(holding_lmb_with_a_utility_previews_the_real_flight_and_releasing_throws) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.player().pitch = 0.0;
    t.utilKey(0);
    t.click();
    t.run(0.1);
    CHECK(t.trajSize() == 0);                       // not held long enough yet
    t.run(0.3);
    CHECK(t.trajSize() > 10);
    Vec2 predicted = t.trajLanding();
    CHECK(predicted.x > 1200);                      // it goes forward
    size_t before = t.grenades().size();
    t.release();                                    // release: throws
    CHECK(t.grenades().size() == before + 1);
    Vec2 last{0, 0};
    t.run(loadout::utilDef(loadout::UTIL_FRAG).fuse + 0.5, {}, [&] {
        if (!t.grenades().empty()) {
            last = {t.grenades()[0].x, t.grenades()[0].y};
        }
    });
    std::printf("    predicted landing %.0f,%.0f  actual %.0f,%.0f\n", predicted.x, predicted.y, last.x, last.y);
    CHECK(std::hypot(predicted.x - last.x, predicted.y - last.y) < 25);
}

TEST(aiming_zooms_both_axes_instead_of_stretching) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.primary = loadout::SNIPER;
    t.applyKit(k);
    t.setAds(0);
    double hip = t.projScale();
    t.setAds(1);
    double scoped = t.projScale();
    double expectedZoom = std::tan(cfg::FOV / 2) / std::tan(loadout::def(loadout::SNIPER).adsFov / 2);
    std::printf("    sniper zoom: %.1fx (vertical scale %.1fx)\n", expectedZoom, scoped / hip);
    CHECK(std::fabs(scoped / hip - expectedZoom) < 0.01);
    CHECK(expectedZoom > 3.5);
}

// ============================================================
// FLASHBANG / DECOY
// ============================================================

TEST(flashbang_blinds_only_those_with_line_of_sight_and_worst_when_looking) {
    GameTest t;
    t.setMap({{2300, 1500, 40, 700}});   // a wall between the flash and the far side
    t.placePlayer(1600, 1800, 0);         // looking east, toward the flash point
    Enemy& seen = t.addEnemy(2000, 1900, 0, bal::Personality::Cautious);          // faces the flash (east)
    Enemy& away = t.addEnemy(2000, 1700, cfg::kPi, bal::Personality::Cautious);   // back turned
    Enemy& behind = t.addEnemy(2600, 1800, cfg::kPi, bal::Personality::Cautious); // behind the wall
    (void)seen; (void)away; (void)behind;
    t.flash(2150, 1800);
    CHECK(t.enemy(0).blindT > 3.0);
    CHECK(t.enemy(1).blindT > 0.5 && t.enemy(1).blindT < t.enemy(0).blindT);  // dazzled less when looking away
    CHECK(t.enemy(2).blindT == 0);                                              // the wall protects
    CHECK(t.player().blindT > 2.0);
    CHECK(t.player().deafT > 2.0);
    // The bang itself is a huge, alarming noise event.
    bool bang = false;
    for (const SoundEvent& e : t.sounds()) {
        bang = bang || (e.db >= bal::NOISE_FLASHBANG - 0.1 && sound::alarming(e.cat));
    }
    CHECK(bang);

    GameTest away2;
    away2.setMap({});
    away2.placePlayer(1600, 1800, cfg::kPi);   // facing away from the flash
    away2.flash(2150, 1800);
    CHECK(away2.player().blindT > 0 && away2.player().blindT < t.player().blindT);

    GameTest wall;
    wall.setMap({{1900, 1500, 40, 700}});
    wall.placePlayer(1600, 1800, 0);
    wall.flash(2150, 1800);
    CHECK(wall.player().blindT == 0);          // not in view: no white-out
}

TEST(blinded_enemy_cannot_see_the_player_until_it_recovers) {
    GameTest t;
    t.setMap({});
    Enemy& e = t.addEnemy(2400, 1800, 0, bal::Personality::Aggressive);
    e.aw.alarm();                       // on edge: wide view, quick to react
    t.placePlayer(2900, 1800, cfg::kPi);
    t.enemy(0).blindT = 2.5;
    t.enemy(0).stun = 2.5;
    t.run(2.0);
    CHECK(t.enemy(0).aw.state != AwareState::Combat);   // in plain view but blind
    t.run(3.0);
    CHECK(t.enemy(0).aw.state == AwareState::Combat);   // sees again
}

TEST(decoy_draws_enemies_without_revealing_the_player) {
    GameTest t;
    t.setMap({});
    t.addEnemy(2400, 1700, cfg::kPi / 2, bal::Personality::Cautious);
    t.placePlayer(1000, 2400, 0);
    Vec2 start{t.enemy(0).x, t.enemy(0).y};
    t.addGrenade(loadout::UTIL_DECOY, 2900, 1700, 0.3);
    t.run(5.0);
    Enemy& e = t.enemy(0);
    CHECK_MSG(e.aw.atLeast(AwareState::Suspicious), "state %s", awareName(e.aw.state));
    CHECK(!e.hasLkp);                      // it heard noise, it did not find the player
    CHECK(t.heardWarning() == 0);          // and the HUD does not claim the player was heard
    CHECK(e.x > start.x + 60);             // it walked toward the decoy
    CHECK(t.grenades().size() == 1);    // still beeping
    t.run(bal::DECOY_DURATION + 1.0);
    CHECK(t.grenades().empty());        // burnt out
}

TEST(thrown_utilities_fly_and_pay_out_their_fuse) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.throwKind(loadout::UTIL_FLASH);
    CHECK(t.grenades().size() == 1 && t.grenades()[0].kind == loadout::UTIL_FLASH);
    t.run(loadout::utilDef(loadout::UTIL_FLASH).fuse + 0.3);
    CHECK(t.grenades().empty());
}

// ============================================================
// MONEY / COSMETICS
// ============================================================

// Earnings wait in the mission's pot: extraction pays all of it, death a quarter, quitting nothing (#103).
TEST(mission_pay_is_banked_on_extraction_and_only_partly_on_death) {
    auto run = [](int how) {   // 0 extract, 1 killed, 2 quit
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        Enemy& e = t.addEnemy(1300, 1800, cfg::kPi, bal::Personality::Cautious);
        e.health = 1;
        const int m0 = t.profile().money;
        t.damage(t.enemy(0), 50);
        const int pot = t.pot();
        CHECK(pot > 0 && t.profile().money == m0);   // the kill is earned, not yet banked
        if (how == 0) {
            t.settle(true);
        } else if (how == 1) {
            t.player().health = 0;
            t.run(0.1);
        }
        return std::make_pair(t.profile().money - m0, pot);
    };
    const auto out = run(0), dead = run(1), quit = run(2);
    CHECK(out.first == out.second);
    CHECK(dead.first == static_cast<int>(std::lround(dead.second * bal::KIA_PAYOUT_FRAC)));
    CHECK(quit.first == 0);
    // A kill after the mission is settled (a grenade still in the air at extraction) adds nothing to the report.
    GameTest late;
    late.setMap({});
    late.placePlayer(1000, 1800, 0);
    late.addEnemy(1300, 1800, cfg::kPi, bal::Personality::Cautious);
    late.settle(true);
    late.damage(late.enemy(0), 999);
    CHECK(late.game.missionStats().moneyTotal() == 0);
}

TEST(kills_pay_headshots_and_undetected_kills_pay_extra) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    for (int i = 0; i < 4; i++) {
        t.addEnemy(2000 + i * 100, 2000, 0, bal::Personality::Cautious);
    }
    int m0 = t.profile().money;
    t.damage(t.enemy(0), 999, false);   // never saw the player
    CHECK(t.profile().money + t.pot() == m0 + 30 + 5);
    m0 = t.profile().money + t.pot();
    t.damage(t.enemy(1), 999, true);    // headshot, never saw the player
    CHECK(t.profile().money + t.pot() == m0 + 30 + 10 + 5);
    m0 = t.profile().money + t.pot();
    t.enemy(2).aw.see(5.0, 1.0);        // this one spotted the player
    t.damage(t.enemy(2), 999, false);
    CHECK(t.profile().money + t.pot() == m0 + 30);
    m0 = t.profile().money + t.pot();
    t.enemy(3).aw.see(5.0, 1.0);
    t.damage(t.enemy(3), 999, true);
    CHECK(t.profile().money + t.pot() == m0 + 30 + 10);
}

TEST(a_straight_wall_across_the_view_stays_straight_on_screen) {
    // A pinhole camera: equal steps along a line square to the view are equal steps on screen (an angle-linear
    // projection bunches them up toward the edges, which bows walls).
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    int prev = t.screenXOf(1500, 1800 - 300);
    CHECK(prev >= 0);
    int firstStep = 0;
    for (int k = -2; k <= 3; k++) {
        const int sx = t.screenXOf(1500, 1800 + k * 100);
        CHECK(sx >= 0);
        const int step = sx - prev;
        if (firstStep == 0) {
            firstStep = step;
        }
        CHECK_MSG(std::abs(step - firstStep) <= 1, "step %d vs %d", step, firstStep);
        prev = sx;
    }
    CHECK(firstStep > 100);
}

TEST(headshot_band_is_the_top_of_the_soldier) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    const double d = 500;
    double wallH = t.projScale() / d;
    double H = wallH * 0.52;
    double feet = t.horizon() + wallH / 2;
    CHECK(t.headshotY(static_cast<int>(feet - H * 0.92), d));
    CHECK(!t.headshotY(static_cast<int>(feet - H * 0.5), d));
    CHECK(!t.headshotY(static_cast<int>(feet - H * 0.05), d));
}

TEST(a_head_hit_sounds_and_marks_differently_from_a_body_hit) {
    GameTest t;
    t.setMap({});
    t.hitSoundFor(false);
    CHECK(!t.hitMarkerHead());
    const double body = t.lastHitPitch();
    t.hitSoundFor(true);
    CHECK(t.hitMarkerHead());
    const double head = t.lastHitPitch();
    CHECK_MSG(head > body + 0.3, "head %.2f body %.2f", head, body);
    t.hitSoundFor(false);
    CHECK(!t.hitMarkerHead());   // the next body hit clears it
    // Every jitter of a head hit is above every jitter of a body hit.
    CHECK(GameTest::hitPitch(true, 0.0) > GameTest::hitPitch(false, 1.0) + 0.2);
}

TEST(helmets_cost_money_and_absorb_damage) {
    Profile p;
    p.money = 100;
    CHECK(p.buyOrEquipHelmet(1));                     // boonie, $60
    CHECK(p.money == 40 && p.helmet == 1 && p.ownsHelmet(1));
    CHECK(!p.buyOrEquipHelmet(3));                    // FAST, $180: cannot afford
    CHECK(p.money == 40 && p.helmet == 1);
    CHECK(p.buyOrEquipHelmet(0));                     // the issue helmet is free to swap back to
    CHECK(p.buyOrEquipHelmet(1) && p.money == 40);    // already owned: re-equip is free
    p.money = 1000;
    CHECK(p.buyOrEquipNvg(2) && p.nvg == 2 && p.money == 1000 - cosmetics::nvg(2).price);
    CHECK(cosmetics::helmet(5).armor > cosmetics::helmet(3).armor && cosmetics::helmet(0).armor == 0);

    GameTest bare;
    bare.setMap({});
    bare.placePlayer(1000, 1800, 0);
    bare.hit(20);
    bare.run(0.05);
    GameTest armoured;
    armoured.setMap({});
    armoured.placePlayer(1000, 1800, 0);
    armoured.profile().helmet = 5;
    armoured.profile().helmetsOwned |= 1u << 5;
    armoured.hit(20);
    armoured.run(0.05);
    std::printf("    20 damage: bare %.1f hp lost, heavy helmet %.1f hp lost\n", 100 - bare.player().health,
                100 - armoured.player().health);
    CHECK(bare.player().health < armoured.player().health);
    CHECK(std::fabs((100 - armoured.player().health) - 20 * (1 - cosmetics::helmet(5).armor)) < 0.01);
}

// ---- #94: first-run tips, each shown once and remembered in the profile ----
TEST(first_run_tips_name_the_bound_keys_and_are_remembered_in_the_profile) {
    auto key = [](int action) { return "<" + std::to_string(action) + ">"; };
    for (int h = 0; h < hints::COUNT; h++) {
        const std::string s = hints::text(static_cast<hints::Hint>(h), key);
        CHECK_MSG(s.rfind("TIP: ", 0) == 0, "hint %d: %s", h, s.c_str());
    }
    CHECK(hints::text(hints::EMPTY, key).find("<" + std::to_string(settings::ACT_CHECK_AMMO) + ">") != std::string::npos);
    CHECK(hints::text(hints::GPS, key).find("<" + std::to_string(settings::ACT_BIG_MAP) + ">") != std::string::npos);
    CHECK(hints::allBits() == (1u << hints::COUNT) - 1u);

    const std::string path = "build/test_profile_hints.txt";
    Profile fresh;
    CHECK(fresh.hintsSeen == 0);
    fresh.hintsSeen = hints::bit(hints::START) | hints::bit(hints::GATE);
    CHECK(fresh.save(path));
    Profile back;
    CHECK(back.load(path));
    CHECK(back.hintsSeen == (hints::bit(hints::START) | hints::bit(hints::GATE)));
    {
        std::ofstream out(path);
        out << "money 100\n";   // a new player's file from before tips: still to be shown
    }
    Profile newbie;
    CHECK(newbie.load(path) && newbie.hintsSeen == 0);
    {
        std::ofstream out(path);
        out << "money 100\nxp 5000\n";   // a veteran's file from before tips: none
    }
    Profile veteran;
    CHECK(veteran.load(path) && veteran.hintsSeen == hints::allBits());
    std::remove(path.c_str());

    // In play: off by default (tests, screenshots); on, the first tip comes a few seconds in and is marked seen.
    GameTest off(0, 1, false);
    off.run(bal::HINT_FIRST_AT + 0.5);
    CHECK(off.hintNow() < 0 && off.hintsSeen() == 0);
    GameTest t(0, 1, false);
    t.setHints(true);
    t.run(bal::HINT_FIRST_AT - 1.0);
    CHECK(t.hintNow() < 0);
    t.run(1.5);
    CHECK(t.hintNow() == hints::START && (t.hintsSeen() & hints::bit(hints::START)));
    CHECK(t.hintsQueued() >= 1);   // the GPS tip waits its turn
    t.run(bal::HINT_TIME + 0.2);
    CHECK(t.hintNow() == hints::GPS);
    // A profile that has seen them all shows none.
    GameTest seen(0, 1, false);
    seen.setHints(true);
    seen.hintsSeen() = hints::allBits();
    seen.run(bal::HINT_FIRST_AT + 0.5);
    CHECK(seen.hintNow() < 0 && seen.hintsQueued() == 0);
}

TEST(profile_version_and_checksum_reject_damage_before_mutating_progress) {
    const std::string path = "build/test_profile_schema.txt";
    auto write = [&](const std::string& s) { std::ofstream(path) << s; };
    auto read = [&]() {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    Profile p;
    write("money 312\nxp 23\n");
    CHECK(p.load(path) && p.money == 312 && p.xp == 23);
    CHECK(p.save(path));
    const std::string good = read();
    CHECK(good.find("profile_version " + std::to_string(Profile::kVersion) + "\n") == 0);
    Profile restored;
    CHECK(restored.load(path) && restored.money == 312);
    std::string changed = good;
    changed.at(changed.find("312")) = '9';
    for (const auto& bad : std::vector<std::string>{"", "invalid", "profile_version nope\nmoney 1\n",
             good.substr(0, good.size() / 2), changed}) {
        write(bad);
        CHECK(!restored.load(path));
        CHECK(restored.money == 312 && restored.xp == 23);
    }
    // A version 1 file (version line, no checksum yet) still loads.
    write("profile_version 1\nmoney 44\n");
    CHECK(restored.load(path) && restored.money == 44 && !restored.fromNewerBuild());
    // A newer build's file loads, and the game plays from it without writing over it.
    write("profile_version 9\nmoney 1\n");
    CHECK(restored.load(path) && restored.fromNewerBuild());
    // A damaged file the game cannot read is not written over either.
    write(changed);
    Audio audio;
    GameOptions opts;
    opts.profilePath = path;
    opts.layout = 0;
    opts.seed = 1;
    {
        Game game(audio, "assets", opts);
        game.saveProfile();
    }
    CHECK(read() == changed);
    std::remove(path.c_str());
    Game fresh(audio, "assets", opts);
    fresh.saveProfile();
    CHECK(restored.load(path));
    std::remove(path.c_str());
}

TEST(profile_saves_and_loads_what_you_own) {
    const std::string path = "build/test_profile.txt";
    Profile a;
    a.money = 777;
    a.xp = 12345;
    a.uniform = 3;
    a.buyOrEquipHelmet(0);
    a.helmetsOwned |= (1u << 2) | (1u << 4);
    a.helmet = 4;
    a.nvgOwned |= 1u << 1;
    a.nvg = 1;
    CHECK(a.save(path));
    Profile b;
    CHECK(b.load(path));
    CHECK(b.money == 777 && b.xp == 12345 && b.uniform == 3 && b.helmet == 4 && b.nvg == 1);
    CHECK(b.ownsHelmet(2) && b.ownsHelmet(4) && !b.ownsHelmet(5));
    CHECK(b.ownsNvg(1) && !b.ownsNvg(2));
    std::remove(path.c_str());
    Profile c;
    CHECK(!c.load("build/does_not_exist.txt") && c.money == 0);
    CHECK(!c.save("") && !c.load(""));   // no path: no persistence (tests, screenshots)
}

// ---- backpack, magazines, ammo boxes, carry weight ----
TEST(pack_capacity_and_sanitize) {
    loadout::Loadout k;   // small pack, M4 + M9: 4 + 2 mags and 2 medkits fill it
    CHECK(pack::fits(k));
    k.backpack = pack::NONE;
    CHECK(!pack::fits(k));
    pack::sanitize(k);
    CHECK(pack::fits(k));
    CHECK(k.medkits == 2 || k.mags[1] < 2 || k.mags[0] < 4);   // things were dropped
    k = loadout::Loadout();
    k.mags[0] = 99;
    k.boxes[1] = -5;
    k.backpack = pack::LARGE;
    pack::sanitize(k);
    CHECK(k.mags[0] <= bal::MAX_MAGS && k.boxes[1] == 0 && pack::fits(k));
    // Boxes are the space-efficient way to carry rounds, but only hold loose rounds.
    const int ms = loadout::def(loadout::M4).magSize;
    CHECK(pack::boxSlots(ms) < pack::magSlots(ms) * bal::BOX_MAGS);
    CHECK(pack::boxRounds(ms) == ms * bal::BOX_MAGS);
    CHECK(pack::capacity(pack::LARGE) > pack::capacity(pack::SMALL) && pack::capacity(pack::SMALL) > pack::capacity(pack::NONE));
}

TEST(pack_weight_slows_movement) {
    loadout::Loadout light;
    light.backpack = pack::NONE;
    light.medkits = 0;
    light.mags[0] = 1;
    light.mags[1] = 0;
    loadout::Loadout heavy;
    heavy.backpack = pack::LARGE;
    heavy.mags[0] = 8;
    heavy.mags[1] = 4;
    heavy.boxes[0] = 2;
    heavy.medkits = 3;
    pack::sanitize(heavy);
    CHECK(pack::weightKg(heavy) > pack::weightKg(light));
    CHECK(pack::speedFactor(0) == 1.0);
    CHECK(pack::speedFactor(pack::weightKg(heavy)) < pack::speedFactor(pack::weightKg(light)));
    CHECK(pack::speedFactor(pack::weightKg(heavy), true) < pack::speedFactor(pack::weightKg(heavy)));
    CHECK(pack::speedFactor(500) == bal::WEIGHT_MIN_SPEED);   // there is a floor
}

TEST(heavier_pack_walks_slower) {
    GameTest t;
    t.setMap({});
    auto distance = [&](loadout::Loadout k) {
        t.applyKit(k);
        t.placePlayer(500, 500, 0);
        InputState in;
        in.forward = true;
        t.run(1.0, in);
        return t.player().x - 500;
    };
    loadout::Loadout light;
    light.backpack = pack::NONE;
    light.medkits = 0;
    light.mags[0] = 1;
    light.mags[1] = 0;
    loadout::Loadout heavy;
    heavy.backpack = pack::LARGE;
    heavy.primary = loadout::LMG;
    heavy.mags[0] = 5;
    heavy.mags[1] = 4;
    heavy.boxes[0] = 2;
    heavy.boxes[1] = 2;
    heavy.medkits = 3;
    pack::sanitize(heavy);
    CHECK(distance(heavy) < distance(light));
}

TEST(loadout_applies_backpack_mags_and_boxes) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.backpack = pack::LARGE;
    k.mags[0] = 3;
    k.mags[1] = 1;
    k.boxes[0] = 2;
    k.boxes[1] = 1;
    t.applyKit(k);
    Player& p = t.player();
    const int ms0 = loadout::def(k.primary).magSize;
    const int ms1 = loadout::def(k.secondary).magSize;
    CHECK(p.backpack == pack::LARGE);
    CHECK(p.mag[0] == ms0 && p.reserve[0] == 3 * ms0 && p.magsHeld[0] == 3);
    CHECK(p.loose[0] == 2 * pack::boxRounds(ms0) && p.loose[1] == pack::boxRounds(ms1));
    // A kit too big for its pack is trimmed rather than trusted.
    k.backpack = pack::NONE;
    t.applyKit(k);
    CHECK(pack::fits(loadout::Loadout{k.primary, k.secondary, {k.utils[0], k.utils[1], k.utils[2]}, k.melee, p.medkits, p.backpack,
                                      {p.magsHeld[0], p.magsHeld[1]}, {p.boxes[0], p.boxes[1]}}));
}

TEST(manual_load_fills_an_empty_magazine_from_loose_rounds) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.backpack = pack::LARGE;
    k.mags[0] = 2;
    k.boxes[0] = 1;
    t.applyKit(k);
    Player& p = t.player();
    const int ms = loadout::def(k.primary).magSize;
    const int loose = p.loose[0];
    // Both magazines are full, the gun is full: nowhere to put loose rounds.
    t.game.loadMagazines();
    CHECK(p.loadT == 0);
    // Empty the spares by shooting them away.
    p.reserve[0] = 0;
    t.game.loadMagazines();
    CHECK(p.loadT > 0 && p.loadT >= pack::loadTime(ms) - 1e-9);
    t.run(pack::loadTime(ms) + 0.2);
    CHECK(p.loadT == 0);
    CHECK(p.reserve[0] == ms && p.loose[0] == loose - ms);
    // A reload swaps that magazine in.
    p.mag[0] = 0;
    t.game.startReload();
    t.run(loadout::def(k.primary).reloadTime + 0.3);
    CHECK(p.mag[0] == ms && p.reserve[0] == 0);
}

TEST(manual_load_tops_up_the_gun_when_no_magazine_is_empty_and_can_be_interrupted) {
    GameTest t;
    t.setMap({});
    loadout::Loadout k;
    k.backpack = pack::LARGE;
    k.mags[0] = 0;
    k.boxes[0] = 1;
    t.applyKit(k);
    Player& p = t.player();
    const int ms = loadout::def(k.primary).magSize;
    p.mag[0] = ms - 10;
    t.game.loadMagazines();
    CHECK(p.loadT > 0);
    t.run(pack::loadTime(10) + 0.2);
    CHECK(p.mag[0] == ms);
    // Getting hit stops a load part way.
    p.mag[0] = ms - 10;
    t.game.loadMagazines();
    t.run(0.3);
    p.health -= 10;
    t.run(0.1);
    CHECK(p.loadT == 0 && p.mag[0] == ms - 10);
    // No ammo box for the gun in hand: nothing to do.
    p.loose[0] = 0;
    t.game.loadMagazines();
    CHECK(p.loadT == 0);
}

TEST(kit_roundtrips_through_the_profile_and_is_sanitized) {
    const std::string path = "build/test_profile_kit.txt";
    Profile a;
    a.kit.primary = loadout::SMG;
    a.kit.backpack = pack::LARGE;
    a.kit.mags[0] = 4;
    a.kit.boxes[0] = 2;
    a.kit.medkits = 3;
    CHECK(a.save(path));
    Profile b;
    CHECK(b.load(path));
    CHECK(pack::sameKit(a.kit, b.kit));
    std::remove(path.c_str());
    {
        std::ofstream out(path);
        out << "kit_pack 0\nkit_mags0 99\nkit_boxes1 4\nkit_primary 9999\n";
    }
    Profile c;
    CHECK(c.load(path));
    CHECK(pack::fits(c.kit) && c.kit.backpack == pack::NONE && loadout::def(c.kit.primary).primary);
    std::remove(path.c_str());
}

TEST(load_magazines_has_its_own_key) {
    settings::Settings s;
    CHECK(s.keys[settings::ACT_LOAD_MAGS] == 'U');
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        for (int b = a + 1; b < settings::ACTION_COUNT; b++) {
            CHECK_MSG(s.keys[a] == settings::kKeyNone || s.keys[a] != s.keys[b], "%d and %d share a key", a, b);
        }
    }
}

TEST(night_vision_needs_goggles) {
    GameTest t;
    t.setMap({});
    t.nvgToggle();
    CHECK(!t.nvgIsOn());                   // nothing fitted
    t.profile().nvg = 1;
    t.nvgToggle();
    CHECK(t.nvgIsOn());
    t.nvgToggle();
    CHECK(!t.nvgIsOn());
}

// ============================================================
// TIME OF DAY / WEATHER
// ============================================================

TEST(environment_looks_are_ordered) {
    using namespace env;
    Look day = look({DAY, CLEAR});
    Look dusk = look({DUSK, CLEAR});
    Look night = look({NIGHT, CLEAR});
    CHECK(day.sight > dusk.sight && dusk.sight > night.sight);
    CHECK(day.ambient > dusk.ambient && dusk.ambient > night.ambient);
    CHECK(night.stars && !day.stars && night.lampsOn && !day.lampsOn);
    Look rain = look({DAY, RAIN});
    Look storm = look({DAY, STORM});
    Look fog = look({DAY, FOG});
    CHECK(day.hearingDb == 0 && rain.hearingDb > 0 && storm.hearingDb > rain.hearingDb);
    CHECK(rain.rain && storm.rain && storm.lightning && !rain.lightning && !fog.rain);
    CHECK(fog.sight < 0.7 && fog.fogScale < rain.fogScale);
    // Rain shortens the distance enemies can hear you from, a storm much more.
    double r1 = hearingRadiusFactor(rain.hearingDb);
    double r2 = hearingRadiusFactor(storm.hearingDb);
    std::printf("    hearing radius kept: rain %.0f%%, storm %.0f%%\n", r1 * 100, r2 * 100);
    CHECK(r1 < 0.9 && r2 < r1 && r2 > 0.4);
    CHECK(look({NIGHT, STORM}).sight < night.sight);   // the effects stack
}

TEST(soldiers_fade_into_fog_like_the_world) {
    using namespace env;
    Look fog = look({DAY, FOG});
    Look day = look({DAY, CLEAR});
    // Same curve the world shader uses: 0 at the eye, grows with distance, capped, thicker in fog.
    CHECK(fog.fogAmount(0) == 0);
    CHECK(fog.fogAmount(400) > day.fogAmount(400));
    CHECK(fog.fogAmount(800) > fog.fogAmount(400));
    CHECK(std::fabs(fog.fogAmount(1e6) - 235.0 / 255.0) < 1e-9);
    CHECK(std::fabs(day.fogAmount(1e6) - 190.0 / 255.0) < 1e-9);
    // A drawn soldier pixel moves toward the fog colour; empty pixels stay empty; alpha is kept.
    std::vector<uint32_t> px = {0xFF000000u, 0x00000000u, 0x80204060u};
    m3::fogPixels(px, 1.0, 200, 100, 50);
    CHECK(px[0] == 0xFF3264C8u);
    CHECK(px[1] == 0u);
    CHECK((px[2] >> 24) == 0x80 && (px[2] & 0xFF) == 200);
    std::vector<uint32_t> half = {0xFF000000u};
    m3::fogPixels(half, 0.5, 200, 0, 0);
    CHECK((half[0] & 0xFF) == 100);
}

TEST(random_environment_resolves_every_combination) {
    GameTest t;
    t.setMap({});
    bool times[env::TIME_COUNT] = {};
    bool weathers[env::WEATHER_COUNT] = {};
    for (int i = 0; i < 200; i++) {
        t.setEnv(-1, -1);
        const env::Setting& e = t.envResolved();
        CHECK(e.time >= 0 && e.time < env::TIME_COUNT && e.weather >= 0 && e.weather < env::WEATHER_COUNT);
        times[e.time] = true;
        weathers[e.weather] = true;
    }
    for (bool b : times) CHECK(b);
    for (bool b : weathers) CHECK(b);
    t.setEnv(env::NIGHT, env::RAIN);
    CHECK(t.envResolved().time == env::NIGHT && t.envResolved().weather == env::RAIN);
}

TEST(night_and_fog_shorten_how_far_enemies_see) {
    auto stateAfter = [](int time, int weather, double distance) {
        GameTest t;
        t.setMap({});
        t.setEnv(time, weather);
        t.addEnemy(1000 + distance, 1800, cfg::kPi, bal::Personality::Cautious);   // looking at the player
        t.placePlayer(1000, 1800, 0);
        t.run(4.0);
        return t.enemy(0).aw.state;
    };
    CHECK(stateAfter(env::DAY, env::CLEAR, 1100) >= AwareState::Suspicious);   // spotted in daylight
    CHECK(stateAfter(env::NIGHT, env::CLEAR, 1100) == AwareState::Unaware);    // same spot, unseen at night
    CHECK(stateAfter(env::DAY, env::FOG, 900) == AwareState::Unaware);         // fog hides them too
    CHECK(stateAfter(env::DAY, env::CLEAR, 900) >= AwareState::Suspicious);
}

TEST(night_makes_detection_slower_at_the_same_distance) {
    auto timeToCombat = [](int time) {
        GameTest t;
        t.setMap({});
        t.setEnv(time, env::CLEAR);
        t.addEnemy(1500, 1800, cfg::kPi, bal::Personality::Aggressive);
        t.placePlayer(1000, 1800, 0);
        double elapsed = 0;
        for (int i = 0; i < 1200 && t.enemy(0).aw.state != AwareState::Combat; i++) {
            t.run(1.0 / 60);
            elapsed += 1.0 / 60;
        }
        return elapsed;
    };
    double day = timeToCombat(env::DAY);
    double night = timeToCombat(env::NIGHT);
    std::printf("    time to be spotted at 500 units: day %.1fs, night %.1fs\n", day, night);
    CHECK(night > day * 1.8);
}

TEST(rain_and_thunder_hide_footsteps_but_not_gunfire) {
    auto heard = [](int weather, double thunder, double db) {
        GameTest t;
        t.setMap({});
        t.setEnv(env::DAY, weather);
        t.thunderMask(thunder);
        t.addEnemy(1330, 1800, cfg::kPi / 2, bal::Personality::Cautious);   // 330 units away, looking elsewhere
        t.placePlayer(1000, 1800, 0);
        t.noise(db);
        t.run(0.2);
        return t.enemy(0).hasHeard;   // the sound reached it at all
    };
    CHECK(heard(env::CLEAR, 0, bal::NOISE_SPRINT_STEP));        // a sprinting step carries 330 units in clear weather
    CHECK(heard(env::RAIN, 0, bal::NOISE_SPRINT_STEP));         // rain barely changes it ...
    CHECK(!heard(env::STORM, 0, bal::NOISE_SPRINT_STEP));       // ... a storm swallows it
    CHECK(!heard(env::CLEAR, 3.0, bal::NOISE_SPRINT_STEP));     // thunder masks it for a few seconds
    CHECK(heard(env::STORM, 0, bal::NOISE_RIFLE));              // gunfire is still heard in a storm
    CHECK(heard(env::CLEAR, 3.0, bal::NOISE_RIFLE));            // and through thunder
}

TEST(lightning_and_thunder_happen_in_storms_only) {
    GameTest storm;
    storm.setMap({});
    storm.setEnv(env::DAY, env::STORM);
    bool flashed = false;
    bool masked = false;
    storm.run(40.0, {}, [&] {
        flashed = flashed || storm.flashLevel() > 0.5;
        masked = masked || storm.thunderMaskNow() > 0;
    });
    CHECK(flashed && masked);
    GameTest rain;
    rain.setMap({});
    rain.setEnv(env::DAY, env::RAIN);
    bool any = false;
    rain.run(40.0, {}, [&] { any = any || rain.flashLevel() > 0 || rain.thunderMaskNow() > 0; });
    CHECK(!any);
}

TEST(maps_have_street_props) {
    int lamps = 0, barrels = 0, dumpsters = 0, hedges = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (WallMat w : m.wallMat) {
                lamps += w == WallMat::Lamp;
                barrels += w == WallMat::Barrel;
                dumpsters += w == WallMat::Dumpster;
                hedges += w == WallMat::Hedge;
            }
        }
    }
    std::printf("    props over 12 maps: %d lamps, %d barrels, %d dumpsters, %d hedges\n", lamps, barrels, dumpsters, hedges);
    CHECK(lamps > 20 && barrels > 10 && dumpsters > 10 && hedges > 5);
}

// ---- destructible props ----

// A map with one prop of the given material at (x, y, w, h), height 0.4, hit points from its material.
static void placeProp(GameTest& t, WallMat mat, IRect r, uint8_t tint = 0) {
    t.setMap({r}, {}, ZoneType::Street, {0.4f});
    t.setProp(4, mat, tint);
}

// Tilt the view down so a round fired from here is at waist height by the time it gets `dist` units away.
static void aimLow(GameTest& t, double dist) {
    t.player().pitch = std::atan(((0.22 - 0.47) / dist - 0.05 / 700.0) * cfg::WALL_WORLD_HEIGHT);
}

// Pitch that puts a round at height `h` when it has flown `dist` units (see aimSlope).
static double pitchFor(double h, double dist) {
    return std::atan(((h - 0.47) / dist - 0.05 / 700.0) * cfg::WALL_WORLD_HEIGHT);
}

TEST(every_room_gets_a_ceiling_light_and_walls_keep_them_apart) {
    GameTest t;
    // Two rooms side by side, separated by a wall with no opening.
    t.setMap({{1000, 800, 30, 800}, {2000, 800, 30, 800}, {1000, 800, 1030, 30}, {1000, 1570, 1030, 30}},
             {}, ZoneType::Interior);
    CHECK(t.lightCount() >= 2);
    int west = 0, east = 0;
    for (size_t i = 0; i < t.lightCount(); i++) {
        const Vec2 p = t.lightPos(i);
        if (p.x > 1030 && p.x < 1530 && p.y > 830 && p.y < 1570) west++;
        if (p.x > 1530 && p.x < 2000 && p.y > 830 && p.y < 1570) east++;
    }
    CHECK(west >= 1);
    CHECK(east >= 1);
    // And nothing is darkened until something is shot.
    CHECK(t.dark(1500, 1200) == 0.0);
    // An outdoor map has no ceiling lights.
    GameTest o;
    o.setMap({}, {}, ZoneType::Street);
    CHECK(o.lightCount() == 0);
}

TEST(shooting_a_ceiling_light_puts_it_out_and_darkens_the_room) {
    GameTest t;
    t.setMap({{1000, 800, 30, 800}, {2400, 800, 30, 800}, {1000, 800, 1430, 30}, {1000, 1570, 1430, 30}}, {},
             ZoneType::Interior);
    CHECK(t.lightCount() >= 1);
    size_t target = 0;
    double best = 1e9;
    for (size_t i = 0; i < t.lightCount(); i++) {
        const Vec2 p = t.lightPos(i);
        const double d = std::hypot(p.x - 1700, p.y - 1200);
        if (d < best) {
            best = d;
            target = i;
        }
    }
    const Vec2 lp = t.lightPos(target);
    // Stand 500 units away, looking at it, and aim at the ceiling.
    const double ang = std::atan2(0.0, 1.0);
    t.placePlayer(lp.x - 500, lp.y, ang);
    t.player().pitch = pitchFor(0.97, 500);
    CHECK(!t.lightBroken(target));
    t.shoot();
    t.run(0.5);
    CHECK(t.lightBroken(target));
    CHECK(t.dark(lp.x, lp.y) > 0.5);                      // the spot under it is dark now
    CHECK(t.dark(lp.x, lp.y) <= 1.0);
    // A shot at the floor never touches the lights.
    GameTest u;
    u.setMap({{1000, 800, 30, 800}, {2400, 800, 30, 800}, {1000, 800, 1430, 30}, {1000, 1570, 1430, 30}}, {},
             ZoneType::Interior);
    u.placePlayer(lp.x - 500, lp.y, ang);
    u.player().pitch = 0.0;
    u.shoot();
    u.run(0.5);
    for (size_t i = 0; i < u.lightCount(); i++) {
        CHECK(!u.lightBroken(i));
    }
}

TEST(standing_in_the_dark_makes_you_a_little_harder_to_see) {
    auto spotted = [](bool darken, double frac) {
        GameTest t;
        t.setMap({}, {}, ZoneType::Interior);
        t.placePlayer(1000, 1800, 0);
        const double range = bal::VIEW_RANGE_UNAWARE * t.envLook().sight;
        t.addEnemy(1000 + range * frac, 1800, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).stun = 1000;   // stands and looks
        if (darken) {
            for (size_t i = 0; i < t.lightCount(); i++) {
                t.breakLight(i);
            }
        }
        t.run(0.3);
        return t.enemy(0).canSee;
    };
    // Dark everywhere: sight range shrinks by SHADOW_RANGE, so the edge of it moves in.
    CHECK(spotted(false, 1.0 - bal::SHADOW_RANGE * 0.5));
    CHECK(!spotted(true, 1.0 - bal::SHADOW_RANGE * 0.5));
    // Well inside the range it makes no difference to being seen.
    CHECK(spotted(true, 0.5));
}

TEST(the_held_gun_is_lit_by_the_light_where_the_player_stands) {
    auto lum = [](const heldgun::Light& l) {
        double m = 0;
        for (int i = 0; i < 3; i++) {
            m = std::max(m, l.ambCol[i] * l.ambient + l.key[i] * (1.15 - l.ambient));
        }
        return m * l.brightness;
    };
    // A room at night with every ceiling light shot out: close to black, well under the old 0.45 floor.
    GameTest dark;
    dark.setMap({}, {}, ZoneType::Interior);
    dark.setEnv(env::NIGHT, env::CLEAR);
    dark.placePlayer(1000, 1800, 0);
    CHECK(dark.lightCount() >= 1);
    const double lit = lum(dark.game.heldLight());
    for (size_t i = 0; i < dark.lightCount(); i++) {
        dark.breakLight(i);
    }
    const double black = lum(dark.game.heldLight());
    CHECK(black < 0.3);
    CHECK(black < lit * 0.5);
    // Open ground by day: about the old fixed light.
    GameTest day;
    day.setMap({}, {}, ZoneType::Street);
    day.setEnv(env::DAY, env::CLEAR);
    day.placePlayer(1000, 1800, 0);
    const heldgun::Light noon = day.game.heldLight();
    CHECK(lum(noon) >= 0.8);
    CHECK(lum(noon) <= 1.3);
    // Dusk: the key light takes the warm sun tint.
    GameTest dusk;
    dusk.setMap({}, {}, ZoneType::Street);
    dusk.setEnv(env::DUSK, env::CLEAR);
    dusk.placePlayer(1000, 1800, 0);
    const heldgun::Light evening = dusk.game.heldLight();
    CHECK(evening.key[0] > evening.key[2]);
    CHECK(lum(evening) < lum(noon));
    // A white light (the default) shades exactly as the old single-number light did.
    heldgun::Vert v{0, 0, 1, 0, 0.6f, -0.8f, 120, 90, 60, 255, 0, 0};
    std::vector<heldgun::GpuVert> out;
    heldgun::shade({v}, m3::Xform{}, heldgun::Light{}, out);
    const m3::V3 L = m3::normalized(heldgun::Light{}.dir);
    const m3::V3 n = m3::normalized(m3::Xform{}.r.mul({0.0, 0.6, 0.8}));
    const double s = std::max(0.0, 0.62 + (1.15 - 0.62) * std::max(0.0, m3::dot(n, L)) + 0.10 * n.y);
    CHECK(std::abs(int(out[0].r) - int(120 * s)) <= 1);
    CHECK(std::abs(int(out[0].b) - int(60 * s)) <= 1);
}

TEST(blasts_put_out_the_lights_around_them) {
    GameTest t;
    t.setMap({}, {}, ZoneType::Interior);
    t.placePlayer(200, 200, 0);
    CHECK(t.lightCount() >= 3);
    const Vec2 p = t.lightPos(t.lightCount() / 2);
    t.explodeAt(p.x + 100, p.y);
    CHECK(t.lightBroken(t.lightCount() / 2));
    CHECK(t.dark(p.x, p.y) > 0.3);
}

TEST(street_lamps_only_matter_after_dark_and_go_out_when_shot_in_the_head) {
    auto build = [](GameTest& t, int time) {
        t.setMap({{1700, 1000, 26, 26}}, {}, ZoneType::Street, {1.0f});
        t.setProp(4, WallMat::Lamp);
        t.setEnv(time, env::CLEAR);
    };
    GameTest t;
    build(t, env::NIGHT);
    CHECK(t.lightCount() == 1 && t.lightStreet(0));
    t.placePlayer(1200, 1013, 0);
    t.player().pitch = pitchFor(0.95, 500);
    t.shoot();
    t.run(0.5);
    CHECK(t.lightBroken(0));
    CHECK(t.dark(1700, 1013) > 0.5);
    // By day the same lamp makes no difference to the light level.
    GameTest d;
    build(d, env::DAY);
    d.breakLight(0);
    CHECK(d.dark(1700, 1013) == 0.0);
    // Shooting the post lower down does not hurt the bulb.
    GameTest l;
    build(l, env::NIGHT);
    l.placePlayer(1200, 1013, 0);
    l.player().pitch = pitchFor(0.4, 500);
    l.shoot();
    l.run(0.5);
    CHECK(!l.lightBroken(0));
    // Anywhere up the upper post does it.
    GameTest u;
    build(u, env::NIGHT);
    u.placePlayer(1200, 1013, 0);
    u.player().pitch = pitchFor(0.68, 500);
    u.shoot();
    u.run(0.5);
    CHECK(u.lightBroken(0));
}

// ---- attachments ----

TEST(attachment_rules_fit_the_right_guns) {
    using namespace loadout;
    for (int id = 1; id < attach::COUNT; id++) {
        int fitsAny = 0;
        for (int w = 0; w < WEAPON_COUNT; w++) {
            fitsAny += attach::fits(w, id);
        }
        CHECK_MSG(fitsAny > 0 || id == attach::RAIL_KIT, "%s fits nothing", attach::def(id).name);   // the kit is retired: rails are on every gun
        CHECK_MSG(attach::def(id).price > 0 || id == attach::IRON_SIGHTS, "%s is free", attach::def(id).name);   // the open sights cost nothing
    }
    CHECK(!attach::fits(M4, attach::RED_DOT));            // the M4 already wears one
    CHECK(attach::fits(AK, attach::RED_DOT));
    CHECK(attach::fits(SNIPER, attach::SCOPE8) && !attach::fits(M4, attach::SCOPE8));
    CHECK(!attach::fits(SHOTGUN, attach::EXTENDED_MAG) && !attach::fits(REVOLVER, attach::EXTENDED_MAG));
    CHECK(!attach::fits(M9, attach::ACOG));               // too small to carry a combat scope
    CHECK(!attach::fits(M4, attach::NONE) && !attach::fits(M4, attach::COUNT));
}

TEST(classic_hud_pieces_dim_when_idle_and_wake_on_change) {
    HudFade f;
    CHECK(f.alpha(5, 0.0) == 1.0);
    CHECK(f.alpha(5, bal::HUD_IDLE_AFTER - 0.01) == 1.0);               // still bright just before the wait is up
    const double mid = f.alpha(5, bal::HUD_IDLE_AFTER + bal::HUD_IDLE_FADE / 2);
    CHECK(mid < 1.0 && mid > bal::HUD_IDLE_ALPHA);                      // easing down, not snapped
    CHECK(std::fabs(f.alpha(5, 100.0) - bal::HUD_IDLE_ALPHA) < 1e-9);   // settles at the idle opacity, no lower
    CHECK(f.alpha(6, 100.1) == 1.0);                                    // a change brings it straight back
    CHECK(f.alpha(6, 200.0) < 1.0);
    CHECK(f.alpha(6, 200.1, true) == 1.0);                              // and so does a wake (an alarm)
    CHECK(f.alpha(6, 200.2 + bal::HUD_IDLE_AFTER - 0.5) == 1.0);        // the wait starts again from the wake
}

TEST(pause_screen_carries_the_conditions_the_classic_hud_dropped) {
    GameTest t;
    const std::string c = t.game.conditionsText();
    CHECK(c.find("ENEMY SIGHT") != std::string::npos && c.find("HEARING") != std::string::npos);
}

TEST(menu_easing_reaches_its_target_in_time_and_never_overshoots) {
    // approach(): the whole way in the set time, never past the target, either direction.
    double v = 0;
    int frames = 0;
    while (v < 1.0 && frames < 100) {
        v = uiease::approach(v, 1.0, 1.0 / 60, bal::UI_HOVER_IN);
        CHECK(v >= 0 && v <= 1.0);
        ++frames;
    }
    CHECK(v == 1.0);
    CHECK(frames <= static_cast<int>(std::ceil(bal::UI_HOVER_IN * 60)) + 1);
    CHECK(uiease::approach(1.0, 0.0, 10.0, 0.2) == 0.0);       // a long frame lands on the target, not past it
    CHECK(uiease::approach(0.3, 1.0, 0.0, 0.2) == 0.3);        // no time, no movement
    CHECK(uiease::approach(0.3, 1.0, 0.01, 0.0) == 1.0);       // no duration: straight there
    // smooth() and fadeLeft() stay in 0..1 and run the right way.
    double last = 0;
    for (int i = 0; i <= 20; i++) {
        const double sm = uiease::smooth(i / 20.0);
        CHECK(sm >= last && sm >= 0 && sm <= 1);
        last = sm;
    }
    CHECK(uiease::fadeLeft(0, 0.2) == 1.0 && uiease::fadeLeft(0.2, 0.2) == 0.0 && uiease::fadeLeft(5, 0.2) == 0.0);
    // HoverSet: a widget under the pointer eases up to 1 and back down, with one "rose" event as it comes on.
    uiease::HoverSet set(0.1, 0.2);
    const long long k = uiease::HoverSet::key(100, 200);
    double t = 0, h = 0;
    set.frame(t);
    CHECK(set.at(k, false) == 0 && !set.takeRose() && !set.anyHot());
    int rises = 0;
    for (int i = 0; i < 12; i++) {
        t += 1.0 / 60;
        set.frame(t);
        const double nh = set.at(k, true);
        CHECK(nh >= h && nh <= 1.0);
        h = nh;
        rises += set.takeRose();
        CHECK(set.anyHot());
    }
    CHECK(h == 1.0 && rises == 1);
    for (int i = 0; i < 6; i++) {
        t += 1.0 / 60;
        set.frame(t);
        h = set.at(k, false);
    }
    CHECK(h > 0 && h < 1.0);   // still easing out, not snapped off
    for (int i = 0; i < 20; i++) {
        t += 1.0 / 60;
        set.frame(t);
        h = set.at(k, false);
    }
    CHECK(h == 0.0 && !set.anyHot());
}

TEST(gunsmith_preview_matches_the_part_fitted) {
    using namespace loadout;
    attach::Fit fit;
    fit[attach::MUZZLE] = attach::COMPENSATOR;
    // A foregrip under the rail, previewed: the same gun as fitting it by hand.
    bool room = false;
    const attach::Fit prev = smith::withPart(M4, fit, attach::GRIP, attach::VERTICAL_GRIP, attach::SIDE_BOTTOM, &room);
    CHECK(room);
    attach::Fit hand = fit;
    hand[attach::GRIP] = attach::VERTICAL_GRIP;
    CHECK(hand.place(M4, attach::GRIP, attach::SIDE_BOTTOM));
    hand.clampMounts(M4);
    const WeaponDef a = attach::effective(M4, prev), b = attach::effective(M4, hand);
    CHECK(a.recoil == b.recoil && a.adsSpeed == b.adsSpeed && a.spread == b.spread && a.moveSpeed == b.moveSpeed);
    CHECK(fit[attach::GRIP] == attach::NONE);   // the fit itself is untouched
    // The bars move the right way: the grip steadies the gun, the compensator coming off loosens it.
    CHECK(smith::bars(M4, prev).v[smith::CONTROL] > smith::bars(M4, fit).v[smith::CONTROL]);
    const attach::Fit bare = smith::withPart(M4, fit, attach::MUZZLE, attach::NONE, -1);
    CHECK(bare[attach::MUZZLE] == attach::NONE);
    CHECK(smith::bars(M4, bare).v[smith::CONTROL] < smith::bars(M4, fit).v[smith::CONTROL]);
    // A suppressor is judged as the shot leaves it: much quieter, a little softer and wilder.
    const attach::Fit can = smith::withPart(M4, fit, attach::MUZZLE, attach::SUPPRESSOR, -1);
    const smith::Bars sb = smith::bars(M4, can), fb = smith::bars(M4, fit);
    CHECK(sb.v[smith::STEALTH] > fb.v[smith::STEALTH] + 0.5);
    CHECK(sb.v[smith::DAMAGE] < fb.v[smith::DAMAGE]);
    // Its pros and cons: the report goes down (good), the damage down (bad).
    bool quieter = false, softer = false;
    for (const smith::Change& c : smith::changes(smith::handled(M4, fit), smith::handled(M4, can))) {
        quieter = quieter || (c.label == "REPORT" && c.good > 0);
        softer = softer || (c.label == "DAMAGE" && c.good < 0);
    }
    CHECK(quieter && softer);
    // The stock gun shows no changes and its bars are the menu's.
    CHECK(smith::changes(smith::handled(M4, attach::Fit{}), smith::handled(M4, attach::Fit{})).empty());
    CHECK(std::fabs(smith::bars(M4, attach::Fit{}).v[smith::ACCURACY] - def(M4).sAccuracy) < 1e-9);
}

TEST(attachments_change_how_the_gun_handles) {
    using namespace loadout;
    attach::Fit none;
    const WeaponDef stock = attach::effective(loadout::M4, none);
    CHECK(stock.magSize == def(M4).magSize && stock.adsFov == def(M4).adsFov && !stock.scoped);

    attach::Fit mag;
    mag[attach::MAG] = attach::EXTENDED_MAG;
    const WeaponDef ext = attach::effective(loadout::M4, mag);
    CHECK(ext.magSize == 45 && ext.reloadTime > stock.reloadTime);

    attach::Fit acog;
    acog[attach::OPTIC] = attach::ACOG;
    const WeaponDef zoom = attach::effective(loadout::M4, acog);
    CHECK(zoom.adsFov < stock.adsFov * 0.6 && zoom.scoped && zoom.scopeStyle == 1);
    CHECK(zoom.adsSpeed < stock.adsSpeed);                     // heavier glass is slower to raise

    attach::Fit dot;
    dot[attach::OPTIC] = attach::RED_DOT;
    const WeaponDef quick = attach::effective(AK, dot);
    CHECK(quick.adsSpeed > 1.0 && !quick.scoped && quick.adsFov == def(AK).adsFov);

    attach::Fit comp;
    comp[attach::MUZZLE] = attach::COMPENSATOR;
    const WeaponDef c = attach::effective(loadout::M4, comp);
    CHECK(c.recoil < stock.recoil && c.recoilPitch < stock.recoilPitch && c.noiseDb > stock.noiseDb);

    attach::Fit hider;
    hider[attach::MUZZLE] = attach::FLASH_HIDER;
    CHECK(attach::effective(loadout::M4, hider).firingVis < 1.0);

    attach::Fit scope;
    scope[attach::OPTIC] = attach::SCOPE8;
    const WeaponDef sn = attach::effective(SNIPER, scope);
    CHECK(sn.scoped && sn.adsFov < def(SNIPER).adsFov);        // stronger glass: a narrower field of view
    // 4x, 6x and 8x scopes stay in order (higher = narrower) but are not extreme: the world still shows around the target.
    attach::Fit f4, f6;
    f4[attach::OPTIC] = attach::SCOPE4;
    f6[attach::OPTIC] = attach::SCOPE6;
    const double fov4 = attach::effective(M4, f4).adsFov, fov6 = attach::effective(M4, f6).adsFov;
    CHECK(fov4 > fov6 && fov6 > sn.adsFov);
    CHECK(cfg::FOV / fov6 < 3.0 && cfg::FOV / sn.adsFov < 6.0);
    // Things that do not fit, or sit in the wrong slot, are ignored.
    attach::Fit bad;
    bad[attach::OPTIC] = attach::EXTENDED_MAG;
    bad[attach::MUZZLE] = attach::SCOPE8;
    const WeaponDef b = attach::effective(loadout::M4, bad);
    CHECK(b.magSize == stock.magSize && b.adsFov == stock.adsFov);
    // The stock sniper rifle is scoped with no attachments at all.
    CHECK(attach::effective(SNIPER, none).scoped && !attach::effective(AK, none).scoped);
}

TEST(buying_and_fitting_attachments_uses_money_and_survives_saving) {
    using namespace loadout;
    Profile p;
    // The AK-74 and MP5 have no rails of their own: they wear an optic mount and a handguard rail here.
    p.attOwned |= (uint64_t{1} << attach::OPTIC_MOUNT) | (uint64_t{1} << attach::RAIL_KIT);
    for (int w : {AK, SMG}) {
        p.fit[w][attach::MOUNT] = attach::OPTIC_MOUNT;
        p.fit[w][attach::RAIL] = attach::RAIL_KIT;
    }
    p.money = 500;
    CHECK(p.buyOrFit(AK, attach::HOLO));                       // $260
    CHECK(p.money == 240 && p.ownsAttachment(attach::HOLO) && p.fit[AK][attach::OPTIC] == attach::HOLO);
    CHECK(!p.buyOrFit(AK, attach::ACOG));                      // $420: cannot afford
    CHECK(p.money == 240 && p.fit[AK][attach::OPTIC] == attach::HOLO);
    CHECK(!p.buyOrFit(AK, attach::SCOPE8));                    // does not fit an AK
    CHECK(p.buyOrFit(AK, attach::HOLO) && p.fit[AK][attach::OPTIC] == attach::NONE);   // click again: off
    CHECK(p.buyOrFit(AK, attach::HOLO) && p.money == 240);     // owned: back on for free
    // Bought once, usable on any gun it suits.
    CHECK(p.buyOrFit(SMG, attach::HOLO) && p.money == 240 && p.fit[SMG][attach::OPTIC] == attach::HOLO);
    p.money = 1000;
    CHECK(p.buyOrFit(AK, attach::EXTENDED_MAG) && p.buyOrFit(AK, attach::COMPENSATOR));

    const std::string path = "build/test_profile_attach.txt";
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    CHECK(q.attOwned == p.attOwned && q.money == p.money);
    CHECK(q.fit[AK][attach::OPTIC] == attach::HOLO && q.fit[AK][attach::MAG] == attach::EXTENDED_MAG);
    CHECK(q.fit[AK][attach::MUZZLE] == attach::COMPENSATOR && q.fit[SMG][attach::OPTIC] == attach::HOLO);
    CHECK(q.fit[M4][attach::OPTIC] == attach::NONE);
    // Lasers and the later parts live in their own slot and survive saving too.
    p.money = 2000;
    CHECK(p.buyOrFit(AK, attach::LASER_GREEN) && p.buyOrFit(AK, attach::BIPOD));
    CHECK(p.fit[AK][attach::LASER] == attach::LASER_GREEN && p.fit[AK][attach::GRIP] == attach::BIPOD);
    CHECK(p.save(path));
    Profile q2;
    CHECK(q2.load(path) && q2.fit[AK][attach::LASER] == attach::LASER_GREEN && q2.fit[AK][attach::GRIP] == attach::BIPOD);
    const WeaponDef lz = attach::effective(AK, q2.fit[AK]);
    CHECK(lz.laser == 2 && lz.hipSpread < 0.8 && lz.recoil < def(AK).recoil);
    CHECK(!attach::fits(SNIPER, attach::LASER_RED));
    std::remove(path.c_str());

    // A hand-edited file cannot give you parts you do not own or that do not fit.
    {
        std::ofstream out(path);
        out << "money 5\natt_owned " << (4 | (uint64_t{1} << attach::OPTIC_MOUNT)) << "\nfit_0_0 8\nfit_1_0 2\nfit_1_"
            << attach::MOUNT << " " << attach::OPTIC_MOUNT << "\nfit_99_1 3\nfit_4_0 5\n";
    }
    Profile r;
    CHECK(r.load(path));
    CHECK(r.fit[M4][attach::OPTIC] == attach::NONE);           // a vertical grip is not an optic, and not owned
    CHECK(r.fit[AK][attach::OPTIC] == attach::HOLO);           // owned (bit 2) and fits on its mount: kept
    CHECK(r.fit[SNIPER][attach::OPTIC] == attach::NONE);       // the 8x scope was not owned
    std::remove(path.c_str());
}

TEST(a_deployed_gun_uses_its_attachments) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    t.profile().money = 5000;
    CHECK(t.profile().buyOrFit(M4, attach::EXTENDED_MAG));
    CHECK(t.profile().buyOrFit(M4, attach::ACOG));
    CHECK(!t.profile().buyOrFit(M9, attach::RED_DOT));   // the M9 has no rail for one
    Loadout k;
    t.applyKit(k);
    CHECK(t.player().mag[0] == 45);
    CHECK(t.wdef().scoped && t.wdef().adsFov < def(M4).adsFov * 0.6);
    t.select(1);
    CHECK(!t.wdef().scoped);
    // Aiming through the scope zooms the view in far more than the plain sights do.
    GameTest plain;
    plain.setMap({});
    plain.applyKit(k);
    InputState aim;
    aim.aimHeld = true;
    t.select(0);
    t.run(0.8, aim);
    plain.run(0.8, aim);
    CHECK(t.zoomK() > plain.zoomK() * 1.5);
}

TEST(the_tritium_dot_sits_on_the_front_post_of_every_long_gun) {
    // #410: a model-file gun's tritium dot was put 5% of the gun's length back from the muzzle when its align file
    // gives sight_y, wherever the front post really is: it floated in the air (5 cm ahead of the HK416's post).
    // Every long gun on open sights: the dot (its own colour) touches some other part of the gun, within 0.5 mm.
    const RGBA dot(200, 255, 200);
    int checked = 0;
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        const loadout::GunStyle st = loadout::def(w).style;
        if (st == loadout::GunStyle::Pistol || st == loadout::GunStyle::Revolver || st == loadout::GunStyle::MachinePistol) {
            continue;   // (handguns: their own night-sight dots)
        }
        gunmodel::Params p;
        p.weapon = w;
        const gunmodel::Result r = gunmodel::build(p);
        double d0[3] = {1e9, 1e9, 1e9}, d1[3] = {-1e9, -1e9, -1e9};
        bool hasDot = false;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer != 0 || !(q.color.r == dot.r && q.color.g == dot.g && q.color.b == dot.b)) continue;
            hasDot = true;
            for (int i = 0; i < q.n; i++) {
                const double v[3] = {q.p[i].x, q.p[i].y, q.p[i].z};
                for (int a = 0; a < 3; a++) { d0[a] = std::min(d0[a], v[a]); d1[a] = std::max(d1[a], v[a]); }
            }
        }
        if (!hasDot) continue;
        double nearest = 1e9;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer != 0 || (q.color.r == dot.r && q.color.g == dot.g && q.color.b == dot.b)) continue;
            double q0[3] = {1e9, 1e9, 1e9}, q1[3] = {-1e9, -1e9, -1e9};
            for (int i = 0; i < q.n; i++) {
                const double v[3] = {q.p[i].x, q.p[i].y, q.p[i].z};
                for (int a = 0; a < 3; a++) { q0[a] = std::min(q0[a], v[a]); q1[a] = std::max(q1[a], v[a]); }
            }
            double g2 = 0;
            for (int a = 0; a < 3; a++) {
                const double g = std::max({0.0, q0[a] - d1[a], d0[a] - q1[a]});
                g2 += g * g;
            }
            nearest = std::min(nearest, std::sqrt(g2));
        }
        CHECK_MSG(nearest <= 0.0005, "%s: the tritium dot is %.1f mm from the gun", loadout::def(w).name, nearest * 1000);
        checked++;
    }
    CHECK(checked >= 10);
}

TEST(every_optic_stands_on_a_rail_of_the_gun) {
    // #410: an optic was centred on a fixed spot along the bore, whatever the gun's top rail looked like: on the HK416
    // and M110 a sight sat over the break between the receiver and handguard rails, 2.4 mm from both, and on the AUG
    // the LPVO's rings stood out past its short rail, 15 mm over the barrel. Every gun with each optic it takes: the
    // optic (any big piece of the model) is within 1 mm of the rest of the gun.
    struct Box { double lo[3], hi[3]; };
    auto gap = [](const Box& x, const Box& y) {
        double g2 = 0;
        for (int a = 0; a < 3; a++) {
            const double g = std::max({0.0, y.lo[a] - x.hi[a], x.lo[a] - y.hi[a]});
            g2 += g * g;
        }
        return std::sqrt(g2);
    };
    int built = 0;
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        for (int a = 1; a < attach::COUNT; a++) {
            if (attach::def(a).slot != attach::OPTIC || a == attach::IRON_SIGHTS) continue;
            gunmodel::Params p;
            p.weapon = w;
            if (attach::fits(w, attach::OPTIC_MOUNT)) p.fit.id[attach::MOUNT] = attach::OPTIC_MOUNT;
            p.fit.id[attach::OPTIC] = a;
            if (!p.fit.canFit(w, a)) continue;
            const gunmodel::Result r = gunmodel::build(p);
            std::vector<Box> b;
            for (const m3::Poly3& q : r.model.polys) {
                if (q.layer != 0) continue;
                Box x{{1e9, 1e9, 1e9}, {-1e9, -1e9, -1e9}};
                for (int i = 0; i < q.n; i++) {
                    const double v[3] = {q.p[i].x, q.p[i].y, q.p[i].z};
                    for (int k = 0; k < 3; k++) { x.lo[k] = std::min(x.lo[k], v[k]); x.hi[k] = std::max(x.hi[k], v[k]); }
                }
                b.push_back(x);
            }
            // Pieces that touch (within 0.3 mm), by a sweep along x.
            const size_t n = b.size();
            std::vector<size_t> root(n), order(n);
            for (size_t i = 0; i < n; i++) root[i] = order[i] = i;
            std::function<size_t(size_t)> find = [&](size_t i) { return root[i] == i ? i : root[i] = find(root[i]); };
            std::sort(order.begin(), order.end(), [&](size_t i, size_t j) { return b[i].lo[0] < b[j].lo[0]; });
            for (size_t ii = 0; ii < n; ii++)
                for (size_t jj = ii + 1; jj < n && b[order[jj]].lo[0] <= b[order[ii]].hi[0] + 0.0003; jj++)
                    if (gap(b[order[ii]], b[order[jj]]) <= 0.0003) root[find(order[ii])] = find(order[jj]);
            std::map<size_t, int> count;
            for (size_t i = 0; i < n; i++) count[find(i)]++;
            size_t mainRoot = 0;
            int mainCount = -1;
            for (const auto& [k, c] : count) if (c > mainCount) { mainCount = c; mainRoot = k; }
            std::map<size_t, double> lowest;   // a piece's lowest point: an optic stands above the bore
            for (size_t i = 0; i < n; i++) {
                auto it = lowest.find(find(i));
                if (it == lowest.end()) lowest[find(i)] = b[i].lo[1];
                else it->second = std::min(it->second, b[i].lo[1]);
            }
            for (const auto& [k, c] : count) {
                // (an optic is hundreds of polygons, above the bore; pins, dots and a folded bipod are not)
                if (k == mainRoot || c < 500 || lowest[k] < 0) continue;
                double nearest = 1e9;
                for (size_t i = 0; i < n; i++) {
                    if (find(i) != k) continue;
                    for (size_t j = 0; j < n; j++) if (find(j) != k) nearest = std::min(nearest, gap(b[i], b[j]));
                }
                CHECK_MSG(nearest <= 0.001, "%s with optic %d: a piece of %d polygons %.1f mm from the gun",
                          loadout::def(w).name, a, c, nearest * 1000);
            }
            built++;
        }
    }
    CHECK(built > 50);
}

// Pieces of a gun model (layer 0, the hands left out) that touch, by bounding boxes within 2 mm: how far (metres) the
// farthest piece lies from the biggest one's box. A part placed where the gun is not floats in the air (#239: the
// M249's stock ridges behind its butt, a P90 laser out in front of its muzzle).
static double farthestLoosePiece(const m3::Model& model, int* polysOut = nullptr) {
    struct Box { double x0, y0, z0, x1, y1, z1; };
    std::vector<Box> b;
    for (const m3::Poly3& q : model.polys) {
        if (q.layer != 0) continue;
        Box x{1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
        for (int i = 0; i < q.n; i++) {
            x.x0 = std::min(x.x0, q.p[i].x); x.y0 = std::min(x.y0, q.p[i].y); x.z0 = std::min(x.z0, q.p[i].z);
            x.x1 = std::max(x.x1, q.p[i].x); x.y1 = std::max(x.y1, q.p[i].y); x.z1 = std::max(x.z1, q.p[i].z);
        }
        b.push_back(x);
    }
    const int n = static_cast<int>(b.size());
    std::vector<int> par(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) par[static_cast<size_t>(i)] = i;
    auto root = [&](int a) { while (par[static_cast<size_t>(a)] != a) a = par[static_cast<size_t>(a)] = par[static_cast<size_t>(par[static_cast<size_t>(a)])]; return a; };
    std::vector<int> order(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) order[static_cast<size_t>(i)] = i;
    std::sort(order.begin(), order.end(), [&](int a, int c) { return b[static_cast<size_t>(a)].x0 < b[static_cast<size_t>(c)].x0; });
    const double near = 0.002;
    for (int ii = 0; ii < n; ii++) {
        const Box& A = b[static_cast<size_t>(order[static_cast<size_t>(ii)])];
        for (int jj = ii + 1; jj < n && b[static_cast<size_t>(order[static_cast<size_t>(jj)])].x0 <= A.x1 + near; jj++) {
            const Box& B = b[static_cast<size_t>(order[static_cast<size_t>(jj)])];
            if (B.y0 <= A.y1 + near && A.y0 <= B.y1 + near && B.z0 <= A.z1 + near && A.z0 <= B.z1 + near) {
                const int ra = root(order[static_cast<size_t>(ii)]), rb = root(order[static_cast<size_t>(jj)]);
                if (ra != rb) par[static_cast<size_t>(ra)] = rb;
            }
        }
    }
    std::vector<int> count(static_cast<size_t>(n), 0);
    std::vector<Box> box(static_cast<size_t>(n), Box{1e9, 1e9, 1e9, -1e9, -1e9, -1e9});
    for (int i = 0; i < n; i++) {
        const int r = root(i);
        count[static_cast<size_t>(r)]++;
        Box& x = box[static_cast<size_t>(r)];
        const Box& y = b[static_cast<size_t>(i)];
        x = {std::min(x.x0, y.x0), std::min(x.y0, y.y0), std::min(x.z0, y.z0), std::max(x.x1, y.x1), std::max(x.y1, y.y1), std::max(x.z1, y.z1)};
    }
    int main = 0;
    for (int i = 0; i < n; i++) if (count[static_cast<size_t>(i)] > count[static_cast<size_t>(main)]) main = i;
    const Box& M = box[static_cast<size_t>(main)];
    double worst = 0;
    for (int i = 0; i < n; i++) {
        if (count[static_cast<size_t>(i)] == 0 || i == main) continue;
        const Box& C = box[static_cast<size_t>(i)];
        const double gx = std::max({0.0, M.x0 - C.x1, C.x0 - M.x1}), gy = std::max({0.0, M.y0 - C.y1, C.y0 - M.y1});
        const double gz = std::max({0.0, M.z0 - C.z1, C.z0 - M.z1}), gap = std::sqrt(gx * gx + gy * gy + gz * gz);
        if (gap > worst) {
            worst = gap;
            if (polysOut) *polysOut = count[static_cast<size_t>(i)];
        }
    }
    return worst;
}

TEST(no_part_floats_off_any_gun_with_anything_the_gunsmith_can_fit) {
    // Every gun bare, then with each attachment it can take, placed by the Gunsmith's own rules (on a rail kit or a
    // mount where the gun needs one): no piece of the model more than 1 cm from the rest of it.
    int built = 0;
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        for (int a = 0; a < attach::COUNT; a++) {
            gunmodel::Params p;
            p.weapon = w;
            if (a != attach::NONE) {
                if (a == attach::RAIL_KIT || a == attach::OPTIC_MOUNT) continue;   // (fitted below, with what needs them)
                const int slot = attach::def(a).slot;
                if (attach::fits(w, attach::RAIL_KIT) && (slot == attach::LASER || slot == attach::LIGHT || slot == attach::GRIP)) {
                    p.fit.id[attach::RAIL] = attach::RAIL_KIT;
                }
                if (attach::fits(w, attach::OPTIC_MOUNT) && (slot == attach::OPTIC || slot == attach::MAGNIFIER)) {
                    p.fit.id[attach::MOUNT] = attach::OPTIC_MOUNT;
                }
                if (slot == attach::MAGNIFIER) p.fit.id[attach::OPTIC] = attach::RED_DOT;
                p.fit.id[slot] = a;
                if (!p.fit.canFit(w, a)) continue;
                if ((slot == attach::LASER || slot == attach::LIGHT || slot == attach::GRIP) && !p.fit.placeAnywhere(w, slot)) continue;
            }
            const gunmodel::Result r = gunmodel::build(p);
            int polys = 0;
            const double gap = farthestLoosePiece(r.model, &polys);
            CHECK_MSG(gap <= 0.01, "%s with attachment %d: a piece of %d polygons %.1f cm off the gun",
                      loadout::def(w).name, a, polys, gap * 100);
            built++;
        }
    }
    CHECK(built > loadout::WEAPON_COUNT * 5);
}

TEST(every_attachment_builds_a_sensible_model_and_keeps_the_sights_on_the_aim_line) {
    using namespace loadout;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        gunmodel::Params base;
        base.weapon = w;
        const gunmodel::Result stock = gunmodel::build(base);
        for (int id = 1; id < attach::COUNT; id++) {
            if (!attach::fits(w, id)) {
                continue;
            }
            if (id == attach::IRON_SIGHTS) {
                continue;   // takes a sight away rather than adding one: see the iron sights test
            }
            gunmodel::Params p = base;
            p.fit[attach::def(id).slot] = id;
            const gunmodel::Result gun = gunmodel::build(p);
            // A model-file gun brings its own mesh, and so does each attachment with a file (the carbine's own red dot
            // too, which a fitted optic replaces).
            auto filePolys = [](int a) {
                const attachmodel::Part* part = attachmodel::get(a);
                return part ? part->model.polys.size() : size_t(0);
            };
            const size_t ownSight = traits(w).stockOptic == 1 ? filePolys(attach::RED_DOT) : 0;
            const size_t budget = (gunmodel::hasModelFiles(w) ? 20000 : 9000) + ownSight + filePolys(id);
            const size_t floorPolys = stock.model.polys.size() - 400 - (attach::def(id).slot == attach::OPTIC ? ownSight : 0);
            CHECK_MSG(gun.model.polys.size() >= floorPolys && gun.model.polys.size() < budget,
                      "%s + %s: %zu polys", def(w).name, attach::def(id).name, gun.model.polys.size());
            CHECK_MSG(std::fabs(gun.sight.y - gun.sightHeight) < 1e-6, "%s + %s: sight point off the aim line",
                      def(w).name, attach::def(id).name);
            if (attach::def(id).slot == attach::OPTIC) {
                CHECK_MSG(gun.sightHeight > 0.03, "%s + %s", def(w).name, attach::def(id).name);
                // The optic is the highest thing out front once it is on, so it never hides the target.
                CHECK_MSG(gun.model.polys.size() > floorPolys, "%s + %s", def(w).name,
                          attach::def(id).name);
            }
            if (attach::def(id).slot == attach::MUZZLE) {
                // Never behind the barrel's end (it may be shorter than a big stock brake it replaces).
                CHECK_MSG(gun.muzzle.z > gun.barrelZ + 0.005, "%s + %s: muzzle behind the barrel", def(w).name,
                          attach::def(id).name);
            }
        }
    }
}

TEST(maps_get_upper_floors_and_basements_joined_by_stairs) {
    int ground = 0, withFloors = 0, uppers = 0, basements = 0, upperWithWindows = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 17 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            ground++;
            withFloors += !m.floors.empty();
            CHECK_MSG(m.stairs.size() == m.floors.size(), "layout %d seed %d", layout, static_cast<int>(seed));
            for (size_t i = 0; i < m.floors.size(); i++) {
                const MapLayout& f = *m.floors[i];
                uppers += f.level == 1;
                basements += f.level == -1;
                CHECK(f.stairs.size() == 1 && f.stairs[0].toLevel == 0);
                CHECK(m.stairs[i].toLevel == static_cast<int>(i) + 1);
                // The same patch of floor on both levels, and nothing on it but the steps themselves.
                CHECK(f.stairs[0].rect.x == m.stairs[i].rect.x && f.stairs[0].rect.y == m.stairs[i].rect.y);
                for (size_t w = 0; w < f.walls.size(); w++) {
                    CHECK(!f.walls[w].intersects(f.stairs[0].rect) || (f.wallTint[w] & kTintStep));
                }
                for (size_t w = 0; w < m.walls.size(); w++) {
                    CHECK(!m.walls[w].intersects(m.stairs[i].rect) || (m.wallTint[w] & kTintStep));
                }
                // Basements have closed shells with no windows; an upper floor of brick or concrete has a row of windows in
                // its outer walls, and the ground round it is open air (out of doors, seen and shot through).
                int windowWalls = 0, voids = 0;
                for (size_t w = 0; w < f.walls.size(); w++) {
                    const uint8_t t = f.wallTint[w];
                    windowWalls += (t & kTintWindows) != 0;
                    // Open air round the building (not the thin invisible rails along a stair flight).
                    voids += (t & kTintVoid) != 0 && std::min(f.walls[w].width, f.walls[w].height) > 20;
                }
                if (f.level == -1) {
                    CHECK(windowWalls == 0 && voids == 0);
                } else {
                    CHECK(voids == 4);
                    upperWithWindows += windowWalls > 0;
                }
                CHECK(f.baseZone == (f.level == -1 ? ZoneType::Basement : ZoneType::Street));
                CHECK(f.footprint.width >= 520 && f.footprint.height >= 420);
                // The stairs are inside the building.
                CHECK(f.footprint.contains(f.stairs[0].rect.x, f.stairs[0].rect.y));
            }
        }
    }
    std::printf("    %d maps: %d with extra floors (%d upper floors, %d basements)\n", ground, withFloors, uppers, basements);
    CHECK(withFloors >= ground * 3 / 4);
    CHECK(uppers > 5 && basements > 3);
    CHECK(upperWithWindows >= uppers / 2);
}

// A real generated map that has an upper floor or basement.
// A map with an upper floor whose outside walls have windows (a street building), and the stair up to it.
// `fits` (optional): what the test needs of that upper floor, checked on a copy that has climbed the flight (the map
// changes from version to version, so the first candidate need not have, say, a window over open street). The test
// gets a fresh fixture, still at the foot of the flight.
static bool findUpperWithWindows(GameTest*& out, Stair& upOut,
                                 const std::function<bool(GameTest&)>& fits = nullptr) {
    for (int layout : {3, 0, 1, 5, 4}) {
        for (uint64_t seed = 1; seed <= 8; seed++) {
            auto t = std::make_unique<GameTest>(layout, seed, true);
            for (const Stair& s : t->stairs()) {
                if (s.up && t->levelHasWindows(s.toLevel)) {
                    if (fits) {
                        GameTest probe(layout, seed, true);
                        probe.climb(s);
                        if (!fits(probe)) {
                            break;
                        }
                    }
                    upOut = s;
                    out = t.release();
                    return true;
                }
            }
        }
    }
    return false;
}

// A window over open street, `out` units clear in front of it (see GameTest::outerWindow).
static std::function<bool(GameTest&)> windowOverStreet(double out) {
    return [out](GameTest& t) {
        Vec2 glass, outside;
        int key = -1;
        return t.outerWindow(glass, outside, key, out, true);
    };
}

TEST(distant_upper_windows_match_the_upstairs_wall_and_its_partition_mask) {
    GameTest* raw = nullptr;
    Stair up;
    CHECK(findUpperWithWindows(raw, up, windowOverStreet(1)));
    std::unique_ptr<GameTest> t(raw);
    if (!t) return;
    const auto facade = t->openingMesh();
    t->climb(up);
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 1, true));
    if (key < 0) return;
    const bool xFace = outside.x != glass.x;
    const auto upstairs = t->windowRowOf(key / 64);
    const auto distant = t->upperFacadeAt(glass, xFace);
    CHECK(distant.start == upstairs.start && distant.count == upstairs.count && distant.blocked == upstairs.blocked);
    // The cached row drives the classic wall slice and the 3D facade must place glass there too.
    const double start = upstairs.windowStart((key % 64) / 2) + windows::kFrame;
    CHECK(std::any_of(facade.v.begin(), facade.v.end(), [&](const w3d::Vert& v) {
        return v.mat == w3d::kGlass && v.z > cfg::WALL_WORLD_HEIGHT
            && std::abs((xFace ? v.y : v.x) - start) < 0.01
            && std::abs((xFace ? v.x - glass.x : v.y - glass.y)) < 30;
    }));
}

static bool findMapWithFloors(GameTest*& out, int minFloors = 1) {
    for (int layout = 2; layout >= 0; layout--) {
        for (uint64_t seed = 1; seed <= 12; seed++) {
            auto t = std::make_unique<GameTest>(layout, seed, true);
            if (t->levelCount() > static_cast<size_t>(minFloors)) {
                out = t.release();
                return true;
            }
        }
    }
    return false;
}

TEST(the_ground_floor_keeps_running_while_you_are_upstairs) {
    // Upstairs: a grenade lying in the street below goes off on time, killing the soldier beside it; the soldiers
    // below still move, and the traffic too.
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    Stair up{};
    for (const Stair& s : t->stairs()) {
        if (s.up) {
            up = s;
        }
    }
    t->climb(up);
    CHECK(t->level() != 0 && t->levelKind() == 1);
    const IRect f = t->footprint();
    const Vec2 spot{f.x - 400.0, f.y + f.height / 2.0};
    t->groundEnemies().clear();
    Rng rng(3);
    Enemy victim(spot.x + 40, spot.y, rng);
    victim.health = 40;
    t->groundEnemies().push_back(victim);
    Grenade g(spot.x, spot.y, 0, 0, 0.5);
    g.h = 0.04;
    g.vh = 0;
    t->groundGrenades().push_back(g);
    const size_t cars = t->groundCars().size();
    std::vector<double> along;
    for (const Car& c : t->groundCars()) {
        along.push_back(c.along);
    }
    t->run(1.2, {}, [&]() { t->player().health = 100; });
    CHECK(t->groundGrenades().empty());              // it went off down there
    CHECK(!t->groundEnemies().empty() && t->groundEnemies()[0].dead);
    CHECK(t->player().health == 100);                // and not through the floor at you
    bool moved = cars == 0;
    for (size_t i = 0; i < cars && i < t->groundCars().size(); i++) {
        moved = moved || t->groundCars()[i].along != along[i];
    }
    CHECK(moved);
}

TEST(a_soldier_in_the_street_sees_you_at_an_upper_window_and_shoots) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up, windowOverStreet(700)));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    CHECK(t->levelKind() == 1);
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 700, true));   // (one facing the street, not a neighbour's wall)
    if (key < 0) {
        return;
    }
    // You stand just inside the window; a soldier in the street 7 m out looks up at it.
    const double ix = glass.x - (outside.x - glass.x) / 700 * 40, iy = glass.y - (outside.y - glass.y) / 700 * 40;
    t->placePlayer(ix, iy, std::atan2(outside.y - iy, outside.x - ix));
    t->enemies().clear();   // (nobody up here: only the street can shoot)
    t->groundEnemies().clear();
    Rng rng(9);
    Enemy e(outside.x, outside.y, rng);
    e.facing = std::atan2(iy - outside.y, ix - outside.x);
    e.aw.alarm();
    e.stage = -1;
    t->groundEnemies().push_back(e);
    t->setGrace(0);
    double low = 100;
    t->run(6.0, {}, [&]() { low = std::min(low, t->player().health); t->player().health = std::max(t->player().health, 30.0); });
    CHECK_MSG(low < 100, "never hit (health %.0f)", low);
    CHECK(t->paneIsBroken(t->level(), key));   // his rounds came in through the glass
}

TEST(upstairs_a_round_from_the_street_stops_on_another_building_on_its_way) {
    // #31: a round fired up at you from the street flies in your floor's frame, whose walls are only your building's.
    // Another building down there (two storeys tall) between the shooter and you stops it, as it stops yours.
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    Stair up{};
    for (const Stair& s : t->stairs()) {
        if (s.up) {
            up = s;
        }
    }
    t->climb(up);
    CHECK(t->levelKind() == 1);
    const IRect f = t->footprint();
    // A full-height outer wall of another building on the ground floor (brick, concrete or plaster), long and thin.
    const auto& g = t->groundLevel();
    int wall = -1;
    for (size_t i = 0; i < g.walls.size() && wall < 0; i++) {
        const IRect& r = g.walls[i];
        const bool thin = r.width <= 24 || r.height <= 24, longish = std::max(r.width, r.height) >= 200;
        const WallMat m = g.wallMat[i];
        const bool building = m == WallMat::Brick || m == WallMat::Concrete || m == WallMat::Plaster;
        if (building && g.wallHeight[i] > 0.99f && thin && longish
            && !f.contains(r.x + r.width / 2, r.y + r.height / 2)) {
            wall = static_cast<int>(i);
        }
    }
    CHECK(wall >= 0);
    if (wall < 0) {
        return;
    }
    const IRect& r = g.walls[static_cast<size_t>(wall)];
    const Vec2 mid{r.x + r.width / 2.0, r.y + r.height / 2.0};
    const Vec2 you{t->player().x, t->player().y};
    const double d = std::hypot(mid.x - you.x, mid.y - you.y);
    // The shooter 150 units beyond that wall, firing level at you, halfway up the ground storey (your frame: -0.5),
    // under any wall's top.
    const Vec2 from{mid.x + (mid.x - you.x) / d * 150, mid.y + (mid.y - you.y) / d * 150};
    Bullet b = Bullet::enemyShot(from.x, from.y, std::atan2(you.y - from.y, you.x - from.x));
    b.damage = 30;
    b.height01 = -0.5;
    b.groundH = -1;
    b.life = 5.0;
    t->enemyBullets().clear();
    t->impacts().clear();
    t->enemyBullets().push_back(b);
    const double hp = t->player().health;
    bool atWall = false;
    size_t seen = 0;
    t->run(0.5, {}, [&]() {   // (impacts fade: look every frame)
        for (const Impact& im : t->impacts()) {
            seen++;
            atWall = atWall || std::hypot(im.x - mid.x, im.y - mid.y) < std::max(r.width, r.height) / 2.0 + 40;
        }
    });
    CHECK(t->enemyBullets().empty());
    CHECK(t->player().health == hp);
    CHECK_MSG(atWall, "no impact at the wall (%zu impacts seen)", seen);
}

TEST(a_soldier_at_an_upper_window_sees_you_in_the_street_and_shoots) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up, windowOverStreet(600)));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    const int upper = t->level();
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 600, true));   // (one facing the street, not a neighbour's wall)
    if (key < 0) {
        return;
    }
    t->enemies().clear();
    Stair down{};
    for (const Stair& s : t->stairs()) {
        if (!s.up) {
            down = s;
        }
    }
    t->climb(down);
    CHECK(t->level() == 0);
    t->enemies().clear();
    for (size_t li = 1; li < t->levelCount(); li++) {
        t->enemiesOn(static_cast<int>(li)).clear();
    }
    // You in the street 6 m out; a soldier just inside the window above, looking down at you.
    t->placePlayer(outside.x, outside.y, 0);
    const double ix = glass.x - (outside.x - glass.x) / 600 * 40, iy = glass.y - (outside.y - glass.y) / 600 * 40;
    Enemy& e = t->addEnemyOn(upper, ix, iy, std::atan2(outside.y - iy, outside.x - ix));
    e.aw.alarm();
    e.stage = -1;
    t->setGrace(0);
    double low = 100;
    t->run(6.0, {}, [&]() { low = std::min(low, t->player().health); t->player().health = std::max(t->player().health, 30.0); });
    CHECK_MSG(low < 100, "never hit (health %.0f)", low);
    CHECK(t->paneIsBroken(upper, key));   // out through his own window's glass
}

TEST(a_soldier_sees_you_through_intact_glass_but_not_below_the_sill) {
    GameTest t;
    t.setMap({{1500, 600, 30, 1200}});
    t.setTint(4, kTintWindows);
    const windows::Row row = t.windowRowOf(4);
    CHECK(row.count > 0);
    const double wy = row.windowStart(0) + windows::kWidth * 0.25;
    Enemy& e = t.addEnemy(1100, wy, 0, bal::Personality::Cautious);
    e.aw.alarm();
    t.placePlayer(1600, wy, cfg::kPi);
    t.setGrace(0);
    t.run(0.3, {}, [&]() { t.player().health = 100; });
    CHECK(t.enemy(0).canSee);                      // standing: his head is in the glass
    InputState crouch;
    crouch.crouch = true;
    t.run(0.6, crouch, [&]() { t.player().health = 100; });
    CHECK(!t.enemy(0).canSee);                     // crouched under the sill
}

// Looking up, a round lands where the crosshair is: it leaves the muzzle (a little ahead of the eye, and lower) and
// closes on the crosshair line, which looking up has already lifted at the muzzle. (It used to land lower by the
// slope times the muzzle's distance ahead: under an upper window's glass from the street.)
TEST(a_round_aimed_up_lands_on_the_crosshair_line) {
    GameTest t;
    t.setMap({{1500, 300, 30, 1200}});
    t.placePlayer(1100, 900, 0);
    t.run(0.3, {}, [&]() { t.player().health = 100; });
    const double pitch = std::atan2(0.4 * cfg::WALL_WORLD_HEIGHT, 400.0);   // (under the ceiling at the wall)
    t.setGrace(0);
    double worst = 0;
    int samples = 0;
    for (int i = 0; i < 6; i++) {
        t.playerBullets().clear();
        t.setPitch(pitch);   // (each shot from the same aim: recoil lifts it)
        t.shoot();
        for (int f = 0; f < 6 && !t.playerBullets().empty(); f++) {
            const Bullet& b = t.playerBullets()[0];
            const double along = b.x - t.player().x;
            if (along > 300 && b.x < 1500) {
                // The crosshair line there (rounds close on the 0.52 line), less the round's own vertical spread.
                const double line = 0.52 + std::tan(pitch) / cfg::WALL_WORLD_HEIGHT * along;
                const double spread = b.verticalSpread / cfg::WALL_WORLD_HEIGHT * std::hypot(b.x - b.ox, b.y - b.oy);
                worst = std::max(worst, std::fabs(b.height01 - spread - line));
                samples++;
            }
            t.run(1.0 / 60, {}, [&]() { t.player().health = 100; });
        }
        t.run(0.3, {}, [&]() { t.player().health = 100; });
    }
    CHECK(samples > 0);
    CHECK_MSG(worst < 0.03, "a round is %.3f of a storey off the crosshair line", worst);
}

// Looking steeply up (a round starts mostly on the crosshair line instead of climbing to it), a shot at a wall close
// by still lands on the line: the round's path, from where it leaves the muzzle, meets the line at the wall.
TEST(a_round_aimed_steeply_up_lands_on_the_crosshair_line) {
    GameTest t;
    t.setMap({{1220, 300, 30, 1200}});
    t.placePlayer(1100, 900, 0);
    t.run(0.3, {}, [&]() { t.player().health = 100; });
    const double pitch = 0.65;
    t.setGrace(0);
    double worst = 0;
    int samples = 0;
    for (int i = 0; i < 6; i++) {
        t.playerBullets().clear();
        t.setPitch(pitch);
        t.shoot();
        if (t.playerBullets().empty()) {
            continue;
        }
        const Bullet b = t.playerBullets()[0];
        const double s = b.convDist;                       // where it finishes closing on the line (the wall)
        const double spreadClimb = b.verticalSpread / cfg::WALL_WORLD_HEIGHT * s;
        const double hAtWall = b.height01 + (b.vVel + b.vConv) / b.speed * s - spreadClimb;
        const double along = b.x - t.player().x + s;       // from the eye
        const double line = 0.52 + std::tan(pitch) / cfg::WALL_WORLD_HEIGHT * along;
        worst = std::max(worst, std::fabs(hAtWall - line));
        samples++;
        t.run(0.3, {}, [&]() { t.player().health = 100; });
    }
    CHECK(samples > 0);
    CHECK_MSG(worst < 0.03, "a steep round is %.3f of a storey off the crosshair line at the wall", worst);
}

TEST(no_street_prop_stands_inside_a_building) {
    int lamps = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 8; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (size_t w = 0; w < m.walls.size(); w++) {
                const WallMat mat = m.wallMat[w];
                const bool street = mat == WallMat::Lamp || mat == WallMat::Car || mat == WallMat::Dumpster
                        || mat == WallMat::Barrier || mat == WallMat::Sandbag || mat == WallMat::Hedge
                        || mat == WallMat::Container;
                if (!street) {
                    continue;
                }
                lamps += mat == WallMat::Lamp;
                const IRect& q = m.walls[w];
                for (const IRect& b : m.buildings) {
                    CHECK_MSG(!b.contains(q.x + q.width / 2.0, q.y + q.height / 2.0),
                              "layout %d seed %d: street prop (material %d) inside a building at %d, %d", layout,
                              static_cast<int>(seed), static_cast<int>(mat), q.x, q.y);
                }
            }
        }
    }
    CHECK(lamps > 100);   // (the lamps out in the streets are still there)
}

// Uses fit the map (no bar in a military complex, a bunker or a manor that is what its stage says), and a refitted
// ground floor is furnished for its use.
TEST(building_uses_fit_their_map_and_are_furnished) {
    int furnished = 0, refitted = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            const MapLayout m = MapGenerator::generate(rng, layout);
            for (size_t i = 0; i < m.buildings.size(); i++) {
                const auto k = static_cast<BuildingKind>(m.buildingKind[i]);
                const bool homeOrShop = k == BuildingKind::House || k == BuildingKind::Shop || k == BuildingKind::Bar;
                if (layout == 2 || layout == 8) {
                    CHECK_MSG(k == BuildingKind::Office || k == BuildingKind::Clinic || k == BuildingKind::Storehouse,
                              "layout %d seed %d: a %s on an indoor map", layout, static_cast<int>(seed), buildingKindName(k));
                } else if (layout == 5) {
                    CHECK_MSG(k == BuildingKind::House || k == BuildingKind::Office, "estate seed %d: a %s",
                              static_cast<int>(seed), buildingKindName(k));
                } else if (layout != 3 && layout != 7) {
                    CHECK_MSG(!homeOrShop, "layout %d seed %d: a %s on a base", layout, static_cast<int>(seed), buildingKindName(k));
                }
                if (k == BuildingKind::Office) {
                    continue;
                }
                refitted++;
                const IRect& r = m.buildings[i];
                const IRect in{r.x + 30, r.y + 30, r.width - 60, r.height - 60};
                bool any = false;
                for (size_t w = 0; w < m.walls.size() && !any; w++) {
                    const IRect& q = m.walls[w];
                    any = (m.wallMat[w] == WallMat::Desk || m.wallMat[w] == WallMat::Rack || m.wallMat[w] == WallMat::Crate
                           || m.wallMat[w] == WallMat::Cardboard || m.wallMat[w] == WallMat::Cooler)
                            && in.contains(q.x + q.width / 2.0, q.y + q.height / 2.0);
                }
                furnished += any;
                if (!any && std::getenv("FURN_REPORT")) std::printf("empty: layout %d seed %d %s %dx%d at %d,%d\n", layout, static_cast<int>(seed), buildingKindName(k), r.width, r.height, r.x, r.y);
            }
        }
    }
    std::printf("    %d of %d refitted ground floors furnished\n", furnished, refitted);
    CHECK(refitted > 50);
    CHECK_MSG(furnished >= refitted * 95 / 100, "only %d of %d refitted floors have furniture", furnished, refitted);
}

// Issue 195: office desks stand against a wall or in a back-to-back pair, each with its chair; offices get filing
// cabinets, bins, plants or printers and a whiteboard or a clock; dressing never overlaps a wall, door or stair; and
// the same seed dresses the same rooms.
// ---- #183: an outside wall is facade on its street face and painted plaster on its room face
TEST(outside_walls_are_plastered_on_the_room_side) {
    for (const auto& [layout, seed] : {std::pair{3, 2}, std::pair{1, 4}}) {
        GameTest t(layout, seed, false);
        int skinned = 0, halls = 0;
        for (size_t i = 0; i < t.walls().size(); ++i) {
            const WallMat wm = t.wallMatOf(i);
            if ((wm != WallMat::Brick && wm != WallMat::Concrete) || t.wallH(i) < 0.99f || (t.wallTintOf(i) & kTintStep)) continue;
            const int face = t.outdoorFace(i);
            if (face == 0) continue;
            const IRect r = t.walls()[i];
            const bool alongX = r.width >= r.height;
            const float c0 = float(alongX ? r.y : r.x), c1 = c0 + float(alongX ? r.height : r.width);
            const float inner = face > 0 ? c0 : c1, outer = face > 0 ? c1 : c0, in = face > 0 ? -1.f : 1.f;
            const float mid = float(alongX ? r.x + r.width / 2.0 : r.y + r.height / 2.0);
            const bool hall = t.zoneAt(alongX ? mid : inner + in * 24, alongX ? inner + in * 24 : mid) == ZoneType::Warehouse;
            const w3d::Mat facade = wm == WallMat::Brick ? w3d::kBrick : w3d::kConcrete;
            const w3d::MeshData m = t.wallMesh(i);
            bool skin = false, street = false, plasterOutside = false;
            for (const w3d::Vert& v : m.v) {
                const float n = alongX ? v.ny : v.nx, at = alongX ? v.y : v.x;
                if (n * in > 0.9f && std::fabs(at - (inner + in * 0.3f)) < 0.01f) {
                    skin = skin || v.mat == (hall ? facade : w3d::kPlaster);
                }
                if (n * in < -0.9f && std::fabs(at - outer) < 0.01f) {
                    street = street || v.mat == facade;
                    plasterOutside = plasterOutside || v.mat == w3d::kPlaster;
                }
            }
            CHECK_MSG(skin, "layout %d wall %zu: no %s skin on its room face", layout, i, hall ? "hall" : "plaster");
            CHECK_MSG(street && !plasterOutside, "layout %d wall %zu: street face not facade", layout, i);
            ++skinned;
            halls += hall;
        }
        CHECK_MSG(skinned > 10, "layout %d: %d outside walls", layout, skinned);
        if (layout == 1) CHECK_MSG(halls > 0, "warehouse: %d hall walls", halls);
    }
}

TEST(office_rooms_are_furnished_and_dressed) {
    int desks = 0, withChair = 0, atWall = 0, cabinets = 0;
    int kinds[6] = {0, 0, 0, 0, 0, 0};
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 4; seed++) {
            Rng rng(seed * 31 + layout);
            const MapLayout g = MapGenerator::generate(rng, layout);
            std::vector<const MapLayout*> levels{&g};
            for (const auto& f : g.floors) {
                levels.push_back(f.get());
            }
            for (const MapLayout* lp : levels) {
                const MapLayout& m = *lp;
                for (const Decor& d : m.decor) {
                    kinds[static_cast<int>(d.kind)]++;
                    for (size_t w = 0; w < m.walls.size(); w++) {
                        CHECK_MSG(!(m.wallHeight[w] > 0 && m.walls[w].intersects(d.r)),
                                  "layout %d seed %d: dressing at %d,%d inside a wall", layout, static_cast<int>(seed),
                                  d.r.x, d.r.y);
                    }
                    for (const Door& door : m.doors) {
                        CHECK(!door.rect().intersects(d.r));
                    }
                }
                for (size_t i = 0; i < m.walls.size(); i++) {
                    if (m.wallMat[i] != WallMat::Desk) {
                        continue;
                    }
                    const IRect& q = m.walls[i];
                    if (m.wallTint[i] & kTintCabinet) {
                        cabinets++;
                        continue;
                    }
                    const bool office = (q.width == 130 && q.height == 60) || (q.width == 60 && q.height == 130);
                    if (!office) {
                        continue;
                    }
                    desks++;
                    const double cx = q.x + q.width / 2.0, cy = q.y + q.height / 2.0;
                    bool chair = false;
                    for (const Decor& d : m.decor) {
                        chair = chair || (d.kind == DecorKind::Chair
                                          && std::hypot(d.r.x + d.r.width / 2.0 - cx, d.r.y + d.r.height / 2.0 - cy) < 85);
                    }
                    withChair += chair;
                    // Against a wall: a full-height wall within 6 units of a long side, or another desk back to back.
                    const bool horiz = q.width > q.height;
                    const IRect sideA = horiz ? IRect{q.x, q.y - 6, q.width, 6} : IRect{q.x - 6, q.y, 6, q.height};
                    const IRect sideB = horiz ? IRect{q.x, q.y + q.height, q.width, 6} : IRect{q.x + q.width, q.y, 6, q.height};
                    bool backed = false;
                    for (size_t w = 0; w < m.walls.size() && !backed; w++) {
                        if (w != i && (m.wallHeight[w] > 0.99f || m.wallMat[w] == WallMat::Desk)
                            && (m.walls[w].intersects(sideA) || m.walls[w].intersects(sideB))) {
                            backed = true;
                        }
                    }
                    atWall += backed;
                }
            }
        }
    }
    std::printf("    %d office desks: %d with a chair, %d against a wall or a desk; %d cabinets; chairs %d bins %d "
                "plants %d printers %d boards %d clocks %d\n",
                desks, withChair, atWall, cabinets, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5]);
    CHECK(desks > 40);
    CHECK_MSG(withChair >= desks * 95 / 100, "only %d of %d desks have a chair", withChair, desks);
    CHECK_MSG(atWall >= desks * 80 / 100, "only %d of %d desks stand against a wall or a desk", atWall, desks);
    CHECK(cabinets > 10);
    for (int k = 1; k < 6; k++) {
        CHECK_MSG(kinds[k] > 5, "dressing kind %d placed %d times", k, kinds[k]);
    }
    // The same seed, the same dressing.
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        Rng r0(77 + layout), r1(77 + layout);
        const MapLayout a = MapGenerator::generate(r0, layout), b = MapGenerator::generate(r1, layout);
        CHECK(a.decor.size() == b.decor.size());
        for (size_t k = 0; k < a.decor.size() && k < b.decor.size(); k++) {
            CHECK(a.decor[k].r.x == b.decor[k].r.x && a.decor[k].r.y == b.decor[k].r.y && a.decor[k].kind == b.decor[k].kind
                  && a.decor[k].facing == b.decor[k].facing);
        }
    }
}

// A building's use only changes its own ground floor: with uses or without, every wall, door (and whether it is
// locked), opening, staircase, upper floor, painted cell and the spawn outside those ground floors are the same.
TEST(building_uses_change_nothing_but_their_own_ground_floor) {
    int refitted = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 4; seed++) {
            MapGenerator::refitUses = false;
            Rng r0(seed * 31 + layout);
            const MapLayout a = MapGenerator::generate(r0, layout);
            MapGenerator::refitUses = true;
            Rng r1(seed * 31 + layout);
            const MapLayout b = MapGenerator::generate(r1, layout);
            CHECK_MSG(r0.nextInt(1 << 30) == r1.nextInt(1 << 30), "layout %d seed %d: the random stream after the map differs",
                      layout, static_cast<int>(seed));   // (the game goes on drawing from it: spawns, patrols)
            CHECK(a.buildings.size() == b.buildings.size());
            std::vector<IRect> ins;
            for (size_t i = 0; i < b.buildings.size(); i++) {
                if (b.buildingKind[i] != static_cast<uint8_t>(BuildingKind::Office)) {
                    const IRect& r = b.buildings[i];
                    ins.push_back({r.x + 30, r.y + 30, r.width - 60, r.height - 60});
                }
            }
            refitted += static_cast<int>(ins.size());
            auto inside = [&](const IRect& q) {
                for (const IRect& in : ins) {
                    if (q.x >= in.x && q.y >= in.y && q.x + q.width <= in.x + in.width && q.y + q.height <= in.y + in.height) {
                        return true;
                    }
                }
                return false;
            };
            auto same = [](const IRect& p, const IRect& q) {
                return p.x == q.x && p.y == q.y && p.width == q.width && p.height == q.height;
            };
            auto wallsOut = [&](const MapLayout& m) {
                std::vector<size_t> v;
                for (size_t w = 0; w < m.walls.size(); w++) {
                    if (!inside(m.walls[w])) {
                        v.push_back(w);
                    }
                }
                return v;
            };
            const std::vector<size_t> wa = wallsOut(a), wb = wallsOut(b);
            bool wallsSame = wa.size() == wb.size();
            for (size_t k = 0; wallsSame && k < wa.size(); k++) {
                wallsSame = same(a.walls[wa[k]], b.walls[wb[k]]) && a.wallMat[wa[k]] == b.wallMat[wb[k]]
                        && a.wallTint[wa[k]] == b.wallTint[wb[k]] && a.wallHeight[wa[k]] == b.wallHeight[wb[k]];
            }
            CHECK_MSG(wallsSame, "layout %d seed %d: walls outside the refitted floors differ (%zu vs %zu)", layout,
                      static_cast<int>(seed), wa.size(), wb.size());
            std::vector<const Door*> da, db;
            for (const Door& d : a.doors) {
                if (!inside(d.rect())) da.push_back(&d);
            }
            for (const Door& d : b.doors) {
                if (!inside(d.rect())) db.push_back(&d);
            }
            bool doorsSame = da.size() == db.size();
            for (size_t k = 0; doorsSame && k < da.size(); k++) {
                doorsSame = same(da[k]->rect(), db[k]->rect()) && da[k]->locked == db[k]->locked;
            }
            CHECK_MSG(doorsSame, "layout %d seed %d: doors outside the refitted floors differ", layout, static_cast<int>(seed));
            // Openings, chokepoints, stage gates, zones and roads outside the refitted floors.
            auto archesOut = [&](const MapLayout& m) {
                std::vector<IRect> v;
                for (const IRect& q : m.arches) {
                    if (!inside(q)) v.push_back(q);
                }
                return v;
            };
            const std::vector<IRect> aa = archesOut(a), ab = archesOut(b);
            bool archesSame = aa.size() == ab.size();
            for (size_t k = 0; archesSame && k < aa.size(); k++) {
                archesSame = same(aa[k], ab[k]);
            }
            CHECK_MSG(archesSame, "layout %d seed %d: openings outside the refitted floors differ", layout, static_cast<int>(seed));
            auto chokesOut = [&](const MapLayout& m) {
                std::vector<Vec2> v;
                for (const Vec2& c : m.chokepoints) {
                    if (!inside({static_cast<int>(c.x), static_cast<int>(c.y), 1, 1})) v.push_back(c);
                }
                return v;
            };
            const std::vector<Vec2> ca = chokesOut(a), cb = chokesOut(b);
            bool chokesSame = ca.size() == cb.size();
            for (size_t k = 0; chokesSame && k < ca.size(); k++) {
                chokesSame = ca[k].x == cb[k].x && ca[k].y == cb[k].y;
            }
            CHECK(chokesSame);
            CHECK(a.stages.size() == b.stages.size());
            for (size_t k = 0; k < std::min(a.stages.size(), b.stages.size()); k++) {
                const int ga = a.stages[k].gate, gb = b.stages[k].gate;
                CHECK((ga < 0) == (gb < 0));
                if (ga >= 0 && gb >= 0) {
                    CHECK_MSG(same(a.doors[ga].rect(), b.doors[gb].rect()), "layout %d seed %d: stage %zu gate moved", layout,
                              static_cast<int>(seed), k);
                }
            }
            CHECK(a.zones.size() == b.zones.size() && a.roads.size() == b.roads.size());
            CHECK(a.extraction.x == b.extraction.x && a.extraction.y == b.extraction.y);
            // A refitted floor's partitions are plain inner walls: no window row, no outside colour.
            for (size_t w = 0; w < b.walls.size(); w++) {
                if (inside(b.walls[w]) && !(b.wallTint[w] & (kTintStep | kTintVoid))) {
                    CHECK_MSG((b.wallTint[w] & (kTintWindows | kTintLook)) == 0 || b.wallMat[w] == WallMat::Barrel
                                      || b.wallMat[w] == WallMat::Car || b.wallMat[w] == WallMat::Dumpster
                                      || (b.wallMat[w] == WallMat::Desk && b.wallHeight[w] < 0.99f &&
                                          b.wallTint[w] == kTintDeskPositive),
                              "layout %d seed %d: an inner wall at %d, %d has tint %d", layout, static_cast<int>(seed),
                              b.walls[w].x, b.walls[w].y, b.wallTint[w]);
                }
            }
            CHECK(a.stairs.size() == b.stairs.size());
            for (size_t k = 0; k < std::min(a.stairs.size(), b.stairs.size()); k++) {
                CHECK(same(a.stairs[k].rect, b.stairs[k].rect));
            }
            CHECK(a.floors.size() == b.floors.size());
            for (size_t f = 0; f < std::min(a.floors.size(), b.floors.size()); f++) {
                const MapLayout& fa = *a.floors[f];
                const MapLayout& fb = *b.floors[f];
                bool fs = fa.walls.size() == fb.walls.size() && fa.doors.size() == fb.doors.size();
                for (size_t w = 0; fs && w < fa.walls.size(); w++) {
                    fs = same(fa.walls[w], fb.walls[w]) && fa.wallMat[w] == fb.wallMat[w] && fa.wallTint[w] == fb.wallTint[w];
                }
                for (size_t d = 0; fs && d < fa.doors.size(); d++) {
                    fs = same(fa.doors[d].rect(), fb.doors[d].rect()) && fa.doors[d].locked == fb.doors[d].locked;
                }
                CHECK_MSG(fs, "layout %d seed %d: floor %zu differs", layout, static_cast<int>(seed), f);
            }
            CHECK(a.spawn.x == b.spawn.x && a.spawn.y == b.spawn.y);
            int paintDiff = 0;
            const int pw = a.width / PAINT_CELL;
            for (size_t c = 0; c < a.paint.size() && c < b.paint.size(); c++) {
                const int cx = static_cast<int>(c) % pw, cy = static_cast<int>(c) / pw;
                if (a.paint[c] != b.paint[c] && !inside({cx * PAINT_CELL, cy * PAINT_CELL, PAINT_CELL, PAINT_CELL})) {
                    paintDiff++;
                }
            }
            CHECK_MSG(paintDiff == 0, "layout %d seed %d: %d painted cells outside the refitted floors differ", layout,
                      static_cast<int>(seed), paintDiff);
        }
    }
    MapGenerator::refitUses = true;
    std::printf("    %d ground floors refitted\n", refitted);
    CHECK(refitted > 30);
}

TEST(from_the_street_a_round_goes_in_at_an_upper_window_and_hits_whoever_is_behind_it) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    const int upper = t->level();
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 300, true));   // (one facing the street, not a neighbour's wall)
    if (key < 0) {
        return;
    }
    t->enemies().clear();
    Stair down{};
    for (const Stair& s : t->stairs()) {
        if (!s.up) {
            down = s;
        }
    }
    t->climb(down);
    t->enemies().clear();
    for (size_t li = 1; li < t->levelCount(); li++) {
        t->enemiesOn(static_cast<int>(li)).clear();
    }
    const double ix = glass.x - (outside.x - glass.x) / 300 * 30, iy = glass.y - (outside.y - glass.y) / 300 * 30;
    Enemy& e = t->addEnemyOn(upper, ix, iy, 0);
    e.health = 1e6;
    e.aw.state = AwareState::Unaware;
    t->placePlayer(outside.x, outside.y, std::atan2(glass.y - outside.y, glass.x - outside.x));
    t->run(0.6, {}, [&]() { t->player().health = 100; });   // (off the flight: the eye settles back to standing)
    CHECK(t->eyeFrac() < 0.6);   // (standing in the street, not up on something)
    const double d = 300;
    t->player().pitch = std::atan2((1.0 + 0.55 - t->eyeFrac()) * cfg::WALL_WORLD_HEIGHT, d);
    t->setGrace(0);
    const double h0 = t->enemiesOn(upper)[0].health;
    for (int i = 0; i < 6; i++) {
        t->shoot();
        t->run(0.3, {}, [&]() { t->player().health = 100; });
    }
    CHECK(t->paneIsBroken(upper, key));
    CHECK_MSG(t->enemiesOn(upper)[0].health < h0, "not hit behind the window");
}

TEST(a_grenade_goes_out_of_an_upper_window_and_off_in_the_street_and_one_comes_in) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    const int upper = t->level();
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 200));
    if (key < 0) {
        return;
    }
    t->enemies().clear();
    t->groundEnemies().clear();
    // A soldier in the street under the window; a grenade lobbed out of it at window height.
    Rng rng(4);
    const double ux0 = (outside.x - glass.x) / 200, uy0 = (outside.y - glass.y) / 200;
    Enemy below(glass.x + ux0 * 280, glass.y + uy0 * 280, rng);   // about where it comes down
    below.health = 60;
    below.stun = 30;   // (held there: a soldier who sees it coming runs)
    t->groundEnemies().push_back(below);
    const double ux = (outside.x - glass.x) / 200, uy = (outside.y - glass.y) / 200;
    const Vec2 inside{glass.x - ux * 60, glass.y - uy * 60};
    t->placePlayer(inside.x - ux * 100, inside.y - uy * 100, std::atan2(uy, ux));
    Grenade g(inside.x, inside.y, ux * 260, uy * 260, 2.0);
    g.h = 0.55;
    g.vh = 0.3;
    t->grenades().push_back(g);
    t->run(2.6, {}, [&]() { t->player().health = 100; });
    CHECK(t->paneIsBroken(upper, key));                      // out through the glass
    CHECK(t->grenades().empty());
    CHECK_MSG(!t->groundEnemies().empty() && t->groundEnemies()[0].dead, "the man below was not caught");
    // Back down in the street: one thrown up in at a window goes off up there.
    Stair down{};
    for (const Stair& s : t->stairs()) {
        if (!s.up) {
            down = s;
        }
    }
    t->climb(down);
    t->enemies().clear();
    t->enemiesOn(upper).clear();
    Vec2 g2, o2;
    int key2 = -1;
    // (another window: the first one is broken)
    Enemy inner(glass.x - ux * 300, glass.y - uy * 300, rng);   // about where it comes to rest inside
    inner.health = 60;
    inner.stun = 30;
    t->enemiesOn(upper).push_back(inner);
    t->placePlayer(outside.x, outside.y, 0);
    t->run(0.6, {}, [&]() { t->player().health = 100; });
    Grenade up2(outside.x, outside.y, -ux * 420, -uy * 420, 2.5);
    up2.h = 1.5;
    up2.vh = 0.9;
    t->grenades().push_back(up2);
    t->run(3.0, {}, [&]() { t->player().health = 100; });
    (void)g2; (void)o2; (void)key2;
    CHECK(t->grenades().empty());
    CHECK_MSG(!t->enemiesOn(upper).empty() && t->enemiesOn(upper)[0].dead, "the man upstairs was not caught");
}

TEST(a_blast_throws_men_out_of_an_upper_window_dead_or_alive) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 200));
    if (key < 0) {
        return;
    }
    const double ux = (outside.x - glass.x) / 200, uy = (outside.y - glass.y) / 200;
    for (int pass = 0; pass < 2; pass++) {
        t->enemies().clear();
        t->groundEnemies().clear();
        Rng rng(6);
        Enemy e(glass.x - ux * 45, glass.y - uy * 45, rng);
        e.health = pass == 0 ? 1000 : 5;   // a tough one lives through it, the other does not
        e.stun = 30;
        e.stage = -1;
        t->enemies().push_back(e);
        t->placePlayer(glass.x - ux * 600, glass.y - uy * 600, 0);
        t->explodeAt(glass.x - ux * 120, glass.y - uy * 120);
        CHECK(t->enemies().empty());                       // gone out of the window
        CHECK(t->groundEnemies().size() == 1);
        if (t->groundEnemies().empty()) {
            continue;
        }
        const Enemy& o = t->groundEnemies()[0];
        CHECK(std::hypot(o.x - glass.x, o.y - glass.y) > 30 && (o.x - glass.x) * ux + (o.y - glass.y) * uy > 0);
        CHECK((pass == 1) == o.dead);
        if (pass == 0) {
            CHECK(o.health < 1000 - 35 + 1e-6 && o.stun >= 2.0);   // hurt by the blast and the fall
        }
    }
}

TEST(you_can_jump_out_of_a_broken_upper_window_and_the_fall_hurts) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    Vec2 glass, outside;
    int key = -1;
    CHECK(t->outerWindow(glass, outside, key, 200));
    if (key < 0) {
        return;
    }
    t->enemies().clear();
    t->groundEnemies().clear();
    const double ux = (outside.x - glass.x) / 200, uy = (outside.y - glass.y) / 200;
    // An intact pane: a jump at it is stopped.
    t->placePlayer(glass.x - ux * 60, glass.y - uy * 60, std::atan2(uy, ux));
    t->run(0.6);
    InputState go;
    go.forward = true;
    t->run(0.1, go);
    t->jumpKey();
    t->run(0.7, go);
    CHECK(t->level() != 0);
    // Broken: through it and down into the street, hurt by the fall.
    t->breakPaneHere(key);
    t->placePlayer(glass.x - ux * 60, glass.y - uy * 60, std::atan2(uy, ux));
    t->run(0.6);
    const double hp = t->player().health;
    t->run(0.1, go);
    t->jumpKey();
    t->run(0.7, go);
    t->run(1.5);
    CHECK(t->level() == 0);
    CHECK((t->player().x - glass.x) * ux + (t->player().y - glass.y) * uy > 20);   // outside, under the window
    CHECK(t->player().health < hp && t->player().health > 0);
}

TEST(restarting_mid_window_fall_leaves_the_next_jump_harmless) {
    GameTest t;
    t.player().fallHurts = true;   // out of a window and still falling when RESTART is pressed
    t.player().jumpH = 1.38;
    t.game.restartMap();
    CHECK(!t.player().fallHurts);
    t.setMap({});
    t.enemies().clear();
    t.placePlayer(1000, 1800, 0);
    t.run(0.3);
    t.jumpKey();
    t.run(1.0);
    CHECK(t.player().health == 100);
}

// A section cleared while you are upstairs opens its ground-floor gate: back down, it is unsealed and unlocked, and
// the door cache matches the door (#513).
TEST(a_gate_unsealed_from_an_upper_floor_is_open_on_the_way_back_down) {
    std::unique_ptr<GameTest> t;
    Stair up{};
    for (int layout = 4; layout < 9 && !t; ++layout) {
        for (uint64_t seed = 1; seed <= 6 && !t; ++seed) {
            auto g = std::make_unique<GameTest>(layout, seed, false);
            if (g->stageCount() < 2 || g->gateRect(0).width <= 0) continue;
            for (const Stair& s : g->stairs()) {
                if (s.up && g->stageOf(s.rect.x + s.rect.width / 2.0, s.rect.y + s.rect.height / 2.0) == 0) {
                    up = s;
                    t = std::move(g);
                    break;
                }
            }
        }
    }
    CHECK(t != nullptr);
    if (!t) return;
    t->enemies().clear();
    CHECK(t->gateSealed(0));
    t->climb(up);
    CHECK(t->floorNow() != 0);
    t->completeStageNow(0);
    Stair down{};
    bool found = false;
    for (const Stair& s : t->stairs()) {
        if (!s.up) { down = s; found = true; break; }
    }
    CHECK(found);
    if (!found) return;
    t->enemies().clear();
    t->climb(down);
    CHECK(t->floorNow() == 0);
    CHECK(!t->gateSealed(0) && !t->gateLocked(0));
    CHECK(t->gateBoxSolid(0) == t->gateClosed(0));
}

TEST(a_grenade_on_a_far_floor_still_goes_off) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const int li = up.toLevel;
    const IRect f = t->levelFootprintOf(li);
    t->placePlayer(f.x - 2500.0 > 100 ? f.x - 2500.0 : f.x + f.width + 2500.0, f.y + f.height / 2.0, 0);   // well over 40 m off
    Grenade g(f.x + f.width / 2.0, f.y + f.height / 2.0, 0, 0, 0.6);
    g.h = 0.04;
    g.vh = 0;
    t->grenadesOn(li).push_back(g);
    t->run(2.0, {}, [&]() { t->player().health = 100; });
    CHECK(t->grenadesOn(li).empty());
}

TEST(a_wall_between_floors_still_hides_you) {
    GameTest* tp = nullptr;
    Stair up{};
    CHECK(findUpperWithWindows(tp, up, [](GameTest& u) {
        // (A full-height partition between the middle of the building and the soldier 900 units off its west side.)
        const IRect f = u.footprint();
        const double y = f.y + f.height / 2.0;
        for (size_t w = 0; w < u.walls().size(); w++) {
            const IRect& r = u.walls()[w];
            const bool inner = r.x > f.x + 40 && r.x + r.width < f.x + f.width - 40 && r.y > f.y + 40
                    && r.y + r.height < f.y + f.height - 40;
            if (inner && u.wallHeights()[w] > 0.99f && !(u.wallTints()[w] & (kTintStep | kTintVoid))
                && r.y <= y && r.y + r.height > y && r.x + r.width <= f.x + f.width / 2.0) {
                return true;
            }
        }
        return false;
    }));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->climb(up);
    const IRect f = t->footprint();
    // In the middle of the building, a soldier outside: walls all round, no window between.
    t->placePlayer(f.x + f.width / 2.0, f.y + f.height / 2.0, 0);
    t->enemies().clear();
    t->groundEnemies().clear();
    Rng rng(9);
    Enemy e(f.x - 900.0, f.y + f.height / 2.0, rng);
    e.facing = 0;
    e.aw.alarm();
    t->groundEnemies().push_back(e);
    t->setGrace(0);
    double low = 100;
    t->run(4.0, {}, [&]() { low = std::min(low, t->player().health); });
    (void)low;
    CHECK(!t->groundEnemies().empty() && !t->groundEnemies()[0].canSee);
}

TEST(a_soldier_on_the_stairs_can_be_shot) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->enemies().clear();
    const Stair st = t->stairs()[0];
    Rng rng(5);
    Transit tr{Enemy(0, 0, rng), t->level(), 30, {0, 0}, {0, 0}, false};
    tr.arrive = t->stairExitHere(st);
    // Find the moment he is a third of the way down the flight toward this floor.
    Enemy w = tr.enemy;
    double rise = 0;
    double when = -1;
    for (double left = 10; left >= 0; left -= 0.05) {
        tr.t = left;
        if (t->transitOnFlight(tr, w, rise) && std::fabs(rise) < 0.67) {
            when = left;
            break;
        }
    }
    CHECK(when > 0);
    if (when < 0) {
        return;
    }
    tr.enemy.health = 1e6;
    t->transits().push_back(tr);
    t->transits().back().t = when;
    t->transitOnFlight(t->transits().back(), w, rise);
    // Stand back from the foot of the flight, aim at his chest, fire.
    const Vec2 foot = tr.arrive;
    const double ang = std::atan2(w.y - foot.y, w.x - foot.x);
    t->placePlayer(foot.x - std::cos(ang) * 120, foot.y - std::sin(ang) * 120, ang);
    const double d = std::hypot(w.x - t->player().x, w.y - t->player().y);
    t->player().pitch = std::atan2((rise + 0.5 - t->eyeFrac()) * cfg::WALL_WORLD_HEIGHT, d);
    t->shoot();
    t->run(0.1, {}, [&]() { if (!t->transits().empty()) t->transits().back().t = when; });   // (held on the treads)
    CHECK_MSG(!t->transits().empty() && t->transits().back().enemy.health < 1e6, "not hit on the stairs");
}

TEST(a_soldier_coming_down_or_up_the_stairs_is_seen_walking_the_flight) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            // Upstairs: he comes up the well from below.
            const Stair up = t->stairs()[0];
            t->climb(up);
            CHECK(t->level() != 0);
        }
        CHECK(!t->stairs().empty());
        const Stair st = t->stairs()[0];
        Rng rng(5);
        Transit tr{Enemy(0, 0, rng), t->level(), 30, {0, 0}, {0, 0}, false};
        tr.arrive = t->stairExitHere(st);
        tr.t = 30;
        Enemy w = tr.enemy;
        double rise = 0;
        CHECK(!t->transitOnFlight(tr, w, rise));   // still far away on the other floor
        // Walk the last seconds: he moves steadily along the flight, his feet going from a storey away to this floor.
        double lastRise = 0, lastX = 0, lastY = 0;
        int seen = 0;
        bool smooth = true, monotonic = true;
        for (double left = 10; left >= 0; left -= 0.05) {
            tr.t = left;
            if (!t->transitOnFlight(tr, w, rise)) {
                continue;
            }
            if (seen > 0) {
                smooth = smooth && std::hypot(w.x - lastX, w.y - lastY) < 20;
                monotonic = monotonic && std::fabs(rise) <= std::fabs(lastRise) + 1e-9;
            } else {
                CHECK_MSG(std::fabs(rise) > 0.9, "first seen %.2f storeys away", rise);
                CHECK((rise > 0) == st.up);   // down the treads from above, or up the well from below
            }
            lastRise = rise;
            lastX = w.x;
            lastY = w.y;
            seen++;
        }
        CHECK(seen > 20);
        CHECK(smooth && monotonic);
        CHECK(std::fabs(lastRise) < 1e-6);
        CHECK_MSG(std::hypot(lastX - tr.arrive.x, lastY - tr.arrive.y) < 40, "ends %.0f from where he steps off",
                  std::hypot(lastX - tr.arrive.x, lastY - tr.arrive.y));
        // Bound for another floor: not on this one's flight.
        tr.toLevel = t->level() == 0 ? 1 : 0;
        tr.t = 0.5;
        CHECK(!t->transitOnFlight(tr, w, rise));
    }
}

TEST(staircases_are_built_as_steps_you_can_walk_through) {
    int flights = 0, flightsUp = 0, withTreads = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 17 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<const MapLayout*> levels{&m};
            for (const auto& f : m.floors) {
                levels.push_back(f.get());
            }
            for (const MapLayout* L : levels) {
                for (const Stair& st : L->stairs) {
                    flights++;
                    int treads = 0;
                    float lowest = 9, highest = 0;
                    for (size_t w = 0; w < L->walls.size(); w++) {
                        if (!L->walls[w].intersects(st.rect)) {
                            continue;
                        }
                        CHECK_MSG(L->wallTint[w] & kTintStep, "a solid wall stands on a staircase");
                        CHECK(L->wallHeight[w] <= static_cast<float>(kStairClimb) + 0.07f);
                        treads++;
                        lowest = std::min(lowest, L->wallHeight[w]);
                        highest = std::max(highest, L->wallHeight[w]);
                    }
                    if (!st.up) {
                        CHECK(treads == 0);   // the stairwell is open: its rails stand round it, not on it
                        continue;
                    }
                    flightsUp++;
                    if (treads == 0) {
                        continue;   // a patch too small to build steps on
                    }
                    withTreads++;
                    if (st.up) {
                        // A flight climbs: low tread at the bottom, nearly a full climb at the top.
                        CHECK(treads >= 8);
                        CHECK(lowest < static_cast<float>(kStairClimb) * 0.5f);
                        CHECK(highest >= static_cast<float>(kStairClimb) - 0.01f);
                    }
                }
            }
        }
    }
    std::printf("    %d flights, %d with built steps\n", flights, withTreads);
    CHECK(withTreads > flightsUp / 2 && flightsUp > 0);
}

// Nothing stands where you step onto a flight or off it: the landing at its foot (on the floor it goes up from) and
// at its head (on the floor it arrives at) is clear on every map, and so is the spot you are put down at.
TEST(stair_landings_are_never_blocked) {
    int checked = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<const MapLayout*> levels{&m};
            for (const auto& f : m.floors) {
                levels.push_back(f.get());
            }
            for (const MapLayout* L : levels) {
                for (const Stair& st : L->stairs) {
                    const IRect& r = st.rect;
                    const bool alongX = r.width > r.height;
                    // The end you walk on from on this floor: the foot of a flight going up, the head of a well.
                    IRect landing = alongX ? IRect{st.up ? r.x - 90 : r.x + r.width, r.y, 90, r.height}
                                           : IRect{r.x, st.up ? r.y - 90 : r.y + r.height, r.width, 90};
                    for (size_t w = 0; w < L->walls.size(); w++) {
                        CHECK_MSG(!L->walls[w].intersects(landing) || (L->wallTint[w] & kTintStep),
                                  "layout %d seed %d level %d: something stands on a stair landing", layout,
                                  static_cast<int>(seed), L->level);
                    }
                    for (const Door& d : L->doors) {
                        CHECK(!d.rect().intersects(landing));
                    }
                    checked++;
                }
            }
        }
    }
    CHECK(checked > 20);
}

// Each building is its own: a look (one colour of its wall material for the whole shell) and a use. Every piece
// of a building's outer wall carries that building's look, a floor above takes it too, the building generated
// next never repeats both, and a map with several buildings shows several looks and several uses. A wing of an L,
// T or U (MapLayout::buildingWing) is part of the building before it, so it wears that building's look and use.
TEST(every_building_has_its_own_look_and_use) {
    int maps = 0, buildings = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            CHECK(m.buildingLook.size() == m.buildings.size() && m.buildingKind.size() == m.buildings.size()
                  && m.buildingWing.size() == m.buildings.size());
            std::set<int> looks, kinds;
            size_t whole = 0;   // the building the current one is a wing of (itself, when it is not a wing)
            for (size_t b = 0; b < m.buildings.size(); b++) {
                CHECK(b > 0 || !m.buildingWing[b]);
                buildings++;
                const int look = m.buildingLook[b];
                CHECK_MSG(look >= 1 && look <= 7, "layout %d seed %d: building %zu has no look", layout,
                          static_cast<int>(seed), b);
                CHECK(m.buildingKind[b] < static_cast<uint8_t>(BuildingKind::Count));
                looks.insert(look);
                kinds.insert(m.buildingKind[b]);
                if (b > 0 && m.buildingWing[b]) {
                    CHECK_MSG(look == m.buildingLook[whole] && m.buildingKind[b] == m.buildingKind[whole],
                              "layout %d seed %d: wing %zu does not match its building %zu", layout,
                              static_cast<int>(seed), b, whole);
                } else if (b > 0) {
                    CHECK_MSG(look != m.buildingLook[whole], "layout %d seed %d: buildings %zu and %zu look the same",
                              layout, static_cast<int>(seed), whole, b);
                    whole = b;
                }
                // The window walls of its shell all carry its look.
                const IRect& r = m.buildings[b];
                for (size_t w = 0; w < m.walls.size(); w++) {
                    const IRect& wr = m.walls[w];
                    const bool inShell = wr.x >= r.x && wr.y >= r.y && wr.x + wr.width <= r.x + r.width
                            && wr.y + wr.height <= r.y + r.height;
                    if (inShell && (m.wallTint[w] & kTintWindows) && m.wallHeight[w] > 0.99f) {
                        CHECK_MSG((m.wallTint[w] & kTintLook) == look, "layout %d seed %d: a wall of building %zu has look %d, not %d",
                                  layout, static_cast<int>(seed), b, m.wallTint[w] & kTintLook, look);
                    }
                }
            }
            if (m.buildings.size() >= 4) {
                maps++;
                CHECK_MSG(looks.size() >= 3, "layout %d seed %d: only %zu looks among %zu buildings", layout,
                          static_cast<int>(seed), looks.size(), m.buildings.size());
                CHECK_MSG(kinds.size() >= 2, "layout %d seed %d: only %zu uses among %zu buildings", layout,
                          static_cast<int>(seed), kinds.size(), m.buildings.size());
            }
            // A floor above or below wears its building's look on its window walls.
            for (const auto& f : m.floors) {
                int want = 0;
                for (size_t b = 0; b < m.buildings.size(); b++) {
                    if (m.buildings[b].x == f->footprint.x && m.buildings[b].y == f->footprint.y) {
                        want = m.buildingLook[b];
                    }
                }
                for (size_t w = 0; w < f->walls.size() && want; w++) {
                    if (f->wallTint[w] & kTintWindows) {
                        CHECK((f->wallTint[w] & kTintLook) == want);
                    }
                }
            }
        }
    }
    if (const char* ks = std::getenv("KIND_SEED")) {   // KIND_SEED=seed,layout: every building's rectangle and use, as --seed/--layout make it
        int seed = 0, layout = 0;
        std::sscanf(ks, "%d,%d", &seed, &layout);
        Rng rng;
        rng.seed(static_cast<uint64_t>(seed));
        MapLayout m = MapGenerator::generate(rng, layout);
        for (size_t i = 0; i < m.buildings.size(); i++) {
            const IRect& r = m.buildings[i];
            std::printf("  %d,%d %dx%d %s look %d\n", r.x, r.y, r.width, r.height,
                        buildingKindName(static_cast<BuildingKind>(m.buildingKind[i])), m.buildingLook[i]);
        }
    }
    if (std::getenv("KIND_REPORT")) {
        for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
            Rng rng(3 * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            int carpet = 0;
            for (uint8_t p : m.paint) {
                carpet += p == kPaintCarpetBlue || p == kPaintCarpetSand;
            }
            std::printf("layout %d: %zu buildings, carpet cells %d, kinds:", layout, m.buildings.size(), carpet);
            for (uint8_t k : m.buildingKind) {
                std::printf(" %s", buildingKindName(static_cast<BuildingKind>(k)));
            }
            std::printf("\n");
        }
    }
    std::printf("    %d buildings on %d maps with four or more\n", buildings, maps);
    CHECK(buildings > 100 && maps > 10);
}

// Every building's outer wall is whole, on the ground and on every floor above or below: walking its outline,
// each step is on a wall (a window is a wall), a door or a doorless opening. Never a bare gap.
TEST(building_shells_have_no_missing_walls) {
    int shells = 0, holed = 0;
    const int seeds = std::getenv("STAIR_SEEDS") ? std::atoi(std::getenv("STAIR_SEEDS")) : 12;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= static_cast<uint64_t>(seeds); seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<std::pair<const MapLayout*, IRect>> todo;
            for (const IRect& b : m.buildings) {
                todo.push_back({&m, b});
            }
            for (const auto& f : m.floors) {
                todo.push_back({f.get(), f->footprint});
            }
            for (const auto& entry : todo) {
                const MapLayout* const L = entry.first;
                const IRect& b = entry.second;
                shells++;
                int gaps = 0, firstX = 0, firstY = 0;
                auto covered = [&](int x, int y) {
                    const IRect p{x - 1, y - 1, 2, 2};
                    for (const IRect& w : L->walls) {
                        if (w.intersects(p)) {
                            return true;
                        }
                    }
                    for (const Door& d : L->doors) {
                        if (d.rect().intersects(p)) {
                            return true;
                        }
                    }
                    for (const IRect& a : L->arches) {
                        if (a.intersects(p)) {
                            return true;
                        }
                    }
                    return false;
                };
                auto step = [&](int x, int y) {
                    if (!covered(x, y)) {
                        if (gaps++ == 0) {
                            firstX = x;
                            firstY = y;
                        }
                    }
                };
                for (int x = b.x + 6; x < b.x + b.width - 6; x += 10) {
                    step(x, b.y + 6);
                    step(x, b.y + b.height - 6);
                }
                for (int y = b.y + 6; y < b.y + b.height - 6; y += 10) {
                    step(b.x + 6, y);
                    step(b.x + b.width - 6, y);
                }
                holed += gaps > 0;
                CHECK_MSG(gaps == 0, "layout %d seed %d level %d: %d bare steps in a building's outer wall, first at %d, %d",
                          layout, static_cast<int>(seed), L->level, gaps, firstX, firstY);
            }
        }
    }
    std::printf("    %d shells, %d with a gap\n", shells, holed);
    CHECK(shells > 100);
}

// Stairs and the rooms round them, on the ground floor and on every floor above or below: no door or opening has
// a flight standing in front of it, and the whole floor of the building can be walked to from the landing.
TEST(stairs_never_crowd_a_doorway_or_cut_a_floor_in_two) {
    int stairs = 0, crowded = 0, cut = 0;
    double worst = 1.0;
    const int seeds = std::getenv("STAIR_SEEDS") ? std::atoi(std::getenv("STAIR_SEEDS")) : 12;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= static_cast<uint64_t>(seeds); seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<const MapLayout*> levels{&m};
            for (const auto& f : m.floors) {
                levels.push_back(f.get());
            }
            for (const MapLayout* L : levels) {
                for (const Stair& st : L->stairs) {
                    stairs++;
                    const int c = MapGenerator::openingsCrowdedByStair(*L, st.rect);
                    crowded += c > 0;
                    CHECK_MSG(c == 0, "layout %d seed %d level %d: a flight stands in front of %d opening(s)", layout,
                              static_cast<int>(seed), L->level, c);
                    // The building the flight is in: the floor's footprint, or on the ground the shell round it.
                    IRect area = L->footprint;
                    if (L == &m) {
                        for (const IRect& b : m.buildings) {
                            if (b.intersects(st.rect)) {
                                area = b;
                            }
                        }
                    }
                    const double share = MapGenerator::reachShare(*L, area, st.rect, st.up);
                    if (std::getenv("STAIR_REPORT") && share < 0.9) {
                        std::printf("cut layout %d seed %d level %d: with %.2f without %.2f\n", layout, static_cast<int>(seed), L->level, share,
                                    MapGenerator::reachShare(*L, area, st.rect, st.up, false));
                    }
                    worst = std::min(worst, share);
                    cut += share < 0.9;
                    CHECK_MSG(share >= 0.9, "layout %d seed %d level %d: only %.0f%% of the floor is reached from the stairs",
                              layout, static_cast<int>(seed), L->level, share * 100);
                }
            }
        }
    }
    std::printf("    %d flights: %d crowd an opening, %d on a cut floor (worst reach %.0f%%)\n", stairs, crowded, cut,
                worst * 100);
    CHECK(stairs > 40);
}

// The head of every flight on every floor above or below opens onto most of that floor (never a closed room).
TEST(every_floor_landing_opens_onto_the_floor) {
    int floors = 0, open = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (const auto& f : m.floors) {
                for (const Stair& st : f->stairs) {
                    floors++;
                    const bool ok = MapGenerator::landingOpens(*f, st.rect, st.up);
                    open += ok;
                    CHECK_MSG(ok, "layout %d seed %d: a floor's landing is shut in", layout, static_cast<int>(seed));
                }
            }
        }
    }
    CHECK(floors > 10);
    CHECK(open == floors);
}

TEST(stairs_do_not_block_movement_or_paths) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    CHECK(!t->stairs().empty());
    const Stair st = t->stairs()[0];
    // Every point along the middle of the flight is walkable: the treads are scenery, not obstacles.
    const bool alongX = st.rect.width > st.rect.height;
    for (int k = 2; k < 9; k++) {
        const double x = alongX ? st.rect.x + st.rect.width * k / 10.0 : st.rect.x + st.rect.width / 2.0;
        const double y = alongX ? st.rect.y + st.rect.height / 2.0 : st.rect.y + st.rect.height * k / 10.0;
        CHECK_MSG(t->isFree(x, y, 22), "blocked at %.0f,%.0f", x, y);
    }
}

TEST(floors_have_soldiers_and_every_stair_leads_somewhere_walkable) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const size_t floors = t->levelCount() - 1;
    CHECK(floors >= 1);
    size_t soldiers = 0;
    const IRect walled = t->compoundRect();
    for (const Enemy& e : t->activeEnemies()) {
        soldiers += walled.contains(e.x, e.y);   // the perimeter guards outside are extra
    }
    CHECK(soldiers == static_cast<size_t>(bal::ENEMY_COUNT));                     // the ground floor keeps its garrison
    for (size_t i = 1; i <= floors; i++) {
        CHECK(t->floorEnemies(i) >= 2);                                           // and each floor has its own
    }
    const std::vector<Stair> up = t->stairs();
    const size_t groundWalls = t->wallCount();
    for (const Stair& st : up) {
        t->climb(st);
        CHECK(t->level() == st.toLevel);
        CHECK(t->levelKind() != 0);
        // We are on the flight (soldiers keep off it); stepping off it puts us somewhere reachable.
        CHECK_MSG(t->onMainFloorArea(st.arrive.x, st.arrive.y), "arrive %.0f,%.0f rect %d,%d %dx%d up %d free %d", st.arrive.x, st.arrive.y,
                  st.rect.x, st.rect.y, st.rect.width, st.rect.height, st.up, t->isFree(st.arrive.x, st.arrive.y, 20));
        CHECK(t->stairs().size() == 1 && t->stairs()[0].toLevel == 0);          // the way back
        CHECK(t->wallCount() != groundWalls);
        // The enemies up here are on this floor's walkable area too.
        for (const Enemy& e : t->activeEnemies()) {
            // (one who has walked up against a wall can stand in a grid cell counted as blocked: his post is the test then)
            CHECK(t->onMainFloorArea(e.x, e.y) || t->onMainFloorArea(e.post.x, e.post.y));
        }
        // Step off the patch and back on: down again, onto the same spot we left from.
        const Stair back = t->stairs()[0];
        t->placePlayer(back.rect.x + back.rect.width + 70, back.rect.y + back.rect.height / 2.0, 0);
        t->run(0.1);
        t->climb(back);
        CHECK(t->level() == 0);
        CHECK(t->wallCount() == groundWalls);
        CHECK(t->activeEnemies().size() + t->transitCount() >= static_cast<size_t>(bal::ENEMY_COUNT) - 2);
        t->placePlayer(st.rect.x + st.rect.width + 70, st.rect.y + st.rect.height / 2.0, 0);
        t->run(0.1);
    }
}

TEST(a_staircase_needs_a_moment_and_does_not_bounce_you_back) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    t->standOn(st);
    t->run(0.1);
    CHECK(t->level() == 0);                           // not yet
    t->placePlayer(st.rect.x - 90, st.rect.y + 20, 0);
    t->run(0.5);
    CHECK(t->level() == 0);                           // brushing past does nothing
    t->climb(st);
    const int there = t->level();
    CHECK(there == st.toLevel);
    t->run(3.0);                                      // standing on the patch we arrived on: still here
    CHECK(t->level() == there);
}

TEST(stairs_are_climbed_gradually_and_walking_back_undoes_it) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const bool alongX = st.rect.width > st.rect.height;
    t->placePlayer(alongX ? st.rect.x + 6 : st.rect.x + st.rect.width / 2.0, alongX ? st.rect.y + st.rect.height / 2.0 : st.rect.y + 6,
                   alongX ? 0 : cfg::kPi / 2);
    InputState fwd;
    fwd.forward = true;
    double last = -1;
    int rises = 0;
    for (int i = 0; i < 100 && t->level() == 0; i++) {
        t->run(0.05, fwd);
        if (t->level() == 0) {
            CHECK(t->stairRise() >= last - 1e-9);   // it only goes up while you walk on
            rises += t->stairRise() > last + 1e-6 ? 1 : 0;
            last = t->stairRise();
        }
    }
    CHECK(rises >= 3);                             // many small steps, not one jump
    CHECK(t->level() == st.toLevel);
    // Back off before half way: the eye comes back down and you stay on the same floor.
    t->climb(t->stairs()[0]);                      // down again, to the ground floor
    t->placePlayer(alongX ? st.rect.x + st.rect.width * 0.45 : st.rect.x + st.rect.width / 2.0,
                   alongX ? st.rect.y + st.rect.height / 2.0 : st.rect.y + st.rect.height * 0.45, 0);
    t->run(0.05);
    const double high = t->stairRise();
    t->placePlayer(alongX ? st.rect.x + st.rect.width * 0.2 : st.rect.x + st.rect.width / 2.0,
                   alongX ? st.rect.y + st.rect.height / 2.0 : st.rect.y + st.rect.height * 0.2, 0);
    t->run(0.05);
    CHECK(t->stairRise() < high);
    CHECK(t->level() == 0);
}

// Walking a flight changes floors half way up without moving you: the position and the eye's height in the world
// carry on smoothly, and walking back down returns you to the floor below the same way.
TEST(stairs_change_floors_in_place_without_a_jump) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const bool alongX = st.rect.width > st.rect.height;
    const int ground = t->level();
    const double floorH = st.up ? 0.0 : -1.0;   // world height of the flight's lower floor, in storeys (basement: -1)
    (void)floorH;
    const double sx = alongX ? (st.up ? st.rect.x + 6 : st.rect.x + st.rect.width - 6) : st.rect.x + st.rect.width / 2.0;
    const double sy = alongX ? st.rect.y + st.rect.height / 2.0 : (st.up ? st.rect.y + 6 : st.rect.y + st.rect.height - 6);
    const double ang = alongX ? (st.up ? 0.0 : cfg::kPi) : (st.up ? cfg::kPi / 2 : -cfg::kPi / 2);
    t->placePlayer(sx, sy, ang);
    InputState fwd;
    fwd.forward = true;
    double lastX = t->player().x, lastY = t->player().y;
    auto worldEye = [&]() { return (t->levelKind() == -1 ? -1.0 : t->levelKind() == 1 ? 1.0 : 0.0) + t->stairRise(); };
    double lastEye = worldEye();
    bool changed = false;
    for (int i = 0; i < 120 && !changed; i++) {
        t->run(0.05, fwd);
        const double step = std::hypot(t->player().x - lastX, t->player().y - lastY);
        CHECK_MSG(step < 30, "jumped %.0f units", step);
        CHECK_MSG(std::fabs(worldEye() - lastEye) < 0.12, "eye jumped from %.2f to %.2f", lastEye, worldEye());
        changed = t->level() != ground;
        lastX = t->player().x;
        lastY = t->player().y;
        lastEye = worldEye();
    }
    CHECK(changed);
    CHECK(st.rect.contains(t->player().x, t->player().y));   // still on the flight, not put somewhere else
    // Turn round and walk back: back on the first floor, again without a jump.
    t->setAngle(ang + cfg::kPi);
    bool back = false;
    for (int i = 0; i < 120 && !back; i++) {
        t->run(0.05, fwd);
        CHECK(std::fabs(worldEye() - lastEye) < 0.12);
        lastEye = worldEye();
        back = t->level() == ground;
    }
    CHECK(back);
}

TEST(a_flight_takes_a_footstep_per_tread_and_is_quicker_down_than_up) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->enemies().clear();
    Stair st{};
    for (const Stair& s : t->stairs()) {
        if (s.up) {
            st = s;
            break;
        }
    }
    if (st.rect.width == 0) {
        return;
    }
    const bool alongX = st.rect.width > st.rect.height;
    const double len = alongX ? st.rect.width : st.rect.height;
    const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
    const double ang = alongX ? 0.0 : cfg::kPi / 2;   // toward the high end
    InputState fwd;
    fwd.forward = true;
    // Walk the flight end to end (the floor changes half way), counting footsteps and time.
    auto walk = [&](double startAlong, double dir, int& steps) {
        t->placePlayer(alongX ? st.rect.x + startAlong : cx, alongX ? cy : st.rect.y + startAlong, ang + (dir > 0 ? 0 : cfg::kPi));
        t->run(0.3);   // settle on the flight (the latch clears)
        steps = 0;
        int frames = 0;
        auto along = [&] { return (alongX ? t->player().x - st.rect.x : t->player().y - st.rect.y); };
        const double from = along();
        while (std::fabs(along() - from) < len * 0.75 && frames < 600) {
            const bool side = t->player().alternateStep;
            t->run(1.0 / 60, fwd);
            if (side != t->player().alternateStep) ++steps;
            ++frames;
        }
        return frames / 60.0;
    };
    int up = 0, down = 0;
    const double tUp = walk(len * 0.1, 1, up);
    const double tDown = walk(len * 0.9, -1, down);
    // Three quarters of a flight is six treads: about six footsteps (alternateStep flips on odd counts only at a
    // single step per frame, which holds at these speeds).
    CHECK_MSG(up >= 5 && up <= 7, "%d steps up", up);
    CHECK_MSG(down >= 5 && down <= 7, "%d steps down", down);
    CHECK_MSG(tUp > tDown * 1.2, "up %.2f s, down %.2f s", tUp, tDown);
}

// The stairwell is a real opening: the ceiling over a flight is cut away, and the floor round it is open, with the
// floor at the other end of the flight drawn through it (its treads included).
TEST(stairwells_are_open_and_show_the_other_floor) {
    GameTest t(3, 3, true);   // a town: every building has an upper floor
    if (t.levelCount() < 2) {
        CHECK(false);
        return;
    }
    const Stair st = t.stairs()[0];
    auto insideWell = [&](const w3d::Vert& v) {
        return v.x >= st.rect.x - 0.5f && v.x <= st.rect.x + st.rect.width + 0.5f && v.y >= st.rect.y - 0.5f
                && v.y <= st.rect.y + st.rect.height + 0.5f;
    };
    auto strictlyInside = [&](const w3d::Vert& v) {
        return v.x > st.rect.x + 2 && v.x < st.rect.x + st.rect.width - 2 && v.y > st.rect.y + 2 && v.y < st.rect.y + st.rect.height - 2;
    };
    const float H = static_cast<float>(cfg::WALL_WORLD_HEIGHT);
    // Down here: no ceiling over the flight.
    t.standOn(st);
    t.run(0.05);
    const w3d::MeshData down = t.meshWithGroundBelow();
    int ceilingOver = 0, aboveVerts = 0;
    for (const w3d::Vert& v : down.v) {
        ceilingOver += strictlyInside(v) && v.nz < -0.5f && std::fabs(v.z - H) < 1.0f;
        aboveVerts += v.z > H + 1.0f;
    }
    CHECK(ceilingOver == 0);
    CHECK(aboveVerts > 0);   // the floor above is drawn (seen up the stairwell)
    int treadsHere = 0;
    for (const w3d::Vert& v : down.v) {
        treadsHere += insideWell(v) && v.nz > 0.5f && v.z > 2.0f && v.z < H + 1.0f;
    }
    CHECK(treadsHere >= 8 * 4);   // eight treads climbing to the floor above
    // Up there: no floor over the well, and the treads below show through it.
    t.climb(st);

    CHECK(t.level() == st.toLevel);
    const w3d::MeshData up = t.meshWithGroundBelow();
    int floorOver = 0, treadTops = 0;
    for (const w3d::Vert& v : up.v) {
        floorOver += strictlyInside(v) && v.nz > 0.5f && std::fabs(v.z) < 0.6f;
        treadTops += insideWell(v) && v.nz > 0.5f && v.z < -2.0f && v.z > -H - 1.0f;
    }
    CHECK(floorOver == 0);
    // Eight tread tops at eight heights down the well (not just the floor at the bottom).
    std::set<int> heights;
    for (const w3d::Vert& v : up.v) {
        if (insideWell(v) && v.nz > 0.5f && v.z < -0.2f && v.z > -H + 1.0f) {
            heights.insert(static_cast<int>(std::lround(v.z)));
        }
    }
    CHECK_MSG(heights.size() >= 7, "%zu tread heights under the well", heights.size());
    CHECK_MSG(treadTops >= 8, "only %d tread-top vertices under the well", treadTops);
}

// Rounds go up and down a stairwell: from the flight you can hit a soldier on the floor above, and from the top of
// the well one on the floor below.
TEST(you_can_shoot_up_and_down_a_stairwell) {
    GameTest t(3, 3, true);
    Stair st{};
    bool found = false;
    for (const Stair& s : t.stairs()) {
        // (A full-size flight: a compact one, in a building with little room, needs a steeper aim than this sweeps.)
        if (s.up && !found && std::max(s.rect.width, s.rect.height) >= 200) {
            st = s;
            found = true;
        }
    }
    CHECK(found);
    if (!found) {
        return;
    }
    const bool alongX = st.rect.width > st.rect.height;
    const double len = alongX ? st.rect.width : st.rect.height;
    const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
    auto at = [&](double p, double beyond) {   // a point p along the flight (0 low end .. 1 high end), plus `beyond`
        const double a = p * len + beyond;
        return alongX ? Vec2{st.rect.x + a, cy} : Vec2{cx, st.rect.y + a};
    };
    const double fwd = alongX ? 0.0 : cfg::kPi / 2;
    // Up: a quarter of the way up the flight, a soldier on the landing above, past its high end.
    const int above = st.toLevel;
    const Vec2 target = at(1.0, 60);
    t.addEnemyOn(above, target.x, target.y, fwd + cfg::kPi);
    const Vec2 me = at(0.25, 0);
    t.placePlayer(me.x, me.y, fwd);
    t.setNoFloorHearing(true);   // the soldiers stay put to be shot at (a shot by the stairs would call them over)
    t.run(0.02);
    CHECK(t.level() != above);
    bool hit = false;
    for (double pitch = 0.3; pitch < 0.95 && !hit; pitch += 0.04) {
        t.enemiesOn(above).back().health = 1000;
        t.setPitch(pitch);
        t.player().mag[t.player().weapon] = 30;
        t.player().health = 1e6;
        t.shoot();
        t.run(0.6);
        hit = t.enemiesOn(above).back().health < 1000;
    }
    CHECK_MSG(hit, "no round reached the soldier upstairs");
    // Down: walk up into the floor above, stand near the top of the well, a soldier below past its low end.
    t.climb(st);
    CHECK(t.level() == above);
    const int below = t.stairs()[0].toLevel;
    const Vec2 low = at(0.0, -60);
    t.addEnemyOn(below, low.x, low.y, fwd);
    const Vec2 top = at(0.9, 0);
    t.placePlayer(top.x, top.y, fwd + cfg::kPi);
    t.run(0.02);
    CHECK(t.level() == above);
    hit = false;
    for (double pitch = -0.2; pitch > -1.0 && !hit; pitch -= 0.04) {
        t.enemiesOn(below).back().health = 1000;
        t.setPitch(pitch);
        t.player().mag[t.player().weapon] = 30;
        t.player().health = 1e6;   // the floor's own garrison may be shooting at us meanwhile
        t.shoot();
        t.run(0.6);
        hit = t.enemiesOn(below).back().health < 1000;
    }
    CHECK_MSG(hit, "no round reached the soldier downstairs");
}

// Crouched, the eye still carries on smoothly across the floor change (it is not held at a clamp and then let go).
TEST(a_crouched_climb_has_no_jump_in_the_eye) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const bool alongX = st.rect.width > st.rect.height;
    const double sx = alongX ? (st.up ? st.rect.x + 6 : st.rect.x + st.rect.width - 6) : st.rect.x + st.rect.width / 2.0;
    const double sy = alongX ? st.rect.y + st.rect.height / 2.0 : (st.up ? st.rect.y + 6 : st.rect.y + st.rect.height - 6);
    t->placePlayer(sx, sy, alongX ? (st.up ? 0.0 : cfg::kPi) : (st.up ? cfg::kPi / 2 : -cfg::kPi / 2));
    InputState in;
    in.forward = true;
    in.crouch = true;
    t->run(0.3, InputState{false, false, false, false, false, true});
    auto world = [&]() { return (t->levelKind() == -1 ? -1.0 : t->levelKind() == 1 ? 1.0 : 0.0) + t->eyeFrac(); };
    const int from = t->level();
    double last = world();
    bool changed = false;
    for (int i = 0; i < 200 && !changed; i++) {
        t->run(0.05, in);
        CHECK_MSG(std::fabs(world() - last) < 0.08, "eye jumped from %.3f to %.3f", last, world());
        last = world();
        changed = t->level() != from;
    }
    CHECK(changed);
}

// A flight is entered at its foot: walking at it from its top end on the floor below, you are kept off it (it stands
// a storey high there) and stay on your floor.
TEST(you_cannot_step_onto_a_flight_from_its_top_end) {
    GameTest t(3, 3, true);
    Stair st{};
    bool found = false;
    for (const Stair& s : t.stairs()) {
        if (s.up && !found) {
            st = s;
            found = true;
        }
    }
    CHECK(found);
    if (!found) {
        return;
    }
    const bool alongX = st.rect.width > st.rect.height;
    const double x = alongX ? st.rect.x + st.rect.width + 50 : st.rect.x + st.rect.width / 2.0;
    const double y = alongX ? st.rect.y + st.rect.height / 2.0 : st.rect.y + st.rect.height + 50;
    if (!t.isFree(x, y, 22)) {
        return;   // a wall right behind the flight: nothing to walk in from
    }
    t.placePlayer(x, y, alongX ? cfg::kPi : -cfg::kPi / 2);
    const int from = t.level();
    InputState fwd;
    fwd.forward = true;
    t.run(2.0, fwd);
    CHECK(t.level() == from);
    CHECK(!st.rect.contains(t.player().x, t.player().y));
}

// Where you step off a flight, and where soldiers coming by the stairs are put, is clear floor, and soldiers keep
// off the flights themselves.
TEST(stair_exits_are_clear_and_soldiers_keep_off_the_flights) {
    GameTest t(3, 3, true);
    CHECK(t.levelCount() > 1);
    for (const Stair& s : t.stairs()) {
        const Vec2 c{s.rect.x + s.rect.width / 2.0, s.rect.y + s.rect.height / 2.0};
        CHECK(!t.enemyFree(c.x, c.y, 20));   // the flight itself is off limits to soldiers
    }
    for (size_t i = 0; i < t.enemyCount(); i++) {
        bool onFlight = false;
        for (const Stair& s : t.stairs()) {
            onFlight = onFlight || s.rect.contains(t.enemy(i).x, t.enemy(i).y);
        }
        CHECK(!onFlight);
    }
}

// Soldiers on the floor above shoot down the stairwell at you when they can see you through it, and soldiers below
// shoot up it; out of the line through the opening they cannot.
TEST(soldiers_shoot_up_and_down_a_stairwell) {
    GameTest t(3, 3, true);
    Stair st{};
    bool found = false;
    for (const Stair& s : t.stairs()) {
        // (A full-size flight: a compact one, in a building with little room, needs a steeper aim than this sweeps.)
        if (s.up && !found && std::max(s.rect.width, s.rect.height) >= 200) {
            st = s;
            found = true;
        }
    }
    CHECK(found);
    if (!found) {
        return;
    }
    const bool alongX = st.rect.width > st.rect.height;
    const double len = alongX ? st.rect.width : st.rect.height;
    const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
    auto at = [&](double p, double beyond) {
        const double a = p * len + beyond;
        return alongX ? Vec2{st.rect.x + a, cy} : Vec2{cx, st.rect.y + a};
    };
    const double fwd = alongX ? 0.0 : cfg::kPi / 2;
    t.setNoFloorHearing(true);
    t.clearAllSoldiers();   // only the one we place shoots
    // Upstairs, a soldier at the head of the flight; you a third of the way up it, below him.
    const int above = st.toLevel;
    const Vec2 sp = at(1.0, 70);
    Enemy& up = t.addEnemyOn(above, sp.x, sp.y, fwd + cfg::kPi);
    up.aw.state = AwareState::Alert;
    const Vec2 me = at(0.3, 0);
    t.placePlayer(me.x, me.y, fwd);
    t.player().health = 1000;
    t.run(4.0);
    CHECK_MSG(t.player().health < 1000, "the soldier upstairs never hit you through the well");
    CHECK(t.level() != above);
    // Wounded through the well, he keeps fighting (the stagger wears off on his floor too).
    t.strikeOn(above, t.enemiesOn(above).size() - 1, 20);
    CHECK(!t.enemiesOn(above).back().dead);
    t.run(1.0);
    t.player().health = 1000;
    t.run(6.0);   // (his rounds may miss for a while: the dice decide)
    CHECK_MSG(t.player().health < 1000, "a wounded soldier stopped firing");
    // Step back off the foot of the flight and round out of the line: nothing gets through the ceiling.
    GameTest u(3, 3, true);
    u.setNoFloorHearing(true);
    u.clearAllSoldiers();
    Enemy& up2 = u.addEnemyOn(above, sp.x, sp.y, fwd + cfg::kPi);
    up2.aw.state = AwareState::Alert;
    const Vec2 off = at(0.0, -70);
    const double aside = (alongX ? st.rect.height : st.rect.width) + 200.0;   // clear of the opening's line on a short flight too
    const Vec2 side = alongX ? Vec2{off.x, off.y + aside} : Vec2{off.x + aside, off.y};
    // (Either side of the flight, whichever is open floor: furniture can stand on one.)
    const Vec2 other = alongX ? Vec2{off.x, off.y - aside} : Vec2{off.x - aside, off.y};
    const Vec2 spot = u.isFree(side.x, side.y, 22) ? side : u.isFree(other.x, other.y, 22) ? other : off;
    u.placePlayer(spot.x, spot.y, fwd);
    u.player().health = 1000;
    u.run(4.0);
    CHECK(u.player().health == 1000);
    // Unaware and looking the other way, he does not notice you and does not fire.
    GameTest w(3, 3, true);
    w.setNoFloorHearing(true);
    w.clearAllSoldiers();
    Enemy& calm = w.addEnemyOn(above, sp.x, sp.y, fwd);   // facing away from the flight
    calm.aw.state = AwareState::Unaware;
    w.placePlayer(me.x, me.y, fwd);
    w.player().health = 1000;
    w.run(4.0);
    CHECK(w.player().health == 1000);
    // Down: you at the head of the well upstairs, a soldier on the floor below past the foot of the flight.
    t.player().health = 1000;
    t.climb(st);
    CHECK(t.level() == above);
    const int below = t.stairs()[0].toLevel;
    t.clearAllSoldiers();
    const Vec2 low = at(0.0, -90);
    Enemy& dn = t.addEnemyOn(below, low.x, low.y, fwd);
    dn.aw.state = AwareState::Alert;
    const Vec2 top = at(0.8, 0);
    t.placePlayer(top.x, top.y, fwd + cfg::kPi);
    t.player().health = 1000;
    t.run(4.0);
    CHECK_MSG(t.player().health < 1000, "the soldier downstairs never hit you up the well");
}

TEST(enemies_hunting_you_follow_you_up_the_stairs) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
    t->standOn(st);
    t->player().health = 1000;
    // A soldier in full combat close by, with a clear view of the stairs.
    Enemy* chaser = nullptr;
    for (double d : {130.0, 170.0, 210.0}) {
        for (int k = 0; k < 8 && chaser == nullptr; k++) {
            const double a = k * cfg::kPi / 4;
            const double ex = cx + std::cos(a) * d, ey = cy + std::sin(a) * d;
            if (t->isFree(ex, ey, 24) && t->los(ex, ey, cx, cy)) {
                chaser = &t->activeEnemies()[0];
                chaser->x = ex;
                chaser->y = ey;
            }
        }
    }
    CHECK(chaser != nullptr);
    if (chaser == nullptr) {
        return;
    }
    const int id = chaser->id;
    chaser->aw.state = AwareState::Combat;
    chaser->dead = false;
    t->climb(st);
    CHECK(t->level() == st.toLevel);
    bool gone = true, arrived = false;                // it runs for the stairs behind us (on the floor below)
    for (const Enemy& e : t->activeEnemies()) {
        gone = gone && e.id != id;
    }
    CHECK(gone);
    t->run(5.0);
    for (const Enemy& e : t->activeEnemies()) {
        arrived = arrived || e.id == id;
    }
    CHECK(arrived);                                   // now it is up here with us
}

TEST(a_loud_noise_by_the_stairs_brings_down_soldiers_from_the_floor_above) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const size_t toLevel = static_cast<size_t>(st.toLevel);
    const size_t before = t->floorEnemies(toLevel);
    const std::vector<int> upstairs = t->floorEnemyIds(toLevel);
    CHECK(before >= 2);
    // Fire a shot at the bottom of the stairs.
    t->placePlayer(100, 100, 0);
    const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
    t->emit(cx + 60, cy, 60);                         // a footstep-level noise: too quiet to carry upstairs
    CHECK(t->floorEnemies(toLevel) == before);
    t->emit(cx + 60, cy, 118);                        // a gunshot
    int going = 0;                                    // up there, somebody heads for the flight down
    for (const Enemy& e : t->enemiesOn(static_cast<int>(toLevel))) {
        going += e.stairTo == t->level();
    }
    CHECK(going >= 1);
    t->run(12.0);
    // Somebody who was upstairs is now down here, looking into it.
    bool down = false;
    for (const Enemy& e : t->activeEnemies()) {
        down = down || std::find(upstairs.begin(), upstairs.end(), e.id) != upstairs.end();
    }
    CHECK(down);
}

// A real generated map, standing on an upper floor with one of its windows broken (the player in front of it, facing
// out). Returns false if no map has such a floor.
static std::unique_ptr<GameTest> upstairsAtBrokenWindow(double& wx, double& wy, double& nx, double& ny,
                                                       double clearOut = 0) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 12; seed++) {
            auto t = std::make_unique<GameTest>(layout, seed, true);
            for (const Stair& st : std::vector<Stair>(t->stairs())) {
                if (!st.up) {
                    continue;
                }
                t->climb(st);
                if (t->levelKind() == 1 && t->breakFirstUpperWindow(wx, wy, nx, ny, clearOut)) {
                    t->placePlayer(wx - nx * 70, wy - ny * 70, std::atan2(ny, nx));
                    return t;
                }
                break;
            }
        }
    }
    return nullptr;
}

TEST(an_upper_floor_window_once_broken_looks_out_but_does_not_let_you_out) {
    double wx = 0, wy = 0, nx = 0, ny = 0;
    std::unique_ptr<GameTest> t = upstairsAtBrokenWindow(wx, wy, nx, ny);
    CHECK(t != nullptr);
    if (!t) {
        return;
    }
    const IRect f = t->footprint();
    const double px = t->player().x, py = t->player().y;
    const double ox = wx + nx * 400, oy = wy + ny * 400;   // out over the street
    CHECK(!f.contains(ox, oy));
    CHECK(t->los(px, py, ox, oy));                          // seen through the gap
    CHECK(!t->isFree(ox, oy, 20));                          // but there is no floor out there to stand on
    CHECK(!t->isFree(wx, wy, 20));                          // and no climbing out through the window
    // The view: the ground level is drawn a storey down, and nothing of this floor's own is drawn outside it.
    const w3d::MeshData m = t->meshWithGroundBelow();
    int below = 0, strayFloor = 0;
    for (const w3d::Vert& v : m.v) {
        below += v.z < -static_cast<float>(cfg::WALL_WORLD_HEIGHT) * 0.5f;
        const bool out = v.x < f.x - 1 || v.y < f.y - 1 || v.x > f.x + f.width + 1 || v.y > f.y + f.height + 1;
        strayFloor += out && v.modelTex == -1.0f && v.nz > 0.9f && std::fabs(v.z) < 0.01f;
    }
    CHECK(below > 100);
    CHECK(strayFloor == 0);
}

TEST(a_soldier_on_the_ground_cannot_be_shot_from_an_upper_window_but_a_shot_is_heard_below) {
    double wx = 0, wy = 0, nx = 0, ny = 0;
    std::unique_ptr<GameTest> t = upstairsAtBrokenWindow(wx, wy, nx, ny, 800);
    CHECK(t != nullptr);
    if (!t) {
        return;
    }
    t->player().health = 1000;
    std::vector<Enemy>& ground = t->groundEnemies();
    CHECK(!ground.empty());
    if (ground.empty()) {
        return;
    }
    // Stand a ground soldier out in the open in front of the window, nothing on the ground in between. Up close to
    // the window and aiming well out: a steep shot straight down would go into the sill.
    t->placePlayer(wx - nx * 40, wy - ny * 40, std::atan2(ny, nx));
    const double px = t->player().x, py = t->player().y;
    double dist = -1;
    for (double d = 1100; d >= 360; d -= 40) {
        const double ex = wx + nx * d, ey = wy + ny * d;
        if (t->groundWallHit(px, py, ex + nx * 30, ey + ny * 30, 0.0) < 0) {
            dist = d;
            break;
        }
    }
    std::printf("    ground soldier %.0f out from the window\n", dist);

    CHECK(dist > 0);
    if (dist < 0) {
        return;
    }
    Enemy& target = ground[0];
    target.x = wx + nx * dist;
    target.y = wy + ny * dist;
    target.dead = false;
    target.health = 100;
    const int id = target.id;
    // Aim down at his chest: a storey below the floor and some way out.
    const double horiz = std::hypot(target.x - px, target.y - py);
    t->setPitch(std::atan((0.3 - 1.0 - 0.5) * cfg::WALL_WORLD_HEIGHT / horiz));
    bool struck = false;
    for (int shot = 0; shot < 12 && !struck; shot++) {
        t->shoot();
        t->run(0.4);
        for (const Enemy& e : t->groundEnemies()) {
            struck = struck || (e.id == id && (e.health < 100 || e.dead));
        }
    }
    CHECK(!struck);   // another floor: a window is for looking and listening, not for shooting through
    for (const Enemy& e : t->groundEnemies()) {
        CHECK(e.id != id || (e.health >= 100 && !e.dead));
    }
    CHECK(t->levelKind() == 1);
    // A shot out of the window is heard down there: soldiers outside within earshot head for the stairs.
    if (ground.size() >= 2) {
        Enemy& other = t->groundEnemies()[1];
        other.x = wx + nx * 300;
        other.y = wy + ny * 300;
        other.dead = false;
        const int otherId = other.id;
        t->playerFires();
        bool still = false;
        for (const Enemy& e : t->groundEnemies()) {
            still = still || e.id == otherId;
        }
        CHECK(still);                                 // they look up first: still out there for a moment
        t->run(4.0);
        bool left = true;
        for (const Enemy& e : t->groundEnemies()) {
            left = left && (e.id != otherId || e.stairTo >= 0);
        }
        CHECK(left);                                  // then off to the stairs (walking there, on them, or up here)
    }
}

TEST(floors_you_are_not_on_keep_running) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->setNoFloorHearing(true);
    t->player().health = 1000;
    // On the ground floor; the upper floor's soldiers are not in the active list. They must still move about.
    std::vector<Vec2> before;
    for (const Enemy& e : t->enemiesOn(1)) {
        before.push_back({e.x, e.y});
    }
    CHECK(!before.empty());
    t->run(25.0);
    CHECK(t->level() == 0);
    double moved = 0;
    const std::vector<Enemy>& now = t->enemiesOn(1);
    for (size_t i = 0; i < now.size() && i < before.size(); i++) {
        moved = std::max(moved, std::hypot(now[i].x - before[i].x, now[i].y - before[i].y));
    }
    std::printf("    most a soldier on the other floor moved: %.0f\n", moved);
    CHECK(moved > 20);
    CHECK(t->player().health >= 1000);   // nobody up there can see (or shoot) you from the ground floor
}

TEST(an_enemy_partly_behind_a_pole_or_corner_is_still_seen) {
    GameTest t;
    // A pole dead centre between you and the enemy (narrower than a man), a long wall further along.
    t.setMap({{1600, 1000, 20, 20}, {1800, 1200, 40, 600}});
    t.placePlayer(1000, 1010, 0);
    const Vec2 eye{1000, 1010};
    CHECK(!t.los(1000, 1010, 2200, 1010));                  // the old single line through the middle is blocked
    CHECK(t.partlyVisible(eye, 2200, 1010));                // ...but his shoulders are not
    CHECK(t.partlyVisible(eye, 2200, 1100));                // out in the open
    CHECK(!t.partlyVisible(eye, 2200, 1500));               // wholly behind the long wall: not seen
    // Standing at the edge of the wall so only a sliver sticks out: still seen.
    CHECK(!t.los(1000, 1500, 2200, 1065));
    CHECK(t.partlyVisible({1000, 1500}, 2200, 1065));
}

TEST(the_held_gun_points_where_the_bullets_go) {
    using namespace loadout;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        GameTest t;
        t.setMap({});
        Loadout k;
        (def(w).primary ? k.primary : k.secondary) = w;
        t.applyKit(k);
        t.select(def(w).primary ? 0 : 1);
        t.run(1.0);   // (past the slowest draw: a gun just switched to is still coming up)
        CHECK_MSG(t.barrelError() < 0.012, "%s: barrel %.4f rad off the crosshair line", def(w).name, t.barrelError());
    }
}

// ---- melee ----

TEST(melee_weapons_are_defined_sensibly) {
    using namespace loadout;
    for (int m = 0; m < MELEE_COUNT; m++) {
        const MeleeDef& d = melee(m);
        CHECK(d.damage > 0 && d.reach > 30 && d.time > 0.2 && d.noiseDb > 0);
        CHECK(d.noiseDb < bal::NOISE_PISTOL - 10);          // quieter than any gun
    }
    CHECK(melee(KNIFE).noiseDb < melee(CROWBAR).noiseDb);   // the knife is the quiet one
    CHECK(melee(CROWBAR).stun > melee(KNIFE).stun);
}

// Every melee hit that lands kills, whichever weapon, from the front or behind, aware or not.
TEST(every_melee_hit_kills_outright) {
    auto swing = [](bool fromBehind, bool aware, int kind, double health) {
        GameTest t;
        t.setMap({});
        t.setMelee(kind);
        t.placePlayer(1000, 1000, 0);
        Enemy& e = t.addEnemy(1050, 1000, fromBehind ? 0.0 : cfg::kPi, bal::Personality::Cautious);
        e.stun = 1000;
        e.health = health;
        if (aware) {
            e.aw.state = AwareState::Alert;
        }
        t.melee();
        t.run(1.0);
        return t.enemy(0).dead;
    };
    for (int kind = 0; kind < loadout::MELEE_COUNT; kind++) {
        for (int k = 0; k < 4; k++) {
            CHECK_MSG(swing(k & 1, k & 2, kind, 60), "melee %d, case %d", kind, k);
        }
        CHECK_MSG(swing(false, true, kind, 1000), "melee %d against a very tough soldier", kind);
    }
}

TEST(melee_has_reach_stuns_makes_noise_and_cannot_be_spammed) {
    GameTest t;
    t.setMap({});
    t.setMelee(loadout::CROWBAR);
    t.placePlayer(1000, 1000, 0);
    t.addEnemy(1400, 1000, cfg::kPi, bal::Personality::Cautious);   // far out of reach
    t.enemy(0).stun = 0;
    t.melee();
    CHECK(t.swingT() > 0);
    const double first = t.swingT();
    t.melee();                                                        // pressing again mid-swing does nothing
    CHECK(t.swingT() == first);
    t.run(1.2);
    CHECK(t.enemy(0).health == 60);                                   // missed: too far
    CHECK(t.swingT() == 0);
    // Close enough: it kills, and the whole neighbourhood hears the clang.
    GameTest u;
    u.setMap({});
    u.setMelee(loadout::CROWBAR);
    u.placePlayer(1000, 1000, 0);
    u.addEnemy(1060, 1000, cfg::kPi, bal::Personality::Cautious);
    u.enemy(0).aw.state = AwareState::Alert;
    u.sounds().clear();
    u.melee();
    u.run(0.6);
    CHECK(u.enemy(0).dead);
    double loudest = 0;
    for (const SoundEvent& e : u.sounds()) {
        loudest = std::max(loudest, e.db);
    }
    CHECK(loudest >= loadout::melee(loadout::CROWBAR).noiseDb - 1);
    // You cannot fire a gun mid-swing.
    GameTest v;
    v.setMap({});
    v.placePlayer(1000, 1000, 0);
    const int mag = v.player().mag[0];
    v.melee();
    v.shoot();
    CHECK(v.player().mag[0] == mag);
}

TEST(melee_breaks_props_in_front_of_you) {
    GameTest t;
    t.setMap({{1060, 970, 60, 60}}, {}, ZoneType::Street, {0.3f});
    t.setProp(4, WallMat::Cardboard);
    t.setMelee(loadout::TOMAHAWK);
    t.placePlayer(1000, 1000, 0);
    t.melee();
    t.run(1.0);
    CHECK(t.hp(4) <= 0);
    // Behind you does not count.
    GameTest u;
    u.setMap({{900, 970, 40, 60}}, {}, ZoneType::Street, {0.3f});
    u.setProp(4, WallMat::Cardboard);
    u.placePlayer(1000, 1000, 0);
    u.melee();
    u.run(1.0);
    CHECK(u.hp(4) > 0);
}

TEST(rail_parts_go_on_the_rails_each_gun_has) {
    using namespace loadout;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        // The handguard rail kit is only offered for a gun without rails of its own.
        CHECK(attach::fits(w, attach::RAIL_KIT) == attach::mountable(w));
        gunmodel::Params rp;
        rp.weapon = w;
        const gunmodel::Result r = gunmodel::build(rp);
        for (int i = 0; i < 4; i++) {
            CHECK_MSG(r.railSpot[i].z != 0 || r.railSpot[i].y != 0, "%s rail %d", def(w).name, i);
            CHECK_MSG(std::fabs(r.railSpot[i].z) < 0.6 && std::fabs(r.railSpot[i].y) < 0.12, "%s rail %d", def(w).name, i);
        }
        CHECK(r.railSpot[0].y > r.railSpot[3].y + 0.05);                       // top rail above the under rail
        CHECK(r.railSpot[1].x > 0.02 && r.railSpot[2].x < -0.02);              // right and left rails
        // The default places of a laser, a light and a grip are all on the rails and clear of each other.
        // With a kit on a gun that takes one, every rail part that suits it finds a place; on a gun with no rails none
        // stays; the Glock's one short under rail takes a laser or a light, not both.
        attach::Fit f;
        if (attach::fits(w, attach::RAIL_KIT)) {
            f[attach::RAIL] = attach::RAIL_KIT;
        }
        for (int id : {attach::LASER_RED, attach::FLASHLIGHT, attach::VERTICAL_GRIP}) {
            if (attach::fits(w, id)) {
                f[attach::def(id).slot] = id;
            }
        }
        const attach::Fit before = f;
        f.clampMounts(w);
        const unsigned rails = f.rails(w);
        for (int slot : {attach::LASER, attach::LIGHT, attach::GRIP}) {
            const attach::RailGeom g = attach::railGeom(w);
            const bool longRails = g.r1 - g.r0 > 6.5 + 9.6 + 1;   // a laser and a light both fit along it
            const bool full = (rails & attach::RAIL_SIDES) && (rails & attach::RAIL_UNDER);
            if (!(rails & (attach::RAIL_SIDES | attach::RAIL_UNDER)) || (slot == attach::GRIP && !(rails & attach::RAIL_UNDER))) {
                CHECK_MSG(f[slot] == attach::NONE, "%s slot %d", def(w).name, slot);   // no rail for it
            } else if (full && (slot != attach::LIGHT || longRails)) {
                CHECK_MSG(f[slot] == before[slot], "%s slot %d", def(w).name, slot);   // (a short rail drops the light)
            }
            if (f[slot] != attach::NONE) {
                CHECK_MSG(f.spotFree(w, slot, f.sideOf(slot), f.slideOf(slot)), "%s slot %d", def(w).name, slot);
            }
        }
    }
    // An old profile with the kit fitted loads without it, and its parts keep their places.
    const std::string path = "build/test_profile_oldrails.txt";
    {
        std::ofstream out(path);
        out << "att_owned " << ((uint64_t{1} << attach::RAIL_KIT) | (uint64_t{1} << attach::LASER_RED)) << "\n"
            << "fit_0_" << attach::RAIL << " " << attach::RAIL_KIT << "\nfit_0_" << attach::LASER << " " << attach::LASER_RED
            << "\nmount_0_1 -3\nmount_0_2 2\nmount_0_9 5\n";
    }
    Profile p;
    CHECK(p.load(path));
    CHECK(p.fit[M4][attach::RAIL] == attach::NONE && p.fit[M4][attach::LASER] == attach::LASER_RED);
    CHECK(p.fit[M4].laserSide == attach::SIDE_RIGHT && p.fit[M4].laserSlide == -3);   // the top is no longer a laser rail
    std::remove(path.c_str());
}

TEST(old_profile_with_overlapping_rail_parts_reloads_into_stable_free_positions) {
    using namespace attach;
    const int w = loadout::AK;
    const std::string path = "build/test_profile_short_rail.txt";
    {
        std::ofstream out(path);
        out << "att_owned " << ((uint64_t{1} << RAIL_KIT) | (uint64_t{1} << LASER_GREEN)
                             | (uint64_t{1} << FLASHLIGHT)) << "\n";
        for (int id : {RAIL_KIT, LASER_GREEN, FLASHLIGHT})
            out << "fit_" << w << "_" << def(id).slot << " " << id << "\n";
        out << "mount_" << w << "_1 90\nmount_" << w << "_4 90\n"
            << "mount_" << w << "_2 0\nmount_" << w << "_5 0\n";
    }
    Profile first, next;
    CHECK(first.load(path));
    const Fit& f = first.fit[w];
    CHECK(f[LASER] == LASER_GREEN && f[LIGHT] == FLASHLIGHT);
    CHECK(f.spotFree(w, LASER, f.laserSide, f.laserSlide));
    CHECK(f.spotFree(w, LIGHT, f.lightSide, f.lightSlide));
    CHECK(first.save(path) && next.load(path));
    CHECK(next.fit[w].laserSide == f.laserSide && next.fit[w].laserSlide == f.laserSlide);
    CHECK(next.fit[w].lightSide == f.lightSide && next.fit[w].lightSlide == f.lightSlide);
    std::remove(path.c_str());
}

TEST(lasers_and_lights_go_on_any_handguard_rail_and_grips_only_underneath) {
    using namespace loadout;
    attach::Fit f;
    f[attach::RAIL] = attach::RAIL_KIT;   // the AK-74's wooden handguard has no rails of its own
    f[attach::LASER] = attach::LASER_GREEN;
    f[attach::LIGHT] = attach::FLASHLIGHT;
    f[attach::GRIP] = attach::VERTICAL_GRIP;
    f.clampMounts(AK);
    // (Model-file guns have real-length rails, so look for any free slide rather than fixed ones.)
    auto freeSomewhere = [&](int side) {
        for (int sl = -attach::Fit::kSearch; sl <= attach::Fit::kSearch; sl++) {
            if (f.spotFree(AK, attach::LASER, side, sl)) return true;
        }
        return false;
    };
    // The real AK handguard is too short for a laser and a light on one side: with the light under it (behind
    // the grip), the laser fits on either side rail; with nothing else under it, it fits there too.
    CHECK(f.place(AK, attach::LIGHT, attach::SIDE_BOTTOM));
    for (int side : {attach::SIDE_RIGHT, attach::SIDE_LEFT}) {
        CHECK_MSG(freeSomewhere(side), "side %d", side);
    }
    {
        attach::Fit lone;
        lone[attach::RAIL] = attach::RAIL_KIT;
        lone[attach::LASER] = attach::LASER_GREEN;
        lone.clampMounts(AK);
        bool under = false;
        for (int sl = -attach::Fit::kSearch; sl <= attach::Fit::kSearch && !under; sl++) {
            under = lone.spotFree(AK, attach::LASER, attach::SIDE_BOTTOM, sl);
        }
        CHECK(under);
    }
    CHECK(!f.spotFree(AK, attach::LASER, attach::SIDE_TOP, 0));
    CHECK(!f.spotFree(AK, attach::GRIP, attach::SIDE_RIGHT, 0) && !f.spotFree(AK, attach::GRIP, attach::SIDE_LEFT, 0));
    CHECK(f.spotFree(AK, attach::GRIP, attach::SIDE_BOTTOM, f.gripSlide));
    // Put the light under the handguard (behind the grip) and the laser on the left rail: the model follows.
    CHECK(f.place(AK, attach::LIGHT, attach::SIDE_BOTTOM) && f.place(AK, attach::LASER, attach::SIDE_LEFT));
    gunmodel::Params gp;
    gp.weapon = AK;
    gp.fit = f;
    const gunmodel::Result r = gunmodel::build(gp);
    CHECK_MSG(r.laserLens.x < -0.03 && r.lightLens.y < -0.04 && std::fabs(r.lightLens.x) < 1e-4, "laser x %.4f, light %.4f %.4f",
              r.laserLens.x, r.lightLens.x, r.lightLens.y);
    // The light shares the under rail with the grip without touching it.
    CHECK(!attach::partSpan(AK, attach::FLASHLIGHT, f.lightSlide).overlaps(attach::partSpan(AK, attach::VERTICAL_GRIP, f.gripSlide)));
    // Sliding the light into the grip stops it against the grip.
    f.slideTo(AK, attach::LIGHT, f.gripSlide < f.lightSlide ? -40 : 40);
    CHECK(f.spotFree(AK, attach::LIGHT, attach::SIDE_BOTTOM, f.lightSlide));
    const attach::Span light = attach::partSpan(AK, attach::FLASHLIGHT, f.lightSlide);
    const attach::Span grip = attach::partSpan(AK, attach::VERTICAL_GRIP, f.gripSlide);
    CHECK(std::min(std::fabs(light.z1 - grip.z0), std::fabs(grip.z1 - light.z0)) < 1.01);
    // A big drag never carries the light through the grip: every target keeps the light on the side it started.
    const bool lightBehindGrip = f.lightSlide < f.gripSlide;
    for (double want = -40; want <= 40; want += 1.5) {
        f.slideTo(AK, attach::LIGHT, want);
        CHECK((f.lightSlide < f.gripSlide) == lightBehindGrip);
        CHECK(f.spotFree(AK, attach::LIGHT, attach::SIDE_BOTTOM, f.lightSlide));
    }
    // The LMG's own folded bipod takes the front of its under rail; a saved slide far off the rail still finds a place.
    attach::Fit lf;
    lf[attach::LIGHT] = attach::FLASHLIGHT;
    lf[attach::GRIP] = attach::VERTICAL_GRIP;
    lf.lightSide = attach::SIDE_BOTTOM;
    lf.gripSlide = 100;
    lf.clampMounts(LMG);
    const double underEnd = attach::railGeom(LMG).underEnd();
    CHECK(lf[attach::GRIP] == attach::VERTICAL_GRIP && attach::partSpan(LMG, attach::VERTICAL_GRIP, lf.gripSlide).z1 <= underEnd + 1e-9);
    CHECK(lf.lightSide != attach::SIDE_BOTTOM || attach::partSpan(LMG, attach::FLASHLIGHT, lf.lightSlide).z1 <= underEnd + 1e-9);
    // With a model-file LMG its bipod is part of the model, so the whole under rail is free.
    CHECK(!gunmodel::hasModelFiles(LMG) || attach::railGeom(LMG).u1 == 0);
    // The Glock's under rail is too short for both a laser and a light (and the M9 has no rail at all).
    attach::Fit pf;
    pf[attach::LASER] = attach::LASER_RED;
    pf[attach::LIGHT] = attach::FLASHLIGHT;
    pf.clampMounts(MACHINE_PISTOL);
    CHECK(pf[attach::LASER] == attach::LASER_RED && pf.laserSide == attach::SIDE_BOTTOM);
    CHECK(pf[attach::LIGHT] == attach::NONE);
    attach::Fit m9;
    m9[attach::LASER] = attach::LASER_RED;
    m9.clampMounts(M9);
    CHECK(m9[attach::LASER] == attach::LASER_RED && m9.laserSide == attach::SIDE_BOTTOM);   // its under rail
    attach::Fit rev;
    rev[attach::LASER] = attach::LASER_RED;
    rev.clampMounts(REVOLVER);
    CHECK(rev[attach::LASER] == attach::NONE);   // a revolver has no rail at all
}

TEST(a_rail_carries_several_parts_when_they_fit_and_a_full_rail_refuses_more) {
    using namespace loadout;
    // The M4's right rail takes a laser and a light one behind the other.
    attach::Fit f;
    f[attach::LASER] = attach::LASER_RED;
    f[attach::LIGHT] = attach::FLASHLIGHT;
    f.clampMounts(M4);
    f.slideTo(M4, attach::LASER, -attach::Fit::kSearch);   // to the back of the rail, leaving room ahead of it
    CHECK(f.place(M4, attach::LIGHT, attach::SIDE_RIGHT));
    CHECK(f.laserSide == attach::SIDE_RIGHT && f.lightSide == attach::SIDE_RIGHT);
    CHECK(!attach::partSpan(M4, attach::LASER_RED, f.laserSlide).overlaps(attach::partSpan(M4, attach::FLASHLIGHT, f.lightSlide)));
    // Two parts saved on top of each other are pulled apart on load.
    attach::Fit clash;
    clash[attach::LASER] = attach::LASER_RED;
    clash[attach::LIGHT] = attach::FLASHLIGHT;
    clash.lightSide = attach::SIDE_RIGHT;
    clash.clampMounts(M4);
    CHECK(clash[attach::LIGHT] == attach::FLASHLIGHT
          && (clash.lightSide != clash.laserSide
              || !attach::partSpan(M4, attach::LASER_RED, clash.laserSlide).overlaps(attach::partSpan(M4, attach::FLASHLIGHT, clash.lightSlide))));
    // Fill the under rail with a laser and a light so no foregrip fits between them: buying one is refused, unpaid.
    Profile p;
    p.money = 3000;
    CHECK(p.buyOrFit(M4, attach::LASER_RED) && p.buyOrFit(M4, attach::FLASHLIGHT));
    // The laser at the back of the under rail and the light at its front: the gaps left are shorter than the
    // 5.2 cm a grip needs.
    {
        attach::Fit& m = p.fit[M4];
        const attach::RailGeom g = attach::railGeom(M4);
        m.laserSide = m.lightSide = attach::SIDE_BOTTOM;
        m.laserSlide = static_cast<int>(std::ceil(g.r0 - g.partRef));
        m.lightSlide = static_cast<int>(std::floor(g.underEnd() - 9.6 - g.partRef));
        const attach::Span ls = attach::partSpan(M4, attach::LASER_RED, m.laserSlide);
        const attach::Span hs = attach::partSpan(M4, attach::FLASHLIGHT, m.lightSlide);
        CHECK(ls.z1 <= hs.z0 && hs.z0 - ls.z1 < 5.2 && ls.z0 - g.r0 < 5.2 && g.underEnd() - hs.z1 < 5.2);
    }
    const int laserWas = p.fit[M4].laserSlide, lightWas = p.fit[M4].lightSlide;
    p.fit[M4].clampMounts(M4);
    CHECK(p.fit[M4].laserSlide == laserWas && p.fit[M4].lightSlide == lightWas);
    const int money = p.money;
    CHECK(!p.buyOrFit(M4, attach::VERTICAL_GRIP) && p.noRoom && p.money == money && p.fit[M4][attach::GRIP] == attach::NONE);
    // Move the light to the side rail and the grip goes on.
    CHECK(p.fit[M4].place(M4, attach::LIGHT, attach::SIDE_LEFT));
    CHECK(p.buyOrFit(M4, attach::VERTICAL_GRIP) && !p.noRoom && p.fit[M4][attach::GRIP] == attach::VERTICAL_GRIP);
    CHECK(p.fit[M4].spotFree(M4, attach::GRIP, attach::SIDE_BOTTOM, p.fit[M4].gripSlide));
    // Every mount is saved and read back.
    p.fit[M4].opticSlide = 3;
    const std::string path = "build/test_profile_rails.txt";
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    const attach::Fit& a = p.fit[M4];
    const attach::Fit& b = q.fit[M4];
    CHECK(b.opticSlide == 3 && b.laserSlide == a.laserSlide && b.laserSide == a.laserSide && b.gripSlide == a.gripSlide
          && b.lightSlide == a.lightSlide && b.lightSide == a.lightSide && b[attach::GRIP] == attach::VERTICAL_GRIP);
    std::remove(path.c_str());
    // The optic still slides along the top within its travel, and the gun comes with it so the eye relief holds.
    attach::Fit o;
    o[attach::MOUNT] = attach::OPTIC_MOUNT;   // the AK-74 takes an optic on a mount
    o[attach::OPTIC] = attach::HOLO;
    gunmodel::Params gp;
    gp.weapon = AK;
    gp.fit = o;
    const gunmodel::Result r0 = gunmodel::build(gp);
    gp.fit.opticSlide = 5;
    const gunmodel::Result r5 = gunmodel::build(gp);
    CHECK(std::fabs(r5.opticMid.z - r0.opticMid.z - 0.05) < 1e-6 && std::fabs(r5.adsDepth - (r0.adsDepth - 0.05)) < 1e-6);
    CHECK(std::fabs(r5.sight.y - r5.sightHeight) < 1e-6);
    o.opticSlide = 99;
    o.clampMounts(AK);
    CHECK(o.opticSlide == attach::Fit::kSlideMax);
    // And a mission uses the saved mounts.
    GameTest t;
    t.setMap({});
    t.profile().money = 2000;
    t.profile().buyOrFit(M4, attach::LASER_RED);
    t.profile().fit[M4].place(M4, attach::LASER, attach::SIDE_LEFT);
    Loadout k;
    t.applyKit(k);
    CHECK(t.slotLaserSide(0) == attach::SIDE_LEFT);
}

TEST(every_building_in_town_has_a_second_storey) {
    int towns = 0, buildings = 0, withUpper = 0;
    for (uint64_t seed = 1; seed <= 12; seed++) {
        Rng rng(seed * 13 + 3);
        MapLayout m = MapGenerator::generate(rng, 3);
        towns++;
        for (const IRect& b : m.buildings) {
            if (b.width < 520 || b.height < 420) {
                continue;
            }
            buildings++;
            for (const auto& f : m.floors) {
                if (f->level == 1 && f->footprint.x == b.x && f->footprint.y == b.y) {
                    withUpper++;
                    break;
                }
            }
        }
    }
    std::printf("    %d towns: %d of %d buildings have an upper floor\n", towns, withUpper, buildings);
    CHECK(buildings > 20);
    CHECK(withUpper >= buildings * 9 / 10);
}

TEST(a_holstered_gun_cannot_be_used_and_taking_it_out_is_one_key) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    const int mag = t.player().mag[0];
    t.holster();
    CHECK(t.holstered());
    t.shoot();
    CHECK(t.player().mag[0] == mag);                       // hands empty: nothing fires
    InputState aim;
    aim.aimHeld = true;
    t.run(0.5, aim);
    CHECK(t.adsNow() < 0.01);                              // and you cannot aim down sights that are not there
    t.holster();
    CHECK(!t.holstered());
    t.shoot();
    CHECK(t.player().mag[0] == mag - 1);
    t.holster();
    t.select(1);                                           // picking a weapon takes it out
    CHECK(!t.holstered());
}

TEST(the_third_person_camera_swings_freely_with_empty_hands_and_drifts_back_with_a_gun) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.camera();
    t.orbit(200, 0);
    const double swung = t.orbitYaw();
    CHECK(swung > 0.5);
    // Armed: it eases back behind you, slowly (still partway after a second, mostly gone after several).
    t.run(1.0);
    CHECK(t.orbitYaw() < swung && t.orbitYaw() > swung * 0.2);
    t.run(5.0);
    CHECK(t.orbitYaw() < swung * 0.05);
    // Empty hands: it stays exactly where you left it.
    t.holster();
    t.orbit(200, 0);
    const double held = t.orbitYaw();
    t.run(4.0);
    CHECK(t.orbitYaw() == held);
    // Back to first person: no orbit left over.
    t.camera();
    t.run(0.1);
    CHECK(t.orbitYaw() == 0);
}

// ---- stages ----

TEST(insertion_identifies_free_roam_and_the_first_operation_section) {
    GameTest roam(0);
    CHECK(roam.game.insertionObjective().find("FREE ROAM") != std::string::npos);
    roam.game.changeEnvironment({99, 99});
    CHECK(roam.envNow().time >= 0 && roam.envNow().time < env::TIME_COUNT);
    CHECK(roam.envNow().weather >= 0 && roam.envNow().weather < env::WEATHER_COUNT);
    GameTest operation(4, 3);
    Rng r(3);
    const auto layout = MapGenerator::generate(r, 4);
    CHECK(operation.game.insertionObjective().find(layout.stages.front().title) != std::string::npos);
    CHECK(operation.game.insertionObjective().find("3 SECTIONS") == 0);
    CHECK(objective::sectionCount(1) == "1 SECTION" && objective::sectionCount(3) == "3 SECTIONS");   // #539
}

TEST(the_large_maps_are_three_sealed_stages_with_their_own_garrisons) {
    for (int layout = 4; layout <= 7; layout++) {   // HARBOR, ESTATE, REFINERY, BORDER (COMPLEX, 8, is standard size)
        GameTest t(layout, 3, true);
        CHECK_MSG(t.stageCount() == 3, "layout %d has %zu stages", layout, t.stageCount());
        if (t.stageCount() != 3) {
            continue;
        }
        for (size_t s = 0; s < 3; s++) {
            CHECK_MSG(t.stageLeft(static_cast<int>(s)) >= 4, "layout %d stage %zu has %d soldiers", layout, s, t.stageLeft(static_cast<int>(s)));
            CHECK(!t.stageDone(s));
            if (s < 2) {
                CHECK(t.gateSealed(s) && t.gateLocked(s));
            }
        }
        // Everyone is inside their own section (the perimeter guards outside the wall belong to none).
        for (const Enemy& e : t.activeEnemies()) {
            if (e.stage == -1 && !t.compoundRect().contains(e.x, e.y)) {
                continue;
            }
            CHECK(t.stageOf(e.x, e.y) == e.stage);
        }
        // The player starts in the first section.
        CHECK(t.stageOf(t.player().x, t.player().y) == 0);
    }
}

// ---- optional stage objectives ----

TEST(objectives_are_placed_the_same_for_a_seed_and_reach_the_objective_line) {
    GameTest a(7, 2, true), b(7, 2, true);
    CHECK(!a.objectivesList().empty());
    CHECK(a.objectivesList().size() == b.objectivesList().size());
    for (size_t i = 0; i < a.objectivesList().size() && i < b.objectivesList().size(); i++) {
        CHECK(a.objectivesList()[i].kind == b.objectivesList()[i].kind);
        CHECK(a.objectivesList()[i].x == b.objectivesList()[i].x && a.objectivesList()[i].y == b.objectivesList()[i].y);
        CHECK(a.stageOf(a.objectivesList()[i].x, a.objectivesList()[i].y) >= 0);
        CHECK(a.objectiveReachable(i));
    }
    CHECK(a.objectiveLine().find("OPTIONAL") != std::string::npos);
    CHECK(objective::pick(5, 3) == objective::pick(5, 3));
    CHECK(objective::pick(5, 0).empty());
}

// Several intel jobs read as one entry naming their sections, and carried intel is counted apart (#555).
TEST(the_objective_line_tells_intel_jobs_apart_by_section) {
    std::unique_ptr<GameTest> t;
    for (int seed = 1; seed < 80 && !t; ++seed) {
        for (const int layout : {4, 7}) {
            auto g = std::make_unique<GameTest>(layout, seed, false);
            int intel = 0;
            for (const Objective& o : g->objectivesList()) {
                intel += !o.primary && o.kind == static_cast<int>(objective::Kind::Intel);
            }
            if (intel >= 2 && g->stageCount() > 1) {
                t = std::move(g);
                break;
            }
        }
    }
    CHECK(t != nullptr);
    if (!t) return;
    auto count = [](const std::string& s, const std::string& w) {
        int n = 0;
        for (size_t p = s.find(w); p != std::string::npos; p = s.find(w, p + 1)) ++n;
        return n;
    };
    std::vector<size_t> intel;
    for (size_t i = 0; i < t->objectivesList().size(); ++i) {
        const Objective& o = t->objectivesList()[i];
        if (!o.primary && o.kind == static_cast<int>(objective::Kind::Intel)) intel.push_back(i);
    }
    std::string line = t->objectiveLine();
    CHECK_MSG(count(line, "GRAB THE INTEL") == 1 && line.find("SECTION") != std::string::npos, "\"%s\"", line.c_str());
    CHECK_MSG(line.find("(" + std::to_string(intel.size()) + " LEFT)") != std::string::npos, "\"%s\"", line.c_str());
    t->objectivesMut()[intel[0]].carried = true;
    line = t->objectiveLine();
    CHECK_MSG(count(line, "GRAB THE INTEL") == 1 && line.find("INTEL TAKEN, EXTRACT WITH IT") != std::string::npos, "\"%s\"", line.c_str());
    for (size_t i : intel) t->objectivesMut()[i].carried = true;
    line = t->objectiveLine();
    CHECK_MSG(line.find("GRAB THE INTEL") == std::string::npos
              && line.find(std::to_string(intel.size()) + " INTEL TAKEN, EXTRACT WITH THEM") != std::string::npos, "\"%s\"", line.c_str());
}

// A solid wall between you and the intel blocks the prompt and the pick-up; a nearer blocked one does not hide a
// reachable one (#536).
TEST(intel_cannot_be_taken_through_a_wall) {
    GameTest t;
    t.setMap({{1040, 800, 20, 400}});
    t.placePlayer(1000, 1000, 0);
    Objective intel;
    intel.kind = static_cast<int>(objective::Kind::Intel);
    intel.x = 1088;
    intel.y = 1000;
    t.objectivesMut() = {intel};
    CHECK(t.objectiveNear() < 0);
    t.interact();
    CHECK(!t.objectivesList()[0].carried);
    Objective open = intel;
    open.x = 1000;
    open.y = 1085;   // farther, on this side of the wall
    t.objectivesMut().push_back(open);
    CHECK(t.objectiveNear() == 1);
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.objectivesMut() = {intel};
    CHECK(t.objectiveNear() == 0);
    t.interact();
    CHECK(t.objectivesList()[0].carried);
}

// ---- #70: a standard map is a one-section operation: clear it, then extract where you came in
TEST(standard_maps_are_one_section_operations_with_an_extraction) {
    struct Operation {
        Operation() { GameTest::freeRoamDefault = false; }
        ~Operation() { GameTest::freeRoamDefault = true; }
    } on;
    const char* const titles[] = {"CLEAR THE COMPOUND", "SECURE THE WAREHOUSE", "CLEAR THE OFFICE BLOCK", "SWEEP THE TOWN"};
    for (int layout = 0; layout < 4; ++layout) {
        GameTest t(layout, 3, true);
        CHECK_MSG(t.stageCount() == 1, "layout %d: %zu stages", layout, t.stageCount());
        if (t.stageCount() != 1) continue;
        CHECK(t.stageOf(t.player().x, t.player().y) == 0);
        const std::string line = t.objectiveLine();
        CHECK_MSG(line.find(titles[layout]) == 0 && line.find("LEFT") != std::string::npos, "layout %d: \"%s\"", layout, line.c_str());
        CHECK(t.stageLeft(0) > 0 && !t.stageDone(0));
        // The extraction is where the player came in (snapped to open floor).
        const Vec2 ex = t.extraction();
        CHECK_MSG(std::hypot(ex.x - t.player().x, ex.y - t.player().y) < 200, "layout %d: extraction %.0f,%.0f", layout, ex.x, ex.y);
        if (layout != 0) continue;
        // Walking onto it early ends nothing.
        t.placePlayer(ex.x, ex.y, 0);
        t.run(0.3);
        CHECK(!t.missionDone());
        // Kill the garrison (perimeter guards are outside the count), and the section is clear.
        t.killStage(0);
        t.placePlayer(ex.x + 400, ex.y, 0);
        t.run(0.3);
        CHECK(t.stageDone(0) && !t.missionDone());
        CHECK(t.objectiveLine().find("EXTRACTION") != std::string::npos);
        t.placePlayer(ex.x, ex.y, 0);
        t.run(bal::EXTRACT_HOLD + 0.3);   // (extracting takes a moment, #89)
        CHECK(t.missionDone());
    }
    // COMPLEX (layout 8) is a standard map too; the large maps keep their three sections.
    GameTest complex(8, 3, false);
    CHECK(complex.stageCount() == 1 && complex.objectiveLine().find("CLEAR THE COMPLEX") == 0);
    GameTest harbor(4, 3, false);
    CHECK(harbor.stageCount() == 3);
    // In real play the helicopter is called in: its LZ is open ground outdoors on every standard map.
    GameTest::calledDefault = true;
    for (const int layout : {0, 1, 2, 3, 8}) {
        GameTest c(layout, 3, false);
        CHECK_MSG(c.lzOutdoor(), "layout %d: LZ %s", layout, c.lzDebug().c_str());
    }
    GameTest::calledDefault = false;
}

TEST(free_roam_standard_maps_have_no_objective) {
    GameTest t(0, 3, true);   // (tests play free-roam by default)
    CHECK(t.stageCount() == 0 && t.objectiveLine().empty());
}

TEST(intel_pays_only_when_you_extract_and_only_once) {
    uint64_t seed = 1;
    auto has = [](uint64_t sd, int kind) {
        GameTest g(7, sd, true);
        for (const Objective& o : g.objectivesList()) if (o.kind == kind && !o.primary) return true;
        return false;
    };
    while (seed < 40 && !has(seed, 1)) seed++;
    CHECK(has(seed, 1));
    GameTest t(7, seed, true);
    size_t i = 0;
    while (i < t.objectivesList().size() && (t.objectivesList()[i].kind != 1 || t.objectivesList()[i].primary)) i++;
    if (i == t.objectivesList().size()) { return; }
    t.clearEnemies();
    t.placeAtObjective(i);
    t.interact();
    CHECK(t.objectivesList()[i].carried);
    t.run(0.2);
    CHECK(t.objectiveMoney() == 0 && t.objectivesDoneCount() == 0);   // carried is not banked
    t.killStage(0); t.killStage(1); t.killStage(2);
    t.run(0.3);
    const Vec2 ex = t.extraction();
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD + 0.3);   // (extracting takes a moment, #89)
    CHECK(t.missionDone());
    CHECK(t.objectiveMoney() == bal::OBJ_INTEL_REWARD);
    CHECK(t.objectivesDoneCount() == 1);
    t.run(1.0);
    CHECK(t.objectiveMoney() == bal::OBJ_INTEL_REWARD);       // once
}

TEST(a_planted_cache_charge_blows_after_its_fuse_and_pays_once) {
    uint64_t seed = 1;
    auto has = [](uint64_t sd, int kind) {
        GameTest g(7, sd, true);
        for (const Objective& o : g.objectivesList()) if (o.kind == kind && !o.primary) return true;
        return false;
    };
    while (seed < 40 && !has(seed, 2)) seed++;
    CHECK(has(seed, 2));
    GameTest t(7, seed, true);
    size_t i = 0;
    while (i < t.objectivesList().size() && (t.objectivesList()[i].kind != 2 || t.objectivesList()[i].primary)) i++;
    if (i == t.objectivesList().size()) { return; }
    t.clearEnemies();
    t.placeAtObjective(i);
    InputState hold;
    hold.interact = true;
    t.run(bal::OBJ_PLANT_TIME * 0.5, hold);
    CHECK(!t.objectivesList()[i].done && t.objectivesList()[i].fuse < 0);
    t.run(bal::OBJ_PLANT_TIME * 0.6, hold);
    CHECK(t.objectivesList()[i].fuse >= 0);                   // charge set
    t.placePlayer(t.objectivesList()[i].x + 1500, t.objectivesList()[i].y, 0);
    t.run(bal::OBJ_FUSE + 0.5);
    CHECK(t.objectivesList()[i].done);
    CHECK(t.objectiveMoney() == bal::OBJ_CACHE_REWARD);
    t.run(1.0);
    CHECK(t.objectiveMoney() == bal::OBJ_CACHE_REWARD);
}

// ---- #97: a section can have a goal of its own besides "clear it": an officer, a laptop or a radio relay ----

// The first map (large layouts 4..7, seeds 1..) whose section `s` has goal g; false when none is found.
static bool findGoal(objective::Goal g, int& layout, uint64_t& seed, int& stage) {
    for (uint64_t sd = 1; sd <= 12; sd++) {
        for (int l = 4; l <= 7; l++) {
            GameTest t(l, sd, true);
            for (size_t i = 0; i < t.stageCount(); i++) {
                if (t.stageGoal(i) == static_cast<int>(g)) {
                    layout = l;
                    seed = sd;
                    stage = static_cast<int>(i);
                    return true;
                }
            }
        }
    }
    return false;
}

TEST(section_goals_are_seeded_and_their_targets_are_placed_in_their_section) {
    CHECK(objective::pickGoals(9, 3) == objective::pickGoals(9, 3));
    CHECK(objective::pickGoals(9, 0).empty());
    CHECK(objective::pickGoals(9, 1) == std::vector<objective::Goal>{objective::Goal::Clear});
    for (uint64_t k = 0; k < 200; k++) {
        const auto g = objective::pickGoals(k, 3);
        CHECK(g[0] == objective::Goal::Clear);   // the way in is always a clear
        CHECK(g[1] != objective::Goal::Clear || g[2] != objective::Goal::Clear);
    }
    CHECK(objective::placeOf("CLEAR THE WAREHOUSES") == "WAREHOUSES");
    CHECK(objective::goalLine(objective::Goal::Hvt, "TAKE THE MANOR") == "TAKE OUT THE OFFICER IN THE MANOR");
    CHECK(objective::goalLine(objective::Goal::Clear, "TAKE THE MANOR") == "TAKE THE MANOR");
    bool seen[4] = {};
    for (int layout = 4; layout <= 7; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            GameTest t(layout, seed, true), u(layout, seed, true);
            for (size_t i = 0; i < t.stageCount(); i++) {
                CHECK(t.stageGoal(i) == u.stageGoal(i));   // the same map, the same goals
                seen[t.stageGoal(i)] = true;
                const int officers = t.officerCount(static_cast<int>(i));
                CHECK_MSG(officers == (t.stageGoal(i) == static_cast<int>(objective::Goal::Hvt) ? 1 : 0),
                          "layout %d seed %llu stage %zu: %d officers", layout, static_cast<unsigned long long>(seed), i, officers);
                CHECK(!t.stageGoalMet(static_cast<int>(i)) && !t.stageDone(i));
            }
            int primaries = 0;
            for (size_t i = 0; i < t.objectivesList().size(); i++) {
                const Objective& o = t.objectivesList()[i];
                if (!o.primary) continue;
                primaries++;
                const int g = t.stageGoal(static_cast<size_t>(o.stage));
                CHECK(g == static_cast<int>(objective::Goal::Data) || g == static_cast<int>(objective::Goal::Destroy));
                CHECK(o.kind == (g == static_cast<int>(objective::Goal::Data) ? 3 : 2));
                CHECK(t.stageOf(o.x, o.y) == o.stage);   // in its own section...
                CHECK(t.objectiveReachable(i));          // ...on floor the gate leads to
            }
            int wanted = 0;
            for (size_t i = 0; i < t.stageCount(); i++)
                wanted += t.stageGoal(i) == static_cast<int>(objective::Goal::Data) || t.stageGoal(i) == static_cast<int>(objective::Goal::Destroy);
            CHECK(primaries == wanted);
        }
    }
    CHECK(seen[1] && seen[2] && seen[3]);   // every kind turns up somewhere
}

TEST(an_officer_section_opens_when_its_officer_dies_and_not_before) {
    int layout = 0, stage = 0;
    uint64_t seed = 0;
    CHECK(findGoal(objective::Goal::Hvt, layout, seed, stage));
    if (layout == 0) return;
    GameTest t(layout, seed, true);
    for (int s = 0; s < stage; s++) t.killStage(s);
    t.run(0.2);
    CHECK(t.objectiveLine().find("TAKE OUT THE OFFICER") != std::string::npos);
    const Enemy* o = t.officer(stage);
    CHECK(o != nullptr && o->maxHealth > 60);
    CHECK(!t.stageDone(static_cast<size_t>(stage)));
    t.killOfficer(stage);
    t.run(0.2);
    CHECK(t.stageDone(static_cast<size_t>(stage)) && t.stageLeft(stage) > 0);   // his men are still there
    if (static_cast<size_t>(stage) + 1 < t.stageCount()) CHECK(!t.gateSealed(static_cast<size_t>(stage)));
}

TEST(a_data_section_opens_when_its_download_finishes_and_progress_is_kept) {
    int layout = 0, stage = 0;
    uint64_t seed = 0;
    CHECK(findGoal(objective::Goal::Data, layout, seed, stage));
    if (layout == 0) return;
    GameTest t(layout, seed, true);
    size_t i = 0;
    while (i < t.objectivesList().size() && !t.objectivesList()[i].primary) i++;
    CHECK(i < t.objectivesList().size());
    if (i == t.objectivesList().size()) return;
    // (its garrison stays: a later section's soldiers are dormant until the sections before it are done)
    t.placeAtObjective(i);
    InputState hold;
    hold.interact = true;
    t.run(bal::OBJ_DOWNLOAD_TIME * 0.5, hold);
    const double half = t.objectivesList()[i].plant;
    CHECK(half > 0 && !t.objectivesList()[i].done && !t.stageGoalMet(stage));
    CHECK(t.stageLine(stage).find("DOWNLOAD THE DATA") == 0 && t.stageLine(stage).find("%") != std::string::npos);
    t.run(1.0);   // let go: kept, not reset
    CHECK(t.objectivesList()[i].plant == half);
    t.run(bal::OBJ_DOWNLOAD_TIME * 0.6, hold);
    CHECK(t.objectivesList()[i].done);
    t.run(0.1);
    CHECK(t.stageDone(static_cast<size_t>(stage)));
    CHECK(t.objectiveMoney() == 0);   // paid as the stage, not as an optional job
}

TEST(a_relay_section_opens_when_its_charge_goes_off) {
    int layout = 0, stage = 0;
    uint64_t seed = 0;
    CHECK(findGoal(objective::Goal::Destroy, layout, seed, stage));
    if (layout == 0) return;
    GameTest t(layout, seed, true);
    size_t i = 0;
    while (i < t.objectivesList().size() && !t.objectivesList()[i].primary) i++;
    CHECK(i < t.objectivesList().size());
    if (i == t.objectivesList().size()) return;
    t.placeAtObjective(i);
    InputState hold;
    hold.interact = true;
    t.run(bal::OBJ_PLANT_TIME + 0.2, hold);
    CHECK(t.objectivesList()[i].fuse >= 0 && !t.stageGoalMet(stage));
    t.placePlayer(t.objectivesList()[i].x + 1500, t.objectivesList()[i].y, 0);
    t.run(bal::OBJ_FUSE + 0.5);
    CHECK(t.objectivesList()[i].done && t.stageGoalMet(stage) && t.stageDone(static_cast<size_t>(stage)));
    CHECK(t.objectiveMoney() == 0);
}

TEST(clearing_a_stage_opens_its_gate_pays_out_and_the_last_one_leads_to_extraction) {
    GameTest t(7, 2, true);
    CHECK(t.stageCount() == 3);
    const int money0 = t.money();
    const int G = bal::STAGE_GHOST_BONUS;   // (nobody saw you: each section pays the GHOST bonus on top, #99)
    t.killStage(0);
    t.run(0.2);
    CHECK(t.stageDone(0) && !t.gateSealed(0) && !t.gateLocked(0));      // the gate is open
    CHECK(!t.stageDone(1) && t.gateSealed(1));                          // the next one is not
    CHECK(t.money() + t.pot() == money0 + 150 + G);
    t.run(3.0);
    CHECK(t.stageDone(0) && t.stageLeft(1) > 0);
    t.killStage(1);
    t.run(0.2);
    CHECK(t.stageDone(1) && !t.gateSealed(1));
    CHECK(t.money() + t.pot() == money0 + 150 + 300 + 2 * G);
    CHECK(!t.missionDone());
    // Soldiers upstairs and downstairs count: the last section is not clear while any are left.
    t.run(0.2);
    CHECK(!t.stageDone(2));
    t.killStage(2);
    t.run(0.2);
    CHECK(t.stageDone(2));
    CHECK(!t.missionDone());                                            // clear is not the same as finished
    const Vec2 ex = t.extraction();
    CHECK(t.onMainFloorArea(ex.x, ex.y));                               // and the extraction point can be walked to
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD + 0.3);   // (extracting takes a moment, #89)
    CHECK(t.missionDone());
    const int gradeBonus = t.game.missionStats().money[prog::MONEY_GRADE];   // S or A pays on top
    CHECK(t.money() + t.pot() == money0 + 150 + 300 + 450 + 3 * G + 500 + gradeBonus);
    t.run(1.0);
    CHECK(t.money() + t.pot() == money0 + 150 + 300 + 450 + 3 * G + 500 + gradeBonus);                 // paid once
}

// How a section was passed pays (#99): GHOST unseen, SILENT without the alarm, LOUD nothing. And the gate can be
// opened without a full clear: hold X at it from inside while the alarm is down, and its soldiers stay behind, alive.
TEST(a_section_passed_unseen_pays_a_ghost_bonus_and_its_gate_can_be_overridden) {
    CHECK(prog::stageStealth(false, 0, 0) == prog::STAGE_GHOST);
    CHECK(prog::stageStealth(false, 1, 0) == prog::STAGE_SILENT);
    CHECK(prog::stageStealth(false, 0, 1) == prog::STAGE_SILENT);
    CHECK(prog::stageStealth(true, 0, 0) == prog::STAGE_LOUD);
    CHECK(prog::stageStealthBonus(prog::STAGE_GHOST) > prog::stageStealthBonus(prog::STAGE_SILENT));
    CHECK(prog::stageStealthBonus(prog::STAGE_LOUD) == 0);
    auto atGate = [](GameTest& t) {
        // In front of the first gate, on its own section's side, facing it; its garrison blind for the test.
        for (Enemy& e : t.enemies()) e.blindT = 1e9;
        const IRect g = t.gateRect(0);
        const double cx = g.x + g.width / 2.0, cy = g.y + g.height / 2.0;
        const bool thinX = g.width < g.height;
        for (int side : {-1, 1}) {
            const double px = thinX ? cx + side * 60 : cx, py = thinX ? cy : cy + side * 60;
            if (t.stageOf(px, py) == 0 && t.freeAt(px, py, 10)) {
                t.placePlayer(px, py, std::atan2(cy - py, cx - px));
                return true;
            }
        }
        return false;
    };
    InputState hold;
    hold.interact = true;
    GameTest t(7, 2, true);
    CHECK(atGate(t));
    const int money0 = t.money() + t.pot();
    t.run(bal::GATE_OVERRIDE_TIME * 0.5, hold);
    CHECK(!t.stageDone(0) && t.gateSealed(0));   // not yet
    t.run(bal::GATE_OVERRIDE_TIME * 0.5 + 0.5, hold);
    CHECK(t.stageDone(0) && !t.gateSealed(0) && !t.gateLocked(0));
    CHECK(t.stageLeft(0) > 0);                   // its soldiers are still there
    CHECK_MSG(t.money() + t.pot() == money0 + 150 + bal::STAGE_GHOST_BONUS, "+%d", t.money() + t.pot() - money0);
    // With the alarm up the gate is locked down: only the full clear opens it.
    GameTest r(7, 2, true);
    CHECK(atGate(r));
    r.setRaid(true);
    r.run(bal::GATE_OVERRIDE_TIME + 1.0, hold);
    CHECK(!r.stageDone(0) && r.gateSealed(0));
}

// A checkpoint past each cleared section's gate (#77): killed later, retry from it on the same map, with the sections
// before it done and empty, the next one still garrisoned, you where you stood with the kit you had, and the
// mission's money as it was then (the K.I.A. payout taken back).
TEST(a_death_after_a_cleared_section_retries_from_the_checkpoint_past_its_gate) {
    GameTest t(7, 2, true);
    CHECK(t.stageCount() == 3);
    const IRect gate0 = t.gateRect(0);
    t.killStage(0);
    t.run(0.2);
    CHECK(t.stageDone(0) && !t.gateSealed(0));
    CHECK(t.game.checkpointStage() == 0);   // not until you are through
    // Just past the gate, in section 2.
    const double cx = gate0.x + gate0.width / 2.0, cy = gate0.y + gate0.height / 2.0;
    const bool thinX = gate0.width < gate0.height;
    Vec2 past{0, 0};
    for (int side : {-1, 1}) {
        const double px = thinX ? cx + side * 80 : cx, py = thinX ? cy : cy + side * 80;
        if (t.stageOf(px, py) == 1 && t.freeAt(px, py, 10)) past = {px, py};
    }
    CHECK(past.x != 0);
    t.placePlayer(past.x, past.y, 0);
    t.player().mag[0] = 7;
    t.player().medkits = 1;
    t.player().health = 64;
    t.run(1.0 / 60);
    CHECK(t.game.checkpointStage() == 1);
    const int left1 = t.stageLeft(1);
    const int wallet = t.money() + t.pot();
    // Later: more money earned, then killed.
    t.player().mag[0] = 2;
    t.player().health = 0;
    t.run(0.5);
    CHECK(t.game.missionStats().paid >= 0);   // the K.I.A. share was paid
    CHECK(t.game.canRetryCheckpoint());
    CHECK(t.game.retryFromCheckpoint());
    CHECK(t.gateRect(0).x == gate0.x && t.gateRect(0).y == gate0.y);   // the same map
    CHECK(t.stageDone(0) && !t.gateSealed(0) && t.stageLeft(0) == 0);
    CHECK(!t.stageDone(1) && t.stageLeft(1) == left1);
    CHECK(t.stageOf(t.player().x, t.player().y) == 1);
    CHECK(t.player().mag[0] == 7 && t.player().medkits == 1 && t.player().health == 64);
    CHECK_MSG(t.money() + t.pot() == wallet, "%d, was %d", t.money() + t.pot(), wallet);
    CHECK(t.game.checkpointStage() == 1);
    // A new map has no checkpoint.
    t.game.replayLayout(7);
    CHECK(t.game.checkpointStage() == 0);
}

// Barricaded doors: planks nailed across. More hit points, no lockpicking, several loud kicks, and shots or blasts
// still break them.
TEST(a_barricaded_door_cannot_be_picked) {
    GameTest t;
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    Door door(2000, 1745, 30, 110, 0, 120);
    door.locked = true;
    door.barricaded = true;
    t.setMap(wall, {door});
    t.placePlayer(1880, 1800, 0);
    InputState pick;
    pick.interact = true;
    t.run(bal::LOCKPICK_TIME * 3, pick);
    CHECK(t.doors()[0].locked && t.doors()[0].closed() && !t.doors()[0].opening);
    CHECK(door.hitPoints() == bal::BARRICADE_HIT_POINTS && bal::BARRICADE_HIT_POINTS > Door::kHitPoints);
}

TEST(a_barricaded_door_takes_several_loud_kicks) {
    GameTest t;
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    Door door(2000, 1745, 30, 110, 0, 120);
    door.barricaded = true;
    t.setMap(wall, {door});
    t.placePlayer(1880, 1800, 0);
    const int need = static_cast<int>(std::ceil(bal::BARRICADE_HIT_POINTS / bal::BARRICADE_KICK_DAMAGE - 1e-9));
    CHECK(need > 1);
    for (int i = 0; i < need; i++) {
        CHECK_MSG(!t.doors()[0].broken, "broke early at kick %d", i);
        t.game.kickDoor();
        t.run(0.1);
        CHECK(t.meter() > 70);   // every kick is loud
    }
    CHECK(t.doors()[0].broken && !t.doors()[0].barricaded);
    // A plain door goes on one kick.
    GameTest p;
    Door plain(2000, 1745, 30, 110, 0, 120);
    p.setMap(wall, {plain});
    p.placePlayer(1880, 1800, 0);
    p.game.kickDoor();
    p.run(0.1);
    CHECK(p.doors()[0].opening && !p.doors()[0].broken);
}

TEST(a_soldier_hacks_through_a_barricade_on_his_route) {
    GameTest t;
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    Door door(2000, 1745, 30, 110, 0, 120);
    door.barricaded = true;
    t.setMap(wall, {door});
    t.addEnemy(1800, 1800, 0, bal::Personality::Cautious, false);
    t.placePlayer(3800, 3200, 0);
    t.setGrace(0);
    const Vec2 goal{2300, 1800};
    t.run(25.0, {}, [&]() {
        Enemy& s = t.enemy(0);
        if (!t.doors()[0].broken || s.x < 2100) {
            s.aw.state = AwareState::Unaware;
            t.goTo(s, goal, 3);
        }
    });
    CHECK_MSG(t.doors()[0].broken, "door damage %.1f", t.doors()[0].damage);
    CHECK_MSG(t.enemy(0).x > 2040, "soldier stuck at %.0f,%.0f", t.enemy(0).x, t.enemy(0).y);
}

TEST(a_blast_breaks_a_barricaded_door) {
    GameTest g;
    Door door(1700, 940, 30, 140, 0, 140);
    door.barricaded = true;
    g.setMap({}, {door});
    g.placePlayer(800, 1010, 0);
    for (int i = 0; i < 6 && !g.door(0).broken; i++) {
        g.blastAt(1650, 1010, 260, 120);
    }
    CHECK(g.door(0).broken);
}

TEST(barricades_are_seeded_and_kept_off_the_start) {
    int total = 0, barricaded = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            Rng a(seed * 77 + layout), b(seed * 77 + layout);
            const MapLayout m = MapGenerator::generate(a, layout);
            const MapLayout n = MapGenerator::generate(b, layout);
            CHECK(m.doors.size() == n.doors.size());
            for (size_t i = 0; i < m.doors.size() && i < n.doors.size(); i++) {
                CHECK(m.doors[i].barricaded == n.doors[i].barricaded);
                total++;
                if (m.doors[i].barricaded) {
                    barricaded++;
                    CHECK(std::hypot(m.doors[i].centerX() - m.spawn.x, m.doors[i].centerY() - m.spawn.y) >= bal::BARRICADE_SPAWN_CLEAR);
                }
            }
        }
    }
    std::printf("    barricaded doors: %d of %d\n", barricaded, total);
    CHECK(barricaded > 0 && barricaded < total);
}

TEST(a_sealed_gate_cannot_be_opened_picked_or_kicked) {
    GameTest t(5, 1, true);
    CHECK(t.stageCount() == 3 && t.gateSealed(0));
    const IRect r = t.gateRect(0);
    const bool horizontal = r.width > r.height;           // a wall running east-west: approach from the south
    const double cx = r.x + r.width / 2.0, cy = r.y + r.height / 2.0;
    if (horizontal) {
        t.placePlayer(cx, cy + 90, -cfg::kPi / 2);
    } else {
        t.placePlayer(cx + 90, cy, cfg::kPi);
    }
    InputState pick;
    pick.interact = true;
    t.run(6.0, pick);                                       // far longer than any lock takes
    CHECK(t.gateSealed(0) && t.gateLocked(0) && t.gateClosed(0));
    t.kick();
    t.run(1.0);
    CHECK(t.gateSealed(0) && t.gateClosed(0));
    // Control: the same spot, same lock, but not sealed - it can be picked. (So the test did reach the gate.)
    t.unsealGate(0);
    t.run(6.0, pick);
    CHECK(!t.gateLocked(0));
}

TEST(clearing_a_stage_upstairs_unlocks_the_ground_gate_and_preserves_collision_until_opened) {
    GameTest t(5, 1, true);
    const IRect r = t.gateRect(0);
    CHECK(t.gateSealed(0) && t.gateLocked(0));
    const bool upstairs = t.climbToUpperFloor();
    CHECK(upstairs);
    if (!upstairs) return;
    t.killStage(0);
    t.run(0.2);
    CHECK(t.level() != 0 && t.stageDone(0));
    CHECK(t.changeFloorByFirstFlight(false));
    CHECK(t.level() == 0);
    if (t.level() != 0) return;
    CHECK(!t.gateSealed(0) && !t.gateLocked(0) && t.gateClosed(0));
    const double x = r.x + r.width / 2.0, y = r.y + r.height / 2.0;
    const bool horizontal = r.width > r.height;
    const double dx = horizontal ? 0 : 90, dy = horizontal ? 90 : 0;
    t.placePlayer(x + dx, y + dy, horizontal ? -cfg::kPi / 2 : cfg::kPi);
    CHECK(!t.los(x + dx, y + dy, x - dx, y - dy));
    InputState use;
    use.interact = true;
    t.run(1.5, use);
    CHECK(!t.gateClosed(0));
    CHECK(t.los(x + dx, y + dy, x - dx, y - dy));
}

TEST(a_cleared_stage_gate_stays_shut_until_the_player_opens_it) {
    GameTest t(5, 1, true);
    const IRect r = t.gateRect(0);
    const bool horizontal = r.width > r.height;
    const double cx = r.x + r.width / 2.0, cy = r.y + r.height / 2.0;
    t.killStage(0);
    t.run(0.2);
    CHECK(t.stageDone(0) && !t.gateSealed(0) && !t.gateLocked(0));
    t.run(5.0);
    CHECK(t.gateClosed(0));                               // no auto-open, and soldiers do not open it either
    if (horizontal) {
        t.placePlayer(cx, cy + 90, -cfg::kPi / 2);
    } else {
        t.placePlayer(cx + 90, cy, cfg::kPi);
    }
    InputState use;
    use.interact = true;
    t.run(1.5, use);
    CHECK(!t.gateClosed(0));                              // the interact key opens it
}

TEST(glass_breaks_in_stages_a_piece_at_a_time) {
    // Whole when it breaks, empty by half a second, and the pieces go at different moments.
    int dropMoments[9];
    int distinct = 0;
    for (int piece = 0; piece < 9; piece++) {
        const double u = (piece % 3 + 0.5) / 3.0, v = (piece / 3 + 0.5) / 3.0;
        CHECK(GameTest::paneHasPiece(70, u, v, 0.0));
        CHECK(!GameTest::paneHasPiece(70, u, v, 0.6));
        int t = 0;
        while (t < 60 && GameTest::paneHasPiece(70, u, v, t / 100.0)) {
            t++;
        }
        dropMoments[piece] = t;
        bool seen = false;
        for (int k = 0; k < piece; k++) {
            seen = seen || dropMoments[k] == t;
        }
        distinct += !seen;
        // Once a piece has gone it stays gone.
        CHECK(!GameTest::paneHasPiece(70, u, v, t / 100.0 + 0.2));
    }
    CHECK(distinct >= 5);
    // And a real pane that is shot has an age that runs up and is then forgotten.
    GameTest g;
    g.setMap({{1700, 650, 30, 800}});
    g.makeWindowWall();
    g.placePlayer(1200, 1010, 0);
    g.shoot();
    g.run(0.3);
    CHECK(g.paneBroken(g.paneKey(4, 1700, 1010)));
    CHECK(g.paneAgeCount() == 1);
    g.run(1.0);
    CHECK(g.paneAgeCount() == 0);
}

TEST(jumping_clears_low_cover_but_not_walls_and_crouching_goes_lower) {
    auto cross = [](bool jump, float wallHeight) {
        GameTest t;
        t.setMap({{1100, 900, 40, 300}}, {}, ZoneType::Street, {wallHeight});
        t.placePlayer(1035, 1000, 0);
        InputState go;
        go.forward = true;
        if (jump) {
            t.jumpKey(go);
        }
        t.run(1.2, go);
        return t.player().x > 1200;
    };
    CHECK(!cross(false, 0.3f));      // walking into a low crate stops you
    CHECK(cross(true, 0.3f));        // jumping gets you over it
    CHECK(!cross(true, 1.0f));       // a wall is a wall
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    CHECK(t.jumpH() == 0);
    const double groundHorizon = t.horizon();
    const int groundFloor = t.floorRow(150);
    t.jumpKey();
    t.run(0.2);
    const double up = t.jumpH();
    CHECK(up > 0.05);
    // A jump lifts the eye: the horizon stays level and the floor ahead drops away below it.
    CHECK(std::fabs(t.horizon() - groundHorizon) < 1.0);
    CHECK(t.floorRow(150) > groundFloor + 20);
    t.run(1.0);
    CHECK(t.jumpH() == 0);           // and back down
    // Crouching lowers the eye: the horizon stays put and the floor ahead moves up toward it.
    GameTest c;
    c.setMap({});
    c.placePlayer(1000, 1000, 0);
    const double stand = c.horizon();
    const int standFloor = c.floorRow(150);
    InputState duck;
    duck.crouch = true;
    c.run(0.6, duck);
    CHECK(std::fabs(c.horizon() - stand) < 1.0);
    CHECK(c.floorRow(150) < standFloor - 40);       // a lower eye sees the floor nearer the horizon
    c.jumpKey();                     // no jumping from a crouch
    c.run(0.1, duck);
    CHECK(c.jumpH() == 0);
}

TEST(a_jump_keeps_its_take_off_speed_and_landing_slows_you_and_blocks_a_hop) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    InputState go;
    go.forward = true;
    t.run(1.0, go);
    const double runSpeed = t.velocityX();
    CHECK(runSpeed > 100);
    t.jumpKey();
    InputState back;
    back.back = true;
    double minVx = runSpeed;
    int airFrames = 0;
    while (t.jumpH() > 0 && airFrames < 120) {   // reverse the keys for the whole jump
        t.run(1.0 / 60, back);
        minVx = std::min(minVx, t.velocityX());
        ++airFrames;
    }
    CHECK(airFrames > 20);
    CHECK(minVx > runSpeed * 0.4);   // the jump still carries you forward (ground control would have reversed it)
    // Landed: the same keys on the ground move you slower for a moment than they do once settled.
    GameTest a;
    a.setMap({});
    a.placePlayer(1000, 1800, 0);
    a.run(1.0, go);
    a.jumpKey();
    int f = 0;
    while ((a.jumpH() > 0 || f == 0) && f < 120) {
        a.run(1.0 / 60, go);
        ++f;
    }
    a.run(0.1, go);
    const double justLanded = a.moveSpeedNow();
    a.jumpKey();                       // a hop straight off the landing does nothing
    a.run(1.0 / 60, go);
    CHECK(a.jumpH() == 0);
    a.run(1.0, go);
    CHECK(justLanded < a.moveSpeedNow() * 0.85);
    a.jumpKey();                       // once settled, jumping works again
    a.run(0.1, go);
    CHECK(a.jumpH() > 0.05);
}

TEST(no_footsteps_are_heard_in_mid_air) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    InputState go;
    go.forward = true;
    t.run(1.0, go);
    t.jumpKey(go);
    const double phase = t.player().stepAccum;
    const bool side = t.player().alternateStep;
    int frames = 0;
    while (frames < 15) {   // a quarter second, well inside the jump
        t.run(1.0 / 60, go);
        ++frames;
    }
    CHECK(t.jumpH() > 0);
    CHECK(t.player().stepAccum == phase && t.player().alternateStep == side);
}

// Up against a prop too tall to jump onto, the jump key climbs it: a moment's mantle, then standing on top; with
// nothing in reach it is a plain, lower jump (#147).
TEST(mission_difficulty_scales_garrison_damage_and_payout) {
    GameTest regular(0, 711, true), veteran(0, 711, true);
    veteran.game.setDifficulty(difficulty::VETERAN);
    for (GameTest* t : {&regular, &veteran}) {
        t->game.startRoundOnThisLevel({});
        t->game.earn(prog::MONEY_STAGES, 100);
    }
    CHECK(veteran.enemyCount() > regular.enemyCount());
    CHECK(regular.game.missionPot() == 100);
    CHECK(veteran.game.missionPot() == 150);
    for (GameTest* t : {&regular, &veteran}) {
        t->clearEnemies();
        t->addEnemy(100, 100, 0, bal::Personality::Cautious);
        t->seedRand(390);
        t->fireAt(0, 200, 100, 0);
    }
    CHECK(std::fabs(veteran.enemyBullets().back().damage - regular.enemyBullets().back().damage * 1.3) < 1e-8);
    veteran.settle(true);
    CHECK(veteran.profile().bestSeconds.size() == 1);
    const std::string path = "build/test_difficulty_records.txt";
    CHECK(veteran.profile().save(path));
    Profile restored;
    CHECK(restored.load(path));
    CHECK(restored.bestSeconds == veteran.profile().bestSeconds);
    std::remove(path.c_str());
}

TEST(a_won_map_keeps_its_best_grade_time_and_targets_per_difficulty) {
    Profile p;
    MapResult r = p.recordWin("DEPOT", difficulty::REGULAR, 600, prog::GRADE_B, false, true, false);
    CHECK(r.firstClear && !r.newBestTime && !r.newBestGrade);
    r = p.recordWin("DEPOT", difficulty::REGULAR, 700, prog::GRADE_C, true, false, false);   // slower and worse
    CHECK(!r.firstClear && !r.newBestTime && !r.newBestGrade);
    r = p.recordWin("DEPOT", difficulty::REGULAR, 500, prog::GRADE_S, false, false, true);   // both beaten
    CHECK(!r.firstClear && r.newBestTime && r.newBestGrade);
    const MapRecord& rec = p.mapRecords.at({"DEPOT", difficulty::REGULAR});
    CHECK(rec.wins == 3 && rec.bestGrade == prog::GRADE_S && rec.ghost && rec.night && rec.storm);
    CHECK((p.bestSeconds.at({"DEPOT", difficulty::REGULAR}) == 500));
    // Another difficulty is its own record.
    CHECK(p.recordWin("DEPOT", difficulty::VETERAN, 900, prog::GRADE_D, false, false, false).firstClear);
    // The records survive save and load...
    const std::string path = "build/test_map_records.txt";
    CHECK(p.save(path));
    Profile back;
    CHECK(back.load(path));
    CHECK(back.mapRecords.size() == 2);
    const MapRecord& b = back.mapRecords.at({"DEPOT", difficulty::REGULAR});
    CHECK(b.wins == 3 && b.bestGrade == prog::GRADE_S && b.ghost && b.night && b.storm);
    CHECK(back.mapRecords.at({"DEPOT", difficulty::VETERAN}).bestGrade == prog::GRADE_D);
    std::remove(path.c_str());
    // ...and a profile written before them loads with none.
    const std::string old = "build/test_map_records_old.txt";
    {
        std::ofstream o(old);
        o << "best_seconds 640 0 \"DEPOT\"\nprogression 1\nmoney 120\n";
    }
    Profile older;
    CHECK(older.load(old));
    CHECK(older.mapRecords.empty() && older.money == 120 && older.bestSeconds.size() == 1);
    std::remove(old.c_str());
}

TEST(winning_a_mission_records_the_map_for_the_debrief) {
    GameTest t(0, 712, true);
    t.game.startRoundOnThisLevel({});
    t.settle(true);
    const prog::MissionStats& m = t.game.missionStats();
    CHECK(m.firstClear && !m.newBestTime && !m.newBestGrade);
    CHECK(t.profile().mapRecords.size() == 1);
    CHECK(t.profile().mapRecords.begin()->second.wins == 1);
    CHECK(t.profile().mapRecords.begin()->first.first == t.game.debrief().map);
}

TEST(the_jump_key_mantles_onto_a_tall_prop_in_reach) {
    GameTest t;
    t.setMap({{1100, 900, 120, 300}}, {}, ZoneType::Street, {0.55f});
    t.placePlayer(1050, 1000, 0);
    t.run(0.3);
    t.jumpKey();
    double highest = 0;
    for (int i = 0; i < 90; ++i) {
        t.run(1.0 / 60);
        highest = std::max(highest, t.jumpH());
    }
    CHECK_MSG(std::fabs(t.jumpH() - 0.55) < 0.01, "standing at %.2f", t.jumpH());
    CHECK(t.player().x > 1078);   // on top of it, not against its face
    CHECK(highest < 0.56);        // climbed, not leapt over it
    GameTest open;
    open.setMap({});
    open.placePlayer(1000, 1800, 0);
    open.jumpKey();
    double apex = 0;
    for (int i = 0; i < 60; ++i) {
        open.run(1.0 / 60);
        apex = std::max(apex, open.jumpH());
    }
    CHECK(apex > 0.14 && apex < 0.16);
}

TEST(a_jump_lands_on_top_of_low_props_and_you_can_crouch_and_walk_off) {
    GameTest t;
    t.setMap({{1100, 900, 120, 300}}, {}, ZoneType::Street, {0.4f});
    t.placePlayer(1035, 1000, 0);
    InputState go;
    go.forward = true;
    t.jumpKey(go);
    t.run(0.35, go);                       // up and over the near edge of the crate
    InputState none;
    t.run(1.5, none);
    CHECK(t.player().x > 1078);            // on the crate, not pushed back
    CHECK(t.player().x < 1220);
    CHECK(std::fabs(t.jumpH() - 0.4) < 0.01);   // standing on top (height of the prop), not sunk to the ground
    InputState duck;
    duck.crouch = true;
    t.run(0.5, duck);
    CHECK(t.player().crouched);
    CHECK(std::fabs(t.jumpH() - 0.4) < 0.01);   // crouching up there keeps the height
    t.run(0.5, none);
    t.jumpKey();                           // and a jump from the top works
    t.run(0.1, none);
    CHECK(t.jumpH() > 0.42);
    t.run(1.5, none);
    CHECK(std::fabs(t.jumpH() - 0.4) < 0.01);
    t.run(2.0, go);                        // walking on off the far edge drops to the ground
    CHECK(t.player().x > 1260);
    CHECK(t.jumpH() == 0);
}

TEST(the_gun_stays_on_the_crosshair_on_a_crate_and_through_a_jump) {
    GameTest t;
    t.setMap({{1100, 900, 120, 300}}, {}, ZoneType::Street, {0.4f});
    t.placePlayer(1035, 1000, 0);
    InputState go;
    go.forward = true;
    t.jumpKey(go);
    t.run(0.35, go);
    InputState none;
    t.run(1.5, none);
    CHECK(std::fabs(t.jumpH() - 0.4) < 0.01);      // standing on the crate
    t.setAds(0);
    CHECK(t.viewmodelDrop() < 1e-9);                // on a crate the gun does not sink (it is not in the air)
    t.setAds(1);
    CHECK(t.viewmodelDrop() < 1e-9);
    t.jumpKey();                                    // a jump from the top
    t.run(0.1, none, [&] { t.setAds(1); });
    CHECK(t.jumpH() > 0.42);
    CHECK(t.viewmodelDrop() < 1e-9);                // down the sights: the sight stays put mid-jump
    t.setAds(0);
    CHECK(t.viewmodelDrop() > 0.001);               // from the hip the gun still lags in the air
}

// ---- ragdoll (core/Ragdoll.h) ----
namespace {
struct FlatWorld : rag::World {
    double floorAt(double, double) const override { return 0; }
    bool solid(double, double, double) const override { return false; }
};
struct WallWorld : rag::World {   // a tall wall for x > 1030
    double floorAt(double, double) const override { return 0; }
    bool solid(double x, double, double) const override { return x > 1030; }
};
struct CrateWorld : rag::World {   // low cover 40 high (waist height) for x in [1020, 1080]
    double floorAt(double x, double) const override { return x >= 1020 && x <= 1080 ? 40 : 0; }
    bool solid(double x, double, double z) const override { return x >= 1020 && x <= 1080 && z < 40; }
};
double bone(const rag::Ragdoll& r, int a, int b) {
    const double dx = r.p[a].x - r.p[b].x, dy = r.p[a].y - r.p[b].y, dz = r.p[a].z - r.p[b].z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
void settle(rag::Ragdoll& r, const rag::World& w, double seconds) {
    for (double t = 0; t < seconds; t += 1.0 / 60) {
        r.step(1.0 / 60, w);
    }
}
}

TEST(ragdoll_crumples_and_settles_on_flat_ground) {
    rag::Ragdoll r;
    r.start(1000, 1000, 0, 0.3, 88.4, 0);
    const double thigh = bone(r, rag::L_HIP, rag::L_KNEE), shin = bone(r, rag::L_KNEE, rag::L_FOOT);
    const double upper = bone(r, rag::R_SHOULDER, rag::R_ELBOW), spine = bone(r, rag::CHEST, rag::PELVIS);
    CHECK(r.active && r.p[rag::HEAD].z > 75);
    FlatWorld w;
    settle(r, w, 5);
    CHECK(r.asleep);
    for (int i = 0; i < rag::POINT_COUNT; i++) {
        CHECK(r.p[i].z < 30 && r.p[i].z >= -0.5);
    }
    CHECK(r.pelvis().z < 20);
    CHECK(r.pelvis().z > 10.5 && r.p[rag::CHEST].z > 10.5);   // the torso (plates, pack) never sinks into the floor
    CHECK(std::fabs(bone(r, rag::L_HIP, rag::L_KNEE) / thigh - 1) < 0.1);
    CHECK(std::fabs(bone(r, rag::L_KNEE, rag::L_FOOT) / shin - 1) < 0.1);
    CHECK(std::fabs(bone(r, rag::R_SHOULDER, rag::R_ELBOW) / upper - 1) < 0.1);
    CHECK(std::fabs(bone(r, rag::CHEST, rag::PELVIS) / spine - 1) < 0.1);
    // Crumpled, not flung: the pelvis ends near where he stood.
    CHECK(std::hypot(r.pelvis().x - 1000, r.pelvis().y - 1000) < 60);
}

TEST(ragdoll_never_ends_inside_a_wall) {
    rag::Ragdoll r;
    r.start(1012, 1000, 0, 0, 88.4, 0);   // facing +x, the wall just ahead
    r.push(rag::CHEST, 90, 0, 0);
    WallWorld w;
    for (double t = 0; t < 5; t += 1.0 / 60) {
        r.step(1.0 / 60, w);
        for (int i = 0; i < rag::POINT_COUNT; i++) {
            CHECK(r.p[i].x <= 1030);
        }
    }
    CHECK(r.asleep);
}

TEST(ragdoll_drapes_over_a_crate_edge) {
    rag::Ragdoll r;
    r.start(1005, 1000, 0, 0, 88.4, 0);
    r.push(rag::CHEST, 70, 0, 0);
    CrateWorld w;
    settle(r, w, 6);
    bool high = false, low = false;
    for (int i = 0; i < rag::POINT_COUNT; i++) {
        high = high || r.p[i].z > 35;   // on top of the cover
        low = low || r.p[i].z < 25;
        CHECK(r.p[i].z >= w.floorAt(r.p[i].x, r.p[i].y) - 0.5);
    }
    CHECK(high && low);
}

TEST(ragdoll_wakes_when_pushed) {
    rag::Ragdoll r;
    r.start(1000, 1000, 0, 0, 88.4, 0);
    FlatWorld w;
    settle(r, w, 5);
    CHECK(r.asleep);
    const rag::P3 before = r.pelvis();
    r.pushAll(200, 0, 120);
    CHECK(!r.asleep);
    settle(r, w, 1);
    CHECK(std::hypot(r.pelvis().x - before.x, r.pelvis().y - before.y) > 20);
}

TEST(a_killed_soldier_crumples_and_his_body_rests) {
    GameTest t;
    t.setMap({});
    t.placePlayer(800, 1000, 0);
    Enemy& e = t.addEnemy(1000, 1000, 3.1, bal::Personality::Aggressive);
    t.kill(e);
    CHECK(e.rag.active && !e.rag.asleep);
    t.run(4.0, {});
    Enemy& body = t.enemies()[0];
    CHECK(body.dead && body.rag.asleep);
    CHECK(std::fabs(body.x - body.rag.pelvis().x) < 1e-6 && std::fabs(body.y - body.rag.pelvis().y) < 1e-6);
    CHECK(body.rag.pelvis().z < 20);
    CHECK(std::hypot(body.x - 1000, body.y - 1000) < 60);   // crumpled where he stood
}

TEST(a_grenade_throws_a_lying_body) {
    GameTest t;
    t.setMap({});
    t.placePlayer(600, 1000, 0);
    Enemy& e = t.addEnemy(1000, 1000, 3.1, bal::Personality::Aggressive);
    t.kill(e);
    t.run(4.0, {});
    CHECK(t.enemies()[0].rag.asleep);
    const rag::P3 before = t.enemies()[0].rag.pelvis();
    t.blastAt(970, 1000, 200, 50);
    CHECK(!t.enemies()[0].rag.asleep);
    t.run(2.0, {});
    CHECK(std::hypot(t.enemies()[0].x - before.x, t.enemies()[0].y - before.y) > 20);
}

TEST(the_ragdoll_model_lies_where_the_skeleton_lies) {
    rag::Ragdoll r;
    r.start(1000, 1000, 0, 0.7, 88.4, 0);
    FlatWorld w;
    settle(r, w, 5);
    m3::V3 j[rag::POINT_COUNT];
    ragdollToModel(r, r.pelvis().x, r.pelvis().y, 88.4, j);
    SoldierLook look;
    const m3::Model m = buildSoldierRagdollModel(j, look, true, 0);
    CHECK(!m.polys.empty());
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9, y1 = -1e9;
    for (const m3::Poly3& p : m.polys) {
        for (int i = 0; i < p.n; i++) {
            x0 = std::min(x0, p.p[i].x);
            x1 = std::max(x1, p.p[i].x);
            z0 = std::min(z0, p.p[i].z);
            z1 = std::max(z1, p.p[i].z);
            y1 = std::max(y1, p.p[i].y);
        }
    }
    CHECK(y1 < 0.35);                                  // lying, not standing (a standing soldier is 1 tall)
    CHECK(std::max(x1 - x0, z1 - z0) > 0.6);           // stretched out along the ground
}

TEST(ragdoll_rifle_never_ends_beyond_a_thin_wall) {
    struct ThinWall : rag::World {   // an inner wall 22 thick at x 1030..1052
        double floorAt(double, double) const override { return 0; }
        bool solid(double x, double, double) const override { return x > 1030 && x < 1052; }
    };
    rag::Ragdoll r;
    r.start(1012, 1000, 0, 0, 88.4, 0);   // flush against it and facing it: the muzzle starts past the far side
    ThinWall w;
    settle(r, w, 5);
    for (int i = 0; i < rag::POINT_COUNT; i++) {
        CHECK(r.p[i].x <= 1030);
    }
}

TEST(a_body_on_another_floor_stays_out_of_that_floors_walls) {
    GameTest t;
    t.setMap({});
    const auto open = t.mapCopy();       // the floor being played: no wall
    t.setMap({{1030, 900, 200, 200}});
    const auto walled = t.mapCopy();     // floor 1: a wall just ahead of him
    t.setLevelData(0, open);
    t.setLevelData(1, walled);
    t.playMap(open);
    t.placePlayer(500, 1000, 0);
    Enemy& e = t.addEnemy(1012, 1000, 0, bal::Personality::Aggressive);
    t.kill(e);                            // pushed toward +x, into where floor 1's wall is
    Enemy body = t.enemies()[0];
    for (int k = 0; k < 300; k++) {
        t.stepBodyOn(1, body, 1.0 / 60);
    }
    for (int i = 0; i < rag::POINT_COUNT; i++) {
        CHECK_MSG(body.rag.p[i].x <= 1030, "point %d at %.1f %.1f %.1f", i, body.rag.p[i].x, body.rag.p[i].y, body.rag.p[i].z);
    }
}

TEST(destroying_the_cover_under_a_body_wakes_it) {
    GameTest t;
    t.setMap({{960, 940, 120, 120}}, {}, ZoneType::Street, {0.235f});
    t.placePlayer(500, 1000, 0);
    Enemy& e = t.addEnemy(1020, 1000, 0, bal::Personality::Aggressive);
    t.kill(e);                            // killed standing on the cover: he falls on top of it
    t.run(5.0);
    CHECK(t.enemies()[0].rag.asleep);
    CHECK(t.enemies()[0].rag.pelvis().z > 30);
    t.destroyWallAt(t.wallCount() - 1);
    CHECK(!t.enemies()[0].rag.asleep);
    t.run(3.0);
    CHECK(t.enemies()[0].rag.pelvis().z < 20);   // down on the floor, not floating where the cover was
}

TEST(a_body_lying_on_cover_is_still_found) {
    GameTest t;
    t.setMap({{2640, 1740, 120, 120}}, {}, ZoneType::Street, {0.235f});
    t.placePlayer(500, 500, 0);
    t.addEnemy(2000, 1800, 0, bal::Personality::Cautious);   // faces +x, toward the body
    t.addEnemy(2700, 1800, 0, bal::Personality::Cautious);   // standing on the cover
    t.kill(t.enemy(1));
    t.setAlertBar(0);
    t.run(3.0);
    CHECK(t.enemy(1).rag.pelvis().z > 30);                   // lying on top of it
    CHECK(t.enemy(1).bodyFound);
}

// ---- real rails, notches, mounts, magnifier, skins (core/Attachments.h, core/Profile) ----
TEST(real_rails_decide_what_fits) {
    using namespace attach;
    CHECK(nativeRails(loadout::M4) == (RAIL_TOP | RAIL_SIDES | RAIL_UNDER));
    CHECK(nativeRails(loadout::AK) == 0u);
    CHECK(nativeRails(loadout::SMG) == 0u);
    CHECK(nativeRails(loadout::SHOTGUN) == 0u);
    CHECK(nativeRails(loadout::SNIPER) == (RAIL_TOP | RAIL_UNDER));
    CHECK(nativeRails(loadout::LMG) == (RAIL_TOP | RAIL_SIDES | RAIL_UNDER));
    CHECK(nativeRails(loadout::M9) == RAIL_UNDER);   // an M9A3-style dust-cover rail
    CHECK(nativeRails(loadout::REVOLVER) == 0u);
    CHECK(nativeRails(loadout::MACHINE_PISTOL) == RAIL_UNDER);
    Fit ak;
    CHECK(!ak.canFit(loadout::AK, ACOG));          // no top rail on an AK-74
    CHECK(!ak.canFit(loadout::AK, LASER_RED));     // nor rails on its wooden handguard
    CHECK(!ak.canFit(loadout::AK, VERTICAL_GRIP));
    CHECK(ak.canFit(loadout::AK, OPTIC_MOUNT));
    CHECK(ak.canFit(loadout::AK, RAIL_KIT));
    CHECK(ak.canFit(loadout::AK, SUPPRESSOR) == fits(loadout::AK, SUPPRESSOR));   // the muzzle needs no rail
    Fit m4;
    CHECK(!m4.canFit(loadout::M4, OPTIC_MOUNT));   // it has rails of its own
    CHECK(!m4.canFit(loadout::M4, RAIL_KIT));
    Fit m9, glock;
    CHECK(m9.canFit(loadout::M9, LASER_RED) && !m9.canFit(loadout::M9, VERTICAL_GRIP) && !m9.canFit(loadout::M9, RED_DOT));
    CHECK(glock.canFit(loadout::MACHINE_PISTOL, LASER_RED));
    CHECK(!glock.canFit(loadout::MACHINE_PISTOL, RED_DOT));
}

TEST(mounts_add_rails_and_take_their_parts_with_them) {
    using namespace attach;
    Fit f;
    f[MOUNT] = OPTIC_MOUNT;
    f[RAIL] = RAIL_KIT;
    CHECK(f.rails(loadout::AK) == (RAIL_TOP | RAIL_SIDES | RAIL_UNDER));
    CHECK(f.canFit(loadout::AK, ACOG) && f.canFit(loadout::AK, LASER_RED) && f.canFit(loadout::AK, VERTICAL_GRIP));
    f[OPTIC] = ACOG;
    f[LASER] = LASER_RED;
    CHECK(f.placeAnywhere(loadout::AK, LASER));
    f.clampMounts(loadout::AK);
    CHECK(f[OPTIC] == ACOG && f[LASER] == LASER_RED);
    f.clearPart(MOUNT);
    f.clampMounts(loadout::AK);
    CHECK(f[OPTIC] == NONE);                        // no mount, no top rail, no scope
    CHECK(f[LASER] == LASER_RED);
    f.clearPart(RAIL);
    f.clampMounts(loadout::AK);
    CHECK(f[LASER] == NONE);
}

TEST(parts_snap_to_whole_notches) {
    using namespace attach;
    const RailGeom g = railGeom(loadout::M4);
    Fit f;
    f[LASER] = LASER_RED;
    f.laserSide = SIDE_RIGHT;
    f.laserSlide = (g.r0 - g.partRef) + 1.4;   // near the back of the rail, between notches
    f.opticSlide = -1.4;
    f.clampMounts(loadout::M4);
    CHECK_MSG(f.laserSlide == (g.r0 - g.partRef) + 1.0 || f.laserSlide == std::round((g.r0 - g.partRef) + 1.4),
              "laser %.2f", f.laserSlide);
    CHECK(f.laserSlide == std::round(f.laserSlide) && f.opticSlide == -1.0);
    f.slideTo(loadout::M4, LASER, f.laserSlide + 2.3);
    CHECK(f.laserSlide == std::round(f.laserSlide));
}

TEST(dragging_a_part_pushes_its_neighbour_when_there_is_room) {
    using namespace attach;
    // A laser at the back of the M4's under rail with the foregrip just ahead of it.
    const RailGeom g = railGeom(loadout::M4);
    const double back = std::ceil(g.r0 - g.partRef);
    const double grip0 = std::ceil((g.partRef + back + 6.5) - g.gripRef + 2.6);   // the grip's back clear of the laser
    Fit f;
    f[LASER] = LASER_RED;
    f[GRIP] = VERTICAL_GRIP;
    f.laserSide = SIDE_BOTTOM;
    f.laserSlide = back;
    f.gripSlide = grip0;
    f.clampMounts(loadout::M4);
    CHECK_MSG(f.laserSlide == back && f.laserSide == SIDE_BOTTOM && f.gripSlide == grip0, "laser %.1f side %d grip %.1f",
              f.laserSlide, f.laserSide, f.gripSlide);
    f.slideTo(loadout::M4, LASER, back + 2);
    CHECK(f.laserSlide == back + 2);                // it moved...
    CHECK(f.gripSlide == grip0 + 2);                // ...and shoved the grip along
    CHECK(!partSpan(loadout::M4, LASER_RED, f.laserSlide).overlaps(partSpan(loadout::M4, VERTICAL_GRIP, f.gripSlide)));
    // At the front of the rail there is no room left: the grip cannot go further, so neither can the laser.
    f.slideTo(loadout::M4, LASER, 100);
    const double laserEnd = f.laserSlide, gripEnd = f.gripSlide;
    CHECK(laserEnd > back + 2 && gripEnd > grip0 + 2);
    f.slideTo(loadout::M4, LASER, laserEnd + 1);
    CHECK(f.laserSlide == laserEnd && f.gripSlide == gripEnd);
    CHECK(f.spotFree(loadout::M4, LASER, SIDE_BOTTOM, f.laserSlide) && f.spotFree(loadout::M4, GRIP, SIDE_BOTTOM, f.gripSlide));
}

TEST(a_magnifier_needs_a_red_dot_or_holo_ahead_of_it) {
    using namespace attach;
    CHECK(magnifies(ACOG) && magnifies(SCOPE4) && magnifies(MAGNIFIER_3X));
    CHECK(!magnifies(RED_DOT) && !magnifies(HOLO));
    Fit f;
    f[OPTIC] = RED_DOT;
    CHECK(f.canFit(loadout::AK, MAGNIFIER_3X) == false);   // no top rail yet
    CHECK(f.canFit(loadout::LMG, MAGNIFIER_3X));
    f[MAGNIFIER] = MAGNIFIER_3X;
    f.clampMounts(loadout::LMG);
    CHECK(f[MAGNIFIER] == MAGNIFIER_3X);
    CHECK(topSpan(f, MAGNIFIER).z1 <= topSpan(f, OPTIC).z0 + 1e-9);   // behind the sight
    Fit stock;                                       // the M4's own red dot counts
    CHECK(stock.canFit(loadout::M4, MAGNIFIER_3X));
    f[OPTIC] = ACOG;                                 // two magnifying optics: the magnifier comes off
    f.clampMounts(loadout::LMG);
    CHECK(f[MAGNIFIER] == NONE);
    Fit g;
    g[OPTIC] = HOLO;
    g[MAGNIFIER] = MAGNIFIER_3X;
    g.clampMounts(loadout::LMG);
    g.clearPart(OPTIC);                              // the sight goes: so does the magnifier
    g.clampMounts(loadout::LMG);
    CHECK(g[MAGNIFIER] == NONE);
    Fit sniper;
    CHECK(!sniper.canFit(loadout::SNIPER, MAGNIFIER_3X));   // it already wears a scope
}

TEST(the_magnifier_zooms_only_when_flipped_in) {
    using namespace attach;
    Fit f;
    f[OPTIC] = RED_DOT;
    f[MAGNIFIER] = MAGNIFIER_3X;
    f.clampMounts(loadout::LMG);
    const double out = effective(loadout::LMG, f, false).adsFov;
    const double in = effective(loadout::LMG, f, true).adsFov;
    CHECK(in < out * 0.5);
    Fit plain;
    plain[OPTIC] = RED_DOT;
    CHECK(std::fabs(effective(loadout::LMG, plain, true).adsFov - effective(loadout::LMG, plain, false).adsFov) < 1e-12);
}

TEST(skins_cost_250_once_per_attachment) {
    Profile p;
    p.money = 600;
    CHECK(bal::SKIN_PRICE == 250);
    CHECK(p.ownsSkin(attach::ACOG, 0));              // as made: free
    CHECK(!p.ownsSkin(attach::ACOG, 2));
    CHECK(p.buySkin(attach::ACOG, 2));
    CHECK(p.money == 350 && p.ownsSkin(attach::ACOG, 2));
    CHECK(p.buySkin(attach::ACOG, 2) && p.money == 350);   // owned: no second charge
    CHECK(!p.ownsSkin(attach::RED_DOT, 2));          // per attachment type
    CHECK(p.buySkin(attach::RED_DOT, 3) && p.money == 100);
    CHECK(!p.buySkin(attach::HOLO, 4) && p.money == 100 && !p.ownsSkin(attach::HOLO, 4));   // not enough money
}

TEST(an_old_profile_loads_onto_the_real_rails) {
    const std::string path = "build/test_profile_rails.txt";
    {
        std::ofstream out(path);
        const unsigned long long owned = (1ull << attach::ACOG) | (1ull << attach::LASER_RED);
        out << "money 100\natt_owned " << owned << "\n";
        out << "fit_" << loadout::AK << "_" << attach::OPTIC << " " << attach::ACOG << "\n";
        out << "fit_" << loadout::AK << "_" << attach::LASER << " " << attach::LASER_RED << "\n";
        out << "fit_" << loadout::AK << "_" << attach::OPTIC << " " << attach::ACOG << "\n";
        out << "partskin_" << loadout::AK << "_" << attach::OPTIC << " 2\n";
        out << "mount_" << loadout::M4 << "_0 2.6\n";
    }
    Profile p;
    CHECK(p.load(path));
    CHECK(p.fit[loadout::AK][attach::OPTIC] == attach::NONE);       // off the AK: it has no top rail
    CHECK(p.fit[loadout::AK][attach::LASER] == attach::NONE);
    CHECK(p.ownsAttachment(attach::ACOG) && p.ownsAttachment(attach::LASER_RED));   // still owned
    CHECK(p.ownsSkin(attach::ACOG, 2));                             // a finish worn before skins cost money is kept
    CHECK(p.fit[loadout::M4].opticSlide == 3.0);                    // onto a whole notch
    std::remove(path.c_str());
}

TEST(the_magnifier_and_mounts_add_geometry) {
    using namespace loadout;
    gunmodel::Params gp;
    gp.weapon = AK;
    const size_t bare = gunmodel::build(gp).model.polys.size();
    gp.fit[attach::MOUNT] = attach::OPTIC_MOUNT;
    gp.fit[attach::RAIL] = attach::RAIL_KIT;
    const size_t mounted = gunmodel::build(gp).model.polys.size();
    CHECK(mounted > bare + 40);                      // a mount with a notched rail, and rails round the handguard
    gp.fit[attach::OPTIC] = attach::HOLO;
    gp.fit[attach::MAGNIFIER] = attach::MAGNIFIER_3X;
    gp.fit.clampMounts(AK);
    CHECK(gp.fit[attach::MAGNIFIER] == attach::MAGNIFIER_3X);
    const gunmodel::Result out = gunmodel::build(gp);
    CHECK(out.magnifierMid.z < out.opticMid.z);      // behind the sight
    CHECK(out.magnifierMid.x < -0.02);               // swung aside to the left
    gp.magnifierIn = true;
    const gunmodel::Result in = gunmodel::build(gp);
    CHECK(std::fabs(in.magnifierMid.x) < 1e-6 && std::fabs(in.magnifierMid.y - in.sight.y) < 0.004);   // on the sight line
    gp.magnifierView = true;                         // looking through it: its tube is not drawn
    CHECK(gunmodel::build(gp).model.polys.size() < in.model.polys.size());
}

TEST(the_magnifier_key_flips_the_magnifier_while_aiming) {
    using namespace loadout;
    CHECK(settings::defaultKey(settings::ACT_MAGNIFIER) == 'I');   // rebindable (the middle button orbits the camera, #119)
    GameTest t;
    t.setMap({});
    t.profile().attOwned |= uint64_t{1} << attach::MAGNIFIER_3X;
    t.profile().fit[M4] = attach::Fit{};
    t.profile().fit[M4][attach::MAGNIFIER] = attach::MAGNIFIER_3X;   // behind the M4's own red dot
    t.profile().fit[M4].clampMounts(M4);
    CHECK(t.profile().fit[M4][attach::MAGNIFIER] == attach::MAGNIFIER_3X);
    Loadout k;
    t.applyKit(k);
    const double out = t.wdef().adsFov;
    t.setAds(0);
    t.magnifierKey();                      // not aiming: nothing happens
    CHECK(t.wdef().adsFov == out && !t.game.magnifierFlippedIn());
    t.setAds(1);
    t.magnifierKey();                      // aiming: flipped in, 3x
    CHECK(t.game.magnifierFlippedIn() && t.wdef().adsFov < out * 0.5);
    t.magnifierKey();                      // and out again
    CHECK(!t.game.magnifierFlippedIn() && t.wdef().adsFov == out);
    // A gun without one: the key does nothing.
    t.select(1);
    t.magnifierKey();
    CHECK(!t.game.magnifierFlippedIn());
}

TEST(gun_behaviour_comes_from_its_data_not_its_class) {
    using namespace loadout;
    CHECK(traits(SNIPER).action == Action::Bolt && traits(SHOTGUN).action == Action::Pump);
    for (int w : {M4, AK, SMG, LMG, M9, REVOLVER, MACHINE_PISTOL}) {
        CHECK_MSG(traits(w).action == Action::SelfLoading, "%s", def(w).name);
    }
    CHECK(traits(SHOTGUN).shellFed && traits(REVOLVER).shellFed && !traits(M4).shellFed && !traits(MACHINE_PISTOL).shellFed);
    CHECK(traits(M4).stockOptic == 1 && traits(SNIPER).stockOptic == 2);
    for (int w : {AK, SMG, SHOTGUN, LMG, M9, REVOLVER, MACHINE_PISTOL}) {
        CHECK_MSG(traits(w).stockOptic == 0, "%s", def(w).name);
    }
    CHECK(std::string(traits(M4).folder) == "m4a1" && std::string(traits(MACHINE_PISTOL).folder) == "glock18");
    // Mounts go where the real gun takes them.
    for (int w = 0; w < WEAPON_COUNT; w++) {
        CHECK_MSG(attach::mountable(w) == (w == AK || w == SMG || w == SHOTGUN || w == AKM || w == SAIGA12 || w == PKM || w == RPK), "%s", def(w).name);
        CHECK(attach::fits(w, attach::OPTIC_MOUNT) == attach::mountable(w));
    }
}

TEST(a_shot_leaves_one_streak_from_the_muzzle_even_at_a_wall_close_by) {
    // A round crosses about 160 units a frame: one that strikes a wall 100 units away is gone before it is ever
    // drawn, so the last of its streak has to stay behind for a moment.
    GameTest t;
    t.setMap({{1100, 1500, 40, 600}});
    t.placePlayer(1000, 1800, 0);
    t.shoot();
    CHECK(t.bullets().size() == 1);
    t.run(1.0 / 60.0);
    CHECK(t.bullets().empty());
    CHECK(t.spentStreaks().size() == 1);
    if (!t.spentStreaks().empty()) {
        const SpentStreak& s = t.spentStreaks()[0];
        CHECK(s.fromGun);                                  // short enough to reach back to the muzzle
        CHECK(s.len > 20 && s.len < 120);                  // and no further: not from behind the player
        CHECK(s.x < 1100 && s.x > 1000);                   // its head is in front of the wall
    }
    t.run(0.3);
    CHECK(t.spentStreaks().empty());                       // it fades in a fraction of a second
    // In the open the round carries its own streak, which never reaches back past the muzzle.
    GameTest open;
    open.setMap({});
    open.placePlayer(1000, 1800, 0);
    open.shoot();
    open.run(1.0 / 60.0);
    CHECK(open.bullets().size() == 1 && open.spentStreaks().empty());
    if (!open.bullets().empty()) {
        const Bullet& b = open.bullets()[0];
        bool fromGun = false;
        const double len = GameTest::streakLength(b, fromGun);
        CHECK(fromGun && len > 100 && len < 321);
        CHECK(std::fabs(len - std::hypot(b.x - b.ox, b.y - b.oy)) < 1e-6);
    }
    open.run(4.0 / 60.0);
    if (!open.bullets().empty()) {
        const Bullet& b = open.bullets()[0];
        bool fromGun = true;
        CHECK(std::fabs(GameTest::streakLength(b, fromGun) - 320) < 1e-6 && !fromGun);
    }
}

TEST(a_laser_beam_is_hidden_where_the_gun_is_in_front_of_it) {
    // A figure 100 x 100 with a solid bar (depth 50) across columns 40..59; nothing elsewhere.
    m3::RasterOut out;
    out.w = 100;
    out.h = 100;
    out.rgba.assign(10000, 0u);
    out.invZ.assign(10000, 0.0f);
    for (int y = 0; y < 100; y++) {
        for (int x = 40; x < 60; x++) {
            out.invZ[static_cast<size_t>(y) * 100 + x] = 1.0f / 50.0f;
        }
    }
    // A beam starting behind the bar (depth 100) and going away: cut where it passes behind the bar.
    auto far = m3::visibleRuns(out, 10, 50, 1.0 / 100.0, 90, 50, 0.0);
    CHECK(far.size() == 2);
    if (far.size() == 2) {
        CHECK(far[0].first == 0.0 && std::fabs(far[0].second - 0.37) < 0.03);
        CHECK(std::fabs(far[1].first - 0.63) < 0.03 && far[1].second == 1.0);
    }
    // A beam starting well in front of the bar (depth 5) is still in front of it where they cross: one piece.
    auto near = m3::visibleRuns(out, 10, 50, 1.0 / 5.0, 90, 50, 0.0);
    CHECK(near.size() == 1 && near[0].first == 0.0 && near[0].second == 1.0);
    // Outside the figure's rectangle nothing hides it; a figure without depth hides nothing.
    CHECK(m3::visibleRuns(out, 10, 150, 0.01, 90, 150, 0.0).size() == 1);
    out.invZ.clear();
    CHECK(m3::visibleRuns(out, 10, 50, 0.01, 90, 50, 0.0).size() == 1);
}

TEST(every_sight_can_be_seen_through_when_aiming) {
    // Every gun with its own sights, and with every optic it takes: just above the aim point the view is open.
    const int optics[] = {attach::NONE, attach::RED_DOT, attach::HOLO, attach::ACOG, attach::SCOPE4, attach::SCOPE6,
                          attach::SCOPE8, attach::IRON_SIGHTS, attach::MICRO_DOT, attach::LPVO, attach::REFLEX,
                          attach::PRISM_2X};
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        for (int optic : optics) {
            if (optic != attach::NONE && !attach::fits(w, optic)) {
                continue;
            }
            GameTest t;
            t.setMap({});
            t.profile().money = 100000;
            if (optic != attach::NONE && !t.profile().buyOrFit(w, optic)) {
                continue;
            }
            loadout::Loadout k;
            (loadout::def(w).primary ? k.primary : k.secondary) = w;
            t.applyKit(k);
            t.select(loadout::def(w).primary ? 0 : 1);
            const double open = t.aimOpenRadius();
            if (std::getenv("SIGHT_REPORT")) {
                std::printf("sight %-16s optic %2d  open %.0f\n", loadout::def(w).name, optic, open);
            }
            // (Before the fix the plate sights measured 4 to 18 here and the solid windows 4; the M24's small folding
            // frame sight is the lowest sound one, at 18.)
            CHECK_MSG(open >= 18, "%s with optic %d: the view is open only %.0f px above the aim point", loadout::def(w).name,
                      optic, open);
        }
    }
}

TEST(the_new_rifles_are_in_with_their_own_numbers) {
    using namespace loadout;
    struct Want { int id; const char* name; int mag; double rpm; int calibre; unsigned rails; bool mount; };
    const Want want[] = {
        {HK416, "HK416", 30, 850, inv::C_556, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER, false},
        {SCAR_H, "SCAR-H", 20, 600, inv::C_308, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER, false},
        {G36C, "G36C", 30, 750, inv::C_556, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER, false},
        {AKM, "AKM", 30, 600, inv::C_762X39, 0u, true},
        {AUG, "STEYR AUG", 30, 680, inv::C_556, attach::RAIL_TOP, false},
    };
    for (const Want& w : want) {
        const WeaponDef& d = def(w.id);
        CHECK_MSG(std::string(d.name) == w.name && d.primary, "%s", d.name);
        CHECK_MSG(d.magSize == w.mag, "%s mag %d", d.name, d.magSize);
        CHECK_MSG(std::fabs(60.0 / d.fireDelay - w.rpm) < 15, "%s %.0f rpm", d.name, 60.0 / d.fireDelay);
        CHECK_MSG(inv::calibreOf(w.id) == w.calibre, "%s calibre", d.name);
        CHECK_MSG(attach::nativeRails(w.id) == w.rails && attach::mountable(w.id) == w.mount, "%s rails", d.name);
        CHECK_MSG(gunmodel::hasModelFiles(w.id), "%s model", d.name);
        gunmodel::Params gp;
        gp.weapon = w.id;
        CHECK_MSG(gunmodel::build(gp).model.polys.size() > 2000, "%s model detail", d.name);
        for (int o = 0; o < WEAPON_COUNT; o++) {   // its own numbers: no two guns alike
            CHECK_MSG(o == w.id || def(o).damage != d.damage || def(o).fireDelay != d.fireDelay || def(o).magSize != d.magSize,
                      "%s same as %s", d.name, def(o).name);
        }
    }
    // The 7.62 rifles hit harder and kick more than the 5.56 ones.
    CHECK(def(SCAR_H).damage > def(HK416).damage && def(SCAR_H).recoil > def(HK416).recoil);
    CHECK(def(AKM).damage > def(AK).damage && def(AKM).recoil > def(AK).recoil);
    // The compact G36C comes up fastest; the AUG's long barrel is the most accurate of them.
    CHECK(def(AUG).spread < def(HK416).spread && def(AUG).spread < def(G36C).spread);
}

TEST(the_new_smgs_are_in_with_their_own_numbers) {
    using namespace loadout;
    struct Want { int id; const char* name; int mag; double rpm; int calibre; unsigned rails; int optic; };
    const Want want[] = {
        {MP7, "MP7A1", 30, 950, inv::C_46X30, attach::RAIL_TOP | attach::RAIL_SIDES, 0},
        {UMP45, "UMP45", 25, 600, inv::C_45ACP, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER, 0},
        {P90, "P90", 50, 900, inv::C_57X28, attach::RAIL_TOP | attach::RAIL_SIDES, 1},
        {VECTOR, "KRISS VECTOR", 25, 1200, inv::C_45ACP, attach::RAIL_TOP | attach::RAIL_UNDER, 0},
    };
    for (const Want& w : want) {
        const WeaponDef& d = def(w.id);
        CHECK_MSG(std::string(d.name) == w.name && d.primary && d.style == GunStyle::Smg, "%s", d.name);
        CHECK_MSG(d.magSize == w.mag, "%s mag %d", d.name, d.magSize);
        CHECK_MSG(std::fabs(60.0 / d.fireDelay - w.rpm) < 15, "%s %.0f rpm", d.name, 60.0 / d.fireDelay);
        CHECK_MSG(inv::calibreOf(w.id) == w.calibre, "%s calibre", d.name);
        CHECK_MSG(attach::nativeRails(w.id) == w.rails && traits(w.id).stockOptic == w.optic, "%s rails", d.name);
        CHECK_MSG(gunmodel::hasModelFiles(w.id), "%s model", d.name);
        for (int o = 0; o < WEAPON_COUNT; o++) {
            CHECK_MSG(o == w.id || def(o).damage != d.damage || def(o).fireDelay != d.fireDelay || def(o).magSize != d.magSize,
                      "%s same as %s", d.name, def(o).name);
        }
    }
    CHECK(def(VECTOR).recoil < def(UMP45).recoil);            // the Vector's recoil system
    CHECK(def(UMP45).noiseDb < def(MP7).noiseDb);             // subsonic .45
    CHECK(def(P90).magSize > def(SMG).magSize);
}

TEST(the_new_marksman_and_sniper_rifles_are_in_with_their_own_numbers) {
    using namespace loadout;
    struct Want { int id; const char* name; int mag; Action action; int calibre; unsigned rails; };
    const Want want[] = {
        {M110, "M110 SASS", 20, Action::SelfLoading, inv::C_308, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER},
        {SVD, "SVD DRAGUNOV", 10, Action::SelfLoading, inv::C_762X54R, attach::RAIL_TOP},
        {MK14, "MK 14 EBR", 20, Action::SelfLoading, inv::C_308, attach::RAIL_TOP | attach::RAIL_SIDES | attach::RAIL_UNDER},
        {AWM, "AWM", 5, Action::Bolt, inv::C_338, attach::RAIL_TOP | attach::RAIL_UNDER},
        {M82, "BARRETT M82", 10, Action::SelfLoading, inv::C_50BMG, attach::RAIL_TOP},
    };
    for (const Want& w : want) {
        const WeaponDef& d = def(w.id);
        CHECK_MSG(std::string(d.name) == w.name && d.primary && d.style == GunStyle::Sniper, "%s", d.name);
        CHECK_MSG(d.magSize == w.mag && traits(w.id).action == w.action, "%s", d.name);
        CHECK_MSG(inv::calibreOf(w.id) == w.calibre && attach::nativeRails(w.id) == w.rails, "%s", d.name);
        CHECK_MSG(traits(w.id).stockOptic == 2 && attach::effective(w.id, attach::Fit{}).scoped, "%s scope", d.name);
        CHECK_MSG(gunmodel::hasModelFiles(w.id), "%s model", d.name);
        CHECK_MSG(!attach::fits(w.id, attach::IRON_SIGHTS), "%s: no iron sights modelled", d.name);
        for (int o = 0; o < WEAPON_COUNT; o++) {
            CHECK_MSG(o == w.id || def(o).damage != d.damage || def(o).fireDelay != d.fireDelay || def(o).magSize != d.magSize,
                      "%s same as %s", d.name, def(o).name);
        }
    }
    // The semi-autos fire faster than the bolt guns; the .338 and .50 hit hardest.
    CHECK(def(M110).fireDelay < def(SNIPER).fireDelay && def(MK14).fireDelay < def(AWM).fireDelay);
    CHECK(def(AWM).damage > def(SNIPER).damage && def(M82).damage > def(AWM).damage && def(M82).recoil > def(AWM).recoil);
    // Iron sights are only offered on guns that have them modelled.
    for (int w = 0; w < WEAPON_COUNT; w++) {
        CHECK_MSG(attach::fits(w, attach::IRON_SIGHTS) == (w == M4 || w == SNIPER), "%s", def(w).name);
    }
}

TEST(the_new_shotguns_and_machine_guns_are_in_with_their_own_numbers) {
    using namespace loadout;
    struct Want { int id; const char* name; int mag; GunStyle style; bool shellFed; int calibre; unsigned rails; bool mount; };
    const Want want[] = {
        {M1014, "BENELLI M1014", 7, GunStyle::Shotgun, true, inv::C_12G, attach::RAIL_TOP, false},
        {SAIGA12, "SAIGA-12", 8, GunStyle::Shotgun, false, inv::C_12G, 0u, true},
        {PKM, "PKM", 100, GunStyle::Lmg, false, inv::C_762X54R, 0u, true},
        {RPK, "RPK", 75, GunStyle::Lmg, false, inv::C_762X39, 0u, true},
    };
    for (const Want& w : want) {
        const WeaponDef& d = def(w.id);
        CHECK_MSG(std::string(d.name) == w.name && d.primary && d.style == w.style, "%s", d.name);
        CHECK_MSG(d.magSize == w.mag && traits(w.id).shellFed == w.shellFed && traits(w.id).action == Action::SelfLoading,
                  "%s", d.name);
        CHECK_MSG(inv::calibreOf(w.id) == w.calibre && attach::nativeRails(w.id) == w.rails && attach::mountable(w.id) == w.mount,
                  "%s", d.name);
        CHECK_MSG(gunmodel::hasModelFiles(w.id), "%s model", d.name);
        for (int o = 0; o < WEAPON_COUNT; o++) {
            CHECK_MSG(o == w.id || def(o).damage != d.damage || def(o).fireDelay != d.fireDelay || def(o).magSize != d.magSize,
                      "%s same as %s", d.name, def(o).name);
        }
    }
    // The semi-auto shotguns cycle far faster than the pump; the Saiga reloads a whole magazine.
    CHECK(def(M1014).fireDelay < def(SHOTGUN).fireDelay * 0.5 && def(SAIGA12).pellets > 1 && def(M1014).pellets > 1);
    CHECK(def(PKM).damage > def(LMG).damage && def(PKM).moveSpeed < def(RPK).moveSpeed);
}

TEST(the_new_pistols_are_in_with_their_own_numbers) {
    using namespace loadout;
    struct Want { int id; const char* name; int mag; int calibre; unsigned rails; };
    const Want want[] = {
        {DEAGLE, "DESERT EAGLE", 7, inv::C_50AE, attach::RAIL_TOP | attach::RAIL_UNDER},
        {FIVESEVEN, "FIVE-SEVEN", 20, inv::C_57X28, attach::RAIL_UNDER},
        {USP, "USP45", 12, inv::C_45ACP, attach::RAIL_UNDER},
    };
    for (const Want& w : want) {
        const WeaponDef& d = def(w.id);
        CHECK_MSG(std::string(d.name) == w.name && !d.primary && d.style == GunStyle::Pistol, "%s", d.name);
        CHECK_MSG(d.magSize == w.mag && inv::calibreOf(w.id) == w.calibre && attach::nativeRails(w.id) == w.rails, "%s", d.name);
        CHECK_MSG(gunmodel::hasModelFiles(w.id), "%s model", d.name);
        gunmodel::Params gp;
        gp.weapon = w.id;
        const gunmodel::Result r = gunmodel::build(gp);
        CHECK_MSG(std::fabs(r.sight.y - r.sightHeight) < 1e-6, "%s sight line", d.name);
        for (int o = 0; o < WEAPON_COUNT; o++) {
            CHECK_MSG(o == w.id || def(o).damage != d.damage || def(o).fireDelay != d.fireDelay || def(o).magSize != d.magSize,
                      "%s same as %s", d.name, def(o).name);
        }
    }
    CHECK(def(DEAGLE).damage > def(REVOLVER).damage && def(DEAGLE).recoil > def(REVOLVER).recoil);
    CHECK(attach::Fit{}.canFit(DEAGLE, attach::RED_DOT));       // its top rail takes a red dot
    CHECK(!attach::Fit{}.canFit(USP, attach::RED_DOT));
}

TEST(the_saiga_reloads_a_magazine_and_only_pump_guns_pump) {
    using namespace loadout;
    CHECK(gunmodel::specMagKind(SAIGA12) != 5);          // a box magazine, not a tube
    CHECK(gunmodel::specMagKind(SHOTGUN) == 5 && gunmodel::specMagKind(M1014) == 5);
    GameTest t;
    t.setMap({});
    Loadout k;
    k.primary = SAIGA12;
    t.applyKit(k);
    t.me().mag[0] = 0;
    t.reloadKey();
    t.run(0.6, {});
    CHECK(!t.me().shellReload);                          // a magazine change, not shell by shell
    CHECK(t.viewPump() == 0);                            // and no pump stroke on a gun without one
}

TEST(gun_parts_shine_by_their_material) {
    std::vector<gltf::Tri> tris;
    CHECK(gltf::load("assets/models/guns/m4a1/body.glb", tris));
    float lo = 1, hi = 0;
    for (const gltf::Tri& t : tris) {
        lo = std::min(lo, t.gloss);
        hi = std::max(hi, t.gloss);
    }
    CHECK(hi > 0.4f);    // bright steel pins catch a sharp highlight
    CHECK(lo < 0.06f);   // the rubber butt pad and the polymer stock barely shine
}

TEST(imported_m4_keeps_baked_surface_colours) {
    std::vector<gltf::Tri> tris;
    CHECK(gltf::load("assets/models/guns/m4a1/body.glb", tris));
    CHECK_MSG(tris.size() > 5000, "%zu triangles", tris.size());
    int darkest = 255, lightest = 0, painted = 0;
    for (const gltf::Tri& t : tris) {
        painted += t.painted;
        const int luminance = (static_cast<int>(t.color.r) + t.color.g + t.color.b) / 3;
        darkest = std::min(darkest, luminance);
        lightest = std::max(lightest, luminance);
    }
    CHECK_MSG(painted > 5000, "%d painted triangles", painted);
    CHECK_MSG(lightest - darkest > 30, "colour range %d", lightest - darkest);
}

TEST(the_new_attachments_fit_where_they_should_and_change_the_gun) {
    using namespace attach;
    using loadout::M4; using loadout::AK; using loadout::SMG; using loadout::LMG; using loadout::M9;
    using loadout::MACHINE_PISTOL; using loadout::SNIPER;
    // Optics.
    CHECK(def(MICRO_DOT).slot == OPTIC && !magnifies(MICRO_DOT) && def(MICRO_DOT).adsSpeed > def(RED_DOT).adsSpeed);
    CHECK(def(LPVO).slot == OPTIC && magnifies(LPVO) && def(LPVO).adsFov < def(ACOG).adsFov);
    CHECK(Fit{}.canFit(LMG, MICRO_DOT) && Fit{}.canFit(LMG, LPVO) && !Fit{}.canFit(M9, LPVO));
    Fit mag;
    mag[OPTIC] = MICRO_DOT;                      // a magnifier goes behind a micro dot too
    CHECK(mag.canFit(LMG, MAGNIFIER_3X));
    // Laser, grips, muzzle, magazines.
    CHECK(def(PEQ15).slot == LASER && def(PEQ15).laser > 0 && fits(M4, PEQ15) && !fits(MACHINE_PISTOL, PEQ15));
    CHECK(def(HANDSTOP).slot == GRIP && def(STUBBY_GRIP).slot == GRIP && fits(M4, HANDSTOP) && fits(SMG, STUBBY_GRIP));
    CHECK(def(LINEAR_COMP).slot == MUZZLE && fits(M4, LINEAR_COMP) && def(LINEAR_COMP).firingVis < 1);
    CHECK(def(DRUM_MAG).slot == MAG && def(FAST_MAG).slot == MAG && fits(AK, DRUM_MAG) && !fits(SNIPER, DRUM_MAG));
    Fit drum;
    drum[MAG] = DRUM_MAG;
    CHECK(effective(AK, drum).magSize == 60 && effective(AK, drum).reloadTime > loadout::def(AK).reloadTime);
    Fit fast;
    fast[MAG] = FAST_MAG;
    CHECK(effective(AK, fast).reloadTime < loadout::def(AK).reloadTime * 0.85 && effective(AK, fast).magSize == loadout::def(AK).magSize);
    // Every new part with a model file loads it and adds geometry on the gun.
    for (int id : {MICRO_DOT, LPVO, PEQ15, HANDSTOP, STUBBY_GRIP, LINEAR_COMP}) {
        CHECK_MSG(attachmodel::get(id) != nullptr, "%s model", def(id).name);
        gunmodel::Params gp;
        gp.weapon = M4;
        const size_t before = gunmodel::build(gp).model.polys.size();
        gp.fit[def(id).slot] = id;
        gp.fit.clampMounts(M4);
        CHECK_MSG(gp.fit[def(id).slot] == id, "%s placed", def(id).name);
        CHECK_MSG(gunmodel::build(gp).model.polys.size() > before + 20 || def(id).slot == OPTIC, "%s drawn", def(id).name);
    }
}

TEST(the_outside_is_twice_as_big_with_terraced_hills_to_snipe_from) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 7, false);
        const IRect c = t.compoundRect();
        // The margins round the compound: 1600 on three sides, a 3584-deep field on the fourth.
        const int extraW = t.mapWidth() - c.width, extraH = t.mapHeight() - c.height;
        CHECK_MSG(extraW >= 3200 && extraH >= 3200 && std::max(extraW, extraH) >= 1600 + 3584, "layout %d: %d x %d", layout,
                  extraW, extraH);
        // Hills: a 0.6 top inside rings of rock each a small step lower (walked up, not jumped), some of them in the
        // side margins, not only in the field.
        const std::vector<IRect>& w = t.walls();
        const std::vector<float>& h = t.wallHeights();
        const std::vector<WallMat>& m = t.wallMats();
        auto within = [](const IRect& in, const IRect& out) {
            return in.x > out.x && in.y > out.y && in.x + in.width < out.x + out.width && in.y + in.height < out.y + out.height;
        };
        int hills = 0, sideHills = 0;
        for (size_t top = 0; top < w.size(); top++) {
            if (m[top] != WallMat::Rock || std::fabs(h[top] - 0.6f) > 1e-3f) {
                continue;
            }
            int rings = 0;
            for (size_t k = 0; k < w.size(); k++) {
                rings += m[k] == WallMat::Rock && h[k] < 0.59f && within(w[top], w[k]) && h[k] > 0.0f;
            }
            if (rings >= 6) {
                hills++;
                CHECK_MSG(!c.intersects(w[top]), "layout %d: a hill inside the compound", layout);
                // The field is on the side with the widest margin.
                const int mt = c.y, mb = t.mapHeight() - c.y - c.height, ml = c.x, mr = t.mapWidth() - c.x - c.width;
                const int fs = std::max({mt, mb, ml, mr}) == mt ? 0 : std::max({mb, ml, mr}) == mb ? 2 : std::max(ml, mr) == ml ? 3 : 1;
                const bool field = fs == 0 ? w[top].y + w[top].height < c.y
                                 : fs == 2 ? w[top].y > c.y + c.height
                                 : fs == 3 ? w[top].x + w[top].width < c.x : w[top].x > c.x + c.width;
                sideHills += field ? 0 : 1;
            }
        }
        CHECK_MSG(hills >= 4, "layout %d: %d hills", layout, hills);
        CHECK_MSG(sideHills >= 1, "layout %d: no hill in the side margins", layout);
    }
}

TEST(close_soldiers_are_far_more_detailed_and_far_ones_cheap) {
    SoldierPose pose;
    pose.raise = 1;
    pose.armed = false;   // the figure itself (the rifle is its own model, detailed already)
    const SoldierLook look = lookFromProfile(Profile{});
    const size_t far = buildSoldierModel(pose, look, 0).polys.size();
    const size_t mid = buildSoldierModel(pose, look, 1).polys.size();
    const size_t near = buildSoldierModel(pose, look, 2).polys.size();
    std::printf("    soldier polys: far %zu, mid %zu, near %zu\n", far, mid, near);
    CHECK(near >= mid * 4);        // the MPFB face raised the middle LOD and the lofted limbs (#411) cost little up
                                   // close; close still has four times its detail
    CHECK(mid > far && far < near / 10);   // and the far one stays cheap
    // The level is picked by size on screen.
    CHECK(soldierDetailFor(40) == 0 && soldierDetailFor(100) == 1 && soldierDetailFor(220) == 1 && soldierDetailFor(420) == 2);
}

// Soldier limbs are lofted meshes, not pipes (#411): closed and outward-facing in every pose, the knee and elbow
// sharing one ring so a bent joint has no gap, and cheap at every distance.
TEST(soldier_limbs_are_closed_shaped_meshes_within_budget) {
    using m3::V3;
    struct Pose {
        V3 root, joint, end;
    };
    const double l = 0.222;
    // Straight, bent at a right angle, and folded deep as in a crouch.
    const Pose poses[] = {{{0, 0.5, 0}, {0, 0.5 - l, 0}, {0, 0.5 - 2 * l, 0}},
                          {{0, 0.5, 0}, {0, 0.5 - l * 0.7, l * 0.7}, {0, 0.5 - l * 1.4, 0}},
                          {{0, 0.3, 0}, {0, 0.3 + l * 0.17, l * 0.98}, {0, 0.3 - l * 0.17, 0.1}}};
    const size_t budget[3] = {36, 64, 168};
    for (int arm = 0; arm < 2; arm++) {
        for (int detail = 0; detail <= 2; detail++) {
            for (const Pose& p : poses) {
                const m3::Model m = buildSoldierLimb(arm != 0, p.root, p.joint, p.end, V3{0, 0, 1}, detail);
                CHECK_MSG(m.polys.size() <= budget[detail], "arm %d detail %d: %zu faces", arm, detail, m.polys.size());
                // Every directed edge once, its reverse once: closed, no boundary, consistently wound.
                auto key = [](V3 a) {
                    return std::make_tuple(std::llround(a.x * 1e7), std::llround(a.y * 1e7), std::llround(a.z * 1e7));
                };
                std::map<std::pair<decltype(key(V3{})), decltype(key(V3{}))>, int> edges;
                double volume = 0;
                for (const m3::Poly3& f : m.polys) {
                    for (int i = 0; i < f.n; i++) {
                        edges[{key(f.p[i]), key(f.p[(i + 1) % f.n])}]++;
                    }
                    for (int i = 1; i + 1 < f.n; i++) {
                        volume += m3::dot(f.p[0], m3::cross(f.p[i], f.p[i + 1])) / 6;
                    }
                }
                int open = 0;
                for (const auto& e : edges) {
                    const auto back = edges.find({e.first.second, e.first.first});
                    open += e.second != 1 || back == edges.end() || back->second != 1;
                }
                CHECK_MSG(open == 0, "arm %d detail %d: %d open or doubled edges", arm, detail, open);
                CHECK_MSG(volume > 0.0005, "arm %d detail %d: volume %.5f (inside out?)", arm, detail, volume);
                // Shaped, not a pipe: the straight limb is a quarter again as wide somewhere as at its far end (ankle,
                // wrist).
                if (&p != &poses[0]) {
                    continue;
                }
                const V3 d2 = m3::normalized(p.end - p.joint);
                const double lower = m3::length(p.end - p.joint);
                double minR = 0, maxR = 0;
                for (const m3::Poly3& f : m.polys) {
                    for (int i = 0; i < f.n; i++) {
                        const double r = std::fabs(f.p[i].x - p.root.x);   // half width across the hinge (x)
                        maxR = std::max(maxR, r);
                        if (m3::dot(f.p[i] - p.joint, d2) >= lower - 1e-9) {
                            minR = std::max(minR, r);
                        }
                    }
                }
                CHECK_MSG(maxR > minR * 1.25 && minR > 0.01, "arm %d detail %d: widths %.3f..%.3f", arm, detail, minR, maxR);
            }
        }
    }
}

TEST(the_outside_has_ground_detail_clutter_and_lamps) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 9, false);
        CHECK_MSG(t.paintCount(kPaintGrass) > 200, "layout %d grass %d", layout, t.paintCount(kPaintGrass));
        CHECK_MSG(t.paintCount(kPaintGravel) > 30, "layout %d gravel", layout);
        CHECK_MSG(t.paintCount(kPaintPuddle) > 10, "layout %d puddles", layout);
        CHECK_MSG(t.paintCount(kPaintPath) > 60, "layout %d path", layout);
        const IRect c = t.compoundRect();
        const std::vector<IRect>& w = t.walls();
        const std::vector<WallMat>& m = t.wallMats();
        const std::vector<float>& h = t.wallHeights();
        int clutter = 0, lamps = 0;
        for (size_t i = 0; i < w.size(); i++) {
            const bool outside = !c.intersects(w[i]);
            const bool small = w[i].width <= 80 && w[i].height <= 80;
            if (outside && small && h[i] <= 0.25f && (m[i] == WallMat::Crate || m[i] == WallMat::Barrel || m[i] == WallMat::Rock)) {
                clutter++;   // pallets, tyres, rubble: low enough to step or jump over
            }
            if (outside && m[i] == WallMat::Lamp) {
                lamps++;
            }
        }
        CHECK_MSG(clutter >= 12, "layout %d clutter %d", layout, clutter);
        CHECK_MSG(lamps >= 4, "layout %d lamps %d", layout, lamps);
    }
}

TEST(batch_3_4_review_fixes) {
    using namespace loadout;
    // A micro red dot on a Desert Eagle is the small slide sight, not a rifle scope.
    gunmodel::Params gp;
    gp.weapon = DEAGLE;
    gp.fit[attach::OPTIC] = attach::MICRO_DOT;
    const gunmodel::Result r = gunmodel::build(gp);
    CHECK_MSG(r.sightHeight < 0.08, "sight %.3f", r.sightHeight);
    // The LPVO steps through its powers with the wheel and starts at the low end; at full power it is below the 6x.
    CHECK(attach::def(attach::LPVO).adsFov > attach::def(attach::SCOPE6).adsFov);
    GameTest t;
    t.setMap({});
    t.profile().attOwned |= uint64_t{1} << attach::LPVO;
    t.profile().fit[M4] = attach::Fit{};
    t.profile().fit[M4][attach::OPTIC] = attach::LPVO;
    Loadout k;
    t.applyKit(k);
    t.setAds(1);
    const double low = t.scopeMul();
    t.game.adjustScopeZoom(1);
    t.game.adjustScopeZoom(1);
    const double high = t.scopeMul();
    CHECK_MSG(low > high * 1.5 && t.wdef().adsFov * low >= 0.99, "low %.2f high %.2f", low, high);
    // Middle-distance soldiers carry the plain rifle, not the first-person model.
    SoldierPose armed;
    armed.raise = 1;
    SoldierPose bare = armed;
    bare.armed = false;
    const SoldierLook look = lookFromProfile(Profile{});
    CHECK(buildSoldierModel(armed, look, 1).polys.size() - buildSoldierModel(bare, look, 1).polys.size() < 400);
    // Clutter tyres never explode.
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest g(layout, 9, false);
        const IRect c = g.compoundRect();
        for (size_t i = 0; i < g.walls().size(); i++) {
            if (!c.intersects(g.walls()[i]) && g.wallMats()[i] == WallMat::Barrel && g.wallHeights()[i] < 0.2f) {
                CHECK_MSG(!materials::explosive(WallMat::Barrel, g.wallTints()[i]), "layout %d: an explosive tyre", layout);
            }
        }
    }
}

TEST(gun_surfaces_have_texture_by_material) {
    // A flat panel facing the camera: plain is one colour; brushed, stippled, wood and anodised are not.
    auto spread = [](int surface) {
        m3::Model m;
        m.box({-0.05, -0.05, 0.0}, {0.05, 0.05, 0.01}, RGBA(120, 120, 120));
        for (m3::Poly3& q : m.polys) {
            q.surface = static_cast<uint8_t>(surface);
        }
        m3::Xform xf;
        xf.t = {0, 0, 0.3};
        m3::Camera cam;
        cam.f = 600;
        cam.cx = 200;
        cam.cy = 200;
        m3::Light light;
        light.perPixel = true;
        m3::RasterOut out;
        CHECK(m3::rasterize(m, xf, cam, light, 400, 400, nullptr, 1.0, out));
        int lo = 255, hi = 0;
        for (uint32_t px : out.rgba) {
            if ((px >> 24) == 255) {
                const int r = static_cast<int>(px & 255);
                lo = std::min(lo, r);
                hi = std::max(hi, r);
            }
        }
        return hi - lo;
    };
    const int plain = spread(0);
    CHECK_MSG(plain <= 6, "plain %d", plain);
    for (int s = 1; s <= 4; s++) {
        CHECK_MSG(spread(s) > plain + 8, "surface %d spread %d", s, spread(s));
    }
    // The model files say which surface each part has.
    std::vector<gltf::Tri> tris;
    CHECK(gltf::load("assets/models/guns/m4a1/body.glb", tris));
    bool brushed = false, stipple = false;
    for (const gltf::Tri& t : tris) {
        brushed = brushed || t.surface == 1;
        stipple = stipple || t.surface == 2;
    }
    CHECK(brushed && stipple);
}

TEST(batch_3_last_attachments_and_the_drum) {
    using namespace attach;
    using loadout::M4; using loadout::AK; using loadout::LMG; using loadout::SNIPER;
    CHECK(def(REFLEX).slot == OPTIC && !magnifies(REFLEX) && def(REFLEX).adsSpeed > 1.05);
    CHECK(def(PRISM_2X).slot == OPTIC && magnifies(PRISM_2X) && def(PRISM_2X).adsFov > def(ACOG).adsFov);
    CHECK(def(FOLDING_GRIP).slot == GRIP && def(TRIPLE_BRAKE).slot == MUZZLE && def(LIGHT_XL).slot == LIGHT);
    CHECK(def(POLYMER_MAG).slot == MAG && def(LAM).slot == LASER && def(LIGHT_XL).laser == 4 && def(LAM).laser == 1);
    CHECK(Fit{}.canFit(LMG, REFLEX) && Fit{}.canFit(LMG, PRISM_2X) && !fits(SNIPER, PRISM_2X));
    Fit dot;
    dot[OPTIC] = REFLEX;
    CHECK(dot.canFit(LMG, MAGNIFIER_3X));   // a magnifier goes behind a reflex sight too
    Fit poly;
    poly[MAG] = POLYMER_MAG;
    CHECK(effective(AK, poly).reloadTime < loadout::def(AK).reloadTime && effective(AK, poly).magSize == loadout::def(AK).magSize);
    for (int id : {REFLEX, PRISM_2X, FOLDING_GRIP, TRIPLE_BRAKE, LIGHT_XL, LAM, DRUM_MAG}) {
        CHECK_MSG(attachmodel::get(id) != nullptr, "%s model", def(id).name);
    }
    // The drum is drawn in place of the gun's own magazine.
    gunmodel::Params gp;
    gp.weapon = AK;
    const size_t plain = gunmodel::build(gp).model.polys.size();
    gp.fit[MAG] = DRUM_MAG;
    CHECK(gunmodel::build(gp).model.polys.size() > plain + 200);
    // The high-output light is drawn with its own model.
    gunmodel::Params lp;
    lp.weapon = M4;
    lp.fit[LIGHT] = FLASHLIGHT;
    lp.fit.clampMounts(M4);
    const size_t small = gunmodel::build(lp).model.polys.size();
    lp.fit[LIGHT] = LIGHT_XL;
    lp.fit.clampMounts(M4);
    CHECK(lp.fit[LIGHT] == LIGHT_XL && gunmodel::build(lp).model.polys.size() != small);
}

TEST(you_walk_up_low_steps_and_gentle_slopes_without_jumping) {
    GameTest t;
    // A gentle slope: rings of rock each a small step above the last, up to a vantage height.
    std::vector<IRect> rings;
    std::vector<float> heights;
    for (int k = 0; k < 8; k++) {
        rings.push_back({1100 + k * 40, 700, 1000 - k * 80, 600});
        heights.push_back(0.06f * (k + 1));
    }
    t.setMap(rings, {}, ZoneType::Field, heights);
    t.placePlayer(1000, 1000, 0);
    InputState go;
    go.forward = true;
    t.run(3.0, go);                        // walk straight up it, no jump
    CHECK_MSG(t.jumpH() > 0.45, "only up to %.2f", t.jumpH());
    // A step too tall to walk up (a crate) still needs a jump.
    GameTest c;
    c.setMap({{1100, 900, 120, 300}}, {}, ZoneType::Street, {0.2f});
    c.placePlayer(1000, 1000, 0);
    c.run(1.5, go);
    CHECK(c.player().x < 1090 && c.jumpH() == 0);
}

TEST(mist_hides_you_only_when_it_is_out_and_only_on_lines_through_it) {
    GameTest t;
    t.setMap({});
    t.addMist(2000, 1500, 300);
    t.setEnv(env::DAY, env::CLEAR);
    CHECK(t.mistCover(1500, 1500, 2600, 1500) == 0);          // a clear day burns it off
    t.setEnv(env::NIGHT, env::CLEAR);
    const double middle = t.mistCover(1500, 1500, 2600, 1500);
    const double edge = t.mistCover(1500, 1760, 2600, 1760);
    CHECK_MSG(middle > 0.45 && middle <= bal::MIST_MAX, "through the middle %.2f", middle);
    CHECK(edge > 0 && edge < middle);
    CHECK(t.mistCover(1500, 1900, 2600, 1900) == 0);           // passes by it
    CHECK(t.mistCover(1500, 1500, 1650, 1500) == 0);           // stops short of it
    const double half = t.mistCover(1500, 1500, 2000, 1500);   // ends in its middle
    CHECK(half > 0 && half < middle);
    t.setEnv(env::DAY, env::FOG);
    CHECK(t.mistCover(1500, 1500, 2600, 1500) > 0.45);
}

TEST(classic_mist_and_lamp_dust_are_clipped_by_the_wall_depth) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.setEnv(env::NIGHT, env::CLEAR);
    t.addMist(1200, 1000, 250);  // rim crosses the eye
    for (int kind = 0; kind < 2; ++kind) {
        if (kind) {
            t.setMap({});
            t.placePlayer(1000, 1000, 0);
            t.setCeilingLamp(1150, 1000, 260);
        }
        const auto mesh = t.atmosphere();
        std::vector<uint32_t> pixels(320 * 240);
        std::vector<float> depth(pixels.size(), 1);
        auto draw = [&]() {
            classic::atmosphere(mesh, 1000, 1000, 90, 0, 200, 120, 320, 240, depth.data(), pixels.data());
            return std::count_if(pixels.begin(), pixels.end(), [](uint32_t p) { return p != 0; });
        };
        CHECK(draw() == 0);
        std::fill(depth.begin(), depth.end(), 1000);
        CHECK(draw() > 0);
    }
}

TEST(mist_is_drawn_as_soft_layers_only_when_it_is_out) {
    w3d::MeshData d;
    d.veilDisc(100, 100, 5, 50, 12, 0xc0c0c0, 60);
    CHECK(d.v.size() == 1 + 12 * 2 && d.idx.size() == 12 * 9);
    CHECK(d.v[0].a == 60 && d.v[1].a == 60 && d.v[2].a == 0);   // full cover inside, nothing at the rim
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.addMist(1500, 1000, 300);
    t.setEnv(env::DAY, env::CLEAR);
    CHECK(t.veilVerts() == 0);
    t.setEnv(env::NIGHT, env::CLEAR);
    CHECK(t.veilVerts() >= 4 * 41);
}

TEST(rolling_grenade_light_tracks_the_visible_model) {
    constexpr int size = 240;
    for (int kind : {loadout::UTIL_FRAG, loadout::UTIL_FLASH, loadout::UTIL_DECOY}) {
        for (int i = 0; i < 8; ++i) {
            m3::V3 light;
            m3::RasterOut out;
            CHECK(gunmodel::rasterGrenade(kind, 120, 120, 50, i * 3.141592653589793 / 4, 1, size, size,
                                          nullptr, out, &light));
            const int x = static_cast<int>(light.x) - out.x0, y = static_cast<int>(light.y) - out.y0;
            CHECK(x >= 0 && x < out.w && y >= 0 && y < out.h && (out.rgba[y * out.w + x] >> 24) != 0);
            if (i == 2) CHECK(light.x < 120);
            if (i == 6) CHECK(light.x > 120);
        }
    }
}

// #50: a grenade in the world is hidden where scenery is nearer and fades into the fog, like a soldier there.
TEST(grenade_models_in_the_world_take_the_depth_test_and_the_fog) {
    CHECK(gunmodel::grenadeModel(loadout::UTIL_FRAG) != nullptr);
    const int W = cfg::WIDTH, H = cfg::HEIGHT;
    auto drawn = [&](const gunmodel::GrenadeInWorld* w, m3::RasterOut& out) {
        int n = 0;
        if (gunmodel::rasterGrenade(loadout::UTIL_FRAG, 600, 400, 30, 0.3, 1.0, W, H, w, out)) {
            for (uint32_t px : out.rgba) n += (px >> 24) != 0;
        }
        return n;
    };
    m3::RasterOut out;
    const int menu = drawn(nullptr, out);   // a menu picture: no world
    CHECK(menu > 500);
    std::vector<float> scene(size_t(W) * H, 1e9f);
    gunmodel::GrenadeInWorld w;
    w.sceneDepth = scene.data();
    w.depth = 400;
    CHECK(drawn(&w, out) == menu);          // open floor all round: all of it shows
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < 600; ++x) scene[size_t(y) * W + x] = 250;   // a crate edge nearer than it over the left half
    const int half = drawn(&w, out);
    CHECK(half > 0 && half < menu * 3 / 4);
    std::fill(scene.begin(), scene.end(), 250.0f);                      // a wall in front of all of it
    CHECK(drawn(&w, out) == 0);
    std::fill(scene.begin(), scene.end(), 1e9f);
    w.haze = 1.0;
    w.fog = RGBA(150, 165, 182);
    CHECK(drawn(&w, out) == menu);
    for (uint32_t px : out.rgba) {
        if ((px >> 24) != 0) CHECK((px & 0xFFFFFF) == (182u << 16 | 165u << 8 | 150u));
    }

    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.setEnv(env::DAY, env::FOG);
    const gunmodel::GrenadeInWorld nearG = t.grenadeInWorld(1100, 1000, 0.05, 100, true);
    const gunmodel::GrenadeInWorld farG = t.grenadeInWorld(3000, 1000, 0.05, 2000, true);
    CHECK(nearG.haze < farG.haze && farG.haze > 0.1 && nearG.sceneDepth != nullptr && nearG.depth == 100);
    CHECK(t.grenadeInWorld(1100, 1000, 0.05, 100, false).sceneDepth == nullptr);
    t.addMist(1500, 1000, 300);
    CHECK(t.grenadeInWorld(2000, 1000, 0.05, 1000, true).haze > t.grenadeInWorld(1000, 2000, 0.05, 1000, true).haze);
}

// #187: dust motes hang only in a lamp's beam, near the eye but not on it, as soft dots tinted by the room light.
TEST(dust_motes_show_only_inside_a_lamps_beam_and_a_few_metres_away) {
    CHECK(dust::cover(60, dust::coneRadius(60) + 1, 300, 150) == 0);   // beside the beam
    CHECK(dust::cover(60, 0, 300, 150) > 0.5);                          // on its axis
    CHECK(dust::cover(60, 0, 300, bal::DUST_FAR_FADE + 1) == 0);        // beyond about 6 m
    CHECK(dust::cover(60, 0, 300, 20) == 0);                            // right in front of the eye
    CHECK(dust::cover(-5, 0, 300, 150) == 0);                           // above the fixture
    CHECK(dust::cover(20, 0, 300, 150) > dust::cover(120, 0, 300, 150)); // brightest near the lamp

    auto motes = [](env::Time time, double lampX, double& red) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1000, 0);
        t.setEnv(time, env::CLEAR);
        t.setCeilingLamp(lampX, 1000, 260);
        const w3d::MeshData m = t.atmosphere();
        int centres = 0, rims = 0;
        red = 0;
        for (const w3d::Vert& v : m.v) {
            if (v.a == 0) {
                ++rims;
                continue;
            }
            ++centres;
            red = std::max(red, double(v.r));
            const double below = (cfg::WALL_WORLD_HEIGHT - 14) - v.z;
            CHECK_MSG(below > 0 && std::hypot(v.x - lampX, v.y - 1000) <= dust::coneRadius(below) + 4, "mote at %.0f %.0f %.0f", v.x, v.y, v.z);
            CHECK(std::hypot(v.x - 1000, v.y - 1000) <= bal::DUST_FAR_FADE);
            CHECK(v.a <= bal::DUST_ALPHA && v.glow == 0);
        }
        CHECK(rims == centres * 6);   // a soft round dot: the rim fades to nothing
        return centres;
    };
    double dayRed = 0, nightRed = 0, farRed = 0;
    CHECK(motes(env::DAY, 1150, dayRed) > 0);
    CHECK(motes(env::NIGHT, 1150, nightRed) > 0);
    CHECK(nightRed < dayRed && dayRed < 240);    // never pure white, dimmer at night
    CHECK(motes(env::DAY, 1700, farRed) == 0);   // a lamp across the hall: none
}

TEST(a_soldier_looking_through_mist_is_slower_to_spot_you) {
    auto spotTime = [](bool withMist, bool high = false) {
        GameTest t;
        if (high) {
            t.setMap({{1660, 960, 80, 80}}, {}, ZoneType::Field, {0.4f});   // a crate to stand on, above the mist
        } else {
            t.setMap({});
        }
        t.setEnv(env::DUSK, env::CLEAR);
        if (withMist) {
            t.addMist(1350, 1000, 220);
        }
        t.addEnemy(1000, 1000, 0, bal::Personality::Cautious);
        t.placePlayer(1700, 1000, cfg::kPi);
        InputState still;
        double s = 0;
        while (s < 12 && !t.enemy(0).aw.atLeast(AwareState::Alert)) {
            t.setHealth(100);
            t.run(0.05, still);
            s += 0.05;
        }
        return s;
    };
    const double clear = spotTime(false), misty = spotTime(true);
    CHECK_MSG(misty > clear * 1.3, "clear %.2f s, through mist %.2f s", clear, misty);
    // Standing up on something above the mist, you are as plain to see as on a clear night.
    const double highClear = spotTime(false, true), highMisty = spotTime(true, true);
    CHECK_MSG(std::fabs(highMisty - highClear) < 0.3, "high: clear %.2f s, mist %.2f s", highClear, highMisty);
}

TEST(generated_open_country_has_mist_banks_and_floodlights_round_the_compound) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 7, false);
        const IRect c = t.compoundRect();
        if (c.width <= 0) {
            continue;
        }
        CHECK_MSG(t.mist().size() >= 4, "layout %d: %zu banks", layout, t.mist().size());
        CHECK_MSG(t.floodLights() >= 3, "layout %d: %d floodlights", layout, t.floodLights());
        for (const auto& m : t.mist()) {
            const double cx = std::clamp(m.x, double(c.x), double(c.x + c.width));
            const double cy = std::clamp(m.y, double(c.y), double(c.y + c.height));
            CHECK(std::hypot(m.x - cx, m.y - cy) >= m.r);
            CHECK(m.x - m.r > 0 && m.y - m.r > 0 && m.x + m.r < t.mapWidth() && m.y + m.r < t.mapHeight());
        }
    }
}

TEST(you_walk_down_a_slope_without_stalling_or_loud_landings) {
    GameTest t;
    std::vector<IRect> rings;
    std::vector<float> heights;
    for (int k = 0; k < 8; k++) {
        rings.push_back({1100 + k * 40, 700, 1000 - k * 80, 600});
        heights.push_back(0.06f * (k + 1));
    }
    t.setMap(rings, {}, ZoneType::Field, heights);
    t.placePlayer(1600, 1000, cfg::kPi);   // on the top ring, facing down the slope
    InputState still;
    t.run(0.2, still);
    CHECK(t.jumpH() > 0.47);
    InputState go;
    go.forward = true;
    go.crouch = true;
    double lastX = t.player().x;
    int stuck = 0;
    bool landed = false;
    for (int i = 0; i < 300 && t.player().x > 1000; i++) {
        t.run(1.0 / 30, go);
        if (i > 10 && t.player().x >= lastX - 0.5) {
            stuck++;
        }
        landed = landed || t.noiseLabel() == "LANDING";
        lastX = t.player().x;
    }
    CHECK_MSG(stuck == 0, "stalled %d frames", stuck);
    CHECK(!landed);
    CHECK(t.jumpH() < 0.07);
}

TEST(water_is_never_walked_onto_even_though_it_is_low) {
    GameTest t;
    t.setMap({{1100, 700, 600, 600}}, {}, ZoneType::Street, {0.05f});
    t.setWallMat(4, WallMat::Water);
    t.placePlayer(1000, 1000, 0);
    InputState go;
    go.forward = true;
    t.run(1.5, go);
    CHECK(t.player().x < 1090);
    CHECK(t.jumpH() == 0);
}

TEST(a_prop_too_tall_to_stand_on_blocks_the_jump) {
    GameTest t;
    t.setMap({{1100, 900, 120, 300}}, {}, ZoneType::Street, {0.9f});
    t.placePlayer(1000, 1000, 0);
    InputState go;
    go.forward = true;
    t.jumpKey();
    t.run(1.5, go);
    CHECK(t.player().x < 1090);
    CHECK(t.jumpH() == 0);
}

TEST(the_laser_can_be_switched_off_and_grenades_go_further) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    t.profile().money = 1000;
    t.profile().buyOrFit(M4, attach::LASER_RED);
    Loadout k;
    t.applyKit(k);
    CHECK(t.laserOn());
    t.laserKey();
    CHECK(!t.laserOn());
    t.laserKey();
    CHECK(t.laserOn());
    CHECK(t.thrownSpeed() > 760);                      // a long throw (it used to be 520)
    // Third person: with empty hands the camera sits dead behind the soldier, so it is the point of rotation.
    GameTest c;
    c.setMap({});
    c.placePlayer(1500, 1500, 0);
    c.camera();
    c.holster();
    CHECK(std::fabs(c.eyeNow().y - 1500) < 1.0);
    c.holster();                                       // armed again: over the shoulder
    CHECK(std::fabs(c.eyeNow().y - 1500) > 20);
    c.orbit(300, 0);                                   // swung round: centred again, wherever it points
    const Vec2 e = c.eyeNow();
    const double r = std::hypot(e.x - 1500, e.y - 1500);
    CHECK(std::fabs(r - 380) < 2.0);                   // exactly the camera distance from the soldier
}

TEST(crouched_shots_hit_at_every_range_like_standing_ones) {
    auto damage = [](double dist, bool crouch) {
        GameTest t;
        t.setMap({});
        t.placePlayer(500, 1000, 0);
        t.addEnemy(500 + dist, 1000, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        InputState in;
        in.crouch = crouch;
        t.run(0.6, in);
        t.shoot();
        t.run(1.5, in);
        return 1000 - t.enemy(0).health;
    };
    for (double dist : {80.0, 200.0, 500.0, 900.0, 1500.0, 2200.0, 3000.0}) {
        CHECK_MSG(damage(dist, true) > 0, "crouched, %.0f units away: no hit", dist);
        CHECK_MSG(damage(dist, false) > 0, "standing, %.0f units away: no hit", dist);
    }
}

TEST(a_medkit_heals_you_over_a_few_seconds_and_getting_hit_does_not_stop_it) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    CHECK(t.medkits() == 2);                            // two come with you by default
    t.medkit();
    CHECK(t.healT() == 0);                              // full health: nothing to do
    t.setHealth(30);
    t.medkit();
    CHECK(t.healT() > 1.9);
    t.run(1.0);
    CHECK(t.player().health == 30 && t.healT() > 0.5);  // not instant
    t.run(1.5);
    CHECK(t.player().health == 100 && t.medkits() == 1 && t.healT() == 0);
    // It cannot take you past full, and uses one medkit.
    t.setHealth(70);
    t.medkit();
    t.run(2.2);
    CHECK(t.player().health == 100 && t.medkits() == 0);
    t.setHealth(40);
    t.medkit();
    CHECK(t.healT() == 0);                              // none left
    // Getting hit does not break it off: the full 75 lands on what is left (50, hit down to 10, ends at 85).
    GameTest u;
    u.setMap({});
    u.placePlayer(1000, 1000, 0);
    u.setHealth(50);
    u.medkit();
    u.run(1.0);
    u.setHealth(10);
    u.run(0.3);
    CHECK(u.healT() > 0 && u.medkits() == 2);
    u.run(1.0);
    CHECK(u.healT() == 0 && u.medkits() == 1 && std::fabs(u.player().health - 85) < 1e-9);
    // A real round mid-treatment does not stop it either.
    GameTest h;
    h.setMap({});
    h.placePlayer(1000, 1000, 0);
    h.setHealth(40);
    h.medkit();
    h.run(1.0);
    h.hit(10);
    h.run(0.3);
    CHECK(h.healT() > 0 && h.player().health < 40);
    const double left = h.player().health;
    h.run(1.0);
    CHECK(h.healT() == 0 && h.medkits() == 1 && std::fabs(h.player().health - std::min(100.0, left + bal::MEDKIT_HEAL)) < 1e-9);
    // While treating: no firing, slow walking.
    GameTest v;
    v.setMap({});
    v.placePlayer(1000, 1000, 0);
    v.setHealth(50);
    v.medkit();
    const int mag = v.player().mag[0];
    v.shoot();
    CHECK(v.player().mag[0] == mag);
    InputState go;
    go.forward = true;
    v.run(1.0, go);
    const double healing = v.player().x - 1000;
    GameTest w;
    w.setMap({});
    w.placePlayer(1000, 1000, 0);
    w.run(1.0, go);
    CHECK(healing < (w.player().x - 1000) * 0.85);
    // The number brought comes from the loadout.
    GameTest k;
    k.setMap({});
    loadout::Loadout kit;
    kit.medkits = 3;
    k.applyKit(kit);
    CHECK(k.medkits() == 3);
}

TEST(rounds_follow_the_crosshair_up_and_down) {
    auto damage = [](double pitch) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1200, 1000, 0);
        t.addEnemy(2200, 1000, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        t.player().pitch = pitch;
        t.shoot();
        t.run(0.6);
        return 1000 - t.enemy(0).health;
    };
    CHECK(damage(0.0) > 0);        // level: hits the man ahead
    CHECK(damage(0.3) == 0);       // aimed at the ceiling: sails over his head
    CHECK(damage(-0.3) == 0);      // aimed at the floor: into the dirt in front of him
}

TEST(maps_have_breakable_props) {
    int cardboard = 0, coolers = 0, crates = 0, explosive = 0, breakable = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (size_t i = 0; i < m.wallMat.size(); i++) {
                cardboard += m.wallMat[i] == WallMat::Cardboard;
                coolers += m.wallMat[i] == WallMat::Cooler;
                crates += m.wallMat[i] == WallMat::Crate;
                explosive += materials::explosive(m.wallMat[i], m.wallTint[i]);
                breakable += materials::hitPoints(m.wallMat[i]) > 0;
            }
        }
    }
    std::printf("    breakable over 12 maps: %d of which %d cardboard, %d coolers, %d crates, %d explosive drums\n",
                breakable, cardboard, coolers, crates, explosive);
    CHECK(cardboard > 10 && coolers > 3 && crates > 20 && explosive > 2);
}

// A destroyed crate leaves its wreck on the floor (drawn, but not in the way), and its pieces fly for a second or more
// (#170).
TEST(a_destroyed_crate_leaves_wreckage_that_does_not_block) {
    GameTest t;
    t.setMap({{1500, 1500, 60, 60}});
    t.setProp(4, WallMat::Crate);
    t.placePlayer(1000, 1800, 0);
    w3d::MeshData before;
    t.syncDynamicMeshInto(before);
    t.particles().clear();
    t.destroyWallAt(4);
    CHECK(t.wreckCount() == 1);
    w3d::MeshData after;
    t.syncDynamicMeshInto(after);
    CHECK(after.v.size() > before.v.size());
    CHECK(t.isFree(1530, 1530, 22));
    double longest = 0;
    for (const Particle& p : t.particles()) longest = std::max(longest, p.life);
    CHECK(longest >= 1.0);
}

TEST(shooting_a_crate_pocks_it_with_holes_but_never_blows_it_apart) {
    GameTest t;
    placeProp(t, WallMat::Crate, {1700, 1000, 90, 90});
    t.placePlayer(1200, 1045, 0);
    CHECK(!t.isFree(1745, 1045, 20));            // solid
    // One round leaves one hole going in and one coming out the far side: never a decal for the strike on top of
    // the entry hole, or a second strike from the next frame starting inside the crate.
    aimLow(t, 500);
    t.shoot();
    t.run(0.3);
    CHECK_MSG(t.holesOn(4) == 2, "%zu decals on the crate from one round", t.holesOn(4));
    for (int shots = 1; shots < 12; shots++) {
        aimLow(t, 500);
        t.shoot();
        t.run(0.3);
    }
    CHECK(t.hp(4) > 0);                          // still standing after a dozen rounds
    CHECK(!t.isFree(1745, 1045, 20));
    CHECK(t.wallH(4) > 0.0f);
    CHECK(t.holesOn(4) > 0);                     // but full of holes
    // A grenade still breaks it apart.
    t.explodeAt(1745, 1045);
    t.run(0.1);
    CHECK(t.hp(4) <= 0);
    CHECK(t.isFree(1745, 1045, 20));
    CHECK(t.holesOn(4) == 0);                    // its holes went with it
}

TEST(every_map_has_tall_cover_and_the_street_maps_have_roads) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 2; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            int tall = 0;
            for (size_t i = 0; i < m.walls.size(); i++) {
                const WallMat mat = m.wallMat[i];
                const float h = m.wallHeight[i];
                if ((mat == WallMat::Barrier || mat == WallMat::Crate || mat == WallMat::Container) && h >= 0.6f
                    && h < 1.0f) {
                    tall++;
                }
                if (mat == WallMat::Hedge && h >= 0.75f) {
                    tall++;
                }
            }
            if (layout == 2 || layout == 8) {
                continue;   // OFFICE and COMPLEX are indoor: their cover is furniture
            }
            CHECK_MSG(tall >= 6, "layout %d seed %llu: only %d tall pieces", layout, static_cast<unsigned long long>(seed), tall);
        }
    }
    Rng a(31), b(34);
    CHECK(!MapGenerator::generate(a, 0).roads.empty());   // COMPOUND
    CHECK(!MapGenerator::generate(b, 3).roads.empty());   // TOWN
}

TEST(hedges_and_tall_cover_stand_above_a_man) {
    constexpr float kMan = 0.52f;      // standing soldier height, in walls
    constexpr float kHide = 0.75f;     // must clear the head by a decent amount
    int hedges = 0, tall = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 2; seed++) {
            Rng rng(seed * 41 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (size_t i = 0; i < m.walls.size(); i++) {
                if (m.wallMat[i] == WallMat::Hedge) {
                    hedges++;
                    CHECK_MSG(m.wallHeight[i] >= kHide, "layout %d hedge %.2f", layout, m.wallHeight[i]);
                    CHECK(m.wallHeight[i] > kMan);
                }
                if (m.wallMat[i] == WallMat::Barrier && m.wallHeight[i] >= 0.7f && m.wallHeight[i] < 1.0f) {
                    tall++;
                    CHECK_MSG(m.wallHeight[i] >= kHide, "layout %d blast wall %.2f", layout, m.wallHeight[i]);
                }
            }
        }
    }
    CHECK(hedges > 20);
    CHECK(tall > 8);
}

TEST(the_complex_is_one_building_of_halls_and_rooms) {
    for (uint64_t seed = 1; seed <= 4; seed++) {
        Rng rng(seed * 19);
        MapLayout m = MapGenerator::generate(rng, 8);
        CHECK(m.name == std::string("COMPLEX"));
        CHECK(m.roads.empty());
        int interior = 0, warehouse = 0;
        for (const Zone& z : m.zones) {
            interior += z.type == ZoneType::Interior;
            warehouse += z.type == ZoneType::Warehouse;
        }
        CHECK_MSG(interior >= 8, "seed %llu: %d interior wings", static_cast<unsigned long long>(seed), interior);
        CHECK_MSG(warehouse >= 1, "seed %llu: no stores", static_cast<unsigned long long>(seed));
        CHECK_MSG(m.doors.size() >= 20, "seed %llu: %zu doors", static_cast<unsigned long long>(seed), m.doors.size());
        CHECK_MSG(m.chokepoints.size() >= 24, "seed %llu: %zu hall openings", static_cast<unsigned long long>(seed),
                  m.chokepoints.size());
        CHECK(m.compound.width > 0);
    }
}

TEST(a_car_drives_its_road_and_throws_you_out_of_it) {
    GameTest t(0, 1, false);
    CHECK(t.carCount() >= 2 && t.roadCount() > 0);
    bool tried = false;
    for (size_t i = 0; i < t.carCount() && !tried; i++) {
        const Car c = t.car(i);
        const double px = c.x + std::cos(c.heading) * 260, py = c.y + std::sin(c.heading) * 260;
        const double far = c.x + std::cos(c.heading) * 900, farY = c.y + std::sin(c.heading) * 900;
        if (!t.isFree(px, py, 22) || !t.isFree(far, farY, 22)) {
            continue;
        }
        tried = true;
        // Standing well ahead in its lane: the driver sees you and stops short.
        t.placePlayer(px, py, c.heading + cfg::kPi);
        const double hpSeen = t.me().health;
        t.run(2.5);
        CHECK(t.me().health == hpSeen);
        CHECK_MSG(t.car(i).speed < 1, "still doing %.0f", t.car(i).speed);
        // Stepping out right in front of it at speed: too late to stop (at 70% it hurts, 73, without killing).
        Car& fast = t.carRef(i);
        fast.speed = bal::CAR_SPEED * 0.7;
        const double sx = fast.x + std::cos(fast.heading) * (bal::CAR_LEN / 2 + 30), sy = fast.y + std::sin(fast.heading) * (bal::CAR_LEN / 2 + 30);
        t.placePlayer(sx, sy, fast.heading + cfg::kPi);
        const double hp0 = t.me().health;
        t.run(2.5);
        CHECK(t.me().health < hp0 && t.me().health > 0);   // it hurt
        CHECK(t.me().health >= hp0 - bal::CAR_HIT_DAMAGE * 0.49 - 0.01);   // once, not every frame it touches you
        const double moved = std::hypot(t.me().x - sx, t.me().y - sy);
        // Out of its lane, or thrown against something that stopped you short.
        const double ux = (t.me().x - sx) / std::max(1.0, moved), uy = (t.me().y - sy) / std::max(1.0, moved);
        CHECK_MSG(moved > 60 || !t.isFree(t.me().x + ux * 30, t.me().y + uy * 30, 22), "only thrown %.0f", moved);
        CHECK(t.me().knockVX == 0 && t.me().knockVY == 0);  // and slid to a stop
    }
    CHECK(tried);
    GameTest office(2, 1, false);
    CHECK(office.carCount() == 0);                      // no roads indoors
}

TEST(a_driving_car_stops_rounds_both_ways) {
    // A car crossing between a soldier and you: his rounds hit the car, and yours do not reach him.
    GameTest t;
    t.setMap({});
    const size_t ci = t.addCar({1500, 400}, {1500, 3200}, 1400, 1, 0);   // standing still across the line
    Enemy& e = t.addEnemy(1000, 1800, 0, bal::Personality::Cautious);
    e.health = 1e6;
    t.placePlayer(2000, 1800, cfg::kPi);
    t.setGrace(0);
    t.run(0.05);
    const double carHp = t.car(ci).hp;
    for (int k = 0; k < 10; k++) {
        t.fireAt(0, 2000, 1800, 0.0);
    }
    t.run(0.6, {}, [&]() { t.carRef(ci).speed = 0; });
    CHECK(t.me().health == 100);
    CHECK(t.car(ci).hp < carHp);
    // A low round of yours (under the roof line, 0.36) toward him and the wall behind him: cut at the car, so neither
    // the soldier nor the wall is reached. (A round at chest height goes over the roof, as it should.)
    t.setMapKeepCars({{700, 1500, 30, 600}});
    Bullet low(2000, 1800, cfg::kPi);
    low.x = 600;
    low.height01 = 0.3;
    BulletPath path;
    t.sweep(low, path);
    CHECK(!path.holes.empty() || path.stopped);   // the wall is on the uncut path
    CHECK(t.clipPath(low, path));
    CHECK(path.holes.empty() && path.struck.empty());
    CHECK(path.legs.back().x1 > 1500 - bal::CAR_WID / 2 - 1);   // ends at the car's near side
}

TEST(cars_give_way_at_a_crossing_instead_of_driving_through_each_other) {
    GameTest t;
    t.setMap({});
    // Two roads crossing at (2400, 1800); one car on each, the same distance from the middle.
    const size_t a = t.addCar({600, 1800}, {4200, 1800}, 1100, 1, bal::CAR_SPEED);
    const size_t b = t.addCar({2400, 200}, {2400, 3400}, 900, 1, bal::CAR_SPEED);
    t.placePlayer(600, 3300, 0);
    int overlaps = 0;
    t.run(8.0, {}, [&]() {
        const Car& p = t.car(a);
        const Car& q = t.car(b);
        overlaps += std::fabs(p.x - q.x) < (bal::CAR_LEN + bal::CAR_WID) / 2 && std::fabs(p.y - q.y) < (bal::CAR_LEN + bal::CAR_WID) / 2;
    });
    CHECK_MSG(overlaps == 0, "%d frames on top of each other", overlaps);
    CHECK(t.car(a).x > 2600 || t.car(b).y > 2000);   // and one of them got through
}

TEST(cars_waiting_on_each_other_in_a_ring_let_the_lowest_numbered_go) {
    // #32: three cars round two crossings, each giving way to the next: car 2 waits for 0, 0 for 1, 1 for 2.
    std::vector<int> wait{1, 2, 0, -1};
    auto w = [&](size_t k) { return wait[k]; };
    CHECK(waitring::firstInRing(0, wait.size(), w));     // the lowest in the ring goes
    CHECK(!waitring::firstInRing(1, wait.size(), w));
    CHECK(!waitring::firstInRing(2, wait.size(), w));
    CHECK(!waitring::firstInRing(3, wait.size(), w));    // not waiting at all
    // Two cars waiting on each other: the old rule, the one listed first goes.
    wait = {1, 0};
    CHECK(waitring::firstInRing(0, wait.size(), w) && !waitring::firstInRing(1, wait.size(), w));
    // A chain that ends at a moving car is no ring: everyone keeps waiting for it.
    wait = {1, 2, -1};
    CHECK(!waitring::firstInRing(0, wait.size(), w) && !waitring::firstInRing(1, wait.size(), w));
    // A car waiting on a ring it is not part of does not go: 3 waits for the ring 0-1-2.
    wait = {1, 2, 0, 0};
    CHECK(!waitring::firstInRing(3, wait.size(), w) && waitring::firstInRing(0, wait.size(), w));
}

TEST(a_fast_car_can_kill_a_soldier_and_nobody_is_paid) {
    GameTest t;
    t.setMap({});
    const size_t ci = t.addCar({600, 1800}, {4200, 1800}, 1000, 1, bal::CAR_SPEED);
    const Car& c = t.car(ci);
    Enemy& e = t.addEnemy(c.x + bal::CAR_LEN / 2 + 20, c.y, cfg::kPi / 2, bal::Personality::Cautious);
    e.health = 100;
    t.placePlayer(600, 3300, 0);
    const int money0 = t.money();
    t.run(1.0);
    CHECK(t.enemy(0).dead);
    CHECK(t.money() == money0);
}

TEST(a_passing_car_covers_footsteps_near_it) {
    GameTest t;
    t.setMap({});
    t.addCar({600, 1800}, {4200, 1800}, 1000, 1, bal::CAR_SPEED);
    t.run(0.02);
    const Car& c = t.car(0);
    CHECK(t.carMask(c.x, c.y + 150) > bal::CAR_MASK_DB * 0.9);
    CHECK(t.carMask(c.x, c.y + 2000) == 0);
    t.carRef(0).speed = 0;
    CHECK(t.carMask(c.x, c.y + 150) == 0);   // a car standing still is quiet
}

TEST(a_car_has_500_hp_then_burns_out_blows_up_and_stays) {
    GameTest t(0, 1, false);
    CHECK(t.car(0).hp == 500);
    t.hurtCar(0, 499);
    CHECK(!t.car(0).wrecked);
    const double x0 = t.car(0).x, y0 = t.car(0).y;
    t.hurtCar(0, 5);
    CHECK(t.car(0).wrecked && t.car(0).speed == 0);
    t.run(2.0);
    CHECK(std::hypot(t.car(0).x - x0, t.car(0).y - y0) < 1.0);   // it stays where it burnt out
    // A parked car prop: 500 hp, rounds count, and the shell stays (still blocks).
    GameTest p;
    placeProp(p, WallMat::Car, {1700, 1000, 176, 82});
    CHECK(p.hp(4) == 500);
    p.hurtWall(4, 300);
    CHECK(p.hp(4) == 200);
    p.hurtWall(4, 250);
    CHECK(p.hp(4) < 0 && !p.isFree(1780, 1040, 20));
}

TEST(parked_car_rounds_pass_over_the_bonnet_and_stop_on_the_body_or_cabin) {
    GameTest t;
    placeProp(t, WallMat::Car, {1700, 1000, 176, 82});

    Bullet bonnet(1710, 960, cfg::kPi / 2);
    bonnet.y = 1120;
    bonnet.height01 = 0.3;
    const double initialPower = bonnet.power;
    const BulletPath clear = t.sweepRound(bonnet, 0.3);
    CHECK(!clear.stopped && clear.struck.empty() && clear.holes.empty());
    CHECK(bonnet.y == 1120 && bonnet.power == initialPower);

    Bullet body(1710, 960, cfg::kPi / 2);
    body.y = 1120;
    body.height01 = 0.1;
    const BulletPath bodyHit = t.sweepRound(body, 0.1);
    CHECK(bodyHit.stopped && bodyHit.stopWall == 4);
    CHECK(std::fabs(body.y - 1000) < 1e-6);

    Bullet cabin(1660, 1041, 0);
    cabin.x = 1820;
    cabin.height01 = 0.3;
    const BulletPath cabinHit = t.sweepRound(cabin, 0.3);
    CHECK(cabinHit.stopped && cabinHit.stopWall == 4);
    CHECK(std::fabs(cabin.x - (1700 + 176 * 0.18)) < 1e-6);

    Bullet dropping(1710, 960, cfg::kPi / 2);
    dropping.y = 1120;
    dropping.height01 = 0.1;
    dropping.power = 20;
    const BulletPath bonnetHit = t.sweepRound(dropping, 0.34);
    CHECK(bonnetHit.stopped && bonnetHit.stopWall == 4);
    CHECK(dropping.y > 1000 && dropping.y < 1082);
}

TEST(a_parked_truck_still_stops_a_round_on_its_whole_box) {
    // A truck's cab is at one end, not where a car's cabin is, so a round high over either end still meets the box.
    GameTest t;
    t.setMap({{1700, 1000, 176, 82}}, {}, ZoneType::Street, {0.84f});   // a truck is 0.84 high (MapGeneratorOutside)
    t.setProp(4, WallMat::Car, kTintTruck | 2);
    Bullet high(1860, 960, cfg::kPi / 2);
    high.y = 1120;
    high.height01 = 0.6;
    const BulletPath hit = t.sweepRound(high, 0.6);
    CHECK(hit.stopped && hit.stopWall == 4);
}

TEST(shooting_through_the_cabin_shoots_out_a_parked_cars_windows_for_good) {
    GameTest low;
    placeProp(low, WallMat::Car, {1700, 1000, 176, 82});
    low.placePlayer(1200, 1041, 0);
    low.player().pitch = pitchFor(0.08, 500);
    low.shoot();
    low.run(0.5);
    CHECK(!(low.wallTintOf(4) & kTintCarGlassOut));      // a round into the sill leaves the glass alone
    GameTest t;
    placeProp(t, WallMat::Car, {1700, 1000, 176, 82});
    t.placePlayer(1200, 1041, 0);
    t.player().pitch = pitchFor(0.28, 500);
    t.shoot();
    t.run(0.5);
    CHECK(t.wallTintOf(4) & kTintCarGlassOut);
    CHECK(t.hp(4) < 500);
    t.run(5.0);
    CHECK(t.wallTintOf(4) & kTintCarGlassOut);           // and it stays out
}

TEST(shooting_through_the_cabin_shoots_out_a_driving_cars_windows) {
    GameTest t(0, 1, false);
    CHECK(!t.carGlassOut(0));
    CHECK(t.roundThroughCar(0, 0.08) && !t.carGlassOut(0));   // into the sill: the glass stays
    CHECK(t.roundThroughCar(0, 0.28) && t.carGlassOut(0));
    CHECK(t.car(0).hp < 500);
    t.run(3.0);
    CHECK(t.carGlassOut(0));                                  // and it stays out
}

// Cars have rounded bodywork with wheel arches, not a slab on a slab (#194): the shell is smoothly shaded, its corners
// are rounded in plan, the body rises over each wheel, and it all stays inside the car's footprint and height.
TEST(cars_have_rounded_bodywork_and_wheel_arches) {
    GameTest t;
    t.setMap({});
    const size_t ci = t.addCar({600, 1800}, {4200, 1800}, 1000, 1, 0);
    t.carRef(ci).paint = 0;
    w3d::MeshData mesh;
    t.syncDynamicMeshInto(mesh);
    const Car& c = t.car(ci);
    const float L = static_cast<float>(bal::CAR_LEN / 2), W = static_cast<float>(bal::CAR_WID / 2);
    const float top = static_cast<float>(cfg::WALL_WORLD_HEIGHT * 0.36), wheelR = std::min(top * 0.22f, W * 0.4f);
    const float ch = static_cast<float>(std::cos(c.heading)), sh = static_cast<float>(std::sin(c.heading));
    std::vector<uint32_t> near(mesh.v.size(), 0);
    float archMin = 1e9f, endMaxY = 0;
    std::set<std::tuple<int, int, int>> normals;
    bool inside = true;
    int verts = 0;
    for (size_t i = 0; i < mesh.v.size(); i++) {
        const w3d::Vert& v = mesh.v[i];
        const float dx = v.x - static_cast<float>(c.x), dy = v.y - static_cast<float>(c.y);
        if (dx * dx + dy * dy > 140 * 140) continue;
        near[i] = 1;
        verts++;
        const float x = dx * ch + dy * sh, y = -dx * sh + dy * ch;   // along the car, across it
        inside = inside && std::fabs(x) <= L + 6 && std::fabs(y) <= W + 7 && v.z >= -0.1f && v.z <= top + 11;
        if (v.r != 0xc0 || v.g != 0x26 || v.b != 0x2a) continue;   // the red paint
        normals.insert({static_cast<int>(std::lround(v.nx * 20)), static_cast<int>(std::lround(v.ny * 20)),
                        static_cast<int>(std::lround(v.nz * 20))});
        if (std::fabs(std::fabs(x) - 53.7f) < 1.5f && std::fabs(y) > W - 8) archMin = std::min(archMin, v.z);
        if (std::fabs(x) > L - 0.5f && v.z < top * 0.4f) endMaxY = std::max(endMaxY, std::fabs(y));
    }
    size_t tris = 0;
    for (size_t k = 0; k + 2 < mesh.idx.size(); k += 3) tris += near[mesh.idx[k]];
    std::printf("    car: %d verts, %zu triangles, %zu paint normals, arch bottom %.1f, end half width %.1f\n", verts, tris,
                normals.size(), archMin, endMaxY);
    CHECK(inside);                                   // inside its footprint (mirrors and bumpers a touch out) and height
    CHECK(normals.size() > 60);                      // smoothly rounded, not six flat faces
    CHECK(archMin > wheelR * 1.5f && archMin < 1e8f);   // over the wheels the body is cut up into an arch
    CHECK(endMaxY > 0 && endMaxY < W - 5);           // the corners are rounded off in plan
    CHECK(tris < 2400);                              // and it stays cheap
}

TEST(a_floor_hides_a_soldier_on_another_floor_but_not_one_on_it) {
    GameTest t;
    // Ground pixels read as far away for the sprites standing on them; a soldier a storey down needs the ground.
    CHECK(t.floorDepthAt(true, 10, 900.0f, 300.0f) == 300.0f);
    CHECK(t.floorDepthAt(false, 10, 900.0f, 300.0f) == 1e9f);
}

TEST(h_inspects_the_gun_and_firing_aiming_or_a_swap_ends_it) {
    GameTest t;
    t.placePlayer(1200, 1045, 0);
    CHECK(!t.inspecting());
    t.inspectKey();
    CHECK(t.inspecting());
    t.run(1.0);
    CHECK(t.inspecting());
    t.run(bal::INSPECT_TIME);                       // it ends by itself
    CHECK(!t.inspecting());
    t.inspectKey();
    t.inspectKey();                                 // H again puts it back
    CHECK(!t.inspecting());
    t.inspectKey();
    t.selectKey(1);
    t.run(0.1);
    CHECK(!t.inspecting());                         // a swap ends it
    t.inspectKey();
    InputState aim;
    aim.aimHeld = true;
    t.run(0.1, aim);
    CHECK(!t.inspecting());                         // so does aiming
    t.aimToggle();
    t.inspectKey();
    CHECK(!t.inspecting());                         // and you cannot start while aiming
}

TEST(a_suppressed_shot_is_95_db_for_every_gun) {
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        if (loadout::def(w).suppressedDb > 0) {
            CHECK_MSG(loadout::def(w).suppressedDb == 95, "weapon %d is %.0f dB", w, loadout::def(w).suppressedDb);
        }
    }
}

// A round climbs from the muzzle to the crosshair line over its flight; near a wall or a tall prop that climb has to be
// finished by the time the round gets there, or it lands far under the crosshair.
static double heightAtDistance(const Bullet& b, double d) {
    return b.height01 + (b.vVel * d + b.vConv * std::min(d, b.convDist)) / b.speed;
}

TEST(rounds_near_a_wall_land_on_the_crosshair_not_under_it) {
    for (const double wallAt : {60.0, 120.0, 300.0}) {
        for (const bool crouch : {false, true}) {
            GameTest t;
            t.setMap({{1000 + static_cast<int>(wallAt), 1700, 40, 400}});
            t.placePlayer(1000, 1800, 0);
            t.player().pitch = 0;
            t.player().crouched = crouch;
            t.shoot();
            CHECK(!t.bullets().empty());
            const Bullet& b = t.bullets()[0];
            const double d = std::max(10.0, wallAt - 14);   // from the muzzle to the wall face
            const double h = heightAtDistance(b, d);
            CHECK_MSG(std::fabs(h - 0.52) < 0.015, "wall %.0f away%s: round at %.3f of the wall height, crosshair line 0.52", wallAt,
                      crouch ? " crouched" : "", h);
        }
    }
}

TEST(held_aim_waits_for_reload_to_finish) {
    GameTest t;
    t.setMag(1, 2);
    t.reloadKey();
    InputState input;
    input.aimHeld = true;
    t.run(0.4, input);
    CHECK(t.player().reloading);
    CHECK(t.adsNow() < 0.01);
    t.run(5.0, input);
    CHECK(!t.player().reloading);
    CHECK(t.adsNow() > 0.9);
}

TEST(b_latches_aim_until_pressed_again_or_you_sprint) {
    GameTest t;
    t.placePlayer(1200, 1045, 0);
    t.aimToggle();
    CHECK(t.aimLatched());
    t.run(0.5);
    CHECK(t.adsNow() > 0.9);
    t.aimToggle();
    t.run(0.5);
    CHECK(!t.aimLatched() && t.adsNow() < 0.1);
    t.aimToggle();
    InputState sprint;
    sprint.forward = true;
    sprint.sprint = true;
    t.run(0.3, sprint);
    CHECK(!t.aimLatched());    t.run(0.5);
    t.aimToggle();
    CHECK(t.aimLatched());
    t.selectKey(1);                                     // changing guns lowers it too
    CHECK(!t.aimLatched());
}

TEST(holding_aim_while_sprinting_ends_the_sprint_and_releasing_it_resumes) {
    // (On an empty map: a run across the generated one can end against a rock or a parked car.)
    GameTest w;                             // reference: plain walk speed with the same gun
    w.setMap({});
    w.placePlayer(1200, 1045, 0);
    InputState walk;
    walk.forward = true;
    w.run(1.0, walk);
    const double walkSpeed = w.moveSpeedNow();
    GameTest t;
    t.setMap({});
    t.placePlayer(1200, 1045, 0);
    InputState both;
    both.forward = true;
    both.sprint = true;
    both.aimHeld = true;
    t.run(1.0, both);
    CHECK(!t.player().sprinting);
    CHECK(t.adsNow() > 0.9);
    CHECK_MSG(t.moveSpeedNow() < walkSpeed, "aimed speed %.0f, walk %.0f", t.moveSpeedNow(), walkSpeed);
    InputState sprint;
    sprint.forward = true;
    sprint.sprint = true;
    t.run(0.5, sprint);                     // aim released, Shift still held
    CHECK(t.player().sprinting);
    CHECK(t.moveSpeedNow() > walkSpeed);
}

TEST(desk_handles_and_scanned_placements_face_the_chair_on_all_four_sides) {
    for (bool horizontal : {false, true}) {
        GameTest t;
        t.setMap({{1000, 1000, horizontal ? 130 : 60, horizontal ? 60 : 130}}, {}, ZoneType::Interior, {0.24f});
        t.setWallMat(4, WallMat::Desk);
        for (bool positive : {false, true}) {
            t.setTint(4, positive ? kTintDeskPositive : 0);
            t.placePlayer(3000, 3000, 0);
            const auto mesh = t.wallMesh(4);
            int handles = 0;
            for (const auto& v : mesh.v) {
                if (v.r != 0xc4 || v.g != 0xc6 || v.b != 0xca) continue;
                CHECK(((horizontal ? v.y : v.x) > 1030) == positive);
                ++handles;
            }
            CHECK(handles > 0);
            t.placePlayer(980, 980, 0);
            std::vector<w3d::ModelPlacement> models;
            worldmodel::Recorder record(&models);
            t.wallMesh(4);
            CHECK(models.size() == 1);
            if (!models.empty()) CHECK(models.front().turns == (horizontal ? (positive ? 2 : 0) : (positive ? 1 : 3)));
        }
    }
}

TEST(cardboard_and_desks_shrug_off_rounds) {
    GameTest t;
    placeProp(t, WallMat::Cardboard, {1700, 1000, 60, 60});
    t.placePlayer(1200, 1030, 0);
    aimLow(t, 500);
    t.shoot();
    t.run(0.4);
    CHECK(t.hp(4) > 0);
    GameTest d;
    placeProp(d, WallMat::Desk, {1700, 1000, 130, 60});
    d.placePlayer(1200, 1030, 0);
    aimLow(d, 500);
    d.shoot();
    d.run(0.4);
    CHECK(d.hp(4) > 0);
    GameTest u;
    placeProp(u, WallMat::Planter, {1700, 1000, 100, 100});     // stone planters do not break
    u.placePlayer(1200, 1050, 0);
    for (int i = 0; i < 6; i++) {
        aimLow(u, 500);
        u.shoot();
        u.run(0.3);
    }
    CHECK(!u.isFree(1750, 1050, 20));
}

TEST(a_red_drum_explodes_and_hurts_what_is_next_to_it) {
    auto run = [](uint8_t tint) {
        GameTest t;
        t.setMap({{1700, 1000, 48, 48}}, {}, ZoneType::Street, {0.4f});
        t.setProp(4, WallMat::Barrel, tint);
        t.placePlayer(1000, 1024, 0);
        t.addEnemy(1800, 1024, cfg::kPi, bal::Personality::Cautious);
        t.enemy(0).health = 1000;
        t.enemy(0).stun = 1000;
        for (int i = 0; i < 6 && t.hp(4) > 0; i++) {
            aimLow(t, 700);
            t.shoot();
            t.run(0.3);
        }
        if (tint == 0) CHECK(t.hp(4) <= 0);     // red goes up
        else CHECK(t.hp(4) > 0);                // blue only takes holes
        return 1000 - t.enemy(0).health;
    };
    CHECK(run(0) > 40);       // red: a blast catches the man standing beside it (the barrel's own round misses him)
    CHECK(run(1) < 1);        // blue: just a drum
}

TEST(a_grenade_clears_the_props_around_it) {
    GameTest t;
    t.setMap({{1700, 1000, 90, 90}, {1900, 1000, 60, 60}, {3500, 1000, 90, 90}}, {}, ZoneType::Street, {0.4f, 0.4f, 0.4f});
    t.setProp(4, WallMat::Crate);
    t.setProp(5, WallMat::Cardboard);
    t.setProp(6, WallMat::Crate);
    t.placePlayer(800, 1030, 0);
    t.explodeAt(1800, 1050);
    CHECK(t.hp(4) <= 0 && t.hp(5) <= 0);
    CHECK(t.hp(6) > 0);                      // far away: untouched
}

TEST(barrels_set_each_other_off) {
    GameTest t;
    t.setMap({{1700, 1000, 48, 48}, {1790, 1000, 48, 48}, {1880, 1000, 48, 48}}, {}, ZoneType::Street,
             {0.4f, 0.4f, 0.4f});
    for (size_t i = 4; i < 7; i++) {
        t.setProp(i, WallMat::Barrel, 0);
    }
    t.placePlayer(1000, 1024, 0);
    for (int i = 0; i < 6 && t.hp(4) > 0; i++) {
        aimLow(t, 700);
        t.shoot();
        t.run(0.3);
    }
    CHECK(t.hp(4) <= 0 && t.hp(5) <= 0 && t.hp(6) <= 0);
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

TEST(points_scored_count_as_experience) {
    GameTest k;
    k.setMap({});
    k.placePlayer(1000, 1800, 0);
    k.addEnemy(1800, 1800, cfg::kPi, bal::Personality::Cautious);
    k.profile().xp = 0;
    const int before = k.player().score;
    k.damage(0, 1000);
    CHECK(k.player().score > before && k.profile().xp == k.player().score - before);
}

TEST(a_soldier_dying_next_to_another_alerts_him) {
    GameTest t;
    t.setMap({{1560, 1500, 12, 600}});                              // a wall between victim and the far-side soldier
    t.placePlayer(500, 1800, 0);
    t.addEnemy(1500, 1800, 0, bal::Personality::Cautious);
    const size_t victim = t.enemyCount() - 1;
    t.addEnemy(1700, 1800, 0, bal::Personality::Cautious);          // 200 units away, behind the wall
    const size_t close = t.enemyCount() - 1;
    t.addEnemy(2400, 1800, 0, bal::Personality::Cautious);          // 900 units away
    const size_t far = t.enemyCount() - 1;
    CHECK(t.enemy(close).aw.state == AwareState::Unaware);
    t.damage(victim, 1000);
    CHECK(t.enemy(victim).dead);
    CHECK(t.enemy(close).aw.atLeast(AwareState::Alert));
    CHECK(t.enemy(close).hasHeard);
    CHECK(!t.enemy(far).aw.atLeast(AwareState::Alert));
}

TEST(saving_the_profile_and_settings_goes_through_a_temporary_file) {
    Profile p;
    p.money = 1234;
    const std::string path = "build/test_profile_atomic.txt";
    CHECK(p.save(path));
    FILE* tmp = std::fopen((path + ".tmp").c_str(), "r");
    CHECK(tmp == nullptr);                                          // the temporary file is gone after the rename
    if (tmp != nullptr) {
        std::fclose(tmp);
    }
    Profile q;
    CHECK(q.load(path) && q.money == 1234);
    settings::Settings s;
    s.mouseSens = 1.7;
    const std::string spath = "build/test_settings_atomic.txt";
    CHECK(s.save(spath));
    FILE* stmp = std::fopen((spath + ".tmp").c_str(), "r");
    CHECK(stmp == nullptr);
    if (stmp != nullptr) {
        std::fclose(stmp);
    }
    settings::Settings s2;
    CHECK(s2.load(spath) && std::fabs(s2.mouseSens - 1.7) < 1e-9);
    CHECK(!s.save("build/no_such_directory/settings.txt"));         // an unwritable place fails cleanly
}

TEST(edge_smoothing_auto_drops_on_long_frames_and_comes_back_when_there_is_room) {
    SmoothGovernor g;
    CHECK(g.step(1.0 / 60, settings::SMOOTH_AUTO) == 2);
    for (int i = 0; i < 120; i++) {
        g.step(1.0 / 60, settings::SMOOTH_AUTO);
    }
    CHECK(g.scale == 2);                        // steady 60 fps: stays smooth
    for (int i = 0; i < 60; i++) {
        g.step(1.0 / 30, settings::SMOOTH_AUTO);
    }
    CHECK(g.scale == 1);                        // a second and more of 30 fps: drops
    double waited = 0;
    while (g.scale == 1 && waited < 40) {
        g.step(1.0 / 120, settings::SMOOTH_AUTO);
        waited += 1.0 / 120;
    }
    CHECK_MSG(g.scale == 2 && waited > 15, "back up after %.1f s", waited);   // lots of room for a long while: tries again
    for (int i = 0; i < 60; i++) {
        g.step(1.0 / 30, settings::SMOOTH_AUTO);
    }
    CHECK(g.scale == 1);                        // slow again at once: back down ...
    for (int i = 0; i < 120 * 30; i++) {
        g.step(1.0 / 120, settings::SMOOTH_AUTO);
    }
    CHECK(g.scale == 1);                        // ... and it holds off a good while before trying again
    CHECK(g.step(1.0 / 20, settings::SMOOTH_HIGH) == 2);
    CHECK(g.step(1.0 / 200, settings::SMOOTH_OFF) == 1);
    // The choice is saved with the other settings.
    settings::Settings s;
    s.smoothing = settings::SMOOTH_OFF;
    CHECK(s.save("build/test_settings_smoothing.txt"));
    settings::Settings s2;
    CHECK(s2.load("build/test_settings_smoothing.txt") && s2.smoothing == settings::SMOOTH_OFF);
    CHECK(settings::Settings().smoothing == settings::SMOOTH_AUTO);
}

TEST(settings_file_with_out_of_range_numbers_loads_into_range) {
    const std::string path = "build/test_settings_range.txt";
    {
        std::ofstream out(path);
        out << "settings_version 1e300\nlens 1e30\nhud -1e30\nflash_color nan\nlightning 1e19\nsmoothing -5\n"
               "key_3 1e20\nkey_4 -1e20\nkey_5 500\nkey_6 1003\nkey_7 1007\nkey_8 349\nkey_9 348\nkey_10 0\n";
    }
    settings::Settings s;
    CHECK(s.load(path));
    CHECK(s.lens >= 0 && s.lens < lens::LENS_COUNT);
    CHECK(s.hud >= 0 && s.hud < settings::HUD_COUNT);
    CHECK(s.flashColor >= 0 && s.flashColor < settings::FLASH_COLOR_COUNT);
    CHECK(s.lightning >= 0 && s.lightning < settings::LIGHTNING_COUNT);
    CHECK(s.smoothing >= 0 && s.smoothing < settings::SMOOTH_COUNT);
    CHECK(s.keys[3] == settings::defaultKey(3));                  // 1e20 is not a key
    CHECK(s.keys[4] == settings::defaultKey(4));
    CHECK(s.keys[5] == settings::defaultKey(5));                  // 500 is not a key
    CHECK(s.keys[6] == settings::kMouseBase + 3);                 // a real mouse button stays
    CHECK(s.keys[7] == settings::defaultKey(7));                  // past the last mouse button
    CHECK(s.keys[8] == settings::defaultKey(8));                  // past KEY_MENU
    CHECK(s.keys[9] == 348);                                      // KEY_MENU (the highest bindable key) stays
    CHECK(s.keys[10] == settings::kKeyNone);                      // unbound stays unbound
    CHECK(s.save(path));
    settings::Settings s2;
    CHECK(s2.load(path));
    CHECK(s2.lens == s.lens && s2.hud == s.hud && s2.flashColor == s.flashColor);
    CHECK(s2.lightning == s.lightning && s2.smoothing == s.smoothing);
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        CHECK(s2.keys[a] == s.keys[a]);
    }
    // The default bindings (letters, shift, mouse buttons, unbound) all survive a clamp.
    settings::Settings d;
    d.clamp();
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        CHECK(d.keys[a] == settings::defaultKey(a));
    }
}

TEST(the_held_gun_is_built_again_only_when_it_changes) {
    GameTest t;
    t.setMap({});
    const auto first = t.viewmodelGun();
    const size_t polys = t.heldGunPolys();
    CHECK(polys == t.freshGunPolys());
    CHECK(t.heldGunPolys() == polys);
    CHECK(t.viewmodelGun().get() == first.get());   // nothing changed: the same build
    InputState aim;
    aim.aimHeld = true;
    t.run(0.6, aim);                                // aimed: the support hand goes under the gun, which changed
    CHECK(t.viewParams().supportBehind);
    CHECK(t.heldGunPolys() == t.freshGunPolys());   // rebuilt to match
    CHECK(t.viewmodelGun().get() != first.get());   // a new build, swapped in (the old one stays whole for its holders)
}

TEST(a_soldier_next_to_you_or_behind_you_is_not_drawn_on_screen) {
    // The margin past the view edge grows as a body gets close, but must stay small: a corpse you have walked
    // past is behind the camera and must drop off the screen.
    for (double d : {1.0, 5.0, 20.0, 60.0, 400.0, 3000.0}) {
        const double m = Game::enemyCullAngle(d);
        CHECK_MSG(m >= 0.2 && m <= 0.56, "distance %.0f: margin %.2f", d, m);
    }
    CHECK(Game::enemyCullAngle(5.0) < cfg::kPi / 2 - cfg::FOV / 2);   // never reaches the side or the back of the player
    CHECK(Game::enemyCullAngle(20.0) >= Game::enemyCullAngle(400.0));
    // Walking up to a soldier only ever makes him bigger on screen (it used to stop growing inside about 1.8 m,
    // so he shrank against the walls around him).
    const double ps = cfg::focalPx(cfg::FOV) * cfg::WALL_WORLD_HEIGHT;
    for (double d = 600; d > 40; d -= 20) {
        CHECK_MSG(Game::enemyWallHeight(ps, d - 20) > Game::enemyWallHeight(ps, d), "depth %.0f", d);
    }
}

namespace {
void modelYRange(const m3::Model& m, double& lo, double& hi) {
    lo = 1e9; hi = -1e9;
    for (const auto& p : m.polys)
        for (int i = 0; i < p.n; ++i) { lo = std::min(lo, p.p[i].y); hi = std::max(hi, p.p[i].y); }
}
int coveredPixels(const m3::RasterOut& o) {
    int n = 0;
    for (uint32_t c : o.rgba) n += (c >> 24) != 0;
    return n;
}
bool rasterSoldier(const m3::Model& m, double yaw, const float* sceneDepth, m3::RasterOut& out) {
    m3::Xform xf{m3::Mat3::rotY(yaw) * m3::Mat3::scale(100, 100, 100), {0, -60, 300}};
    m3::Camera cam{cfg::focalPx(cfg::FOV), cfg::WIDTH / 2.0, cfg::HEIGHT / 2.0, 2};
    return m3::rasterize(m, xf, cam, m3::Light{}, cfg::WIDTH, cfg::HEIGHT, sceneDepth, 1.0, out);
}
}

TEST(a_soldier_is_a_jointed_3d_figure_about_one_unit_tall) {
    SoldierPose pose;
    SoldierLook look = lookFromProfile(Profile{});
    double lo, hi;
    const m3::Model stand = buildSoldierModel(pose, look, true);
    modelYRange(stand, lo, hi);
    CHECK_MSG(lo > -0.03 && lo < 0.03, "feet at %.3f", lo);
    CHECK_MSG(hi > 0.9 && hi < 1.12, "top at %.3f", hi);
    SoldierPose unarmed = pose; unarmed.armed = false;
    CHECK(buildSoldierModel(unarmed, look, true).polys.size() < stand.polys.size());   // no rifle
    CHECK(buildSoldierModel(pose, look, false).polys.size() < stand.polys.size());    // far: less detail
}

TEST(mpfb_face_is_used_for_near_soldiers_and_far_soldiers_remain_lightweight) {
    SoldierPose pose;
    SoldierLook look = lookFromProfile(Profile{});
    setSoldierModelDir("assets/absent");
    const size_t fallback = buildSoldierModel(pose, look, 1).polys.size();
    setSoldierModelDir("assets");
    const size_t near = buildSoldierModel(pose, look, 1).polys.size();
    const size_t far = buildSoldierModel(pose, look, 0).polys.size();
    CHECK_MSG(near > fallback + 500, "MPFB face contributes %zu polygons", near - fallback);
    CHECK(far < near);
}

TEST(animated_soldier_mesh_maps_into_gpu_world_axes) {
    m3::Model body;
    body.quad({-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}, RGBA(70, 80, 90));
    w3d::MeshData gpu;
    soldiergpu::append(gpu, body, 10, 20, 30, 0, 2);
    CHECK(gpu.v.size() == 4);
    CHECK(gpu.idx.size() == 6);
    CHECK(std::abs(gpu.v[0].x - 10) < 0.01);
    CHECK(std::abs(gpu.v[0].y - 18) < 0.01);
    CHECK(std::abs(gpu.v[0].z - 30) < 0.01);
    CHECK(gpu.v[0].r == 70 && gpu.v[0].g == 80 && gpu.v[0].b == 90);
}

// The renderer must not depend on the Game class: gfx code takes plain data (SoldierTypes.h, World3D.h), so a
// second renderer or a test build without the renderer stays possible (#208).
TEST(gfx_sources_do_not_include_the_game_class) {
    namespace fs = std::filesystem;
    CHECK(fs::is_directory("src/gfx"));   // make test runs from the repo root
    std::error_code ec;
    int files = 0;
    for (fs::directory_iterator it("src/gfx", ec), end; !ec && it != end; it.increment(ec)) {
        std::ifstream in(it->path());
        std::string line;
        ++files;
        while (std::getline(in, line)) {
            const size_t first = line.find_first_not_of(" \t");
            const bool directive = first != std::string::npos && line[first] == '#'
                                   && line.find("include", first) != std::string::npos;
            if (directive && line.find("game/Game.h") != std::string::npos) {
                std::printf("  %s includes game/Game.h\n", it->path().string().c_str());
                CHECK(false);
            }
        }
    }
    CHECK(files > 10);
}

// The simulation files R03b took the drawing out of: none includes the canvas or loads an image.
TEST(simulation_sources_do_not_draw_or_load_images) {
    const char* files[] = {"src/game/GameCombat.cpp", "src/game/GameFx.cpp", "src/game/GameHeli.cpp",
                           "src/game/GameInjury.cpp", "src/game/GameNavigation.cpp", "src/game/GameStages.cpp",
                           "src/game/GameWorld.cpp", "src/game/GameInit.cpp", "src/game/HeliModel.h"};
    for (const char* f : files) {
        std::ifstream in(f);
        CHECK(in.good());   // make test runs from the repo root
        std::string line;
        int lines = 0;
        while (std::getline(in, line)) {
            ++lines;
            const size_t first = line.find_first_not_of(" \t");
            if (first == std::string::npos || line.compare(first, 2, "//") == 0) {
                continue;
            }
            // Any mention of the canvas outside a comment (an include, a Canvas& or Canvas* parameter).
            if (line.find("Canvas") != std::string::npos || line.find("loadPixelImage(") != std::string::npos
                || line.find("loadVisualAssets(") != std::string::npos) {
                std::printf("  %s: %s\n", f, line.c_str());
                CHECK(false);
            }
        }
        CHECK(lines > 10);
    }
}

// V15: an interactive legacy launch on macOS hands over to fpsgame-ogre when it is built next to the executable;
// scripted runs, --classic, --renderer and DEADZONE_RENDERER=legacy stay on legacy.
TEST(legacy_launch_prefers_the_metal_build_on_macos) {
    auto prefers = [](std::vector<const char*> a) {
        a.insert(a.begin(), "fpsgame");
        return platform::prefersOgre(int(a.size()), const_cast<char**>(a.data()));
    };
    CHECK(!prefers({"--screenshot", "x.png"}));
    CHECK(!prefers({"--classic"}));
    CHECK(!prefers({"--renderer", "legacy"}));
#if defined(__APPLE__)
    const char* inherited = std::getenv("DEADZONE_RENDERER");
    const bool hadOverride = inherited != nullptr;
    const std::string savedOverride = inherited ? inherited : "";
    unsetenv("DEADZONE_RENDERER");
    const bool built = access("build/fpsgame-ogre", X_OK) == 0;   // the test binary runs from build/
    CHECK(prefers({}) == built);
    CHECK(prefers({"--layout", "3"}) == built);
    setenv("DEADZONE_RENDERER", "legacy", 1);
    CHECK(!prefers({}));
    if (hadOverride) setenv("DEADZONE_RENDERER", savedOverride.c_str(), 1);
    else unsetenv("DEADZONE_RENDERER");
#else
    CHECK(!prefers({}));
#endif
}

// V14a: only the Metal build's known diagnostic flags select a mode; any other two-argument launch is a game run
// (with its lens), and a world check runs alone.
TEST(ogre_modes_come_only_from_known_flags) {
    auto mode = [](std::initializer_list<const char*> args) {
        std::vector<const char*> v{"fpsgame-ogre"};
        v.insert(v.end(), args.begin(), args.end());
        return ogremodes::select(int(v.size()), v.data());
    };
    CHECK(mode({"--fog-check", "out"}) == "--fog-check");
    CHECK(mode({"--hud", "out.png"}) == "--hud");
    CHECK(mode({"--rebuild-check"}) == "--rebuild-check");
    CHECK(mode({"--seed", "5"}).empty());
    CHECK(mode({"--screenshot", "out.png"}).empty());
    CHECK(mode({"--time", "2"}).empty());
    CHECK(mode({"--fog-check"}).empty());                     // a fixture needs its output
    CHECK(mode({"--fog-check", "out", "--seed", "1"}).empty());
    CHECK(mode({}).empty());
    // Every mode main.mm compares against is in the list (a new one would otherwise run as the game).
    std::ifstream in("src/platform/ogre/main.mm");
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::regex compare(R"re((?:diagnostic|mode) == "(--[a-z0-9-]+)")re");
    int seen = 0;
    for (std::sregex_iterator it(src.begin(), src.end(), compare), end; it != end; ++it) {
        const std::string m = (*it)[1];
        if (m == "--gunview" || m == "--soldierview" || m == "--lensview") continue;
        ++seen;
        CHECK(ogremodes::isMode(m));
    }
    CHECK(seen > 40);
    // And the other way: every listed mode has a handler in main.mm (else it would reach render() unhandled).
    static const char* const listed[] = {"--axis-fixture", "--billboard-check", "--canvas-churn", "--canvas-fail",
        "--canvas-shapes", "--canvas-state", "--canvas-text", "--canvas-text-1x", "--effects-check", "--floor-sprite-check",
        "--fog-check", "--foliage-fixture", "--glass-check", "--glow-check", "--grenade-check", "--ground-mark-check",
        "--gun-check", "--heli-check", "--hud", "--hud-recovery", "--instance-light-check", "--lens-check", "--light-check",
        "--light-shadow-check", "--material-board", "--melee-check", "--other-floor-soldier-check", "--paint-check",
        "--ragdoll-check", "--rain-check", "--ramp-check", "--rebuild-check", "--sky-check", "--soldier-check",
        "--soldier-pose-check", "--soldier-prewarm-check", "--transparency-check", "--viewmodel-check", "--walk-check",
        "--wet-check", "--world-check"};
    for (const char* m : listed) {
        CHECK(ogremodes::isMode(m));
        CHECK(src.find(std::string("== \"") + m + "\"") != std::string::npos);
    }
}

// E07: the OGRE frame path reads nothing back from the GPU. Read-back APIs appear only in the screenshot class, the
// diagnostics and OgreWorld's W03b checksum; in main.mm only the capture and world-check calls, never the game loop.
TEST(ogre_frame_sources_read_nothing_back) {
    const char* apis[] = {"readRequest(", "readComposedFrame(", "setWantsToDownload(", "convertFromTexture(",
                          "waitUntilCompleted", "readBackChecksums(", "copyContentsToMemory("};
    const std::set<std::string> allowed = {"MetalScreenshots.cpp", "MetalScreenshots.h", "DepthCheck.mm",
                                           "LightingCheck.mm", "WeatherCheck.mm", "LensCheck.mm", "GlChecks.mm", "Viewers.mm", "OgreWorld.mm", "OgreWorld.h", "main.mm"};
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator("src/platform/ogre")) {
        const std::string name = entry.path().filename().string();
        std::ifstream in(entry.path());
        CHECK(in.good());
        ++files;
        std::string line, loop;
        bool inLoop = false;
        int mainReads = 0;
        while (std::getline(in, line)) {
            const size_t first = line.find_first_not_of(" \t");
            if (first == std::string::npos || line.compare(first, 2, "//") == 0) continue;
            if (name == "main.mm" && line.find("platform::SdlInput input(parent);") != std::string::npos) inLoop = true;
            if (inLoop && line.rfind("int main(", 0) == 0) inLoop = false;
            for (const char* api : apis) {
                if (line.find(api) == std::string::npos) continue;
                if (!allowed.count(name) || inLoop) {
                    std::printf("  %s: %s\n", name.c_str(), line.c_str());
                    CHECK(false);
                }
                if (name == "main.mm") ++mainReads;
            }
        }
        // runCapture's one capture frame and the world check's checksum readback.
        if (name == "main.mm") CHECK_MSG(mainReads == 2, "main.mm read-back calls %d", mainReads);
    }
    CHECK(files > 20);
}

// E08: the HUD the OGRE build draws (drawHUD with shared depth) must not reach the legacy CPU depth consumers, which
// read zbuffer / pixDepth that only the legacy renderers fill. Its shared-depth extras are scanned body by body; the
// rest of GameHud.cpp may name only drawDoorHints, on its legacy branch.
TEST(ogre_hud_does_not_use_the_legacy_depth_buffers) {
    const char* consumers[] = {"occluded(", "pixelHidden(", "restoreNearer(", "depthFor(", "pixDepth", "zbuffer",
                               "groundDepth", "worldRgba"};
    auto body = [](const char* file, const std::string& signature) {
        std::ifstream in(file);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const size_t start = text.find(signature);
        if (start == std::string::npos) return std::string();
        return text.substr(start, text.find("\n}\n", start) - start);
    };
    for (const auto& [file, fn] : {std::pair<const char*, const char*>{"src/game/GameScene.cpp", "void Game::drawWorldInteractionHints("},
                                   {"src/game/GameScene.cpp", "void Game::drawSmokeVeil("}}) {
        const std::string text = body(file, fn);
        CHECK_MSG(text.size() > 100, "%s not found in %s", fn, file);
        for (const char* c : consumers) CHECK_MSG(text.find(c) == std::string::npos, "%s uses %s", fn, c);
    }
    std::ifstream hud("src/game/GameHud.cpp");
    CHECK(hud.good());
    std::string line;
    int doorHints = 0;
    while (std::getline(hud, line)) {
        doorHints += line.find("drawDoorHints(") != std::string::npos;
        for (const char* c : consumers) CHECK_MSG(line.find(c) == std::string::npos, "GameHud.cpp: %s", line.c_str());
    }
    CHECK(doorHints == 1);
}

// C05: the OGRE first-person lens and view space (platform/ogre/FirstPerson.h) against legacy's viewmodel camera.
TEST(ogre_first_person_lens_matches_the_legacy_viewmodel_projection) {
    const m3::Camera lens = viewmodelCamera();
    w3d::View world;   // the world view's own focal must not matter
    world.focal = 1900;
    for (const m3::V3 p : {m3::V3{0.2, -0.3, 1.0}, m3::V3{-0.5, 0.4, 2.5}, m3::V3{0.05, 0.0, 0.3}}) {
        const m3::V3 legacy = m3::project(p, lens);
        double px, py;
        CHECK(firstperson::ogrePixel(lens, world, p.x, p.y, p.z, px, py));
        CHECK_MSG(std::abs(px - legacy.x) < 1e-6 && std::abs(py - legacy.y) < 1e-6, "%.3f,%.3f vs %.3f,%.3f", px, py,
                  legacy.x, legacy.y);
        // Group space: toOgre of the mapped point is camera-local (x, y, -z).
        float gx, gy, gz;
        firstperson::toGroupSpace(p.x, p.y, p.z, gx, gy, gz);
        const ogrespace::V3 local = ogrespace::toOgre(gx, gy, gz);
        CHECK(std::abs(local.x - p.x) < 1e-6 && std::abs(local.y - p.y) < 1e-6 && std::abs(local.z + p.z) < 1e-6);
    }
    double px, py;
    CHECK(!firstperson::ogrePixel(lens, world, 0, 0, lens.nearZ * 0.5, px, py));   // inside the near plane
    // Legacy takes the lean roll and its zoom back off before it draws the held items: the zoom does not scale them.
    world.roll = 0.12;
    world.rollZoom = 1.1;
    CHECK(firstperson::ogrePixel(lens, world, 0.2, -0.3, 1.0, px, py));
    const m3::V3 legacy = m3::project({0.2, -0.3, 1.0}, lens);
    CHECK(std::abs(px - legacy.x) < 1e-6 && std::abs(py - legacy.y) < 1e-6);
    // A pose on the node equals the posed mesh: node(m, t) of the mapped point is the mapped posed point.
    m3::Xform xf;
    xf.r = m3::Mat3::rotY(0.4) * m3::Mat3::rotX(-0.2) * m3::Mat3::scale(1.2, 1.2, 1.2);
    xf.t = {0.3, -0.25, 0.9};
    double m[9], t[3];
    firstperson::poseToNode(xf, m, t);
    for (const m3::V3 p : {m3::V3{0.1, 0.02, -0.3}, m3::V3{-0.05, 0.0, 0.4}}) {
        float gx, gy, gz;
        firstperson::toGroupSpace(p.x, p.y, p.z, gx, gy, gz);
        const ogrespace::V3 local = ogrespace::toOgre(gx, gy, gz);
        const m3::V3 posed = xf.apply(p);
        firstperson::toGroupSpace(posed.x, posed.y, posed.z, gx, gy, gz);
        const ogrespace::V3 want = ogrespace::toOgre(gx, gy, gz);
        const double got[3] = {m[0] * local.x + m[1] * local.y + m[2] * local.z + t[0],
                               m[3] * local.x + m[4] * local.y + m[5] * local.z + t[1],
                               m[6] * local.x + m[7] * local.y + m[8] * local.z + t[2]};
        CHECK(std::abs(got[0] - want.x) < 1e-6 && std::abs(got[1] - want.y) < 1e-6 && std::abs(got[2] - want.z) < 1e-6);
    }
    // The first-person queue is a v2 queue after the world's default queue (10) and its sub-groups.
    CHECK(firstperson::kQueue >= 200 && firstperson::kQueue < 225);
}

// C03: the Metal sink gets one skinned soldier per living enemy within the view distance (it has no CPU sprites for
// the far ones, unlike legacy), posed and coloured as the legacy GPU renderer's, and each one's rifle in the dynamic
// mesh.
TEST(ogre_sink_gets_each_nearby_soldier_with_its_look_and_rifle) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.enemies().clear();
    t.addEnemy(1200, 1000, 3.1, bal::Personality::Cautious);
    t.addEnemy(1000, 1300, 1.0, bal::Personality::Cautious);
    t.addEnemy(2200, 1000, 0.0, bal::Personality::Cautious);   // beyond legacy's 850: OGRE has no sprite fallback
    t.addEnemy(1000 + cfg::VIEW_DIST + 100, 1000, 0.0, bal::Personality::Cautious);   // beyond the view distance
    t.addEnemy(1100, 900, 0.0, bal::Personality::Cautious).dead = true;
    w3d::MeshData none, armed;
    std::vector<w3d::SkinActor> actors = t.syncSoldiersInto(armed);
    t.syncDynamicMeshInto(none);   // the same frame without a skinning sink
    CHECK(actors.size() == 3);
    if (actors.size() != 3) return;
    CHECK(armed.v.size() > none.v.size() + 50);   // three rifles
    for (size_t i = 0; i < 3; ++i) {
        const Enemy& e = t.enemy(i);
        const w3d::SkinActor& a = actors[i];
        CHECK(std::abs(a.x - e.x) < 1e-3 && std::abs(a.y - e.y) < 1e-3 && std::abs(a.facing - e.facing) < 1e-3);
        const w3d::SkinActor expect = soldiergpu::actor(SoldierPose{}, t.lookFor(e), 0, 0, 0, 0, 1);
        CHECK(a.colors == expect.colors);
    }
    // Moving an enemy moves its palette's actor, not a rebuilt mesh: the bind mesh stays on the GPU.
    t.enemy(0).x += 40;
    actors = t.syncSoldiersInto(armed);
    CHECK(actors.size() == 3 && std::abs(actors[0].x - t.enemy(0).x) < 1e-3);
    // C04: a killed enemy stays, as a body along his ragdoll, with his dropped rifle. #211: legacy skins this floor's
    // bodies too (and lists them, so drawEnemies does not draw the procedural figure over them)...
    size_t listed = 0;
    CHECK(t.legacySoldiers(listed) == 2 && listed == 2);   // within 850 and alive
    const size_t before = armed.v.size();
    t.kill(0);
    CHECK(t.enemy(0).dead && t.enemy(0).rag.active);
    actors = t.syncSoldiersInto(armed);
    CHECK(actors.size() == 3);
    CHECK(armed.v.size() + 20 > before);   // his rifle is still there, now lying
    CHECK(t.legacySoldiers(listed) == 2 && listed == 2);
    // ...except while it fades out: legacy cannot blend a skinned body, so drawSoldier3D fades the CPU figure.
    t.enemy(0).deathT = t.enemy(0).bodyLife - bal::BODY_FADE_TIME * 0.5;
    CHECK(t.legacySoldiers(listed) == 1 && listed == 1);
    CHECK(t.syncSoldiersInto(armed).size() == 3);   // OGRE fades the skinned body itself
}

// #211: the Character tab caches its figure by soldierLookKey, so every part of the look must change the key (the
// cache once keyed on the colours only: a new helmet, face gear or pack kept showing the old figure).
TEST(soldier_look_key_changes_with_every_part_of_the_look) {
    SoldierLook base;
    base.uniform = RGBA(80, 90, 60);
    const uint64_t k = soldierLookKey(base);
    CHECK(soldierLookKey(base) == k);
    auto differs = [&](auto change) {
        SoldierLook l = base;
        change(l);
        return soldierLookKey(l) != k;
    };
    CHECK(differs([](SoldierLook& l) { l.uniform.g++; }));
    CHECK(differs([](SoldierLook& l) { l.uniformDark.r++; }));
    CHECK(differs([](SoldierLook& l) { l.pants.b++; }));
    CHECK(differs([](SoldierLook& l) { l.vest.r++; }));
    CHECK(differs([](SoldierLook& l) { l.helmet.g++; }));
    CHECK(differs([](SoldierLook& l) { l.gear.b++; }));
    CHECK(differs([](SoldierLook& l) { l.skin.r++; }));
    CHECK(differs([](SoldierLook& l) { l.helmetStyle = 2; }));
    CHECK(differs([](SoldierLook& l) { l.nvgType = 1; }));
    CHECK(differs([](SoldierLook& l) { l.nvgDown = true; }));
    CHECK(differs([](SoldierLook& l) { l.face = 3; }));
    CHECK(differs([](SoldierLook& l) { l.pack = 1; }));
    CHECK(differs([](SoldierLook& l) { l.hostile = true; }));
}

// C09c/C09b: a soldier just hit turns white for a moment (legacy pose.flash: the skin), and a body fades out over its
// last seconds (bal::bodyFade) instead of popping out.
TEST(ogre_sink_keeps_a_hit_soldiers_colours_and_fades_an_old_body) {
    GameTest t;
    t.setMap({}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.placePlayer(1000, 1000, 0);
    t.enemies().clear();
    t.addEnemy(1300, 1000, 3.1, bal::Personality::Cautious);
    t.addEnemy(1000, 1300, 1.0, bal::Personality::Cautious);
    w3d::MeshData mesh;
    std::vector<w3d::SkinActor> actors = t.syncSoldiersInto(mesh);
    CHECK(actors.size() == 2);
    if (actors.size() != 2) return;
    CHECK(actors[0].alpha == 1.0f && actors[1].alpha == 1.0f);
    const std::array<float, 18> plain = actors[0].colors;
    // When enemy.flash > 0, the skin color should be tinted white (indices 15,16,17 = RGB of skin)
    t.enemy(0).flash = 0.1;
    actors = t.syncSoldiersInto(mesh);
    CHECK(actors[0].colors[15] == 1.0f && actors[0].colors[16] == 1.0f && actors[0].colors[17] == 1.0f);  // skin goes white
    // Other colors (uniform, pants, vest, helmet, gear) should be unchanged
    for (int i = 0; i < 15; ++i) {
        CHECK(actors[0].colors[i] == plain[i]);
    }
    t.enemy(0).flash = 0;
    actors = t.syncSoldiersInto(mesh);
    CHECK(std::equal(plain.begin(), plain.end(), actors[0].colors.begin()));   // back to normal
    t.kill(1);
    Enemy& body = t.enemy(1);
    body.deathT = 1;
    actors = t.syncSoldiersInto(mesh);
    CHECK(actors.size() == 2 && actors[1].alpha == 1.0f);
    body.deathT = body.bodyLife - bal::BODY_FADE_TIME / 2;
    actors = t.syncSoldiersInto(mesh);
    CHECK(actors.size() == 2 && std::abs(actors[1].alpha - 0.5f) < 1e-3f);
    body.deathT = body.bodyLife;   // faded away: not sent at all
    actors = t.syncSoldiersInto(mesh);
    CHECK(actors.size() == 1);
}

// C09a/C09e: the awareness mark sits over a soldier's head through the world camera, only while some of him is in
// sight and he is alive; a sniper taking aim shows his glint once the aim has built far enough.
TEST(ogre_frame_marks_aware_soldiers_and_a_sniper_glint) {
    GameTest t;
    t.setMap({{1580, 1150, 40, 300}}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.placePlayer(1000, 1000, 0);
    t.enemies().clear();
    t.addEnemy(1400, 1000, cfg::kPi, bal::Personality::Cautious);
    t.addEnemy(1800, 1300, cfg::kPi, bal::Personality::Cautious);   // behind the wall
    t.addEnemy(600, 1000, 0, bal::Personality::Cautious);           // behind you
    Enemy& seen = t.enemy(0);
    auto marks = t.actorMarks();
    CHECK(marks.size() == 1);
    if (marks.size() != 1) return;
    CHECK(marks[0].enemy == &seen);
    CHECK_MSG(std::abs(marks[0].x - cfg::WIDTH / 2.0) < 4, "mark at x %.1f", marks[0].x);
    CHECK(marks[0].bodyH > 20 && marks[0].top < cfg::HEIGHT / 2.0);
    CHECK(!marks[0].glint);
    const double far = marks[0].bodyH;
    seen.x = 1200;   // nearer: bigger
    marks = t.actorMarks();
    CHECK(marks.size() == 1 && marks[0].bodyH > far * 1.5);
    // A sniper taking aim glints below the top of his head; not before his aim has built.
    seen.type = EnemyType::Sniper;
    seen.aimT = bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN * 0.5;
    marks = t.actorMarks();
    CHECK(marks.size() == 1 && !marks[0].glint);
    seen.aimT = bal::SNIPER_AIM_TIME;
    marks = t.actorMarks();
    CHECK(marks.size() == 1 && marks[0].glint && marks[0].aim == 1.0);
    CHECK(marks.size() == 1 && marks[0].gy > marks[0].top && std::abs(marks[0].gx - marks[0].x) < 4);
    // C10: through a scope the housing hides the world outside the ocular, so a mark out there is left off.
    seen.type = EnemyType::Rifleman;
    seen.aimT = 0;
    loadout::Loadout kit;
    kit.primary = loadout::SNIPER;
    t.applyKit(kit);
    t.setAds(1);
    seen.x = 1400;
    const double perPx = 400 / t.viewFocal();   // world units across per screen pixel at his distance
    seen.y = 1000 + 100 * perPx;                // 100 px to the side: inside the ocular
    CHECK(t.actorMarks().size() == 1);
    seen.y = 1000 + 300 * perPx;                // 300 px: on the screen, but on the scope's housing
    marks = t.actorMarks();
    CHECK(marks.empty());
    t.setAds(0);
    marks = t.actorMarks();
    CHECK(marks.size() == 1);
    t.kill(0);
    CHECK(t.actorMarks().empty());
}

// C09d: soldiers on other floors, as legacy drawEnemies shows them on a GPU frame: up an upper floor, those in the
// street a storey below (outside the building), and a soldier on his way to this floor walking the flight.
TEST(ogre_sink_shows_soldiers_on_other_floors) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) return;
    std::unique_ptr<GameTest> t(tp);
    Stair up{};
    for (const Stair& s : t->stairs()) {
        if (s.up) up = s;
    }
    t->climb(up);
    CHECK(t->level() != 0 && t->levelKind() == 1);
    t->clearAllSoldiers();
    const IRect f = t->footprint();
    const float sx = float(f.x - 300.0), sy = float(f.y + f.height / 2.0);
    Rng rng(3);
    t->groundEnemies().push_back(Enemy(sx, sy, rng));
    w3d::MeshData mesh;
    std::vector<w3d::SkinActor> actors = t->syncSoldiersInto(mesh);
    const float storey = float(cfg::WALL_WORLD_HEIGHT) + 0.5f;
    bool below = false;
    for (const auto& a : actors) below = below || (std::abs(a.x - sx) < 1e-3f && std::abs(a.z + storey) < 1e-3f);
    CHECK_MSG(below, "%zu actors, none a storey below in the street", actors.size());
    // C10: another floor's soldiers only within kOtherFloorReach (a full skinned body each).
    t->groundEnemies().back().x = t->player().x - GameTest::kOtherFloorReach - 200;
    t->groundEnemies().back().y = t->player().y;
    const size_t near = actors.size();
    actors = t->syncSoldiersInto(mesh);
    CHECK(actors.size() + 1 == near);
    // He comes up (or down) the flight: drawn at the height of the treads under him.
    t->groundEnemies().clear();
    const Stair st = t->stairs()[0];
    Transit tr{Enemy(0, 0, rng), t->level(), 0, {0, 0}, {0, 0}, false};
    tr.arrive = t->stairExitHere(st);
    Enemy w = tr.enemy;
    double rise = 0;
    for (double left = 10; left >= 0; left -= 0.05) {
        tr.t = left;
        if (t->transitOnFlight(tr, w, rise) && std::fabs(rise) > 0.3 && std::fabs(rise) < 0.7) break;
    }
    CHECK(std::fabs(rise) > 0.3 && std::fabs(rise) < 0.7);
    t->transits().push_back(tr);
    actors = t->syncSoldiersInto(mesh);
    bool walking = false;
    for (const auto& a : actors)
        walking = walking || (std::abs(a.x - float(w.x)) < 1e-3f && std::abs(a.z - float(rise) * storey) < 1e-2f);
    CHECK_MSG(walking, "%zu actors, none on the flight at %.2f storeys", actors.size(), rise);
}

// C04: the skin laid along a falling ragdoll, frame after frame. Through the palette and the actor transform, the
// torso is centred on its ragdoll segment with its right across the shoulders, and each limb starts at its parent's
// joint and points at its ragdoll point.
TEST(ogre_ragdoll_palette_keeps_the_skin_on_the_physics_joints) {
    struct Flat final : rag::World {
        double floorAt(double, double) const override { return 0; }
        bool solid(double, double, double) const override { return false; }
    } floor;
    const double tall = 0.52 * cfg::WALL_WORLD_HEIGHT;
    rag::Ragdoll body;
    body.start(300, 200, 0, 0.7, tall, 0);
    body.pushAll(30, -20, 0);
    double worstCentre = 0, worstTurn = 0;
    int frames = 0, segments = 0;
    for (int step = 0; step < 240; ++step) {
        body.step(1.0 / 60, floor);
        if (step % 20) continue;
        ++frames;
        const w3d::SkinActor a = soldiergpu::ragdoll(body.p, SoldierLook{}, 300, 200, 0, float(tall));
        for (float v : a.bones) CHECK(std::isfinite(v));
        // Model point through bone `slot` and the actor (facing 0, C01: model (x, y, z) to world (y, x, z)).
        auto world = [&](int slot, const float* q) {
            const float* m = a.bones.data() + 16 * slot;
            float p[3];
            for (int r = 0; r < 3; ++r) p[r] = m[r] * q[0] + m[4 + r] * q[1] + m[8 + r] * q[2] + m[12 + r];
            return m3::V3{a.x + a.height * p[1], a.y + a.height * p[0], a.z + a.height * p[2]};
        };
        float p0[3], p1[3];
        int slot, parent, j0, j1;
        for (int i = 0; soldiergpu::ragdollSegment(i, p0, p1, slot, parent, j0, j1); ++i) {
            ++segments;
            const m3::V3 w0 = world(slot, p0), w1 = world(slot, p1);
            const m3::V3 r0{body.p[j0].x, body.p[j0].y, body.p[j0].z}, r1{body.p[j1].x, body.p[j1].y, body.p[j1].z};
            if (parent < 0) {
                // The torso: centred on its segment, along it, its right across the shoulders.
                worstCentre = std::max(worstCentre, m3::length((w0 + w1) * 0.5 - (r0 + r1) * 0.5));
                worstTurn = std::max(worstTurn, 1 - m3::dot(m3::normalized(w1 - w0), m3::normalized(r1 - r0)));
                const float right[3] = {p0[0] + 1, p0[1], p0[2]};
                const m3::V3 up = m3::normalized(r1 - r0);
                m3::V3 across = m3::V3{body.p[rag::R_SHOULDER].x, body.p[rag::R_SHOULDER].y, body.p[rag::R_SHOULDER].z} -
                                m3::V3{body.p[rag::L_SHOULDER].x, body.p[rag::L_SHOULDER].y, body.p[rag::L_SHOULDER].z};
                across = m3::normalized(across - up * m3::dot(across, up));
                worstTurn = std::max(worstTurn, 1 - m3::dot(m3::normalized(world(slot, right) - w0), across));
            } else {
                // A limb: it starts where its parent puts the joint and points at its ragdoll segment's far end.
                worstCentre = std::max(worstCentre, m3::length(w0 - world(parent, p0)));
                worstTurn = std::max(worstTurn, 1 - m3::dot(m3::normalized(w1 - w0), m3::normalized(r1 - w0)));
            }
        }
    }
    CHECK(frames == 12 && segments == 120);
    CHECK_MSG(worstCentre < 1e-3 * tall, "the torso off its centre or a limb off its parent's joint by %.5f units",
              worstCentre);
    CHECK_MSG(worstTurn < 1e-5, "a segment turned off its ragdoll direction (1 - cos %.2e)", worstTurn);
    // It fell: the pelvis is near the floor, not standing.
    CHECK(body.p[rag::PELVIS].z < 0.25 * tall);
}

TEST(soldier_crouch_matches_mhsk_reference_vertex) {
    std::ifstream body("assets/models/soldier/body.mhsk", std::ios::binary);
    body.seekg(192 + 4976 * 52);
    float pos[3], weights[4];
    uint8_t joints[4];
    body.read(reinterpret_cast<char*>(pos), sizeof(pos));
    body.seekg(20, std::ios::cur); // skip normal, colour and material
    body.read(reinterpret_cast<char*>(joints), sizeof(joints));
    body.read(reinterpret_cast<char*>(weights), sizeof(weights));
    CHECK(body.good());
    if (!body) return;
    CHECK(joints[0] == 9 && joints[1] == 10);
    SoldierPose pose;
    pose.crouch = 1;
    const auto actor = soldiergpu::actor(pose, {}, 0, 0, 0, 0, 1.66f);
    const double reference[] = {0.20253228, 0.14034160, 0.38096784};
    for (int row = 0; row < 3; ++row) {
        double result = 0;
        for (int k = 0; k < 4; ++k) {
            CHECK(joints[k] < w3d::kSoldierBones);
            if (joints[k] >= w3d::kSoldierBones) return;
            const float* m = actor.bones.data() + 16 * joints[k] + row;
            result += weights[k] * (m[0]*pos[0] + m[4]*pos[1] + m[8]*pos[2] + m[12]);
        }
        CHECK(std::abs(result - reference[row]) < 1e-6);
    }
}

// C06: the held gun's GPU mesh and its OGRE node land exactly where the legacy viewmodel draws it, hip and aimed.
TEST(ogre_held_gun_node_matches_the_viewmodel_projection) {
    m3::Camera cam;
    cam.f = 600.0 / std::tan(cfg::toRadians(75.0) * 0.5);
    cam.cx = 600;
    cam.cy = 400;
    w3d::View view;
    view.ex = 37; view.ey = -12; view.ez = 51;
    view.yaw = 0.7; view.pitch = -0.2; view.roll = 0.05;
    view.focal = cam.f; view.cx = cam.cx; view.cy = cam.cy;
    gunmodel::Params p;
    p.weapon = loadout::M4;
    const gunmodel::Result gun = gunmodel::build(p);
    const heldgun::Mesh mesh = heldgun::build(gun.model);
    CHECK(mesh.v.size() % 3 == 0 && mesh.v.size() >= gun.model.polys.size() * 3);
    CHECK(mesh.key == heldgun::build(gunmodel::build(p).model).key);
    gunmodel::Params racked = p;
    racked.reload = 0.5;
    CHECK(mesh.key != heldgun::build(gunmodel::build(racked).model).key);
    const gunmodel::Pose hip = gunmodel::hipPose(p.weapon), ads = gunmodel::adsPose(p.weapon, gun);
    for (const gunmodel::Pose& pose : {hip, ads}) {
        const m3::Xform xf = gunmodel::tiltedPose(pose.pitch, pose.yaw, 0, pose.pos, gunmodel::ReloadTilt{});
        for (double scale : {1.0, 60.0}) {
            const heldgun::NodePose n = heldgun::nodePose(view, xf, scale);
            // A proper rotation: orthonormal, determinant +1.
            const double* r = n.rot;
            const double det = r[0]*(r[4]*r[8]-r[5]*r[7]) - r[1]*(r[3]*r[8]-r[5]*r[6]) + r[2]*(r[3]*r[7]-r[4]*r[6]);
            CHECK(std::abs(det - 1) < 1e-9);
            double worst = 0, worstPx = 0;
            int projected = 0;
            for (size_t i = 0; i < mesh.v.size(); i += 97) {
                const heldgun::Vert& v = mesh.v[i];
                const m3::V3 src{v.x, v.y, -double(v.z)};
                double g[3];
                heldgun::viewToGame(view, xf.apply(src), scale, g);
                const double o[3] = {g[0], g[2], g[1]};
                for (int k = 0; k < 3; ++k) {
                    const double node = n.pos[k] + n.scale * (r[k*3]*v.x + r[k*3+1]*v.y + r[k*3+2]*v.z);
                    worst = std::max(worst, std::abs(node - o[k]) / scale);
                }
                // The game-space point through the OGRE camera is where the legacy viewmodel camera puts it.
                double px, py;
                if (xf.apply(src).z > cam.nearZ && ogrespace::ogrePixel(view, g[0], g[1], g[2], px, py)) {
                    const m3::V3 legacy = m3::project(xf.apply(src), cam);
                    ++projected;
                    worstPx = std::max(worstPx, std::max(std::abs(px - legacy.x), std::abs(py - legacy.y)));
                }
            }
            CHECK_MSG(worst < 1e-5, "node vertex off by %g m", worst);
            CHECK_MSG(worstPx < 1e-6, "projection off by %g px", worstPx);
            CHECK(projected > 20);
        }
    }
    // The alignment metadata: aimed, the sight is on the crosshair; from the hip the muzzle is low and right.
    const m3::V3 sight = m3::project(gunmodel::tiltedPose(ads.pitch, ads.yaw, 0, ads.pos, {}).apply(gun.sight), cam);
    CHECK_MSG(std::abs(sight.x - 600) < 1.5 && std::abs(sight.y - 400) < 1.5, "sight at %.2f %.2f", sight.x, sight.y);
    const m3::V3 muzzle = m3::project(gunmodel::tiltedPose(hip.pitch, hip.yaw, 0, hip.pos, {}).apply(gun.muzzle), cam);
    CHECK(muzzle.x > 600 && muzzle.y > 400);
}

// C06 review: the GPU's cull direction rests on build()'s winding. Each triangle must wind counter-clockwise about its
// polygon's outward normal (mirrored), two-sided polygons come as reversed pairs, and facesEye must agree with the
// legacy rasteriser's per-polygon back-face test.
TEST(ogre_held_gun_winding_matches_the_legacy_back_face_test) {
    gunmodel::Params p;
    p.weapon = loadout::SHOTGUN;
    const gunmodel::Result gun = gunmodel::build(p);
    const heldgun::Mesh mesh = heldgun::build(gun.model);
    const gunmodel::Pose ads = gunmodel::adsPose(p.weapon, gun);
    const m3::Xform xf = heldgun::pose(ads);
    size_t at = 0, wrong = 0, pairs = 0, legacyMismatch = 0, tris = 0;
    for (const m3::Poly3& poly : gun.model.polys) {
        const m3::V3 c = [&] { m3::V3 sum{}; for (int k = 0; k < poly.n; ++k) sum = sum + xf.apply(poly.p[k]); return sum * (1.0 / poly.n); }();
        const bool legacyFront = m3::dot(xf.r.mul(poly.normal), c * -1.0) > 0;
        for (int i = 1; i + 1 < poly.n; ++i) {
            const heldgun::Vert &a = mesh.v[at], &b = mesh.v[at + 1], &d = mesh.v[at + 2];
            const double e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {d.x - a.x, d.y - a.y, d.z - a.z};
            const double cr[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            const double area = std::sqrt(cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2]);
            const double along = cr[0] * poly.normal.x + cr[1] * poly.normal.y - cr[2] * poly.normal.z;
            if (area > 1e-12 && along < -1e-9 * area) ++wrong;
            if (area > 1e-9) {
                ++tris;
                legacyMismatch += heldgun::facesEye(mesh, at, xf) != legacyFront;
            }
            at += 3;
            if (poly.twoSided) {
                const heldgun::Vert &ra = mesh.v[at], &rb = mesh.v[at + 1], &rc = mesh.v[at + 2];
                pairs += ra.x == a.x && rb.x == d.x && rc.x == b.x && ra.nx == -a.nx;
                at += 3;
            }
        }
    }
    CHECK(at == mesh.v.size());
    CHECK_MSG(wrong == 0, "%zu triangles wound against their normal", wrong);
    CHECK_MSG(legacyMismatch * 200 < tris, "facesEye disagrees with legacy on %zu of %zu triangles", legacyMismatch, tris);
    size_t twoSided = 0;
    for (const m3::Poly3& poly : gun.model.polys) twoSided += poly.twoSided ? poly.n - 2 : 0;
    CHECK(pairs == twoSided);
}

// C06b: sight glass (translucent panes) goes to the blended list with its alpha, reticles stay emissive, and a
// camouflage skin carries its blotches in the corner colours.
TEST(ogre_held_gun_carries_glass_reticles_and_camouflage) {
    for (int files : {1, 0}) {
        for (int optic : {attach::RED_DOT, attach::HOLO}) {
            gunmodel::Params p;
            p.weapon = loadout::M4;
            p.fit.id[attach::OPTIC] = optic;
            p.fileAttachments = p.fileModels = files != 0;
            const gunmodel::Result gun = gunmodel::build(p);
            const heldgun::Mesh m = heldgun::build(gun.model);
            size_t translucent = 0, emissive = 0, meshEmissive = 0;
            for (const m3::Poly3& q : gun.model.polys) {
                translucent += q.color.a < 255;
                emissive += q.emissive;
            }
            for (const auto& v : m.v) meshEmissive += (v.flags & heldgun::kEmissive) != 0;
            for (const auto& v : m.glass) {
                CHECK(v.a < 255);
                meshEmissive += (v.flags & heldgun::kEmissive) != 0;
            }
            std::printf("    files=%d optic=%d: %zu translucent polys, %zu glass verts, %zu emissive polys\n", files, optic,
                        translucent, m.glass.size(), emissive);
            CHECK((translucent == 0) == m.glass.empty());
            CHECK((emissive == 0) == (meshEmissive == 0));
        }
    }
    gunmodel::Params c;
    c.weapon = loadout::M4;
    c.fit.id[attach::MUZZLE] = attach::SUPPRESSOR;
    c.suppressor = true;
    c.fit.skin[attach::MUZZLE] = 2;   // woodland
    const heldgun::Mesh skinned = heldgun::build(gunmodel::build(c).model);
    std::set<uint32_t> colours;
    for (const auto& v : skinned.v) colours.insert(uint32_t(v.r) << 16 | uint32_t(v.g) << 8 | v.b);
    const attach::Skin& wood = attach::skinDef(2);
    auto near = [&](unsigned rgb) {   // a blotch colour (scaled by the part's light and dark) is present
        for (uint32_t col : colours) {
            const double r = (col >> 16) & 255, g = (col >> 8) & 255, b = col & 255;
            const double R = (rgb >> 16) & 255, G = (rgb >> 8) & 255, B = rgb & 255;
            for (double f = 0.55; f <= 1.25; f += 0.01)
                if (std::abs(r - R * f) < 2 && std::abs(g - G * f) < 2 && std::abs(b - B * f) < 2) return true;
        }
        return false;
    };
    CHECK(near(wood.base) && near(wood.a) && near(wood.b));
}

// C06a: what the OGRE first-person pass gets each frame: the gun at its viewmodel pose through the viewmodel lens (the
// mesh kept between frames), the aimed muzzle flash as a disc at the muzzle behind it, the blade when it is out, and
// nothing in third person.
TEST(ogre_held_item_follows_what_is_in_hand) {
    GameTest t;
    Game::HeldItem held;
    CHECK(t.heldItem(held));
    CHECK(held.mesh && !held.mesh->v.empty() && held.extraGlass.empty());
    const heldgun::Mesh* first = held.mesh;
    CHECK(std::abs(held.lens.f - 600.0 / std::tan(cfg::toRadians(75.0) * 0.5)) < 1e-9);
    const m3::Xform pose = t.heldPoseNow();
    for (int i = 0; i < 9; ++i) CHECK(std::abs(held.xf.r.m[i] - pose.r.m[i]) < 1e-12);
    const std::vector<heldgun::Vert> before = held.mesh->v;
    Game::HeldItem again;
    CHECK(t.heldItem(again) && again.mesh == first && again.mesh->v.size() == before.size() &&
          std::memcmp(again.mesh->v.data(), before.data(), before.size() * sizeof(heldgun::Vert)) == 0);   // same build
    // A reload moves the magazine: the held mesh is rebuilt with the gun (C06c keys it on heldGun's rebuilds).
    t.player().mag[t.player().weapon] = 0;
    t.reloadKey();
    t.run(0.4, {});
    CHECK(t.heldItem(again));
    CHECK(again.mesh->v.size() != before.size() ||
          std::memcmp(again.mesh->v.data(), before.data(), before.size() * sizeof(heldgun::Vert)) != 0);
    // Aimed and firing: the muzzle flash (#162) gathered at the muzzle (its jets reach a few cm out of it).
    t.setAds(1.0);
    t.setMuzzleFlash(0.05);
    CHECK(t.heldItem(held));
    CHECK(!held.extraGlass.empty() && held.extraGlass.size() % 3 == 0);
    m3::V3 centre{};
    for (const auto& v : held.extraGlass) {
        centre = centre + held.xf.apply({v.x, v.y, -double(v.z)});
        CHECK(v.flags & heldgun::kEmissive);
    }
    centre = centre * (1.0 / held.extraGlass.size());
    const m3::V3 tip = held.xf.apply(t.heldMuzzle());
    CHECK_MSG(m3::length(centre - tip) < 0.05, "flash centre off the muzzle by %g m", m3::length(centre - tip));
    t.setAds(0.0);
    CHECK(t.heldItem(held) && held.extraGlass.empty());   // from the hip the canvas draws it over the gun
    t.setMuzzleFlash(0);
    // The HUD's marks skip what the gun covers: hit on the gun's own pixels, miss on the empty sky above it.
    CHECK(t.heldItem(held));
    {
        int hits = 0, tries = 0;
        for (const auto& v : held.mesh->v) {
            if (++tries % 97) continue;
            const m3::V3 p = m3::project(held.xf.apply({v.x, v.y, -double(v.z)}), held.lens);
            if (p.x > 2 && p.y > 2 && p.x < cfg::WIDTH - 2 && p.y < cfg::HEIGHT - 2) hits += t.heldCovers(p.x, p.y);
        }
        CHECK_MSG(hits > 50, "only %d gun corners covered", hits);
        CHECK(!t.heldCovers(cfg::WIDTH / 2.0, 20));
    }
    t.setMeleeOut(true);
    CHECK(t.heldItem(held) && held.mesh != first);
    t.setMeleeOut(false);
    t.setThirdPerson(true);
    CHECK(!t.heldItem(held));
}

// C07: every weapon family's fixture states (reload, ammo check, inspection, recoil, bolt, attachment kits) build a
// GPU mesh, the states that move parts differ from the hip build, and aimed the sight is on the crosshair.
TEST(ogre_held_gun_family_states_move_their_parts) {
    m3::Camera cam;
    cam.f = 600.0 / std::tan(cfg::toRadians(75.0) * 0.5);
    cam.cx = 600;
    cam.cy = 400;
    CHECK(heldgun::families().size() == 9);
    for (const heldgun::Family& fam : heldgun::families()) {
        const auto list = heldgun::cases(fam);
        CHECK_MSG(list.size() >= 8, "%s: %zu states", fam.name, list.size());
        uint64_t hip = 0;
        std::set<uint64_t> keys;
        for (const heldgun::Case& c : list) {
            const gunmodel::Result gun = gunmodel::build(c.params);
            const heldgun::Mesh mesh = heldgun::build(gun.model);
            CHECK_MSG(mesh.v.size() > 300, "%s: %zu vertices", c.name.c_str(), mesh.v.size());
            if (c.name == std::string(fam.name) + "-hip") hip = mesh.key;
            CHECK_MSG(hip != 0, "%s listed before the hip build", c.name.c_str());
            if (c.partsMove) CHECK_MSG(mesh.key != hip, "%s did not move a part", c.name.c_str());
            keys.insert(mesh.key);
            if (c.name == std::string(fam.name) + "-ads") {
                const m3::V3 sight = m3::project(c.xf.apply(gun.sight), cam);
                CHECK_MSG(std::abs(sight.x - 600) < 1.5 && std::abs(sight.y - 400) < 1.5, "%s sight at %.2f %.2f",
                          c.name.c_str(), sight.x, sight.y);
            }
        }
        CHECK_MSG(keys.size() >= 5, "%s: only %zu distinct builds", fam.name, keys.size());
    }
}

// C08b: the melee swing pose (shared by drawMelee and the OGRE fixture) hits its keyframes and moves between them.
TEST(melee_swing_pose_keeps_its_keyframes) {
    const m3::Xform ready = gunmodel::meleePose(0), cut = gunmodel::meleePose(0.6), back = gunmodel::meleePose(1.0);
    CHECK(std::abs(ready.t.x - 0.10) < 1e-12 && std::abs(ready.t.y + 0.12) < 1e-12 && std::abs(ready.t.z - 0.36) < 1e-12);
    CHECK(std::abs(cut.t.x + 0.05) < 1e-12 && std::abs(cut.t.z - 0.46) < 1e-12);
    for (int i = 0; i < 9; ++i) CHECK(std::abs(ready.r.m[i] - back.r.m[i]) < 1e-12);
    const m3::Xform mid = gunmodel::meleePose(0.45);
    CHECK(mid.t.x < 0.20 && mid.t.x > -0.05);
}

// C08c: the helicopter as world geometry lands where drawHeli's own transform puts it for any view, its rotors turn,
// and the fast ropes run from the door points to the ground.
TEST(ogre_helicopter_mesh_matches_the_legacy_placement) {
    const helimodel::HeliModel& hm = helimodel::get("assets");
    const double s = bal::HELI_SCALE;
    helimesh::State st;
    st.x = 900; st.y = -300; st.z = 420; st.heading = 2.1; st.pitch = 0.08; st.roll = 0.3; st.rotor = 1.1; st.tail = 0.4;
    w3d::MeshData mesh;
    helimesh::append(mesh, hm, st, s);
    const size_t hull = hm.body.polys.size();
    CHECK(!mesh.v.empty() && mesh.idx.size() % 3 == 0);
    // Legacy: view = rotY(heading - angle) * rotX(-pitch) * rotZ(roll) * p + (dx * right + dy * fwd ..., z - eyeZ, camZ).
    const double ex = 100, ey = 250, eyeZ = 60;
    double worst = 0;
    size_t vi = 0;
    for (double angle : {0.0, 0.9, -2.5}) {
        const double ca = std::cos(angle), sa = std::sin(angle);
        m3::Xform xf;
        xf.r = m3::Mat3::rotY(st.heading - angle) * m3::Mat3::rotX(-st.pitch) * m3::Mat3::rotZ(st.roll);
        xf.t = {(st.x - ex) * -sa + (st.y - ey) * ca, st.z - eyeZ, (st.x - ex) * ca + (st.y - ey) * sa};
        vi = 0;
        for (size_t pi = 0; pi < hull; ++pi) {
            const m3::Poly3& p = hm.body.polys[pi];
            for (int c = 0; c < p.n; ++c, ++vi) {
                const w3d::Vert& v = mesh.v[vi];
                const m3::V3 legacy = xf.apply(p.p[c]);
                const double X = (v.x - ex) * -sa + (v.y - ey) * ca, Z = (v.x - ex) * ca + (v.y - ey) * sa;
                worst = std::max({worst, std::abs(X - legacy.x), std::abs(v.z - eyeZ - legacy.y), std::abs(Z - legacy.z)});
            }
        }
    }
    CHECK_MSG(worst < 1e-2, "hull off by %g units", worst);
    // Turning the main rotor moves only rotor vertices.
    helimesh::State turned = st;
    turned.rotor += 0.7;
    w3d::MeshData mesh2;
    helimesh::append(mesh2, hm, turned, s);
    CHECK(mesh2.v.size() == mesh.v.size());
    double hullMoved = 0, rotorMoved = 0;
    for (size_t i = 0; i < mesh.v.size(); ++i) {
        const double d = std::hypot(mesh.v[i].x - mesh2.v[i].x, mesh.v[i].y - mesh2.v[i].y, mesh.v[i].z - mesh2.v[i].z);
        (i < vi ? hullMoved : rotorMoved) = std::max(i < vi ? hullMoved : rotorMoved, d);
    }
    CHECK(hullMoved == 0);
    CHECK(rotorMoved > 10);
    // The ropes: two, from the door points (Game::heliLocal) at the rope height down to the ground.
    w3d::MeshData r;
    helimesh::ropes(r, hm, st, s, 0.0);
    CHECK(r.v.size() == 2 * 12 * 2 * 4);
    double tx, ty;
    helimesh::local(st, s, hm.ropeX, hm.ropeY, tx, ty);
    double top = -1e9, bottom = 1e9, near = 1e9;
    for (const auto& v : r.v) {
        top = std::max(top, double(v.z));
        bottom = std::min(bottom, double(v.z));
        if (v.z > st.z + hm.ropeZ * s - 1) near = std::min(near, std::hypot(v.x - tx, v.y - ty));
    }
    CHECK(std::abs(top - (st.z + hm.ropeZ * s)) < 1e-3 && std::abs(bottom) < 1e-3 && near < 2);
}

// C08: a thrown grenade tumbles end over end about its middle in the air, about an axis fixed at the throw, and eases
// back upright once it rests, on the ground or on a prop's top; its fuse light rides the turned top.
TEST(ogre_thrown_grenade_tumbles_in_the_air_and_rests_upright) {
    Grenade g(300, 140, 200, 0, 2.0);
    g.kind = loadout::UTIL_FRAG;
    g.h = 0.4;
    const double dt = 0.01;
    worldsprites::spinStep(g, 0.04, dt);
    CHECK(g.spinAxisSet && std::abs(g.spinHeading) < 1e-12 && std::abs(g.spin - 0.09) < 1e-12);
    // A bounce off a wall reverses the flight; the axis stays.
    g.vx = -90;
    worldsprites::spinStep(g, 0.04, dt);
    CHECK(std::abs(g.spinHeading) < 1e-12 && std::abs(g.spin - 0.18) < 1e-12);
    g.vx = 200;
    g.spin = 4.5;
    auto mesh = [&](double spin) {
        g.spin = spin;
        w3d::MeshData m;
        worldsprites::append(m, {}, {g}, 0, 0, 0.5);
        return m;
    };
    const w3d::MeshData a = mesh(4.5), b = mesh(5.4);
    w3d::MeshData up;
    worldsprites::utility(up, 300, 140, float(g.h * cfg::WALL_WORLD_HEIGHT), g.kind, 0, worldsprites::fuseLight(g, 0.5));
    CHECK(a.v.size() == b.v.size() && a.v.size() == up.v.size());
    const float cz = float(g.h * cfg::WALL_WORLD_HEIGHT) + 4.75f;
    double moved = 0, worstRadius = 0, worstNormal = 0, worstY = 0;
    const size_t body = a.v.size() - (worldsprites::fuseLight(g, 0.5) > 0 ? 4 : 0);
    for (size_t i = 0; i < body; ++i) {
        const auto& p = a.v[i]; const auto& q = up.v[i];
        moved = std::max(moved, double(std::abs(p.z - q.z)));
        // A rotation about the middle keeps every distance to it, and keeps normals unit length.
        const double r0 = std::hypot(q.x - 300, q.y - 140, q.z - cz), r1 = std::hypot(p.x - 300, p.y - 140, p.z - cz);
        worstRadius = std::max(worstRadius, std::abs(r0 - r1));
        worstNormal = std::max(worstNormal, double(std::abs(std::hypot(p.nx, p.ny, p.nz) - std::hypot(q.nx, q.ny, q.nz))));
        worstY = std::max(worstY, double(std::abs(p.y - q.y)));   // flying along +x, it turns about the y axis
    }
    CHECK(moved > 1);
    CHECK(worstRadius < 1e-3 && worstNormal < 1e-4 && worstY < 1e-3);
    bool differs = false;
    for (size_t i = 0; i < body; ++i) differs |= std::abs(a.v[i].x - b.v[i].x) > 0.01f;
    CHECK(differs);   // turned further a tenth of a second later
    // Resting on a prop's top (well above the 0.06 the legacy sprite tests): it settles upright and stays still.
    Grenade r(300, 140, 1, 0, 2.0);
    r.h = 0.39;
    r.vh = 0;
    r.spin = 7.0;
    for (int i = 0; i < 40; ++i) worldsprites::spinStep(r, 0.35 + 0.04, dt);
    CHECK_MSG(std::abs(r.spin - 6.283185307179586) < 1e-9, "spin %g", r.spin);
    const double settled = r.spin;
    worldsprites::spinStep(r, 0.39, dt);
    CHECK(r.spin == settled);
    // Item drops and a grenade that was never thrown keep the upright E03 geometry.
    Grenade still(300, 140, 0, 0, 2.0);
    still.h = 0;
    w3d::MeshData placed, flat;
    worldsprites::append(placed, {}, {still}, 0, 0, 1.0);
    worldsprites::utility(flat, 300, 140, 0, still.kind, 0, worldsprites::fuseLight(still, 1.0));
    CHECK(placed.v.size() == flat.v.size());
    double off = 0;
    for (size_t i = 0; i < flat.v.size() && i < placed.v.size(); ++i)
        off = std::max({off, double(std::abs(placed.v[i].x - flat.v[i].x)), double(std::abs(placed.v[i].z - flat.v[i].z))});
    CHECK(off < 1e-4);
}

TEST(gpu_soldier_bone_palette_animates_arms_and_crouch) {
    SoldierPose idle;
    idle.idle = 0;
    const SoldierLook look = lookFromProfile(Profile{});
    const w3d::SkinActor a = soldiergpu::actor(idle, look, 100, 200, 0, 0, 100);
    CHECK(a.bones.size() == w3d::kSoldierBones * 16);
    CHECK(std::abs(a.height - 100.0f / 1.66f) < 0.01f);
    SoldierPose aimed = idle;
    aimed.raise = 1;
    aimed.crouch = 1;
    const w3d::SkinActor b = soldiergpu::actor(aimed, look, 100, 200, 0, 0, 100);
    // Arm pose changes while the hips drop; the full array remains a valid finite shader palette.
    CHECK(std::abs(a.bones[3 * 16 + 5] - b.bones[3 * 16 + 5]) > 0.01f);
    CHECK(b.bones[14] < a.bones[14] - 0.09f);
    for (float v : b.bones) CHECK(std::isfinite(v));
    SoldierPose running = idle;
    running.speed01 = 1;
    running.run = 1;
    running.walk = cfg::kPi / 2;
    const w3d::SkinActor c = soldiergpu::actor(running, look, 100, 200, 0, 0, 100);
    CHECK(std::abs(c.bones[9 * 16 + 6] - a.bones[9 * 16 + 6]) > 0.05f);
    CHECK(std::abs(c.bones[12 * 16 + 6] - a.bones[12 * 16 + 6]) > 0.05f);
}

TEST(gpu_soldier_weapon_attachment_uses_the_correct_gun_and_pose) {
    SoldierPose p;
    CHECK(buildSoldierWeapon(p, 1).polys.size() > 20);
    const size_t rifle = buildSoldierWeapon(p, 1).polys.size();
    p.weapon = 1;
    CHECK(buildSoldierWeapon(p, 1).polys.size() != rifle);
    p.weapon = 2;
    CHECK(buildSoldierWeapon(p, 1).polys.size() != rifle);
    p.armed = false;
    CHECK(buildSoldierWeapon(p, 1).polys.empty());
}

namespace {
bool sameV3(const m3::V3& a, const m3::V3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool sameRgba(const RGBA& a, const RGBA& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }
bool samePolys(const m3::Model& a, const m3::Model& b) {
    if (a.polys.size() != b.polys.size()) return false;
    for (size_t i = 0; i < a.polys.size(); ++i) {
        const m3::Poly3 &x = a.polys[i], &y = b.polys[i];
        if (x.n != y.n || !sameV3(x.normal, y.normal) || !sameRgba(x.color, y.color) || x.layer != y.layer
            || x.twoSided != y.twoSided || x.emissive != y.emissive || x.smooth != y.smooth || x.pattern != y.pattern
            || !sameRgba(x.color2, y.color2) || !sameRgba(x.color3, y.color3) || x.gloss != y.gloss
            || x.surface != y.surface) return false;
        for (int k = 0; k < x.n; ++k)
            if (!sameV3(x.p[k], y.p[k]) || !sameV3(x.vn[k], y.vn[k]) || !sameV3(x.uv[k], y.uv[k])) return false;
    }
    return true;
}
}

TEST(soldier_weapon_cache_is_identical_to_a_fresh_build_and_does_not_rebuild) {
    clearSoldierRifleCache();
    CHECK(soldierRifleBuilds() >= 0);
    const int base = soldierRifleBuilds();
    int distinct = 0;
    for (int weapon = 0; weapon < 3; ++weapon)
        for (int muzzle = 0; muzzle < 2; ++muzzle) {
            ++distinct;
            for (int i = 0; i < 6; ++i) {
                SoldierPose p;
                p.weapon = weapon;
                p.muzzle = muzzle != 0;
                p.walk = 0.37 * i;
                p.idle = 1.9 * i + 0.3;
                p.raise = i / 5.0;
                p.speed01 = i % 2 ? 1.0 : 0.3;
                p.run = i % 3 / 2.0;
                p.lean = 0.2 * i - 0.5;
                p.crouch = i % 2 ? 0.8 : 0.0;
                p.aimPitch = 0.1 * i - 0.2;
                const m3::Model fresh = buildSoldierWeaponUncached(p, 1);
                CHECK(!fresh.polys.empty());
                CHECK(samePolys(buildSoldierWeapon(p, 1), fresh));   // miss on i == 0, hits after
                CHECK(samePolys(buildSoldierWeapon(p, 1), fresh));
            }
        }
    CHECK_MSG(soldierRifleBuilds() - base == distinct, "built %d rifles for %d keys", soldierRifleBuilds() - base, distinct);
    const int after = soldierRifleBuilds();
    SoldierPose q;
    for (int i = 0; i < 100; ++i) { q.walk = i * 0.1; buildSoldierWeapon(q, 1); }
    CHECK(soldierRifleBuilds() - after <= 1);
    // 20 soldiers, 200 frames: cached vs uncached, reported for the handoff.
    using clk = std::chrono::steady_clock;
    SoldierPose r;
    size_t sink = 0;
    const auto t0 = clk::now();
    for (int f = 0; f < 200; ++f) for (int s = 0; s < 20; ++s) { r.walk = f * 0.1 + s; sink += buildSoldierWeaponUncached(r, 1).polys.size(); }
    const auto t1 = clk::now();
    for (int f = 0; f < 200; ++f) for (int s = 0; s < 20; ++s) { r.walk = f * 0.1 + s; sink += buildSoldierWeapon(r, 1).polys.size(); }
    const auto t2 = clk::now();
    std::printf("  [C10a] 4000 weapon builds: uncached %.1f ms, cached %.1f ms (%zu)\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(),
                std::chrono::duration<double, std::milli>(t2 - t1).count(), sink);
    clearSoldierRifleCache();
}

TEST(a_3d_soldier_has_a_different_silhouette_from_the_side_and_hides_behind_walls) {
    SoldierPose pose;
    const m3::Model m = buildSoldierModel(pose, lookFromProfile(Profile{}), true);
    m3::RasterOut front, side;
    CHECK(rasterSoldier(m, 0, nullptr, front));
    CHECK(rasterSoldier(m, cfg::kPi / 2, nullptr, side));
    CHECK(coveredPixels(front) > 500);
    CHECK_MSG(std::abs(front.w - side.w) > 4 || std::abs(coveredPixels(front) - coveredPixels(side)) > 200,
              "front %dx%d (%d px), side %dx%d (%d px)", front.w, front.h, coveredPixels(front), side.w, side.h,
              coveredPixels(side));
    std::vector<float> wall(cfg::WIDTH * cfg::HEIGHT, 100.0f);   // a wall 100 units away, nearer than the soldier
    m3::RasterOut hidden;
    CHECK(!rasterSoldier(m, 0, wall.data(), hidden) || coveredPixels(hidden) == 0);
    std::vector<float> far(cfg::WIDTH * cfg::HEIGHT, 5000.0f);
    m3::RasterOut shown;
    CHECK(rasterSoldier(m, 0, far.data(), shown) && coveredPixels(shown) == coveredPixels(front));
}

TEST(a_soldier_right_in_your_face_or_through_a_15x_scope_is_drawn_safely_and_quickly) {
    SoldierPose pose;
    const m3::Model m = buildSoldierModel(pose, lookFromProfile(Profile{}), 2);
    const auto t0 = std::chrono::steady_clock::now();
    for (double f : {cfg::focalPx(cfg::FOV), cfg::focalPx(cfg::FOV) * 15}) {
        for (double z : {2.5, 12.0, 40.0}) {   // the nearest at the near plane, partly cut by it
            m3::Xform xf{m3::Mat3::scale(88, 88, 88), {0, -60, z}};
            m3::Camera cam{f, cfg::WIDTH / 2.0, cfg::HEIGHT / 2.0, 2};
            m3::RasterOut out;
            m3::RasterClip lens{400, 200, 800, 600};
            m3::rasterize(m, xf, cam, m3::Light{}, cfg::WIDTH, cfg::HEIGHT, nullptr, 1.0, out, lens);
            CHECK_MSG(out.w <= 400 && out.h <= 400 && out.x0 >= 400 && out.y0 >= 200, "f %.0f z %.1f: %dx%d at %d,%d", f, z,
                      out.w, out.h, out.x0, out.y0);
            m3::rasterize(m, xf, cam, m3::Light{}, cfg::WIDTH, cfg::HEIGHT, nullptr, 1.0, out);
            CHECK(out.w <= cfg::WIDTH && out.h <= cfg::HEIGHT);
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    12 close-up soldier renders: %.1f ms\n", ms);
    CHECK_MSG(ms < 1500, "%.0f ms", ms);   // generous: about 100 ms on an M1 under load
}

TEST(the_player_starts_out_of_every_soldiers_reach_and_sight_and_unseen_for_a_while) {
    int exposed = 0, total = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            GameTest t(layout, seed * 131 + layout, true);
            total++;
            const Player& p = t.player();
            bool bad = false;
            for (const Enemy& e : t.activeEnemies()) {
                if (e.dead) {
                    continue;
                }
                const double d = std::hypot(e.x - p.x, e.y - p.y);
                if (d < bal::SPAWN_CLEAR_DIST || (d < bal::SPAWN_CLEAR_SIGHT && t.los(e.x, e.y, p.x, p.y))) {
                    bad = true;
                }
            }
            exposed += bad;
            CHECK(t.spawnGrace() > 0);                                  // and nobody can see them at first
        }
    }
    CHECK_MSG(exposed == 0, "%d of %d starts were exposed", exposed, total);
}

TEST(soldiers_cannot_see_the_player_during_the_spawn_grace_but_can_after) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1400, 1800, cfg::kPi, bal::Personality::Cautious);   // facing the player in plain view
    t.setGrace(2.0);
    t.run(1.5);
    CHECK(t.enemy(0).aw.state == AwareState::Unaware);
    t.run(4.0);
    CHECK(t.enemy(0).aw.state != AwareState::Unaware);              // the grace is over: he has seen the player
}

TEST(the_interact_key_can_be_rebound) {
    settings::Settings s;
    CHECK(s.keys[settings::ACT_INTERACT] == 'F');
    s.rebind(settings::ACT_INTERACT, 'I');
    CHECK(s.keys[settings::ACT_INTERACT] == 'I');
}

TEST(grenades_are_thrown_far_and_harder_when_aimed_up) {
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    const double flat = t.throwDistance(0.0);
    const double lob = t.throwDistance(-0.3);
    std::printf("    frag lands %.0f units away flat, %.0f lobbed (about %.0f m)\n", flat, lob, flat / 43.0);
    CHECK(flat > 1100);                 // well over 25 m
    CHECK(lob > flat);                  // looking up adds distance
    CHECK(lob < 3200);                  // but it is still a throw, not artillery
}

TEST(a_thrown_grenade_in_the_flashlight_beam_is_lit_by_it) {
    GameTest t(0, 1);
    t.setMap({});
    t.setEnvironment(env::NIGHT, env::CLEAR);
    t.placePlayer(1000, 1800, 0);
    const double dark = t.thrownGrenadeLit(1300, 1800);
    CHECK(dark < 0.8);
    t.fitLaserKind(4);
    CHECK(t.flashlightOn());
    const double inBeam = t.thrownGrenadeLit(1300, 1800);
    CHECK(inBeam > dark * 1.3 && inBeam <= 1.1);
    CHECK(std::fabs(t.thrownGrenadeLit(1000, 2100) - dark) < 1e-9);   // off to the side: outside the beam
}

TEST(a_grenade_in_hand_is_dark_at_night_and_bright_by_day) {
    GameTest t(0, 1);
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.setEnvironment(env::DAY, env::CLEAR);
    const double day = t.heldItemLit();
    t.setEnvironment(env::NIGHT, env::CLEAR);
    const double night = t.heldItemLit();
    CHECK(day > 0.8 && day <= 1.1);
    CHECK(night < 0.6 && night >= 0.25);   // no longer the full-bright 1.0 it always was
}

TEST(classic_flashlight_reaches_the_near_floor_only_when_aimed_down) {
    GameTest t(0, 1);
    t.setMap({});
    t.setEnvironment(env::NIGHT, env::CLEAR);
    t.fitLaserKind(4);
    const auto down = t.classicGroundPixel(-0.5);
    const auto up = t.classicGroundPixel(0.5);
    t.toggleFlash();
    CHECK(t.classicGroundPixel(0.5) == up);
    CHECK(down > t.classicGroundPixel(-0.5));
}

TEST(a_flashlight_lights_a_cone_toggles_with_the_laser_key_and_reveals_the_player) {
    CHECK(attach::def(attach::FLASHLIGHT).laser == 4 && attach::def(attach::FLASHLIGHT).slot == attach::LIGHT);
    {   // the flashlight and a laser can be worn together, each in its own slot
        attach::Fit f;
        f[attach::LASER] = attach::LASER_RED;
        f[attach::LIGHT] = attach::FLASHLIGHT;
        const loadout::WeaponDef e = attach::effective(loadout::M4, f);
        CHECK(e.laser == 1 && e.light);
        CHECK(attach::effective(loadout::M4, attach::Fit{}).light == false);
    }
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        CHECK(attach::fits(w, attach::FLASHLIGHT));
    }
    // The beam shape: full on the axis, nothing beyond about 29 degrees, and weaker with distance.
    CHECK(std::fabs(GameTest::cone(0.0) - 1.0) < 1e-9);
    CHECK(GameTest::cone(0.6) == 0.0);
    CHECK(GameTest::cone(0.1) > GameTest::cone(0.3));
    CHECK(GameTest::fall(100) > GameTest::fall(800) && GameTest::fall(1300) == 0.0);
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    CHECK(!t.flashlightOn() && t.flashBoost(0, 300) == 0.0);       // nothing fitted
    t.fitLaserKind(4);
    CHECK(t.flashlightOn() && t.flashBoost(0, 300) > 0.5);
    CHECK(t.flashBoost(0.6, 300) == 0.0);                           // outside the beam
    t.toggleFlash();                                                // the flashlight key switches it off
    CHECK(!t.flashlightOn() && t.flashBoost(0, 300) == 0.0);
    t.toggleFlash();
    CHECK(t.flashlightOn());
    // A torch makes the soldier see you faster than the same view without it.
    auto timeToNotice = [](bool torch) {
        GameTest g;
        g.setMap({});
        g.placePlayer(1000, 1800, 0);
        if (torch) {
            g.fitLaserKind(4);
        }
        g.addEnemy(1900, 1800, cfg::kPi, bal::Personality::Cautious);
        double t = 0;
        while (t < 12 && g.enemy(0).aw.state == AwareState::Unaware) {
            g.run(0.1);
            t += 0.1;
        }
        return t;
    };
    CHECK(timeToNotice(true) < timeToNotice(false));
}

TEST(a_building_with_an_upper_floor_looks_two_storey_from_outside_and_others_do_not) {
    int tinted = 0, uppers = 0, strayTints = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 4; seed++) {
            Rng rng(seed * 29 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<IRect> upperFootprints;
            for (const auto& f : m.floors) {
                if (f->level == 1) {
                    upperFootprints.push_back(f->footprint);
                    uppers++;
                }
            }
            auto inUpper = [&](const IRect& w) {
                for (const IRect& fp : upperFootprints) {
                    if (w.x >= fp.x - 2 && w.y >= fp.y - 2 && w.x + w.width <= fp.x + fp.width + 2
                        && w.y + w.height <= fp.y + fp.height + 2) {
                        return true;
                    }
                }
                return false;
            };
            std::vector<int> tintedIn(upperFootprints.size(), 0);
            for (size_t i = 0; i < m.walls.size(); i++) {
                if (!(m.wallTint[i] & kTintStorey)) {
                    continue;
                }
                tinted++;
                CHECK(m.wallHeight[i] > 0.99f);                      // only full-height building walls carry it
                if (!inUpper(m.walls[i])) {
                    strayTints++;                                    // a wall that belongs to no building with an upper floor
                }
                for (size_t k = 0; k < upperFootprints.size(); k++) {
                    const IRect& fp = upperFootprints[k];
                    const IRect& w = m.walls[i];
                    if (w.x >= fp.x - 2 && w.y >= fp.y - 2 && w.x + w.width <= fp.x + fp.width + 2
                        && w.y + w.height <= fp.y + fp.height + 2) {
                        tintedIn[k]++;
                    }
                }
            }
            for (size_t k = 0; k < upperFootprints.size(); k++) {
                // Every building you can climb in shows it on at least one windowed wall.
                CHECK_MSG(tintedIn[k] > 0, "layout %d seed %d: an upper-floor building has no storey walls", layout, static_cast<int>(seed));
            }
        }
    }
    CHECK(uppers > 0 && tinted > 0);
    CHECK_MSG(strayTints == 0, "%d storey-tinted walls outside any upper-floor building", strayTints);
}

TEST(blood_droplets_arc_down_and_stain_the_floor_where_they_land_and_gore_off_shows_none) {
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    t.setGore(true);
    t.spill(2000, 1800, true);
    const size_t drops = t.bloodDroplets();
    CHECK(drops >= 15);
    t.run(0.05);
    CHECK(t.bloodDroplets() > 0);                       // in flight
    t.run(2.0);
    CHECK(t.bloodDroplets() == 0);                      // all landed
    CHECK(t.bloodCells() >= 8);                         // and left stains (a pool plus the spray)
    GameTest off;
    off.setMap({});
    off.placePlayer(500, 1800, 0);
    off.setGore(false);
    off.spill(2000, 1800, true);
    off.run(2.0);
    CHECK(off.bloodDroplets() == 0 && off.bloodCells() == 0);   // the setting really turns it off
}

TEST(appearance_options_are_saved_clamped_and_change_the_soldier_and_gloves) {
    Profile p;
    CHECK(p.skin == 0 && p.face == 0 && p.vestStyle == 0 && p.gloves == 0 && p.pack == 0);
    p.skin = 4;
    p.face = 2;
    p.vestStyle = 3;
    p.gloves = 1;
    p.pack = 1;
    const std::string path = "build/test_profile_look.txt";
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    CHECK(q.skin == 4 && q.face == 2 && q.vestStyle == 3 && q.gloves == 1 && q.pack == 1);
    // A hand-written file cannot push an option out of range. (Edits to a saved file break its checksum and the file
    // is refused, #519; a hand-written one has no version line and is read as an old file.)
    FILE* f = std::fopen(path.c_str(), "w");
    if (f != nullptr) {
        std::fputs("skin 99\nface -4\npack 77\n", f);
        std::fclose(f);
    }
    Profile r;
    CHECK(r.load(path));
    CHECK(r.skin == cosmetics::kSkinCount - 1 && r.face == 0 && r.pack == cosmetics::kPackCount - 1);
    // The soldier model follows the choices.
    const SoldierLook look = lookFromProfile(q);
    CHECK(look.skin == cosmetics::skinTone(4) && look.face == 2 && look.pack == 1);
    CHECK(look.vest == cosmetics::vestStyleColor(3, cosmetics::uniform(q.uniform).vest));
    Profile plain;
    CHECK(lookFromProfile(plain).vest == cosmetics::uniform(plain.uniform).vest);   // style 0 follows the uniform
    CHECK(!(cosmetics::gloveColor(0) == cosmetics::gloveColor(1)));
    for (int i = 1; i < cosmetics::kSkinCount; i++) {
        CHECK(!(cosmetics::skinTone(i) == cosmetics::skinTone(i - 1)));            // every tone is distinct
    }
}

TEST(suppressor_kicks_harder_and_stays_on_its_own_gun) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.profile().money = 5000;
    CHECK(t.profile().buyOrFit(M9, attach::SUPPRESSOR));   // the M9 takes one too
    Loadout k;
    t.applyKit(k);
    t.game.selectWeapon(1);
    CHECK(t.suppressed());
    t.game.selectWeapon(0);
    CHECK(!t.suppressed());                                // but the rifle is still bare
    t.shoot();
    t.run(0.02);
    double plain = t.recoilPitch();
    t.run(1.0);
    CHECK(t.profile().buyOrFit(M4, attach::SUPPRESSOR));
    t.applyKit(k);
    t.game.selectWeapon(0);
    CHECK(t.suppressed());
    t.shoot();
    t.run(0.02);
    double suppressedKick = t.recoilPitch();
    std::printf("    recoil pitch: plain %.4f, suppressed %.4f\n", plain, suppressedKick);
    CHECK(suppressedKick > plain * 1.2);
    t.game.selectWeapon(1);
    CHECK(t.suppressed());   // the pistol still has its own can
    t.game.selectWeapon(0);
    CHECK(t.suppressed());   // and the rifle keeps its own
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
            // (A large map with one building that is a shop or a bar has few inner doors: big rooms, open arches.)
            CHECK_MSG(t.doors().size() >= (layout >= 4 && layout <= 7 ? 2u : 4u), "%s seed %llu: %zu doors", t.mapName().c_str(), static_cast<unsigned long long>(seed), t.doors().size());
            // Random routes across the map all resolve.
            Rng r(seed);
            int ok = 0;
            std::vector<Vec2> path;
            for (int k = 0; k < 30; k++) {
                Vec2 a = nav.centerOf(mainIdx[r.nextInt(static_cast<int>(mainIdx.size()))]);
                Vec2 b = nav.centerOf(mainIdx[r.nextInt(static_cast<int>(mainIdx.size()))]);
                ok += nav.findPath(a, b, path, nullptr, bal::MAX_PATH_EXPAND) ? 1 : 0;   // the game's own search limit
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
        // Everyone hears about the player: a few go to look, the rest hold lanes (they do not all converge).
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
                if (!e.dead && !t.walkerFree(e.x, e.y, e.radius - 1)) {   // (walking over a hill is not clipping)
                    clipped++;
                }
            }
        });
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 2400.0;
        int moved = 0;
        for (size_t i = 0; i < t.enemies().size() && i < start.size(); i++) {   // (soldiers spawned since have no start)
            Enemy& e = t.enemies()[i];
            if (std::hypot(e.x - start[i].x, e.y - start[i].y) > 300) {
                moved++;
            }
        }
        std::printf("    %-9s %zu enemies, %d moved >300 units in 40 s, %d clipping frames, %.2f ms/frame sim\n",
                    t.mapName().c_str(), t.enemies().size(), moved, clipped, ms);
        CHECK(ms < 4.0);  // simulation (AI, hearing, paths) stays cheap
        CHECK(clipped == 0);
        CHECK(moved >= std::max(1, static_cast<int>(t.enemies().size()) / 12));
    }
}

// ============================================================
// ASSETS
// ============================================================

TEST(volume_channels_scale_by_master_save_and_reach_the_audio) {
    // (#98) EFFECTS, AMBIENCE, VOICES and MENU SOUNDS sliders: master x channel, saved, clamped.
    settings::Settings s;
    CHECK(s.effectsVolume == 1.0 && s.ambienceVolume == 1.0 && s.voiceVolume == 1.0 && s.uiVolume == 1.0);
    s.masterVolume = 0.8;
    s.effectsVolume = 0.5;
    CHECK(std::fabs(s.channelGain(audiomix::CH_EFFECTS) - 0.4) < 1e-12);   // a gunshot at effects 0.5, master 0.8
    CHECK(std::fabs(s.channelGain(audiomix::CH_VOICE) - 0.8) < 1e-12 && s.channelVolume(99) == 0.0);
    s.voiceVolume = 7;
    s.uiVolume = -1;
    s.ambienceVolume = std::nan("");
    s.clamp();
    CHECK(s.voiceVolume == 1.0 && s.uiVolume == 0.0 && s.ambienceVolume == 1.0);

    settings::Settings a;
    a.effectsVolume = 0.25;
    a.ambienceVolume = 0.5;
    a.voiceVolume = 0.75;
    a.uiVolume = 0.0;
    const std::string path = "build/test_settings_channels.txt";
    CHECK(a.save(path));
    settings::Settings b;
    CHECK(b.load(path));
    std::remove(path.c_str());
    CHECK(b.effectsVolume == 0.25 && b.ambienceVolume == 0.5 && b.voiceVolume == 0.75 && b.uiVolume == 0.0);

    // A moved slider is previewed on its own channel; RAIN AND THUNDER on ambience, MASTER with a menu click.
    settings::Settings c = b;
    CHECK(settings::volumePreviewChannel(b, c) == -1);
    c.voiceVolume = 0.5;
    CHECK(settings::volumePreviewChannel(b, c) == audiomix::CH_VOICE);
    c = b;
    c.weatherVolume = 0.3;
    CHECK(settings::volumePreviewChannel(b, c) == audiomix::CH_AMBIENCE);
    c = b;
    c.masterVolume = 0.3;
    CHECK(settings::volumePreviewChannel(b, c) == audiomix::CH_UI);

    // The audio scales a sample by its channel: untagged samples are EFFECTS.
    Audio au;
    au.simulateLoadedForTest();
    const SampleId id = au.loadSample("x", 1);
    CHECK(au.sampleChannel(id) == audiomix::CH_EFFECTS && au.sampleChannel(-1) == audiomix::CH_EFFECTS);
    au.setSampleChannel(id, audiomix::CH_UI);
    au.setChannelVolume(audiomix::CH_UI, 2.0f);
    CHECK(au.sampleChannel(id) == audiomix::CH_UI && au.channelVolume(audiomix::CH_UI) == 1.0f);

    // In the game: callouts and cries are VOICES, thunder AMBIENCE, guns EFFECTS, and the sliders reach the mixer.
    GameTest t(0, 1, false, true);
    CHECK(t.voiceLineChannel() == audiomix::CH_VOICE && t.painChannel() == audiomix::CH_VOICE);
    CHECK(t.thunderChannel() == audiomix::CH_AMBIENCE && t.rifleChannel() == audiomix::CH_EFFECTS);
    settings::Settings g = t.game.settings();
    g.effectsVolume = 0.0;
    g.voiceVolume = 0.6;
    t.game.setSettings(g);
    CHECK(t.audio.channelVolume(audiomix::CH_EFFECTS) == 0.0f);
    CHECK(std::fabs(t.audio.channelVolume(audiomix::CH_VOICE) - 0.6) < 1e-6 && t.audio.channelVolume(audiomix::CH_UI) == 1.0f);
}

// Music (#174): the intensity rises at once and falls a level at a time after its hold; SPOTTED only after a quiet spell.
TEST(music_intensity_rises_at_once_and_holds_before_falling) {
    music::Intensity m;
    CHECK(m.level == music::CALM);
    CHECK(!m.update(1, 0, 99, 0.1) && m.level == music::SEARCHING);   // a soldier on alert: tension, no stinger
    CHECK(m.update(1, 0, 1.0, 0.1) && m.level == music::FIGHTING);    // the player fires while they hunt: a fight
    // The fight ends: combat holds for MUSIC_FIGHT_HOLD, then tension, which holds for MUSIC_SEARCH_HOLD.
    double t = 0;
    while (m.level == music::FIGHTING && t < 100) {
        m.update(0, 0, 99, 0.1);
        t += 0.1;
    }
    CHECK(std::fabs(t - bal::MUSIC_FIGHT_HOLD) < 0.15 && m.level == music::SEARCHING);
    t = 0;
    while (m.level == music::SEARCHING && t < 100) {
        m.update(0, 0, 99, 0.1);
        t += 0.1;
    }
    CHECK(std::fabs(t - bal::MUSIC_SEARCH_HOLD) < 0.15 && m.level == music::CALM);
    // A blip of calm shorter than the hold does not drop the level (no flicker).
    music::Intensity f;
    f.update(0, 2, 99, 0.1);
    for (int i = 0; i < 20; i++) {
        f.update(0, i % 10 == 0 ? 0 : 1, 99, 0.2);   // engaging most of the time, a frame of calm now and then
        f.update(0, 0, 99, 0.2);
        f.update(0, 1, 99, 0.2);
    }
    CHECK(f.level == music::FIGHTING);
    // A new fight soon after the last one plays no stinger; after MUSIC_STING_GAP without one it does.
    music::Intensity g;
    CHECK(g.update(0, 1, 99, 0.1));
    for (double s = 0; s < bal::MUSIC_FIGHT_HOLD + 1; s += 0.1) g.update(1, 0, 99, 0.1);
    CHECK(g.level == music::SEARCHING && !g.update(0, 1, 99, 0.1));
    for (double s = 0; s < bal::MUSIC_FIGHT_HOLD + bal::MUSIC_SEARCH_HOLD + bal::MUSIC_STING_GAP; s += 0.1) g.update(0, 0, 99, 0.1);
    CHECK(g.level == music::CALM && g.update(0, 1, 99, 0.1));
    // Shots alone, with nobody hunting, are not a fight (a silenced kill on an unaware guard).
    music::Intensity q;
    CHECK(!q.update(0, 0, 0.0, 0.1) && q.level == music::CALM);
    q.update(0, 1, 99, 0.1);
    q.calm();
    CHECK(q.level == music::CALM && q.update(0, 1, 99, 0.1));   // calm() (a section cleared) makes the next fight fresh
}

TEST(music_layer_gains_follow_the_screen) {
    const auto menu = music::layerGains(music::MODE_MENU, music::FIGHTING, false);
    CHECK(menu[music::MENU] > 0 && menu[music::COMBAT] == 0 && menu[music::EXPLORE] == 0);
    const auto play = music::layerGains(music::MODE_PLAY, music::SEARCHING, false);
    CHECK(play[music::MENU] == 0 && play[music::TENSION] > 0 && play[music::EXPLORE] == 0 && play[music::COMBAT] == 0);
    const auto paused = music::layerGains(music::MODE_PAUSED, music::SEARCHING, false);
    CHECK(paused[music::TENSION] > 0 && paused[music::TENSION] < play[music::TENSION]);
    const auto calm = music::layerGains(music::MODE_PLAY, music::CALM, false);
    const auto fight = music::layerGains(music::MODE_PLAY, music::FIGHTING, false);
    CHECK(calm[music::EXPLORE] > 0 && fight[music::COMBAT] > play[music::TENSION] && play[music::TENSION] > calm[music::EXPLORE]);
    for (const auto& g : {music::layerGains(music::MODE_SILENT, music::FIGHTING, false), music::layerGains(music::MODE_PLAY, music::FIGHTING, true)}) {
        for (float x : g) CHECK(x == 0);   // silent screens and a dead player
    }
}

TEST(music_follows_the_fight_in_game_and_has_its_own_volume) {
    GameTest t(0, 1, true, true);
    CHECK(t.game.musicLevel() == music::CALM);
    if (t.enemies().empty()) {
        CHECK(!"the map has soldiers");
        return;
    }
    t.game.applyMusic(music::MODE_MENU);
    CHECK(t.audio.musicTarget(music::MENU) > 0 && t.audio.musicTarget(music::EXPLORE) == 0);
    t.game.applyMusic(music::MODE_PLAY);
    CHECK(t.audio.musicTarget(music::MENU) == 0 && t.audio.musicTarget(music::EXPLORE) > 0);
    t.enemy(0).aw.state = AwareState::Combat;   // a soldier fights the player
    t.game.advance(1.0 / 60);
    t.game.applyMusic(music::MODE_PLAY);
    CHECK(t.game.musicLevel() == music::FIGHTING && t.audio.stingerRequests(music::STING_SPOTTED) == 1);
    CHECK(t.audio.musicTarget(music::COMBAT) > 0 && t.audio.musicTarget(music::EXPLORE) == 0);
    t.setHealth(0);   // killed: one DEATH stinger, then the score is silent
    t.game.advance(1.0 / 60);
    t.game.advance(1.0 / 60);
    t.game.applyMusic(music::MODE_PLAY);
    CHECK(t.audio.stingerRequests(music::STING_DEATH) == 1 && t.audio.musicTarget(music::COMBAT) == 0);
    // The MUSIC slider: its own channel, saved, previewed, and passed to the audio.
    settings::Settings a;
    a.musicVolume = 0.35;
    CHECK(a.channelVolume(audiomix::CH_MUSIC) == 0.35 && settings::volumePreviewChannel(settings::Settings(), a) == audiomix::CH_MUSIC);
    const std::string path = "build/test_settings_music.txt";
    CHECK(a.save(path));
    settings::Settings b;
    CHECK(b.load(path) && std::fabs(b.musicVolume - 0.35) < 1e-9);
    std::remove(path.c_str());
    t.game.setSettings(a);
    CHECK(std::fabs(t.audio.channelVolume(audiomix::CH_MUSIC) - 0.35) < 1e-6);
}

TEST(settings_clamp_roundtrip_and_defaults) {
    settings::Settings s;
    CHECK(s.mouseSens == 1.0 && s.masterVolume == 1.0 && s.flashColor == settings::FLASH_WHITE && !s.invertY);
    s.mouseSens = 99;
    s.aimSens = -4;
    s.masterVolume = 3;
    s.flashStrength = 0;
    s.flashColor = 42;
    s.lightning = -1;
    s.clamp();
    CHECK(s.mouseSens == settings::Settings::kSensMax && s.aimSens == settings::Settings::kSensMin);
    CHECK(s.masterVolume == 1.0 && s.flashStrength == settings::Settings::kFlashMin);
    CHECK(s.flashColor == settings::FLASH_COLOR_COUNT - 1 && s.lightning == 0);

    settings::Settings a;
    a.mouseSens = 1.75;
    a.aimSens = 0.6;
    a.invertY = true;
    a.masterVolume = 0.4;
    a.weatherVolume = 0.0;
    a.flashColor = settings::FLASH_BLACK;
    a.flashStrength = 0.35;
    a.lightning = settings::LIGHTNING_OFF;
    const std::string path = "build/test_settings.txt";
    CHECK(a.save(path));
    settings::Settings b;
    CHECK(b.load(path));
    CHECK(b.mouseSens == 1.75 && b.aimSens == 0.6 && b.invertY && b.masterVolume == 0.4);
    CHECK(b.weatherVolume == 0.0 && b.flashColor == settings::FLASH_BLACK && b.flashStrength == 0.35);
    CHECK(b.lightning == settings::LIGHTNING_OFF);
    std::remove(path.c_str());
    CHECK(!b.load("build/does_not_exist.txt") && !b.save(""));
    CHECK(settings::flashColorRgb(settings::FLASH_BLACK).r == 0 && settings::flashColorRgb(settings::FLASH_WHITE).r > 240);
}

// Controller (#107): the stick maths, the trigger rest check, the sprint latch, the button map and menu repeats.
TEST(gamepad_stick_dead_zone_and_curve) {
    CHECK(pad::shapeStick(0.1, 0.05, 0.15, 2).x == 0 && pad::shapeStick(0.1, 0.05, 0.15, 2).y == 0);   // inside: nothing
    const pad::Vec2 full = pad::shapeStick(1, 0, 0.15, 2);
    CHECK(std::fabs(full.x - 1) < 1e-9 && full.y == 0);
    const pad::Vec2 diag = pad::shapeStick(0.9, 0.9, 0.15, 1);   // past full throw: clipped to 1, direction kept
    CHECK(std::fabs(std::hypot(diag.x, diag.y) - 1) < 1e-9 && std::fabs(diag.x - diag.y) < 1e-12);
    // Halfway through the live range gives a quarter with the square curve, a half linear.
    const double half = 0.15 + 0.85 * 0.5;
    CHECK(std::fabs(pad::shapeStick(0, -half, 0.15, 2).y + 0.25) < 1e-9);
    CHECK(std::fabs(pad::shapeStick(0, -half, 0.15, 1).y + 0.5) < 1e-9);
    // Just past the edge starts from zero (no jump).
    CHECK(std::fabs(pad::shapeStick(0.151, 0, 0.15, 1).x) < 0.01);
}

TEST(gamepad_look_speed_follows_its_own_setting) {
    pad::Reader r;
    pad::State s;
    s.connected = true;
    s.axis[pad::RIGHT_X] = 1;
    r.next(s, 0.016);
    settings::Settings set;
    const double base = r.lookCounts(set, 0.5).x;
    CHECK(std::fabs(base - bal::PAD_LOOK_SPEED * 0.5) < 1e-6 && r.lookCounts(set, 0.5).y == 0);
    set.mouseSens = 2;   // the game multiplies by mouse sensitivity: divided out, so the stick turns the same
    CHECK(std::fabs(r.lookCounts(set, 0.5).x * set.mouseSens - base) < 1e-6);
    set.mouseSens = 1;
    set.padSens = 1.5;
    CHECK(std::fabs(r.lookCounts(set, 0.5).x - base * 1.5) < 1e-6);
    s.axis[pad::RIGHT_X] = 0.1;   // a resting, slightly worn stick does not drift
    r.next(s, 0.016);
    CHECK(r.lookCounts(set, 1).x == 0);
}

TEST(gamepad_triggers_need_a_rest_reading_before_the_axis_counts) {
    pad::Reader r;
    pad::State s;
    s.connected = true;
    s.axis[pad::RIGHT_TRIGGER] = 0;   // some drivers read 0 until the trigger is first touched
    r.next(s, 0.016);
    CHECK(!r.down(pad::RT_BUTTON) && !r.actionPressed(settings::ACT_FIRE));
    s.axis[pad::RIGHT_TRIGGER] = -1;
    r.next(s, 0.016);
    s.axis[pad::RIGHT_TRIGGER] = 0.2;   // 60 % of the pull
    r.next(s, 0.016);
    CHECK(r.down(pad::RT_BUTTON) && r.actionPressed(settings::ACT_FIRE));
    r.next(s, 0.016);
    CHECK(r.down(pad::RT_BUTTON) && !r.actionPressed(settings::ACT_FIRE));   // held: one press
    s.axis[pad::RIGHT_TRIGGER] = -1;
    r.next(s, 0.016);
    CHECK(r.actionReleased(settings::ACT_FIRE));
    s.button[pad::LT_BUTTON] = true;   // a digital trigger button counts as well
    r.next(s, 0.016);
    InputState in;
    r.addHeld(in, settings::Settings());
    CHECK(in.aimHeld && !in.fireHeld);
}

TEST(gamepad_left_stick_walks_eight_ways_and_l3_latches_sprint) {
    pad::Reader r;
    pad::State s;
    s.connected = true;
    settings::Settings set;
    auto held = [&] {
        InputState in;
        r.addHeld(in, set);
        return in;
    };
    s.axis[pad::LEFT_Y] = -0.1f;   // inside the dead zone
    r.next(s, 0.016);
    CHECK(!held().forward);
    s.axis[pad::LEFT_Y] = -0.8f;
    s.axis[pad::LEFT_X] = 0.7f;    // forward and right
    r.next(s, 0.016);
    CHECK(held().forward && held().right && !held().left && !held().back && !held().sprint);
    s.axis[pad::LEFT_X] = 0.1f;    // nearly straight ahead: forward only
    r.next(s, 0.016);
    CHECK(held().forward && !held().right);
    s.button[pad::L3] = true;      // click the stick: sprint stays on after letting go of the click
    r.next(s, 0.016);
    s.button[pad::L3] = false;
    r.next(s, 0.016);
    CHECK(held().sprint);
    s.axis[pad::LEFT_Y] = 0;       // the stick lets go: sprint ends
    s.axis[pad::LEFT_X] = 0;
    r.next(s, 0.016);
    s.axis[pad::LEFT_Y] = -1;
    r.next(s, 0.016);
    CHECK(held().forward && !held().sprint);
    set.sprintMode = settings::MODE_TOGGLE;   // on TOGGLE the click itself goes through (the game latches it)
    s.button[pad::L3] = true;
    r.next(s, 0.016);
    CHECK(held().sprint);
    // A keyboard key held stays held: the controller only adds.
    InputState kb;
    kb.back = true;
    r.addHeld(kb, set);
    CHECK(kb.back && kb.forward);
}

TEST(gamepad_buttons_reach_the_actions_and_a_disconnect_lets_go) {
    using namespace settings;
    for (int a = 0; a < ACTION_COUNT; a++) {
        for (int b = a + 1; b < ACTION_COUNT; b++) {
            CHECK(pad::Reader::buttonOf(a) == pad::BTN_NONE || pad::Reader::buttonOf(a) != pad::Reader::buttonOf(b));   // one action a button
        }
    }
    CHECK(pad::Reader::buttonOf(ACT_JUMP) == pad::FACE_A && pad::Reader::buttonOf(ACT_FIRE) == pad::RT_BUTTON);
    pad::Reader r;
    pad::State s;
    s.connected = true;
    s.button[pad::FACE_X] = true;
    s.button[pad::DPAD_LEFT] = true;
    r.next(s, 0.016);
    CHECK(r.actionPressed(ACT_RELOAD) && !r.actionPressed(ACT_JUMP) && r.lastInputWasGamepad());
    InputState in;
    r.addHeld(in, Settings());
    CHECK(in.leanLeft && !in.leanRight);
    r.keyboardMouseUsed();
    CHECK(!r.lastInputWasGamepad());
    r.next(pad::State(), 0.016);   // unplugged mid-press: everything is let go
    InputState none;
    r.addHeld(none, Settings());
    CHECK(!none.leanLeft && !r.down(pad::FACE_X) && r.actionReleased(ACT_RELOAD) && !r.connected());
    s = pad::State();
    s.connected = true;
    s.button[pad::MENU] = true;
    r.next(s, 0.016);
    CHECK(r.pausePressed());
}

TEST(gamepad_drives_menus_with_repeats) {
    pad::Reader r;
    pad::State s;
    s.connected = true;
    s.button[pad::DPAD_DOWN] = true;
    r.next(s, 0.016);
    CHECK(r.menuKeyPressed(pad::kKeyDown) && !r.menuKeyPressed(pad::kKeyUp));
    int presses = 0;
    double t = 0;
    while (t < bal::PAD_MENU_REPEAT_DELAY - 0.02) {   // held: nothing more until the repeat delay
        r.next(s, 0.016);
        t += 0.016;
        presses += r.menuKeyPressed(pad::kKeyDown);
    }
    CHECK(presses == 0);
    for (int i = 0; i < 60; i++) {   // then one about every PAD_MENU_REPEAT
        r.next(s, 0.016);
        presses += r.menuKeyPressed(pad::kKeyDown);
    }
    CHECK(presses >= 6 && presses <= 9);
    s.button[pad::DPAD_DOWN] = false;
    s.axis[pad::LEFT_X] = -0.9f;   // the stick works too, with a fresh press for a new direction
    r.next(s, 0.016);
    CHECK(r.menuKeyPressed(pad::kKeyLeft));
    s.axis[pad::LEFT_X] = 0;
    s.button[pad::FACE_A] = true;
    r.next(s, 0.016);
    CHECK(r.menuKeyPressed(pad::kKeyEnter) && !r.menuKeyPressed(pad::kKeyEscape));
    s.button[pad::FACE_A] = false;
    s.button[pad::FACE_B] = true;
    r.next(s, 0.016);
    CHECK(r.menuKeyPressed(pad::kKeyEscape) && !r.menuKeyPressed(pad::kKeyEnter));
}

TEST(settings_controller_look_speed_saves_and_clamps) {
    settings::Settings a;
    CHECK(a.padSens == 1.0);
    a.padSens = 1.6;
    const std::string path = "build/test_settings_pad.txt";
    CHECK(a.save(path));
    settings::Settings b;
    CHECK(b.load(path) && std::fabs(b.padSens - 1.6) < 1e-9);
    std::remove(path.c_str());
    b.padSens = 50;
    b.clamp();
    CHECK(b.padSens == settings::Settings::kSensMax);
}

TEST(lens_setting_defaults_clamps_and_saves) {
    settings::Settings s;
    CHECK(s.lens == lens::LENS_FULL);
    s.lens = 9;
    s.clamp();
    CHECK(s.lens == lens::LENS_COUNT - 1);
    s.lens = -3;
    s.clamp();
    CHECK(s.lens == lens::LENS_OFF);
    s.lens = lens::LENS_SUBTLE;
    const std::string path = "build/test_settings_lens.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && b.lens == lens::LENS_SUBTLE);
    std::remove(path.c_str());
    CHECK(std::string(lens::modeName(lens::LENS_OFF)) == "OFF" && std::string(lens::modeName(99)) == "?");
}

TEST(lens_params_off_subtle_full_and_aim_vignette) {
    const lens::Params off = lens::params(lens::LENS_OFF, 0, false, 0);
    CHECK(!off.on && off.distortion == 0 && off.glare == 0 && off.dirt == 0);
    const lens::Params sub = lens::params(lens::LENS_SUBTLE, 0, false, 0);
    const lens::Params full = lens::params(lens::LENS_FULL, 0, false, 0);
    CHECK(sub.on && full.on);
    CHECK(sub.distortion > 0 && full.distortion > sub.distortion && full.distortion < 0.06f);   // subtle, even at FULL
    CHECK(full.aberration > sub.aberration && full.glare >= sub.glare && full.dirt > sub.dirt);
    // The off vignette is the one the screen always had (GameOverlays applyVignette): 120/255 at the hip.
    CHECK(std::fabs(off.vigMax - 120 / 255.0f) < 1e-4f && std::fabs(off.vigR0 - 0.62f) < 1e-5f);
    // Down the sights it closes in and darkens; not in third person.
    const lens::Params aimed = lens::params(lens::LENS_FULL, 1, false, 0);
    CHECK(aimed.vigR0 < full.vigR0 && aimed.vigR1 < full.vigR1 && aimed.vigMax > full.vigMax);
    const lens::Params third = lens::params(lens::LENS_FULL, 1, true, 0);
    CHECK(third.vigR0 == full.vigR0 && third.vigMax == full.vigMax);
}

TEST(lens_warp_is_barrel_and_keeps_middle_and_side_edges) {
    const double aspect = 1.5, k = lens::params(lens::LENS_FULL, 0, false, 0).distortion;
    double sx, sy;
    lens::warp(0, 0, aspect, k, sx, sy);
    CHECK(sx == 0 && sy == 0);   // the aim point does not move
    lens::warp(1, 0, aspect, k, sx, sy);
    CHECK(std::fabs(sx - 1) < 1e-12 && sy == 0);   // nor do the left and right edges
    lens::warp(-1, 0, aspect, k, sx, sy);
    CHECK(std::fabs(sx + 1) < 1e-12);
    // Barrel: the middle is magnified a little (samples nearer the centre), the edges squeezed.
    lens::warp(0.1, 0, aspect, k, sx, sy);
    CHECK(sx < 0.1 && sx > 0.09);
    lens::warp(0, 1, aspect, k, sx, sy);
    CHECK(sy < 1 && sy > 0.9);   // the top and bottom edges show a sliver less
    // The far corners reach only just past the picture (the housing darkens that sliver).
    lens::warp(1, 1, aspect, k, sx, sy);
    CHECK(sx > 1 && sx < 1.05 && sy > 1 && sy < 1.05);
    // unwarp undoes warp, so HUD marks land on what the lens shows.
    const double pts[3][2] = {{0.3, -0.2}, {-0.9, 0.85}, {0.75, 0.5}};
    for (const auto& q : pts) {
        double wx, wy, ux, uy;
        lens::warp(q[0], q[1], aspect, k, wx, wy);
        lens::unwarp(wx, wy, aspect, k, ux, uy);
        CHECK(std::fabs(ux - q[0]) < 1e-6 && std::fabs(uy - q[1]) < 1e-6);
    }
    // In pixels: the screen middle stays, a point off to the side is shown further out (barrel), OFF changes nothing.
    const lens::Params full = lens::params(lens::LENS_FULL, 0, false, 0);
    double x = 600, y = 400;
    lens::toScreen(full, 1200, 800, x, y);
    CHECK(std::fabs(x - 600) < 1e-9 && std::fabs(y - 400) < 1e-9);
    x = 900;
    y = 400;
    lens::toScreen(full, 1200, 800, x, y);
    CHECK(x > 905 && x < 930);
    x = 900;
    lens::toScreen(lens::params(lens::LENS_OFF, 0, false, 0), 1200, 800, x, y);
    CHECK(x == 900);
    // k = 0 is no lens at all.
    lens::warp(0.37, -0.81, aspect, 0, sx, sy);
    CHECK(std::fabs(sx - 0.37) < 1e-12 && std::fabs(sy + 0.81) < 1e-12);
}

TEST(injury_hit_side_maps_to_the_lens_edge_like_the_old_arcs) {
    double x, y;
    injury::LensDrops::edgePoint(0, x, y);
    CHECK(std::fabs(x) < 1e-9 && y == -1);   // ahead: top
    injury::LensDrops::edgePoint(1.5707963, x, y);
    CHECK(x == 1 && std::fabs(y) < 1e-6);    // right: right edge
    injury::LensDrops::edgePoint(3.1415926, x, y);
    CHECK(y == 0.55 && std::fabs(x) >= 0.85); // behind: a lower corner, clear of the slot bar
    injury::LensDrops::edgePoint(2.4, x, y);
    CHECK(y <= 0.55 && x > 0.8);             // behind-right: the lower right
    injury::LensDrops::edgePoint(-0.7853981, x, y);
    CHECK(x < -0.99 && y < -0.99);           // ahead-left: top-left corner
}

TEST(injury_drops_splash_on_the_hit_side_run_down_dry_and_are_capped) {
    injury::LensDrops d;
    d.splash(1.5707963, 1.0);   // from the right
    // Drops and a finer mist (radius under 0.007), all on the right half and fresh.
    CHECK(d.drops().size() >= 12 && d.drops().size() <= 24);
    int mist = 0;
    for (const injury::Drop& p : d.drops()) {
        CHECK(p.x > 0.2 && p.kind == injury::BLOOD && p.alpha() == 1.0f && p.r > 0.002f && p.r < 0.09f);
        mist += p.r < 0.007f;
    }
    CHECK(mist >= 4);
    // A harder hit throws more.
    injury::LensDrops big;
    big.splash(0, 2.0);
    CHECK(big.drops().size() > d.drops().size());
    // The heavy ones run down and leave a streak; all of them dry up within ten seconds.
    std::vector<float> startY;
    for (const injury::Drop& p : big.drops()) startY.push_back(p.y);
    for (int i = 0; i < 60; i++) big.update(1.0 / 30);
    bool ran = false;
    for (size_t i = 0; i < big.drops().size(); i++) {
        CHECK(big.drops()[i].y >= startY[i]);
        ran = ran || big.drops()[i].trail > 0.01f;
    }
    CHECK(ran);
    for (int i = 0; i < 300; i++) big.update(1.0 / 30);
    CHECK(big.drops().empty());
    // Never more than the shader takes.
    for (int i = 0; i < 20; i++) d.splash(i * 0.3, 1.5, injury::GRIME);
    CHECK(static_cast<int>(d.drops().size()) == injury::LensDrops::kMax);
    d.sweatBead();
    CHECK(static_cast<int>(d.drops().size()) == injury::LensDrops::kMax);
    injury::LensDrops s;
    s.sweatBead();
    CHECK(s.drops().size() == 1 && s.drops()[0].kind == injury::SWEAT && s.drops()[0].y < -0.85f);
}

TEST(injury_look_heart_and_breath_grow_as_health_falls) {
    const injury::Look fine = injury::look(100, 0, 0);
    CHECK(fine.desat == 0 && fine.blur == 0 && fine.tunnel == 0 && fine.dim == 0);
    const injury::Look mid = injury::look(45, 0, 0), low = injury::look(12, 0, 0);
    CHECK(mid.desat > 0 && low.desat > mid.desat && low.blur > mid.blur && low.tunnel > mid.tunnel);
    CHECK(low.desat <= 1 && low.blur <= 1 && low.tunnel <= 1);
    // A fresh hit at full health: a moment of blur and dimming, no lasting colour loss.
    const injury::Look hit = injury::look(100, 1, 0);
    CHECK(hit.blur > 0.4f && hit.dim > 0 && hit.desat > 0);
    CHECK(injury::look(100, 0, 0).desat == 0);
    // Tunnel vision beats with the heart near death.
    CHECK(injury::look(8, 0, 1).tunnel > injury::look(8, 0, 0).tunnel);
    CHECK(injury::heartRate(100, 0) == 70 && injury::heartRate(10, 0) > 140 && injury::heartRate(100, 1) > 100);
    CHECK(injury::breathing(100, 0, 0) == 0 && injury::breathing(20, 0, 0) > 0.7 && injury::breathing(100, 0, 1) == 1);
    // Seconds after the beat: lub at once, dub 0.17 s later (as heartbeat.wav), quiet after.
    CHECK(injury::beatEnvelope(0.025) > 0.95 && injury::beatEnvelope(0.195) > 0.5 && injury::beatEnvelope(0.11) < 0.2);
    CHECK(injury::beatEnvelope(0.6) < 0.01);
    // Light wounds leave a trace; the wound check words.
    CHECK(injury::look(80, 0, 0).desat > 0 && injury::look(95, 0, 0).desat == 0);
    CHECK(std::string(injury::woundWord(100)) == "UNHURT" && std::string(injury::woundWord(80)) == "LIGHT WOUNDS");
    CHECK(std::string(injury::woundWord(5)) == "CRITICAL");
}

TEST(suppression_maths_scale_with_distance_decay_and_loosen_aim) {
    CHECK(suppression::fromMiss(bal::BULLET_WHIZ_RANGE) == 0 && suppression::fromMiss(500) == 0);
    CHECK(suppression::fromMiss(10) > suppression::fromMiss(60) && suppression::fromMiss(60) > suppression::fromMiss(120));
    CHECK(suppression::fromMiss(60, bal::SUPPRESS_SNIPER) > suppression::fromMiss(60));
    CHECK(suppression::add(0.9, 0.5) == 1.0);
    double v = 1.0;
    for (int i = 0; i < 20; i++) v = suppression::decay(v, 0.25);
    CHECK(v == 0);
    CHECK(suppression::spreadScale(0) == 1.0 && suppression::spreadScale(1) > suppression::spreadScale(0.5));
    CHECK(suppression::look(0).blur == 0 && suppression::look(1).tunnel > suppression::look(0.5).tunnel);
    CHECK(!suppression::muffles(0.1) && suppression::muffles(1.0));
}

TEST(game_round_past_the_player_suppresses_scaled_by_distance_and_fades) {
    auto passBy = [](double offset) {
        auto tp = std::make_unique<GameTest>();
        GameTest& t = *tp;
        t.player().health = 100;
        const double px = t.player().x, py = t.player().y;
        t.enemyBullets().clear();
        // Flying along +x past the player at `offset` to the side (the whiz range is 130).
        Bullet b = Bullet::enemyShot(px - 40, py + offset, 0);
        b.damage = 10;
        t.enemyBullets().push_back(b);
        t.run(0.1);
        return tp;
    };
    GameTest none;
    CHECK(none.suppressionLevel() == 0 && none.suppressionSpread() == 1.0 && !none.lensParams().injured());
    auto closeP = passBy(50), farP = passBy(90), wideP = passBy(300);
    GameTest &close = *closeP, &far = *farP, &wide = *wideP;
    CHECK_MSG(close.suppressionLevel() > far.suppressionLevel() && far.suppressionLevel() > 0,
              "close %.3f far %.3f", close.suppressionLevel(), far.suppressionLevel());
    CHECK(wide.suppressionLevel() == 0);
    CHECK(close.suppressionSpread() > 1.0);
    const lens::Params p = close.lensParams();
    CHECK(p.needed() && p.blur > 0 && p.tunnel > 0);
    CHECK(close.player().health == 100);   // a miss is not a hit
    // It fades to nothing in a few seconds.
    close.suppressionLevel() = 1.0;
    for (int i = 0; i < 60 * 6; i++) close.stepInjury(1.0 / 60);
    CHECK(close.suppressionLevel() == 0 && !close.lensParams().injured());
    // Repeated near misses stack but are capped at 1.
    GameTest many;
    many.suppressionLevel() = suppression::add(0.9, suppression::fromMiss(0, 2));
    CHECK(many.suppressionLevel() == 1.0);
}

TEST(enemy_suppression_maths_scale_with_distance_personality_and_decay) {
    using bal::Personality;
    CHECK(suppression::enemyFromMiss(bal::BULLET_WHIZ_RANGE, Personality::Cautious) == 0);
    CHECK(suppression::enemyFromMiss(10, Personality::Flanker) > suppression::enemyFromMiss(100, Personality::Flanker));
    CHECK(suppression::enemyFromMiss(40, Personality::Sentry) < suppression::enemyFromMiss(40, Personality::Aggressive));
    CHECK(suppression::enemyFromMiss(40, Personality::Aggressive) < suppression::enemyFromMiss(40, Personality::Cautious));
    CHECK(suppression::enemySpreadScale(0) == 1.0 && suppression::enemySpreadScale(1) > suppression::enemySpreadScale(0.5));
    CHECK(suppression::enemyPauseScale(1) > 1.0 && suppression::enemyReactionScale(1) > 1.0 && suppression::enemyReactionScale(0) == 1.0);
    CHECK(!suppression::pinned(0.1) && suppression::pinned(1.0));
}

TEST(game_player_round_past_a_soldier_suppresses_him_by_distance_then_it_fades) {
    auto passBy = [](double offset, bal::Personality p) {
        auto tp = std::make_unique<GameTest>();
        GameTest& t = *tp;
        t.setMap({});
        t.addEnemy(3000, 1800, cfg::kPi, p);
        t.placePlayer(1200, 3600, 0);
        t.player().health = 1e9;
        // Flying along +x past the soldier, `offset` to his side.
        t.bullets().push_back(Bullet(2700, 1800 + offset, 0));
        t.run(0.1);
        return tp;
    };
    auto closeP = passBy(30, bal::Personality::Aggressive), farP = passBy(90, bal::Personality::Aggressive);
    auto wideP = passBy(400, bal::Personality::Aggressive), sentryP = passBy(30, bal::Personality::Sentry);
    const double close = closeP->enemy(0).underFire, far = farP->enemy(0).underFire;
    CHECK_MSG(close > far && far > 0, "close %.3f far %.3f", close, far);
    CHECK(wideP->enemy(0).underFire == 0);
    CHECK_MSG(sentryP->enemy(0).underFire > 0 && sentryP->enemy(0).underFire < close, "sentry %.3f", sentryP->enemy(0).underFire);
    CHECK(closeP->enemy(0).health == closeP->enemy(0).maxHealth);   // a miss is not a hit
    // It fades to nothing in a few seconds.
    GameTest& t = *closeP;
    t.enemy(0).underFire = 1.0;
    t.run(bal::SUPPRESS_DECAY_TIME + 0.5);
    CHECK(t.enemy(0).underFire == 0);
}

TEST(a_stream_of_near_rounds_caps_the_flinch_and_a_wall_blocks_suppression) {
    GameTest t;
    t.setMap({});
    t.addEnemy(3000, 1800, cfg::kPi, bal::Personality::Aggressive);
    t.placePlayer(1200, 3600, 0);
    t.player().health = 1e9;
    for (int i = 0; i < 50; i++) {
        t.bullets().push_back(Bullet(2700, 1830, 0));
    }
    t.run(0.1);
    CHECK_MSG(t.enemy(0).underFire > 0.9 && t.enemy(0).reaction <= bal::ENEMY_SUPPRESS_FLINCH_MAX + 1e-9, "reaction %.2f", t.enemy(0).reaction);
    // A wall between the round and him: the round passes the far side of it, and he is not rattled.
    GameTest w;
    w.setMap({{2500, 1815, 1000, 12}});
    w.addEnemy(3000, 1800, cfg::kPi, bal::Personality::Aggressive);
    w.placePlayer(1200, 3600, 0);
    w.player().health = 1e9;
    w.bullets().push_back(Bullet(2700, 1860, 0));
    w.run(0.1);
    CHECK(w.enemy(0).underFire == 0);
}

TEST(a_suppressed_soldier_ducks_into_cover_or_holds_instead_of_advancing) {
    auto fight = [](double underFire, std::vector<IRect> walls) {
        auto tp = std::make_unique<GameTest>();
        GameTest& t = *tp;
        t.setMap(walls);
        Enemy& e = t.addEnemy(2000, 1800, 0, bal::Personality::Aggressive, false);
        e.aw.alarm();
        e.aw.see(10, 1.0);
        e.canSee = true;
        e.hasLkp = true;
        e.lkp = {2450, 1800};
        e.lkpAge = 0;
        e.underFire = underFire;
        t.placePlayer(2450, 1800, cfg::kPi);
        t.player().health = 1e9;
        t.thinkCombat(t.enemy(0));
        return tp;
    };
    // Open ground: nothing to duck behind, so he holds still rather than advance.
    auto openFree = fight(0, {}), openPinned = fight(1.0, {});
    CHECK(openPinned->enemy(0).tactic == Tactic::Cover && !openPinned->enemy(0).hasGoal && openPinned->enemy(0).gait == 0);
    CHECK(openFree->enemy(0).tactic != Tactic::Cover || openFree->enemy(0).hasGoal);
    // With a wall near: he takes cover behind it.
    std::vector<IRect> walls{{2300, 1500, 40, 600}, {1800, 1300, 600, 40}, {1800, 2300, 600, 40}};
    auto covered = fight(1.0, walls);
    const Enemy& e = covered->enemy(0);
    CHECK(e.tactic == Tactic::Cover && e.hasGoal);
    // Below the threshold he is not pinned.
    CHECK(fight(0.2, {})->enemy(0).tactic != Tactic::Cover);
}

TEST(game_hit_from_the_right_bloodies_the_right_of_the_lens_and_reaches_the_shader) {
    GameTest t;
    CHECK(t.lensDrops().drops().empty() && !t.lensParams().injured());
    const double right = t.player().angle + 1.5707963;   // world bearing toward the shooter
    t.hurt(30, right, true);
    CHECK(!t.lensDrops().drops().empty() && t.hurtPulse() > 0.5);
    for (const injury::Drop& d : t.lensDrops().drops()) CHECK(d.x > 0.4 && d.kind == injury::BLOOD);
    const lens::Params p = t.lensParams();
    CHECK(p.needed() && p.drops == static_cast<int>(t.lensDrops().drops().size()) && p.blur > 0);
    CHECK(p.dropA[0] > 0 && p.dropB[1] == 0);   // shader space: x to the right, kind blood
    // From ahead: the top of the lens, which is +y in shader space.
    GameTest a;
    a.hurt(25, a.player().angle, true);
    CHECK(a.lensParams().drops > 0 && a.lensParams().dropA[1] > 0);
    // A fall hurts without a splash; gore off splashes grime, not blood.
    GameTest f;
    f.hurt(20, 0, false);
    CHECK(f.lensDrops().drops().empty() && f.hurtPulse() > 0);
    f.setGore(false);
    f.hurt(20, f.player().angle, true);
    CHECK(!f.lensDrops().drops().empty() && f.lensDrops().drops()[0].kind == injury::GRIME);
    // Lens optics OFF but hurt: the pass runs for the injury alone, without the optics or a second vignette.
    {
        GameTest o;
        settings::Settings st = o.game.settings();
        st.lens = lens::LENS_OFF;
        o.game.setSettings(st);
        o.player().health = 30;
        const lens::Params q = o.lensParams();
        CHECK(!q.on && q.needed() && q.desat > 0 && q.vigMax == 0 && q.distortion == 0 && q.glare == 0);
        o.player().health = 100;
        CHECK(!o.lensParams().needed());
    }
    // The pulse fades and the drops dry.
    for (int i = 0; i < 400; i++) t.stepInjury(1.0 / 30);
    CHECK(t.hurtPulse() == 0 && t.lensDrops().drops().empty());
}

TEST(game_blast_to_the_left_splashes_the_left_and_nothing_lands_on_a_body) {
    GameTest t;
    t.player().health = 100;
    const double left = t.player().angle - 1.5707963;
    const double bx = t.player().x + std::cos(left) * 60, by = t.player().y + std::sin(left) * 60;
    t.blastAt(bx, by, 200, 30);
    CHECK(t.player().health < 100 && !t.lensDrops().drops().empty());
    for (const injury::Drop& d : t.lensDrops().drops()) CHECK(d.x < -0.4);
    // Dead: further blasts add nothing to the lens.
    GameTest dead;
    dead.player().health = 0;
    dead.blastAt(dead.player().x + 40, dead.player().y, 200, 30);
    CHECK(dead.lensDrops().drops().empty());
    // Sweat after a long sprint; in the shoulder camera the drops and the hit still show.
    GameTest r;
    r.player().sprinting = true;
    for (int i = 0; i < 30 * 20; i++) r.stepInjury(1.0 / 30);
    bool sweat = false;
    for (const injury::Drop& d : r.lensDrops().drops()) sweat = sweat || d.kind == injury::SWEAT;
    CHECK(sweat);
}

TEST(night_vision_goes_through_the_lens_tube_and_keeps_hits_inside_it) {
    GameTest t;
    CHECK(!t.lensParams().nvg);
    t.profile().nvg = 1;   // green phosphor
    t.game.toggleNvg();
    lens::Params p = t.lensParams();
    CHECK(p.nvg && p.needed() && p.nvgGain > 2 && p.nvgTint[1] > p.nvgTint[0] && p.vigMax == 0);
    // With the optics OFF the tube still runs.
    settings::Settings st = t.game.settings();
    st.lens = lens::LENS_OFF;
    t.game.setSettings(st);
    CHECK(t.lensParams().needed() && !t.lensParams().on && t.lensParams().nvg);
    // Hurt: no colour to lose, but the hit lands inside the round view on its side.
    t.player().health = 30;
    t.hurt(25, t.player().angle + 1.5707963, true);
    p = t.lensParams();
    CHECK(p.desat == 0 && p.blur > 0 && p.drops > 0);
    for (int i = 0; i < p.drops; i++) {
        CHECK(std::hypot(p.dropA[i * 4], p.dropA[i * 4 + 1]) <= 0.83f && p.dropA[i * 4] > 0);
    }
    // The mapping: the screen edge lands on radius 0.82, the middle stays.
    float ox, oy;
    lens::intoTube(1, 0, 1.5f, ox, oy);
    CHECK(std::fabs(ox - 0.82f) < 1e-5f && oy == 0);
    lens::intoTube(1, 1, 1.5f, ox, oy);
    CHECK(std::fabs(std::hypot(ox, oy) - 0.82f) < 1e-5f);
    lens::intoTube(0, 0, 1.5f, ox, oy);
    CHECK(ox == 0 && oy == 0);
}

TEST(t_checks_the_magazine_on_the_gun_and_then_the_rig_and_firing_ends_it) {
    GameTest t;
    t.setMap({});
    InputState none;
    t.game.checkAmmo();
    t.run(0.5, none);
    CHECK(t.ammoPull() > 0.9 && t.ammoGlance() == 0);
    CHECK(t.viewParams().reload > 0.25 && t.viewParams().reload <= 0.3);   // the magazine part way out
    CHECK(t.viewParams().checkRounds >= 0 && t.viewParams().checkCap > 0);
    t.run(1.2, none);
    CHECK(t.ammoGlance() > 0.5 && t.ammoPull() < 0.1);   // magazine back in, looking down at the pouches
    t.run(1.0, none);
    CHECK(t.ammoPull() == 0 && t.ammoGlance() == 0);   // over
    // Firing (or aiming) ends it at once.
    t.game.checkAmmo();
    t.run(0.3, none);
    InputState fire;
    fire.fireHeld = true;
    t.run(0.05, fire);
    CHECK(t.ammoPull() == 0);
}

TEST(the_magazine_word_changes_at_its_boundaries) {
    CHECK(std::string(magwords::gun(0, 30)) == "EMPTY");
    CHECK(std::string(magwords::gun(1, 30)) == "LAST ROUNDS");
    CHECK(std::string(magwords::gun(4, 30)) == "LAST ROUNDS");   // 13%
    CHECK(std::string(magwords::gun(5, 30)) == "LOW");           // 17%
    CHECK(std::string(magwords::gun(11, 30)) == "LOW");          // 37%
    CHECK(std::string(magwords::gun(12, 30)) == "ABOUT HALF");   // 40%
    CHECK(std::string(magwords::gun(22, 30)) == "ABOUT HALF");   // 73%
    CHECK(std::string(magwords::gun(23, 30)) == "NEARLY FULL");  // 77%
    CHECK(std::string(magwords::gun(29, 30)) == "NEARLY FULL");
    CHECK(std::string(magwords::gun(30, 30)) == "FULL");
    CHECK(std::string(magwords::gun(1, 1)) == "FULL");
    CHECK(std::string(magwords::spares(0)) == "NO SPARES");
    CHECK(std::string(magwords::spares(1)) == "ONE SPARE");
    CHECK(std::string(magwords::spares(2)) == "A FEW SPARES");
    CHECK(std::string(magwords::spares(3)) == "A FEW SPARES");
    CHECK(std::string(magwords::spares(4)) == "PLENTY OF SPARES");
}

TEST(the_realistic_ammo_check_says_a_word_and_never_the_count_classic_says_the_numbers) {
    GameTest t;
    t.setMap({});
    const int cap = t.wdef().magSize;
    t.setMag(cap / 2, 2);
    t.setClassicHud(false);
    t.game.checkAmmo();
    const std::string w = t.hudMsg();
    CHECK(w == "ABOUT HALF  -  A FEW SPARES  -  AUTO");
    CHECK(w.find_first_of("0123456789") == std::string::npos);
    InputState none;
    t.run(3.0, none);
    t.clearHudMsg();
    t.setClassicHud(true);
    t.game.checkAmmo();
    CHECK(t.hudMsg() == "MAG " + std::to_string(cap / 2 - 1) + "/" + std::to_string(cap) + "  SPARE MAGS 2  -  AUTO");
    // Empty magazines on the rig are not spares: eight held, no rounds in reserve.
    t.run(3.0, none);
    t.setMag(cap + 1, 8);
    t.setReserve(0);
    t.setClassicHud(false);
    t.game.checkAmmo();
    CHECK(t.hudMsg() == "FULL  -  NO SPARES  -  AUTO");
}

TEST(internal_magazine_check_excludes_the_chamber_and_preserves_loose_feed_reports) {
    GameTest t;
    t.setMap({});
    loadout::Loadout kit;
    kit.primary = loadout::SNIPER;
    t.applyKit(kit);
    t.setMag(1, 0);
    t.setClassicHud(true);
    t.game.checkAmmo();
    CHECK(t.hudMsg() == "INTERNAL MAG 0/" + std::to_string(t.wdef().magSize) + "  SPARE MAGS 0  -  SEMI");
    CHECK(magwords::report(true, 5, 6, 24, magwords::Feed::Tube) == "TUBE 5/6  SPARE SHELLS 24");
}

TEST(the_checked_magazine_shows_brass_down_to_where_the_rounds_end) {
    auto count = [](const m3::Model& m, RGBA c) {
        int n = 0;
        for (const m3::Poly3& q : m.polys) n += q.color.r == c.r && q.color.g == c.g && q.color.b == c.b;
        return n;
    };
    const RGBA brass(201, 158, 74), dark(14, 14, 16), follower(196, 108, 40);
    // Rifles, an SMG and a pistol (built-in and model-file guns alike). (The M24's model has an internal magazine:
    // nothing to pull out; checking it by opening the bolt is in KNOWN_ISSUES.)
    for (int w : {loadout::M4, loadout::AK, loadout::SMG, loadout::M9, loadout::HK416}) {
        gunmodel::Params p;
        p.weapon = w;
        p.reload = 0.3;
        p.checkCap = 30;
        p.checkRounds = 30;
        const int full = count(gunmodel::build(p).model, brass);
        p.checkRounds = 3;
        const int low = count(gunmodel::build(p).model, brass);
        const int lowDark = count(gunmodel::build(p).model, dark);
        p.checkRounds = 0;
        const m3::Model empty = gunmodel::build(p).model;
        CHECK_MSG(full > low && lowDark > 0, "weapon %d: brass full %d, low %d", w, full, low);
        CHECK_MSG(count(empty, brass) < low, "weapon %d: empty still shows brass", w);
        if (w != loadout::M9) {
            CHECK_MSG(count(empty, follower) > 0, "weapon %d: no follower on an empty magazine", w);
        }
        // Not checking: no marks at all.
        p.checkRounds = -1;
        CHECK(count(gunmodel::build(p).model, follower) == 0);
    }
    // Where nothing can be seen, the check says how the magazine feels instead.
    {
        gunmodel::Params q;
        q.weapon = loadout::M4;
        CHECK(gunmodel::magCheckShows(q));
        q.weapon = loadout::LMG;
        CHECK(!gunmodel::magCheckShows(q));
        q.weapon = loadout::SHOTGUN;
        CHECK(!gunmodel::magCheckShows(q));
        q.weapon = loadout::M9;
        CHECK(gunmodel::magCheckShows(q));
    }
    // The revolver opens on its live rounds and spent cases; nothing is thrown out.
    gunmodel::Params r;
    r.weapon = loadout::REVOLVER;
    r.reload = 0.3;
    r.checkCap = 6;
    r.checkRounds = 6;
    const RGBA live(196, 160, 70), spent(150, 118, 56);
    const m3::Model six = gunmodel::build(r).model;
    r.checkRounds = 2;
    const m3::Model two = gunmodel::build(r).model;
    CHECK(count(six, live) > count(two, live) && count(two, spent) > 0 && count(six, spent) == 0);
}

TEST(k_raises_the_wrist_compass_m_the_gps_and_the_card_settles_on_north) {
    GameTest t;
    t.setMap({});
    InputState none;
    t.setAngle(-cfg::kPi / 2);   // facing up the map: north
    t.game.toggleCompass();
    t.run(1.5, none);
    CHECK(t.compassRaise() == 1);
    CHECK(std::fabs(normAng(t.needle())) < 0.05);   // settled on north
    t.setAngle(0);                                  // turn to face east
    t.run(0.08, none);
    CHECK(std::fabs(normAng(t.needle() - cfg::kPi / 2)) > 0.2);   // the card lags a fast turn...
    t.run(2.5, none);
    CHECK(std::fabs(normAng(t.needle() - cfg::kPi / 2)) < 0.05);  // ...and settles: east is +90 degrees
    // The GPS comes up with M under the REALISTIC HUD; firing puts both away.
    t.game.toggleBigMap();
    t.run(0.6, none);
    CHECK(t.gpsRaise() == 1);
    InputState fire;
    fire.fireHeld = true;
    t.run(0.6, fire);
    CHECK(t.gpsRaise() == 0 && t.compassRaise() == 0);
    // Toggle-aim (B) puts the GPS away too.
    t.game.toggleBigMap();
    t.run(0.6, none);
    CHECK(t.gpsRaise() == 1);
    t.game.toggleAim();
    t.run(0.6, none);
    CHECK(t.gpsRaise() == 0);
    t.game.toggleAim();
    t.run(0.3, none);
    // CLASSIC: M is the old big map, no device.
    settings::Settings st = t.game.settings();
    st.hud = settings::HUD_CLASSIC;
    t.game.setSettings(st);
    t.game.toggleBigMap();
    t.run(0.6, none);
    CHECK(t.gpsRaise() == 0);
}

TEST(hud_setting_defaults_realistic_and_saves) {
    settings::Settings s;
    CHECK(s.hud == settings::HUD_REALISTIC && !s.classicHud());
    s.hud = settings::HUD_CLASSIC;
    const std::string path = "build/test_settings_hud.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && b.classicHud());
    std::remove(path.c_str());
    CHECK(b.keys[settings::ACT_CHECK_AMMO] == 'T' && b.keys[settings::ACT_COMPASS] == 'K' && b.keys[settings::ACT_MIRROR] == 'Z');
}

TEST(colorblind_setting_defaults_off_saves_and_clamps) {
    settings::Settings s;
    CHECK(s.colorblind == settings::CB_OFF);
    const std::string path = "build/test_settings_colorblind.txt";
    for (int m = 0; m < settings::CB_COUNT; m++) {
        s.colorblind = m;
        CHECK(s.save(path));
        settings::Settings b;
        CHECK(b.load(path) && b.colorblind == m);
    }
    {
        std::ofstream out(path);
        out << "colorblind 1e30\n";
    }
    settings::Settings c;
    CHECK(c.load(path) && c.colorblind == settings::CB_COUNT - 1);
    {
        std::ofstream out(path);
        out << "colorblind -7\n";
    }
    settings::Settings d;
    CHECK(d.load(path) && d.colorblind == settings::CB_OFF);
    std::remove(path.c_str());
    for (int m = 0; m < settings::CB_COUNT; m++) CHECK(std::string(settings::colorBlindName(m)).size() > 0);
}

TEST(colorblind_palettes_differ_in_hue_and_lightness_per_noise_band) {
    for (int m = 1; m < settings::CB_COUNT; m++) {
        for (int i = 0; i < statuspal::kNoiseBands; i++) {
            for (int j = i + 1; j < statuspal::kNoiseBands; j++) {
                const RGBA a = statuspal::noise(m, i), b = statuspal::noise(m, j);
                const int dist = std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
                CHECK(dist >= 150);
                CHECK(std::fabs(statuspal::lightness(a) - statuspal::lightness(b)) >= 30);   // not hue alone
            }
        }
        const RGBA heard = statuspal::chip(m, false), alerted = statuspal::chip(m, true);
        CHECK(std::fabs(statuspal::lightness(heard) - statuspal::lightness(alerted)) >= 30);
        // The player's dot never matches a ping.
        const RGBA p = statuspal::ping(m), me = statuspal::playerDot(m);
        CHECK(std::abs(p.r - me.r) + std::abs(p.g - me.g) + std::abs(p.b - me.b) >= 150);
        CHECK(std::fabs(statuspal::lightness(p) - statuspal::lightness(me)) >= 30);
    }
    // OFF is the original ramp; the red-green modes avoid a red or green top and bottom.
    CHECK(statuspal::noise(settings::CB_OFF, 20.0).g == 220 && statuspal::noise(settings::CB_OFF, 120.0).r == 255);
    CHECK(statuspal::noiseBand(41.9) == 0 && statuspal::noiseBand(42) == 1 && statuspal::noiseBand(64.9) == 1
          && statuspal::noiseBand(65) == 2 && statuspal::noiseBand(99.9) == 2 && statuspal::noiseBand(100) == 3);
    for (int m = settings::CB_PROTANOPIA; m <= settings::CB_DEUTERANOPIA; m++) {
        const RGBA q = statuspal::noise(m, 0);
        CHECK(q.b > q.r && q.b > q.g);   // quiet is blue, not green
    }
}

TEST(rain_on_the_visor_is_clear_water_and_never_crowds_out_blood) {
    injury::LensDrops d;
    for (int i = 0; i < 200; i++) d.rainDrop();
    CHECK(static_cast<int>(d.drops().size()) == injury::LensDrops::kMax - 6);   // stops short of full
    for (const injury::Drop& p : d.drops()) CHECK(p.kind == injury::SWEAT && p.r < 0.04f);
    d.splash(0, 1.0);   // a hit still lands: the oldest rain makes room
    int blood = 0;
    for (const injury::Drop& p : d.drops()) blood += p.kind == injury::BLOOD;
    CHECK(blood >= 6 && static_cast<int>(d.drops().size()) <= injury::LensDrops::kMax);
}

TEST(trees_have_bark_limbs_and_leaf_cards_and_hedges_are_leafy) {
    size_t foliage = 0, scannedBark = 0, scannedLeaves = 0, leafCardUv = 0, maps = 0;
    for (int layout : {0, 3, 5}) {
        GameTest t(layout, 7);
        const w3d::MeshData m = t.worldMesh();
        size_t f = 0;
        for (const w3d::Vert& v : m.v) {
            if (static_cast<int>(v.mat + 0.5f) == w3d::kFoliage) {
                f++;
                // A card's texture coordinates ride in glow (u) and alpha (v): the corners are 0 or 1.
                leafCardUv += (v.glow == 0.0f || v.glow == 1.0f) && (v.a == 0 || v.a == 255);
            }
            scannedBark += v.modelTex >= 0.0f;
            scannedLeaves += v.modelTex < -1.5f;
        }
        foliage += f;
        maps += f > 0;
        std::printf("    layout %d: %zu leaf cards, %zu mesh vertices\n", layout, f / 4, m.v.size());
        CHECK_MSG(f < 240000, "layout %d: %zu leaf-card corners is too many", layout, f);
    }
    CHECK(maps >= 2 && foliage > 0 && scannedBark > 0 && scannedLeaves > 0 && leafCardUv == foliage);
    // Cards come four corners at a time.
    CHECK(foliage % 4 == 0);
}

TEST(lens_dirt_map_is_deterministic_sparse_and_has_all_three_layers) {
    const int w = 320, h = 214;
    const std::vector<uint8_t> a = lens::dirtMap(w, h, 1234), b = lens::dirtMap(w, h, 1234), c = lens::dirtMap(w, h, 99);
    CHECK(a.size() == static_cast<size_t>(w) * h * 4);
    CHECK(a == b && a != c);
    size_t dust = 0, scratch = 0, smear = 0, opaque = 0, centreDust = 0, edgeDust = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const size_t i = (static_cast<size_t>(y) * w + x) * 4;
            dust += a[i] > 20;
            scratch += a[i + 1] > 20;
            smear += a[i + 2] > 10;
            opaque += a[i + 3] == 255;
            const double nx = x * 2.0 / w - 1, ny = y * 2.0 / h - 1;
            const double r = std::sqrt(nx * nx + ny * ny);
            if (a[i] > 20) {
                (r < 0.4 ? centreDust : edgeDust) += 1;
            }
        }
    }
    const size_t n = static_cast<size_t>(w) * h;
    CHECK(opaque == n);
    CHECK(dust > 0 && scratch > 0 && smear > 0);
    // Mostly clean glass: dust on well under a third of it, scratches on a few percent at most.
    CHECK(dust < n / 3 && scratch < n / 25);
    // Thinner in the middle, where the eye rests (per unit area: the centre disc is about a sixth of the screen).
    CHECK(centreDust * 4 < edgeDust);
    CHECK(lens::dirtMap(0, 0, 1).size() == 4);   // degenerate sizes still give a pixel
}

TEST(settings_keybinds_swap_and_roundtrip) {
    settings::Settings s;
    CHECK(s.keys[settings::ACT_FORWARD] == 'W' && s.keys[settings::ACT_AIM] == settings::kMouseBase + 1);
    s.rebind(settings::ACT_RELOAD, 'W');   // W was forward: forward takes reload's old key
    CHECK(s.keys[settings::ACT_RELOAD] == 'W' && s.keys[settings::ACT_FORWARD] == 'R');
    const std::string path = "build/test_keys.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && b.keys[settings::ACT_RELOAD] == 'W' && b.keys[settings::ACT_FORWARD] == 'R');
    b.resetKeys();
    CHECK(b.keys[settings::ACT_RELOAD] == 'R' && b.keys[settings::ACT_FORWARD] == 'W');
}

TEST(gore_setting_defaults_on_and_is_saved) {
    settings::Settings s;
    CHECK(s.gore);
    s.gore = false;
    const std::string path = "build/test_gore.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && !b.gore);
}

TEST(settings_change_look_speed_and_invert) {
    auto look = [](double sens, double aim, bool invert, bool aiming, double& dAngle, double& dPitch) {
        GameTest t;
        t.setMap({});
        settings::Settings s;
        s.mouseSens = sens;
        s.aimSens = aim;
        s.invertY = invert;
        t.game.setSettings(s);
        t.placePlayer(1000, 1000, 0);
        InputState in;
        in.aimHeld = aiming;
        t.game.setInput(in);
        if (aiming) t.setAds(1.0);   // fully up: the aim multiplier applies in full
        double a0 = t.player().angle, p0 = t.player().pitch;
        t.look(20, 10);
        t.run(0.5, in);
        dAngle = t.player().angle - a0;
        dPitch = t.player().pitch - p0;
    };
    double a1, p1, a2, p2, a3, p3, a4, p4, a5, p5;
    look(1.0, 1.0, false, false, a1, p1);
    look(2.0, 1.0, false, false, a2, p2);
    look(1.0, 1.0, true, false, a3, p3);
    CHECK(a1 > 0 && std::fabs(a2 / a1 - 2.0) < 0.02);
    CHECK(std::fabs(p2 / p1 - 2.0) < 0.1);
    CHECK(p1 < 0 && p3 > 0);                       // invert flips the vertical look
    look(1.0, 3.0, false, false, a4, p4);
    CHECK(std::fabs(a4 / a1 - 1.0) < 0.001);       // aim sensitivity does nothing from the hip
    look(1.0, 1.0, false, true, a5, p5);
    look(1.0, 3.0, false, true, a4, p4);
    CHECK_MSG(std::fabs(a4 / a5 - 3.0) < 0.03, "a5 %.5f a4 %.5f", a5, a4);   // ...but triples the look while aiming
}

// HOLD / TOGGLE for crouch, sprint, lean and aim (#74).
TEST(toggle_modes_turn_a_press_into_a_switch) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    settings::Settings s;
    s.crouchMode = s.sprintMode = s.leanMode = s.aimMode = settings::MODE_TOGGLE;
    t.game.setSettings(s);
    auto frame = [&t](InputState in) { t.run(0.02, in); };   // one frame
    InputState none;
    InputState c;
    c.crouch = true;
    // Crouch: a press switches it on, letting go keeps it, a second press switches it off.
    frame(c);
    frame(none);
    frame(none);
    CHECK(t.player().crouched);
    frame(c);
    frame(none);
    CHECK(!t.player().crouched);
    // The jump key stands a toggled crouch up.
    frame(c);
    frame(none);
    CHECK(t.player().crouched);
    t.game.jump();
    frame(none);
    CHECK(!t.player().crouched);
    // Sprint: on with a press while going forward, off when you stop.
    InputState fwd;
    fwd.forward = true;
    InputState fwdShift = fwd;
    fwdShift.sprint = true;
    frame(fwdShift);
    for (int i = 0; i < 20; ++i) frame(fwd);
    CHECK(t.player().sprinting);
    frame(none);
    frame(fwd);
    CHECK(!t.player().sprinting);
    // A toggled crouch ends a toggled sprint and the other way round.
    frame(fwdShift);
    frame(fwd);
    CHECK(t.player().sprinting);
    InputState fwdC = fwd;
    fwdC.crouch = true;
    frame(fwdC);
    frame(fwd);
    CHECK(t.player().crouched && !t.player().sprinting);
    frame(fwdShift);
    frame(fwd);
    CHECK(!t.player().crouched && t.player().sprinting);
    frame(none);
    // Lean: a press leans and stays; the other side's press swaps; the same press again straightens.
    InputState q;
    q.leanLeft = true;
    InputState e;
    e.leanRight = true;
    frame(q);
    for (int i = 0; i < 40; ++i) frame(none);
    CHECK(t.player().lean < -0.9);
    frame(e);
    for (int i = 0; i < 40; ++i) frame(none);
    CHECK(t.player().lean > 0.9);
    frame(e);
    for (int i = 0; i < 40; ++i) frame(none);
    CHECK(std::fabs(t.player().lean) < 0.1);
    // Aim: a click of the aim button raises the sights until the next click.
    InputState rmb;
    rmb.aimHeld = true;
    frame(rmb);
    for (int i = 0; i < 40; ++i) frame(none);
    CHECK(t.adsNow() > 0.9);
    frame(rmb);
    for (int i = 0; i < 40; ++i) frame(none);
    CHECK(t.adsNow() < 0.1);
    // A new round starts with every toggle off.
    frame(c);
    frame(none);
    CHECK(t.player().crouched);
    t.resetRoundForTest();
    frame(none);
    CHECK(!t.player().crouched);
    // Sprint on TOGGLE: holding the sprint key still holds the breath on a scope, standing still.
    {
        GameTest u;
        u.setMap({});
        u.placePlayer(1000, 1800, 0);
        loadout::Loadout k;
        k.primary = loadout::AWM;
        u.applyKit(k);
        settings::Settings ts;
        ts.sprintMode = settings::MODE_TOGGLE;
        u.game.setSettings(ts);
        u.run(1.5);   // drawn
        InputState aimShift;
        aimShift.aimHeld = true;
        aimShift.sprint = true;
        u.setAds(1.0);
        u.run(0.5, aimShift, [&u]() { u.setAds(1.0); });
        CHECK_MSG(u.breathLeft() < 2.8, "breath %.2f", u.breathLeft());
    }
    // HOLD (the default) is unchanged: letting go ends it.
    t.game.setSettings(settings::Settings());
    frame(c);
    frame(none);
    CHECK(!t.player().crouched);
    // Saved and loaded.
    const std::string path = "build/test_settings_modes.txt";
    CHECK(s.save(path));
    settings::Settings back;
    CHECK(back.load(path) && back.crouchMode == settings::MODE_TOGGLE && back.aimMode == settings::MODE_TOGGLE);
}

// Vertical look matches horizontal by default, and VERTICAL SENSITIVITY scales it alone (#69).
TEST(vertical_look_is_one_to_one_and_has_its_own_sensitivity) {
    auto look = [](double vert, double& dAngle, double& dPitch) {
        GameTest t;
        t.setMap({});
        settings::Settings s;
        s.verticalSens = vert;
        t.game.setSettings(s);
        t.placePlayer(1000, 1000, 0);
        const double a0 = t.player().angle, p0 = t.player().pitch;
        t.look(20, -20);
        t.run(0.5);
        dAngle = t.player().angle - a0;
        dPitch = t.player().pitch - p0;
    };
    double a1, p1, a2, p2;
    look(1.0, a1, p1);
    CHECK_MSG(std::fabs(p1 / a1 - 1.0) < 0.01, "turn %.5f pitch %.5f", a1, p1);
    look(1.5, a2, p2);
    CHECK(std::fabs(a2 / a1 - 1.0) < 1e-9);
    CHECK(std::fabs(p2 / p1 - 1.5) < 0.01);
    settings::Settings s;
    s.verticalSens = 9;
    s.clamp();
    CHECK(s.verticalSens == settings::Settings::kVertMax);
    s.verticalSens = 0.73;
    const std::string path = "build/test_settings_vert.txt";
    CHECK(s.save(path));
    settings::Settings back;
    CHECK(back.load(path) && std::fabs(back.verticalSens - 0.73) < 1e-9);
    {
        std::ofstream out(path);   // a file from before the setting keeps the old 69% vertical speed
        out << "settings_version 7\nmouse_sens 1.2\n";
    }
    settings::Settings old;
    CHECK(old.load(path) && old.verticalSens == settings::Settings::kVertLegacy && old.mouseSens == 1.2);
}

// FIELD OF VIEW (#90): the hip view follows the setting, aiming still ends at the gun's own view, and the turn per
// mouse count is the same at any setting, from the hip and aimed.
TEST(field_of_view_setting_widens_the_hip_view_only) {
    auto run = [](double fov, bool aiming, double& view, double& turn) {
        GameTest t;
        t.setMap({});
        settings::Settings s;
        s.fov = fov;
        t.game.setSettings(s);
        t.placePlayer(1000, 1000, 0);
        InputState in;
        in.aimHeld = aiming;
        t.game.setInput(in);
        if (aiming) t.setAds(1.0);
        view = t.viewFov();
        const double a0 = t.player().angle;
        t.look(20, 0);
        t.run(0.5, in);
        turn = t.player().angle - a0;
    };
    double v75, t75, v100, t100, a75, at75, a100, at100;
    run(75, false, v75, t75);
    run(100, false, v100, t100);
    CHECK(v75 == cfg::FOV);   // the default is the old fixed view exactly
    CHECK(std::fabs(v100 - 100.0 * cfg::kPi / 180.0) < 1e-9);
    CHECK_MSG(std::fabs(t100 / t75 - 1.0) < 0.01, "hip turn %.5f vs %.5f", t100, t75);
    run(75, true, a75, at75);
    run(100, true, a100, at100);
    CHECK(std::fabs(a100 - a75) < 1e-9);   // aimed: the same view (a scope keeps its power)
    CHECK_MSG(std::fabs(at100 / at75 - 1.0) < 0.02, "aimed turn %.5f vs %.5f", at100, at75);
    // Saved, loaded and clamped to 65..110 whole degrees.
    settings::Settings s;
    s.fov = 140;
    s.clamp();
    CHECK(s.fov == settings::Settings::kFovMax);
    s.fov = 92.4;
    s.clamp();
    CHECK(s.fov == 92);
    const std::string path = "build/test_settings_fov.txt";
    CHECK(s.save(path));
    settings::Settings back;
    CHECK(back.load(path) && back.fov == 92);
    std::remove(path.c_str());
}

TEST(settings_lightning_and_flash_color) {
    GameTest t;
    t.setMap({});
    t.setFlashLevel(1.0);
    CHECK(t.flashVisual() == 1.0);
    settings::Settings s;
    s.lightning = settings::LIGHTNING_SOFT;
    t.game.setSettings(s);
    CHECK(t.flashVisual() > 0.0 && t.flashVisual() < 0.5);
    s.lightning = settings::LIGHTNING_OFF;
    t.game.setSettings(s);
    CHECK(t.flashVisual() == 0.0);
    CHECK(t.flashLevel() == 1.0);                  // the AI still sees by the lightning
    CHECK(t.ambientNow() == t.envLook().ambient);
}

// ---- building shells ----

// Walk one side of a building's outline and return the uncovered stretches (length, start).
static std::vector<std::pair<int, int>> shellGaps(const MapLayout& m, const IRect& b, int side) {
    const int T = 30;
    std::vector<std::pair<int, int>> gaps;
    const bool horiz = side < 2;
    const int from = horiz ? b.x : b.y;
    const int len = horiz ? b.width : b.height;
    int runStart = -1;
    auto close = [&](int end) {
        if (runStart >= 0) {
            if (end - runStart > 12) {   // slivers at a corner are rounding of the sample step
                gaps.push_back({end - runStart, runStart});
            }
            runStart = -1;
        }
    };
    for (int s = 0; s < len; s += 5) {
        double px, py;
        if (horiz) {
            px = from + s + 2.5;
            py = side == 0 ? b.y + T / 2.0 : b.y + b.height - T / 2.0;
        } else {
            py = from + s + 2.5;
            px = side == 2 ? b.x + T / 2.0 : b.x + b.width - T / 2.0;
        }
        bool covered = false;
        for (size_t i = 0; i < m.walls.size() && !covered; i++) {
            const IRect& w = m.walls[i];
            covered = m.wallHeight[i] >= 0.99f && px >= w.x && px < w.x + w.width && py >= w.y && py < w.y + w.height;
        }
        for (size_t i = 0; i < m.doors.size() && !covered; i++) {
            IRect w = m.doors[i].rect();
            covered = px >= w.x && px < w.x + w.width && py >= w.y && py < w.y + w.height;
        }
        if (covered) {
            close(from + s);
        } else if (runStart < 0) {
            runStart = from + s;
        }
    }
    close(from + len);
    return gaps;
}

// Every building shell is closed: the only holes in its outline are the doorways and window openings
// (at most two per side, none wider than an opening), never a missing stretch of wall.
TEST(doorless_openings_are_recorded_so_the_wall_above_them_is_drawn) {
    int arches = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<const MapLayout*> levels{&m};
            for (const auto& f : m.floors) {
                levels.push_back(f.get());
            }
            for (const MapLayout* L : levels) {
                for (const IRect& a : L->arches) {
                    arches++;
                    CHECK(a.width > 0 && a.height > 0);
                    // An opening is not filled by a full-height wall (low furniture may stand in it) or a door.
                    for (size_t w = 0; w < L->walls.size(); w++) {
                        CHECK_MSG(!L->walls[w].intersects(a) || L->wallHeight[w] < 0.99f || (L->wallTint[w] & kTintStep),
                                  "layout %d seed %d: wall mat %d at %d,%d %dx%d in opening %d,%d %dx%d", layout,
                                  static_cast<int>(seed), static_cast<int>(L->wallMat[w]), L->walls[w].x, L->walls[w].y,
                                  L->walls[w].width, L->walls[w].height, a.x, a.y, a.width, a.height);
                    }
                    for (const Door& d : L->doors) {
                        CHECK(!d.rect().intersects(a));
                    }
                }
            }
        }
    }
    std::printf("    %d doorless openings over the sample\n", arches);
    CHECK(arches > 50);
}

TEST(every_door_on_the_large_maps_opens_onto_floor_on_both_sides) {
    // The stage dividers are long walls laid over the finished map: none may sit across a building's doorway.
    for (int layout = 4; layout <= 7; layout++) {
        for (uint64_t seed = 1; seed <= 6; seed++) {
            Rng rng(seed * 31 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (const Door& d : m.doors) {
                const IRect r = d.rect();
                const bool alongX = r.width >= r.height;   // the leaf runs along x: you go through it in y
                const double cx = r.x + r.width / 2.0, cy = r.y + r.height / 2.0;
                const double reach = (alongX ? r.height : r.width) / 2.0 + 30;
                for (int side = -1; side <= 1; side += 2) {
                    const double px = alongX ? cx : cx + side * reach, py = alongX ? cy + side * reach : cy;
                    for (size_t w = 0; w < m.walls.size(); w++) {
                        const IRect& b = m.walls[w];
                        const bool in = px >= b.x && px < b.x + b.width && py >= b.y && py < b.y + b.height;
                        CHECK_MSG(!in || m.wallHeight[w] < 0.99f || (m.wallTint[w] & kTintStep),
                                  "layout %d seed %d: door at %d,%d %dx%d opens into wall %d,%d %dx%d", layout,
                                  static_cast<int>(seed), r.x, r.y, r.width, r.height, b.x, b.y, b.width, b.height);
                    }
                }
            }
        }
    }
}

TEST(generated_doors_are_person_sized_and_always_hold_a_whole_nav_cell) {
    // #184: a single door is kDoorW (64) wide, an exterior double door kDoubleDoorW (100);
    // only the large maps' stage gates (120) are wider doors. Every doorway of 100 or less keeps a whole 40-unit
    // NavGrid cell inside it, so a soldier's route always has a walkable cell column through it.
    int singles = 0, doubles = 0;
    std::function<void(const MapLayout&, int, int)> walk = [&](const MapLayout& m, int layout, int seed) {
        auto holdsCell = [&](int start, int width, const char* what) {
            const int first = (start + NavGrid::CELL - 1) / NavGrid::CELL * NavGrid::CELL;
            CHECK_MSG(first + NavGrid::CELL <= start + width, "layout %d seed %d: %s at %d, %d wide holds no nav cell",
                      layout, seed, what, start, width);
        };
        for (const Door& d : m.doors) {
            const bool alongX = d.w > d.h;
            const int width = static_cast<int>(alongX ? d.w : d.h), start = static_cast<int>(alongX ? d.x : d.y);
            CHECK_MSG(width <= MapGenerator::kDoubleDoorW || width == 120, "layout %d seed %d: a door %d wide", layout,
                      seed, width);
            singles += width == MapGenerator::kDoorW;
            doubles += width == MapGenerator::kDoubleDoorW;
            if (width <= MapGenerator::kDoubleDoorW) holdsCell(start, width, "door");
            // It slides its own width, so it never pokes out past a short wall end.
            CHECK(std::abs(alongX ? d.slideX : d.slideY) <= width);
        }
        for (const IRect& a : m.arches) {
            const int width = std::max(a.width, a.height);
            if (width <= MapGenerator::kDoubleDoorW) holdsCell(a.width > a.height ? a.x : a.y, width, "opening");
        }
        for (const auto& f : m.floors) {
            if (f) walk(*f, layout, seed);
        }
    };
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (int seed = 1; seed <= 4; seed++) {
            Rng rng(static_cast<uint64_t>(seed) * 17 + layout);
            walk(MapGenerator::generate(rng, layout), layout, seed);
        }
    }
    CHECK_MSG(singles > 50, "%d single doors", singles);
    CHECK_MSG(doubles > 0, "%d double doors", doubles);
}

TEST(a_soldier_and_the_player_get_through_a_single_door) {
    // #184: a 64-wide door in a 22-thick wall at x = 2000, its gap on the nav grid as the generator lays it.
    const int w = MapGenerator::kDoorW;
    const int gs = 45 * NavGrid::CELL - 12;
    CHECK(MapGenerator::snapGapPos(gs + w / 2 + 7, w) == gs + w / 2);
    CHECK(MapGenerator::snapGapPos(gs + w / 2 - 19, w) == gs + w / 2);
    const std::vector<IRect> wall{{2000, 1000, 22, gs - 1000}, {2000, gs + w, 22, 1200}};
    const Door shut(2000, gs, 22, w, 0, w);
    {
        // A soldier sent through it opens it and walks on.
        GameTest t;
        t.setMap(wall, {shut});
        t.addEnemy(1800, gs + w / 2, 0, bal::Personality::Cautious, false);
        t.placePlayer(3800, 3200, 0);
        t.setGrace(0);
        const Vec2 goal{2300, gs + w / 2.0};
        t.run(15.0, {}, [&]() {
            Enemy& s = t.enemy(0);
            if (s.x < 2150) {
                s.aw.state = AwareState::Unaware;
                t.goTo(s, goal, 1);
            }
        });
        CHECK_MSG(t.enemy(0).x > 2100, "soldier stuck at %.0f,%.0f", t.enemy(0).x, t.enemy(0).y);
    }
    Door open = shut;
    open.open01 = 1;
    for (double off : {0.0, 9.0, -9.0, 14.0, -14.0}) {
        // The player walking straight at it, centred or a little off (then he slips round the jamb).
        GameTest t;
        t.setMap(wall, {open});
        t.placePlayer(1880, gs + w / 2 + off, 0);
        t.run(3.0, held(true));
        CHECK_MSG(t.player().x > 2100, "offset %.0f: player stuck at %.0f,%.0f", off, t.player().x, t.player().y);
    }
    {
        // Into plain wall he does not slide along it.
        GameTest t;
        t.setMap(wall, {open});
        t.placePlayer(1900, 1400, 0);
        t.run(2.0, held(true));
        CHECK(std::abs(t.player().y - 1400) < 0.5);
        CHECK(t.player().x < 2000 - 21);
    }
}

TEST(the_last_soldiers_are_marked_on_other_floors_too) {
    // A soldier of the current section upstairs (or in a basement) gets a marker, with which way he is.
    GameTest t(5, 1, true);
    CHECK(t.levelCount() > 1);
    if (t.levelCount() < 2) {
        return;
    }
    int other = -1;
    for (int li = 1; li < static_cast<int>(t.levelCount()) && other < 0; li++) {
        if (t.levelKindOf(li) != 0) {
            other = li;
        }
    }
    CHECK(other > 0);
    if (other < 0) {
        return;
    }
    Enemy& e = t.addEnemyOn(other, 1234, 2345, 0);
    e.stage = 0;
    bool found = false;
    for (const auto& m : t.lastMarks(0)) {
        if (m.x == 1234 && m.y == 2345) {
            found = true;
            CHECK(m.dz == (t.levelKindOf(other) > 0 ? 1 : -1));
        }
    }
    CHECK(found);
}

TEST(a_multi_kill_writes_the_profile_once_next_frame) {
    GameTest t;
    t.setMap({});
    t.addEnemy(1500, 1500, 0, bal::Personality::Cautious);
    t.addEnemy(1600, 1500, 0, bal::Personality::Cautious);
    t.addEnemy(1700, 1500, 0, bal::Personality::Cautious);
    t.run(0.02);
    CHECK(!t.game.profileDirty());
    t.kill(0);
    t.kill(1);
    t.kill(2);
    CHECK(t.game.profileDirty());   // three kills, nothing written yet
    t.run(1.0 / 60);
    CHECK(!t.game.profileDirty());  // one write at the start of the next frame
}

TEST(fps_models_dir_is_honoured_for_melee_grenades_and_attachments) {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "fps_models_test";
    std::error_code ec;
    fs::create_directories(root / "grenades" / "frag", ec);
    fs::create_directories(root / "attachments" / "red_dot", ec);
    fs::create_directories(root / "attachments" / "micro_dot", ec);
    const char* old = std::getenv("FPS_MODELS");
    const std::string keep = old ? old : "";
    setenv("FPS_MODELS", root.string().c_str(), 1);
    CHECK(gunmodel::grenadeModelDir(0) == (root / "grenades" / "frag").string());   // there: read from it
    CHECK(gunmodel::meleeModelDir(0).rfind("assets/models/melee/", 0) == 0);      // not there: the game's own
    CHECK(attachmodel::modelDir(attach::RED_DOT) == (root / "attachments" / "red_dot").string());
    CHECK(attachmodel::modelDir(attach::MICRO_DOT) == (root / "attachments" / "micro_dot").string());
    CHECK(attachmodel::modelDir(attach::HOLO) == "assets/models/attachments/holo");
    setenv("FPS_MODELS", "off", 1);
    CHECK(attachmodel::modelDir(attach::RED_DOT).empty());
    if (old) {
        setenv("FPS_MODELS", keep.c_str(), 1);
    } else {
        unsetenv("FPS_MODELS");
    }
    CHECK(gunmodel::grenadeModelDir(0) == "assets/models/grenades/frag");
    fs::remove_all(root, ec);
}

TEST(a_shotguns_rails_and_laser_rack_back_with_the_pump) {
    gunmodel::Params p;
    p.weapon = loadout::SHOTGUN;
    p.fit[attach::RAIL] = attach::RAIL_KIT;
    p.fit[attach::LASER] = attach::LASER_RED;
    p.fit.clampMounts(loadout::SHOTGUN);
    CHECK(p.fit[attach::LASER] == attach::LASER_RED);
    const m3::V3 at = gunmodel::build(p).laserLens;
    p.pump = 6;
    const m3::V3 back = gunmodel::build(p).laserLens;
    CHECK_MSG(std::fabs((at.z - back.z) - 0.06) < 0.006, "laser moved %.3f m", at.z - back.z);   // 6 cm, with the forend (model in metres)
}

TEST(the_revolver_cylinder_turns_a_chamber_a_shot) {
    // The cylinder's geometry: a sixth of a turn changes it, a whole turn puts it back.
    auto sum = [](const gunmodel::Result& r) {
        double s = 0;
        for (const m3::Poly3& q : r.model.polys) {
            for (int k = 0; k < q.n; k++) {
                s += q.p[k].x * 1.7 + q.p[k].y * 3.1;
            }
        }
        return s;
    };
    gunmodel::Params p;
    p.weapon = loadout::REVOLVER;
    const double a = sum(gunmodel::build(p));
    p.cylinderTurn = cfg::kPi / 3;
    const double b = sum(gunmodel::build(p));
    p.cylinderTurn = 2 * cfg::kPi;
    const double c = sum(gunmodel::build(p));
    CHECK(std::fabs(a - b) > 1e-4);
    CHECK(std::fabs(a - c) < 1e-6 * std::max(1.0, std::fabs(a)));
}

TEST(a_triggers_goes_back_on_a_shot) {
    // A model-file gun's trigger: squeezed, the model changes (the trigger slides back); let go, it is back.
    auto sum = [](const gunmodel::Result& r) {
        double s = 0;
        for (const m3::Poly3& q : r.model.polys) {
            for (int k = 0; k < q.n; k++) {
                s += q.p[k].z;
            }
        }
        return s;
    };
    for (int w : {loadout::M4, loadout::M9}) {
        gunmodel::Params p;
        p.weapon = w;
        const double a = sum(gunmodel::build(p));
        p.triggerPull = 1;
        const double b = sum(gunmodel::build(p));
        CHECK_MSG(b < a - 1e-6, "weapon %d trigger did not move", w);
    }
}

TEST(the_m9s_rail_shows_and_an_aimed_shotgun_leaves_its_stock_out) {
    // The M9 (model file, plain dust cover) gets a rail strip drawn under the frame: more polygons than a revolver-like
    // bare frame would have, and they survive the model's own parts replacing the built-in ones.
    gunmodel::Params m9;
    m9.weapon = loadout::M9;
    size_t low = 0;
    for (const m3::Poly3& q : gunmodel::build(m9).model.polys) {
        bool in = q.n > 0;
        for (int k = 0; k < q.n && in; k++) {   // wholly inside the rail's teeth (metres): under the dust cover
            in = q.p[k].y >= -0.0395 && q.p[k].y <= -0.0325 && std::fabs(q.p[k].x) <= 0.0096;
        }
        low += in;
    }
    CHECK_MSG(low >= 10, "%zu polygons in the rail band", low);
    // Aimed, a shotgun's body has nothing left more than 12 cm behind the trigger; from the hip the stock is there.
    gunmodel::Params sg;
    sg.weapon = loadout::SHOTGUN;
    auto behind = [](const gunmodel::Result& r) {
        size_t n = 0;
        for (const m3::Poly3& q : r.model.polys) {
            bool all = q.layer == 0;
            for (int k = 0; k < q.n && all; k++) {
                all = q.p[k].z < -0.12;
            }
            n += all;
        }
        return n;
    };
    CHECK(behind(gunmodel::build(sg)) > 20);
    sg.supportBehind = true;
    CHECK(behind(gunmodel::build(sg)) == 0);
}

TEST(building_shells_are_closed) {
    int checked = 0, bad = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 60; seed++) {
            Rng rng(seed * 7919 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (const Zone& z : m.zones) {
                if (z.type != ZoneType::Interior && z.type != ZoneType::Warehouse) continue;
                const IRect b = z.r;
                if (layout == 6 && b.width == 2800 && b.height == 4200) continue;   // the refinery plant: a zone, not a building
                if (b.x == m.compound.x && b.y == m.compound.y && b.width == m.compound.width) continue;   // the compound's own ground
                for (int side = 0; side < 4; side++) {
                    auto gaps = shellGaps(m, b, side);
                    // A wing of an L, T or U stands against this side: the openings through to it are inside the
                    // building, not holes in its shell.
                    const bool horiz = side < 2;
                    const IRect strip = horiz ? IRect{b.x, side == 0 ? b.y : b.y + b.height - 30, b.width, 30}
                                              : IRect{side == 2 ? b.x : b.x + b.width - 30, b.y, 30, b.height};
                    gaps.erase(std::remove_if(gaps.begin(), gaps.end(), [&](const std::pair<int, int>& g) {
                        for (size_t k = 0; k < m.buildings.size(); k++) {
                            const IRect& w = m.buildings[k];
                            if (!m.buildingWing[k] || !w.intersects(strip) || (w.x == b.x && w.y == b.y)) continue;
                            const int lo = horiz ? w.x : w.y, hi = lo + (horiz ? w.width : w.height);
                            if (g.second >= lo && g.second + g.first <= hi) return true;
                        }
                        return false;
                    }), gaps.end());
                    int big = 0;
                    for (auto& g : gaps) {
                        big += g.first > 245;
                    }
                    checked++;
                    if (big > 0 || gaps.size() > 2) {
                        if (bad++ < 12) {
                            for (auto& g : gaps) std::printf("      gap %d at %d\n", g.first, g.second);
                            std::printf("    layout %d seed %llu building (%d,%d %dx%d) side %d: %zu gaps, first %d long at %d\n",
                                        layout, static_cast<unsigned long long>(seed * 7919 + layout), b.x, b.y, b.width,
                                        b.height, side, gaps.size(), gaps[0].first, gaps[0].second);
                        }
                    }
                }
            }
        }
    }
    std::printf("    %d building sides checked, %d open\n", checked, bad);
    CHECK(checked > 500);
    CHECK(bad == 0);
}

// Two buildings never overlap: one shell cutting through another leaves both with walls across their rooms
// and half their outline inside the other (the border compound's barracks used to run into the bunker).
TEST(buildings_do_not_overlap) {
    int bad = 0, pairs = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 60; seed++) {
            Rng rng(seed * 7919 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            std::vector<IRect> bs;
            for (const Zone& z : m.zones) {
                const bool plant = layout == 6 && z.r.width == 2800 && z.r.height == 4200;
                const bool walled = z.r.x == m.compound.x && z.r.y == m.compound.y && z.r.width == m.compound.width;   // the compound's own ground
                if ((z.type == ZoneType::Interior || z.type == ZoneType::Warehouse) && !plant && !walled) {
                    bs.push_back(z.r);
                }
            }
            for (size_t i = 0; i < bs.size(); i++) {
                CHECK(bs[i].x >= 0 && bs[i].y >= 0 && bs[i].x + bs[i].width <= m.width && bs[i].y + bs[i].height <= m.height);
                for (size_t j = i + 1; j < bs.size(); j++) {
                    pairs++;
                    const int ox = std::min(bs[i].x + bs[i].width, bs[j].x + bs[j].width) - std::max(bs[i].x, bs[j].x);
                    const int oy = std::min(bs[i].y + bs[i].height, bs[j].y + bs[j].height) - std::max(bs[i].y, bs[j].y);
                    // The warehouse annex deliberately shares the hall's 34-thick east wall.
                    if (ox > 40 && oy > 40 && bad++ < 8) {
                        std::printf("    layout %d seed %llu: (%d,%d %dx%d) overlaps (%d,%d %dx%d)\n", layout,
                                    static_cast<unsigned long long>(seed * 7919 + layout), bs[i].x, bs[i].y, bs[i].width,
                                    bs[i].height, bs[j].x, bs[j].y, bs[j].width, bs[j].height);
                    }
                }
            }
        }
    }
    std::printf("    %d building pairs, %d overlapping\n", pairs, bad);
    CHECK(bad == 0);
}

// Upper floors and basements are sealed shells too: nothing but the stairwell may touch the outline, and the
// stairwell must not be cut into the outer wall.
TEST(floor_shells_are_closed) {
    int floors = 0, bad = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed = 1; seed <= 60; seed++) {
            Rng rng(seed * 7919 + layout);
            MapLayout m = MapGenerator::generate(rng, layout);
            for (const auto& f : m.floors) {
                floors++;
                for (int side = 0; side < 4; side++) {
                    auto gaps = shellGaps(*f, f->footprint, side);
                    if (!gaps.empty() && bad++ < 8) {
                        std::printf("    layout %d seed %llu floor level %d (%d,%d %dx%d) side %d: gap %d at %d\n", layout,
                                    static_cast<unsigned long long>(seed * 7919 + layout), f->level, f->footprint.x,
                                    f->footprint.y, f->footprint.width, f->footprint.height, side, gaps[0].first,
                                    gaps[0].second);
                    }
                }
            }
        }
    }
    std::printf("    %d floors checked, %d open sides\n", floors, bad);
    CHECK(floors > 100);
    CHECK(bad == 0);
}

// ---- surfaces and gun sample sets ----

TEST(ambient_event_sound_follows_its_masking_swell_and_is_quieter_indoors) {
    // Steps a 10 s aircraft pass; returns the peak level and fills the levels at the start, middle and end.
    auto pass = [](ZoneType zone, double& first, double& mid, double& last, double& panStart, double& panEnd) {
        GameTest t(-1, 1, false, true);
        t.setMap({}, {}, zone);
        t.placePlayer(1000, 1000, 0);
        for (int i = 0; i < 120; i++) t.stepAmbient(1.0 / 60);   // settle indoors / outdoors
        t.forceAmbientEvent(1, 10.0, bal::AMBIENT_EVENT_FULL_DB);
        double peak = 0;
        first = -1;
        const double dt = 0.05;
        for (int i = 0; t.ambientKind() == 1 && i < 400; i++) {
            t.stepAmbient(dt);
            const double u = (i + 1) * dt / 10.0;
            if (first < 0) {
                first = t.ambientBed();
                panStart = t.ambientPan();
            }
            if (std::fabs(u - 0.5) < dt / 20.0 + 1e-9) mid = t.ambientBed();
            if (t.ambientKind() == 1) {
                last = t.ambientBed();
                panEnd = t.ambientPan();
            }
            peak = std::max(peak, t.ambientBed());
        }
        CHECK(t.ambientKind() == -1);
        CHECK(t.ambientBed() == 0.0);   // the event is over: silent
        return peak;
    };
    double first = 0, mid = 0, last = 0, ps = 0, pe = 0;
    const double outPeak = pass(ZoneType::Street, first, mid, last, ps, pe);
    CHECK(first < 0.05);                         // fades in from nothing
    CHECK(last < 0.05);                          // and out to nothing
    CHECK(mid > 0.95 && outPeak <= mid + 1e-6);  // loudest in the middle
    CHECK(ps * pe < 0 && std::fabs(ps) > 0.5 * bal::AMBIENT_AIRCRAFT_PAN);   // crosses from one side to the other
    double iFirst = 0, iMid = 0, iLast = 0;
    const double inPeak = pass(ZoneType::Interior, iFirst, iMid, iLast, ps, pe);
    CHECK_MSG(inPeak < outPeak * 0.5, "indoors %.2f, outdoors %.2f", inPeak, outPeak);
    CHECK(inPeak > 0);
    // The shape itself, and a weaker event is quieter; the downpour surge has no bed of its own.
    CHECK(GameTest::ambientLevel(0.0, 12, 1) == 0 && GameTest::ambientLevel(1.0, 12, 1) == 0);
    CHECK(GameTest::ambientLevel(0.5, 6, 1) < GameTest::ambientLevel(0.5, 12, 1));
    GameTest t(-1, 1, false, true);
    t.setMap({}, {}, ZoneType::Street);
    t.forceAmbientEvent(3, 6.0, 12);
    t.stepAmbient(3.0);
    CHECK(t.ambientBed() == 0.0);
}

TEST(impact_material_for_walls_props_and_floors) {
    CHECK(impactMatForWall(WallMat::Concrete) == ImpactMat::Concrete);
    CHECK(impactMatForWall(WallMat::Brick) == ImpactMat::Concrete);
    CHECK(impactMatForWall(WallMat::Rock) == ImpactMat::Concrete);
    CHECK(impactMatForWall(WallMat::Container) == ImpactMat::Metal);
    CHECK(impactMatForWall(WallMat::Car) == ImpactMat::Metal);
    CHECK(impactMatForWall(WallMat::Barrel) == ImpactMat::Metal);
    CHECK(impactMatForWall(WallMat::Crate) == ImpactMat::Wood);
    CHECK(impactMatForWall(WallMat::Desk) == ImpactMat::Wood);
    CHECK(impactMatForWall(WallMat::Tree) == ImpactMat::Wood);
    CHECK(impactMatForWall(WallMat::Sandbag) == ImpactMat::Dirt);
    CHECK(impactMatForSurface(Surface::Concrete) == ImpactMat::Concrete);
    CHECK(impactMatForSurface(Surface::Tile) == ImpactMat::Concrete);
    CHECK(impactMatForSurface(Surface::Metal) == ImpactMat::Metal);
    CHECK(impactMatForSurface(Surface::Wood) == ImpactMat::Wood);
    CHECK(impactMatForSurface(Surface::Grass) == ImpactMat::Dirt);
    CHECK(impactMatForSurface(Surface::Gravel) == ImpactMat::Dirt);
    CHECK(impactCanRicochet(ImpactMat::Concrete) && impactCanRicochet(ImpactMat::Metal));
    CHECK(!impactCanRicochet(ImpactMat::Wood) && !impactCanRicochet(ImpactMat::Dirt));
    // A level's walls go through the same table, and a floor hit goes by the floor's surface.
    GameTest t(0, 1, false);
    int seen = 0;
    for (WallMat m : {WallMat::Brick, WallMat::Concrete, WallMat::Crate, WallMat::Container, WallMat::Car}) {
        const int w = t.firstWallOf(m);
        if (w >= 0) {
            CHECK(t.impactMatAt(w, 0, 0) == impactMatForWall(m));
            seen++;
        }
    }
    CHECK(seen >= 2);
    const double px = t.player().x, py = t.player().y;
    CHECK(t.impactMatAt(-1, px, py) == impactMatForSurface(t.surfaceAt(px, py)));
}

TEST(impact_sounds_are_capped_per_window_and_by_range) {
    GameTest t(0, 1, false, true);
    const double px = t.player().x, py = t.player().y;
    CHECK(!t.impactSound(px + bal::IMPACT_SOUND_RANGE + 50, py, ImpactMat::Concrete));   // too far: not heard
    CHECK(t.impactsInWindow() == 0);
    int played = 0;
    for (int i = 0; i < bal::MAX_IMPACT_SOUNDS + 3; i++) {
        played += t.impactSound(px + 100, py, ImpactMat::Metal) ? 1 : 0;
    }
    CHECK(played == bal::MAX_IMPACT_SOUNDS);   // automatic fire does not flood the mixer
    CHECK(t.impactsInWindow() == bal::MAX_IMPACT_SOUNDS);
    t.stepEnemies(bal::IMPACT_WINDOW + 0.01);   // the window rolls over
    CHECK(t.impactsInWindow() == 0);
    CHECK(t.impactSound(px + 100, py, ImpactMat::Wood));
}

TEST(classify_surface_by_zone_paint_and_weather) {
    // Zones.
    CHECK(classifySurface(ZoneType::Street, kPaintNone, 0xffffffffu, 0xffffffffu, false, 0) == Surface::Concrete);
    CHECK(classifySurface(ZoneType::Yard, kPaintNone, 0xffffffffu, 0xffffffffu, false, 0) == Surface::Gravel);
    CHECK(classifySurface(ZoneType::Courtyard, kPaintNone, 0u, 0xffffffffu, false, 0) == Surface::Grass);        // patch hash 0 = grass
    CHECK(classifySurface(ZoneType::Courtyard, kPaintNone, 0xffffffffu, 0xffffffffu, false, 0) == Surface::Concrete);
    CHECK(classifySurface(ZoneType::Interior, kPaintNone, 0, 0xffffffffu, false, 0) == Surface::Tile);
    CHECK(classifySurface(ZoneType::Interior, kPaintNone, 0, 0xffffffffu, false, 1) == Surface::Wood);           // upper floor
    CHECK(classifySurface(ZoneType::Warehouse, kPaintNone, 0, 0xffffffffu, false, 0) == Surface::Concrete);
    CHECK(classifySurface(ZoneType::Warehouse, kPaintHazard, 0, 0xffffffffu, false, 0) == Surface::Metal);
    CHECK(classifySurface(ZoneType::Basement, kPaintNone, 0, 0xffffffffu, false, -1) == Surface::Concrete);
    // Paint overrides the zone.
    CHECK(classifySurface(ZoneType::Interior, kPaintCarpetBlue, 0, 0, false, 0) == Surface::Carpet);
    CHECK(classifySurface(ZoneType::Interior, kPaintCarpetSand, 0, 0, false, 1) == Surface::Carpet);
    CHECK(classifySurface(ZoneType::Interior, kPaintStairUp, 0, 0, false, 0) == Surface::Metal);
    CHECK(classifySurface(ZoneType::Street, kPaintStairDown, 0, 0, true, 0) == Surface::Metal);
    CHECK(classifySurface(ZoneType::Street, kPaintManhole, 0, 0, false, 0) == Surface::Metal);
    // Rain: puddles outdoors (random patches, and oil / water stains), never indoors.
    CHECK(classifySurface(ZoneType::Street, kPaintNone, 0xffffffffu, 0u, true, 0) == Surface::Puddle);
    CHECK(classifySurface(ZoneType::Street, kPaintNone, 0xffffffffu, 0xffffffffu, true, 0) == Surface::Concrete);
    CHECK(classifySurface(ZoneType::Yard, kPaintStain, 0xffffffffu, 0xffffffffu, true, 0) == Surface::Puddle);
    CHECK(classifySurface(ZoneType::Street, kPaintStain, 0xffffffffu, 0xffffffffu, false, 0) == Surface::Concrete);   // dry
    CHECK(classifySurface(ZoneType::Interior, kPaintStain, 0, 0u, true, 0) == Surface::Tile);
    // Loudness ordering: carpet and grass are quiet, metal and gravel carry.
    CHECK(surfaceLoudness(Surface::Carpet) < surfaceLoudness(Surface::Grass));
    CHECK(surfaceLoudness(Surface::Grass) < surfaceLoudness(Surface::Concrete));
    CHECK(surfaceLoudness(Surface::Concrete) < surfaceLoudness(Surface::Gravel));
    CHECK(surfaceLoudness(Surface::Gravel) < surfaceLoudness(Surface::Metal));
}

TEST(surface_lookup_from_the_map) {
    {
        GameTest t;
        t.setMap({}, {}, ZoneType::Yard);
        CHECK(t.surfaceAt(500, 500) == Surface::Gravel);
        t.paintAt(895, 895, kPaintCarpetBlue);
        CHECK(t.surfaceAt(895, 895) == Surface::Carpet);
        t.paintAt(1195, 1195, kPaintStairUp);
        CHECK(t.surfaceAt(1195, 1195) == Surface::Metal);
        CHECK(t.surfaceAt(500, 500) == Surface::Gravel);   // neighbours unaffected
    }
    {
        GameTest t;
        t.setMap({}, {}, ZoneType::Interior);
        CHECK(t.surfaceAt(500, 500) == Surface::Tile);
        t.setLevelKind(1);
        CHECK(t.surfaceAt(500, 500) == Surface::Wood);
    }
    {
        GameTest t;
        t.setMap({}, {}, ZoneType::Street);
        CHECK(t.surfaceAt(500, 500) == Surface::Concrete);
        t.paintAt(695, 695, kPaintStain);
        CHECK(t.surfaceAt(695, 695) == Surface::Concrete);
        t.setWet(true);
        CHECK(t.surfaceAt(695, 695) == Surface::Puddle);
        // Some, but not all, of an open wet street is puddle.
        int puddles = 0, total = 0;
        for (int x = 100; x < 3000; x += 37) {
            for (int y = 100; y < 3000; y += 37) {
                puddles += t.surfaceAt(x, y) == Surface::Puddle;
                total++;
            }
        }
        CHECK(puddles > total / 30 && puddles < total / 3);
    }
    {
        // Real generated levels: every surface that the generator can lay down shows up somewhere on some layout.
        bool seen[kSurfaceCount] = {};
        for (int layout = 0; layout < 6; layout++) {
            GameTest t(layout, 3);
            for (int x = 40; x < cfg::MAP_W; x += 53) {
                for (int y = 40; y < cfg::MAP_H; y += 53) {
                    seen[static_cast<int>(t.surfaceAt(x, y))] = true;
                }
            }
        }
        CHECK(seen[static_cast<int>(Surface::Concrete)]);
        CHECK(seen[static_cast<int>(Surface::Gravel)]);
        CHECK(seen[static_cast<int>(Surface::Tile)]);
        CHECK(seen[static_cast<int>(Surface::Carpet)]);
        CHECK(seen[static_cast<int>(Surface::Metal)]);
    }
}

TEST(every_weapon_has_a_gun_sound_class) {
    bool used[kGunClassCount] = {};
    for (int id = 0; id < loadout::WEAPON_COUNT; id++) {
        const loadout::WeaponDef& wd = loadout::def(id);
        GunClass open = gunClassFor(wd.report, wd.style, false);
        GunClass supp = gunClassFor(wd.report, wd.style, true);
        CHECK(open != GunClass::SuppRifle && open != GunClass::SuppPistol);
        CHECK(supp == GunClass::SuppRifle || supp == GunClass::SuppPistol);
        used[static_cast<int>(open)] = true;
    }
    for (int c = 0; c <= static_cast<int>(GunClass::Sniper); c++) {
        CHECK_MSG(used[c], "%s", gunClassName(static_cast<GunClass>(c)));
    }
    CHECK(gunClassFor(loadout::Report::Rifle, loadout::GunStyle::Lmg, false) == GunClass::Lmg);
    CHECK(gunClassFor(loadout::Report::Rifle, loadout::GunStyle::Ak, false) == GunClass::Rifle);
}

TEST(list_scroll_helper) {
    using namespace listscroll;
    auto near = [](double a, double b, double e) { return std::fabs(a - b) <= e; };
    CHECK(near(contentWidth(9, 204, 14), 1948.0, 1e-9));
    CHECK(near(maxOffset(9, 204, 14, 1080), 868.0, 1e-9));
    CHECK(maxOffset(3, 204, 14, 1080) == 0.0);
    CHECK(clampOffset(-5, 9, 204, 14, 1080) == 0.0);
    CHECK(near(clampOffset(5000, 9, 204, 14, 1080), 868.0, 1e-9));
    CHECK(near(ensureVisible(0, 8, 9, 204, 14, 1080), 868.0, 1e-9));
    CHECK(ensureVisible(868, 0, 9, 204, 14, 1080) == 0.0);
    CHECK(ensureVisible(100, 2, 9, 204, 14, 1080) == 100.0);
    CHECK(itemAt(10, 0, 9, 204, 14, 1080) == 0);
    CHECK(itemAt(210, 0, 9, 204, 14, 1080) == -1);
    CHECK(itemAt(220, 0, 9, 204, 14, 1080) == 1);
    CHECK(itemAt(10, 868, 9, 204, 14, 1080) == 4);
    CHECK(itemAt(1080, 0, 9, 204, 14, 1080) == -1);
    CHECK(thumb(0, 3, 204, 14, 1080, 1080).w == 1080.0);
    const Thumb t = thumb(868, 9, 204, 14, 1080, 1080);
    CHECK(near(t.x + t.w, 1080.0, 1e-9));
    CHECK(thumb(0, 9, 204, 14, 1080, 1080).x == 0.0);
    CHECK(near(offsetFromThumb(thumb(400, 9, 204, 14, 1080, 1080).x, 9, 204, 14, 1080, 1080), 400.0, 1e-6));
}

// ---- backpack screen rules (core/Inventory.h) ----
TEST(inventory_calibres_gate_loading) {
    CHECK(inv::calibreOf(loadout::M4) == inv::calibreOf(loadout::LMG));
    CHECK(inv::calibreOf(loadout::SMG) == inv::calibreOf(loadout::M9));
    CHECK(inv::calibreOf(loadout::M4) != inv::calibreOf(loadout::AK));
    CHECK(inv::calibreOf(loadout::SHOTGUN) != inv::calibreOf(loadout::M9));
    // Primary M4 (30-round mags), secondary M9: an M4 box cannot fill an M9 magazine.
    inv::Bag b;
    b.s[0] = inv::makeStock(loadout::M4, 30, 30, 3, 90, 1);   // one full, two empty magazines, one full box
    b.s[1] = inv::makeStock(loadout::M9, 12, 12, 2, 0, 0);
    const inv::Ref box{inv::Kind::Box, 0, 0};
    CHECK(inv::loadable(b, box, {inv::Kind::Mag, 1, 1}) == 0);
    CHECK(inv::loadMag(b, box, {inv::Kind::Mag, 1, 1}) == 0 && b.s[0].loose == 90);
    CHECK(inv::loadable(b, box, {inv::Kind::Mag, 0, 1}) == 30);
}

TEST(inventory_box_loads_magazine_up_to_capacity) {
    inv::Bag b;
    b.s[0] = inv::makeStock(loadout::M4, 30, 40, 3, 90, 1);   // mags 30, 10, 0; 90 loose rounds
    b.s[1] = inv::makeStock(loadout::M9, 12, 0, 0, 0, 0);
    CHECK(b.s[0].mags[0] == 30 && b.s[0].mags[1] == 10 && b.s[0].mags[2] == 0);
    const inv::Ref box{inv::Kind::Box, 0, 0};
    CHECK(inv::loadMag(b, box, {inv::Kind::Mag, 0, 0}) == 0);   // already full
    CHECK(inv::loadMag(b, box, {inv::Kind::Mag, 0, 1}) == 20);  // only the room that is left
    CHECK(b.s[0].mags[1] == 30 && b.s[0].loose == 70 && b.s[0].boxes == 1);
    CHECK(inv::loadMag(b, box, {inv::Kind::Mag, 0, 2}) == 30);
    CHECK(b.s[0].loose == 40 && b.s[0].reserve() == 90);
    CHECK(b.s[0].reserve() + b.s[0].loose == 40 + 90);          // rounds are conserved
    // A part-empty box: the second box of two holds what is left.
    inv::Stock st = inv::makeStock(loadout::M4, 30, 0, 0, 100, 2);
    CHECK(st.boxContent(0) == 90 && st.boxContent(1) == 10 && st.boxContent(2) == 0);
    // Emptying the loose rounds removes the box.
    inv::Bag c;
    c.s[0] = inv::makeStock(loadout::M4, 30, 0, 1, 20, 1);
    CHECK(inv::loadMag(c, {inv::Kind::Box, 0, 0}, {inv::Kind::Mag, 0, 0}) == 20);
    CHECK(c.s[0].loose == 0 && c.s[0].boxes == 0);
    // Stale or wrong references do nothing.
    CHECK(inv::loadMag(c, {inv::Kind::Box, 0, 0}, {inv::Kind::Mag, 0, 0}) == 0);
    CHECK(inv::loadMag(c, {inv::Kind::Mag, 0, 0}, {inv::Kind::Mag, 0, 0}) == 0);
}

TEST(inventory_dropping_sheds_weight) {
    inv::Bag b;
    b.s[0] = inv::makeStock(loadout::M4, 30, 60, 3, 90, 1);
    b.s[1] = inv::makeStock(loadout::M9, 12, 12, 2, 0, 0);
    b.medkits = 2;
    const double kg0 = inv::weightKg(b);
    const int magsHeld[2] = {3, 2}, rounds[2] = {150, 12}, boxes[2] = {1, 0};
    CHECK(std::fabs(kg0 - pack::weightKg(b.backpack, b.medkits, magsHeld, rounds, boxes)) < 1e-9);
    CHECK(inv::dropItem(b, {inv::Kind::Medkit, 0, 0}) && b.medkits == 1);
    CHECK(inv::weightKg(b) < kg0);
    const double saved = inv::dropSavesKg(b, {inv::Kind::Box, 0, 0});
    CHECK(std::fabs(saved - (bal::BOX_BODY_KG + 90 * bal::ROUND_KG)) < 1e-9);
    CHECK(inv::dropItem(b, {inv::Kind::Box, 0, 0}) && b.s[0].boxes == 0 && b.s[0].loose == 0);
    CHECK(inv::dropItem(b, {inv::Kind::Mag, 0, 0}) && b.s[0].mags.size() == 2 && b.s[0].reserve() == 30);
    CHECK(!inv::dropItem(b, {inv::Kind::Mag, 1, 5}) && !inv::dropItem(b, {inv::Kind::Box, 1, 0}));
    CHECK(inv::dropItem(b, {inv::Kind::Medkit, 0, 0}) && !inv::dropItem(b, {inv::Kind::Medkit, 0, 0}));
    CHECK(pack::speedFactor(inv::weightKg(b)) >= pack::speedFactor(kg0));   // lighter is never slower
}

TEST(inventory_roundtrips_through_the_game) {
    GameTest t;
    t.setMap({});
    Player& p = t.player();
    p.magsHeld[0] = 4;
    p.reserve[0] = 60;
    p.boxes[0] = 1;
    p.loose[0] = t.game.backpackBag().s[0].perBox();
    p.medkits = 2;
    inv::Bag b = t.game.backpackBag();
    CHECK(b.s[0].mags.size() == 4 && b.s[0].reserve() == 60 && b.medkits == 2);
    CHECK(std::fabs(inv::weightKg(b) - t.game.carryKg()) < 1e-9);
    const double kg0 = t.game.carryKg();
    inv::loadMag(b, {inv::Kind::Box, 0, 0}, {inv::Kind::Mag, 0, 2});
    t.game.setBackpackBag(b);
    CHECK(p.reserve[0] == 60 + b.s[0].magSize && p.loose[0] == b.s[0].perBox() - b.s[0].magSize);
    CHECK(std::fabs(t.game.carryKg() - kg0) < 1e-9);   // rounds only moved between containers
    inv::dropItem(b, {inv::Kind::Medkit, 0, 0});
    inv::dropItem(b, {inv::Kind::Mag, 0, 0});
    t.game.setBackpackBag(b);
    CHECK(p.medkits == 1 && p.magsHeld[0] == 3 && t.game.carryKg() < kg0);
}

TEST(backpack_key_has_a_default) {
    settings::Settings s;
    CHECK(s.keys[settings::ACT_INVENTORY] == 'G');
}

// ---- default controls ----
TEST(default_bindings_match_the_documented_layout) {
    using namespace settings;
    Settings s;
    const struct { Action a; int key; } expect[] = {
        {ACT_FORWARD, 'W'}, {ACT_BACK, 'S'}, {ACT_LEFT, 'A'}, {ACT_RIGHT, 'D'}, {ACT_SPRINT, 340}, {ACT_CROUCH, 'C'},
        {ACT_LEAN_LEFT, 'Q'}, {ACT_LEAN_RIGHT, 'E'}, {ACT_JUMP, 32}, {ACT_INTERACT, 'F'}, {ACT_FIRE, kMouseBase},
        {ACT_FIRE_ALT, kKeyNone}, {ACT_AIM, kMouseBase + 1}, {ACT_RELOAD, 'R'}, {ACT_MELEE, '3'}, {ACT_FIRE_MODE, 'V'},
        {ACT_PRIMARY, '1'}, {ACT_SECONDARY, '2'}, {ACT_UTIL1, '4'}, {ACT_UTIL2, kKeyNone}, {ACT_MEDKIT, '5'},
        {ACT_LASER, 'J'}, {ACT_FLASHLIGHT, 'Y'}, {ACT_NVG, 'N'}, {ACT_INVENTORY, 'G'}, {ACT_AIM_TOGGLE, 'B'}, {ACT_INSPECT, 'H'},
    };
    for (const auto& e : expect) {
        CHECK_MSG(s.keys[e.a] == e.key, "%s is %d, expected %d", actionName(e.a), s.keys[e.a], e.key);
    }
    // No two bound actions share a key; the alternate fire key is free; nothing is left for map switching or the
    // suppressor (the action list has no entry for either).
    for (int a = 0; a < ACTION_COUNT; a++) {
        for (int b = a + 1; b < ACTION_COUNT; b++) {
            CHECK_MSG(s.keys[a] == kKeyNone || s.keys[a] != s.keys[b], "%d and %d share a key", a, b);
        }
    }
    for (int a = 0; a < ACTION_COUNT; a++) {
        const std::string n = actionName(a);
        CHECK(n.find("NEW MAP") == std::string::npos && n.find("SUPPRESSOR") == std::string::npos);
    }
    // An unbound action can be bound and cleared again, and survives the settings file.
    s.rebind(ACT_FIRE_ALT, 'B');
    CHECK(s.keys[ACT_FIRE_ALT] == 'B');
    s.rebind(ACT_FIRE_ALT, kKeyNone);
    CHECK(s.keys[ACT_FIRE_ALT] == kKeyNone);
    const std::string path = "build/test_unbound.txt";
    CHECK(s.save(path));
    Settings b;
    b.keys[ACT_FIRE_ALT] = 'B';
    CHECK(b.load(path) && b.keys[ACT_FIRE_ALT] == kKeyNone);
    std::remove(path.c_str());
}

TEST(old_settings_files_keep_their_options_but_get_the_new_controls) {
    using namespace settings;
    const std::string path = "build/test_old_settings.txt";
    {
        std::ofstream out(path);   // no settings_version line: written before the controls changed
        out << "mouse_sens 1.5\ngore 0\nkey_0 90\nkey_4 88\nkey_11 1002\n";
    }
    Settings b;
    CHECK(b.load(path));
    CHECK(b.mouseSens == 1.5 && !b.gore);
    for (int a = 0; a < ACTION_COUNT; a++) {
        CHECK_MSG(b.keys[a] == defaultKey(a), "action %d kept an old key", a);
    }
    // Saving stamps the version, and a current file's keys are read back.
    b.rebind(ACT_RELOAD, 'T');
    CHECK(b.save(path));
    Settings c;
    CHECK(c.load(path) && c.keys[ACT_RELOAD] == 'T' && c.mouseSens == 1.5);
    std::remove(path.c_str());
}

TEST(pressing_the_gun_key_again_holsters_it) {
    GameTest t;
    t.setMap({});
    CHECK(!t.holstered() && t.player().weapon == 0);
    t.selectKey(0);                                  // the gun in hand: put it away
    CHECK(t.holstered());
    t.selectKey(0);                                  // again: take it out
    CHECK(!t.holstered() && t.player().weapon == 0);
    t.selectKey(1);                                  // the other gun
    CHECK(!t.holstered() && t.player().weapon == 1);
    t.selectKey(1);
    CHECK(t.holstered());
    t.selectKey(0);                                  // from empty hands any gun key draws that gun
    CHECK(!t.holstered() && t.player().weapon == 0);
    // With a utility in hand the gun key brings the gun back instead of holstering.
    t.utilKey(0);
    CHECK(t.equipped());
    t.selectKey(0);
    CHECK(!t.equipped() && !t.holstered() && t.player().weapon == 0);
    // Holstered guns do not fire.
    t.selectKey(0);
    const int mag = t.player().mag[0];
    t.shoot();
    CHECK(t.holstered() && t.player().mag[0] == mag);
}

TEST(medkit_key_takes_it_out_and_a_click_uses_it) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1000, 0);
    t.medkitKey();
    CHECK(!t.medEquipped());                         // full health: nothing to treat
    t.setHealth(30);
    t.medkitKey();
    CHECK(t.medEquipped() && t.healT() == 0);
    const int mag = t.player().mag[0];
    t.shoot();
    CHECK(t.player().mag[0] == mag);                 // the gun is down
    t.medkitKey();                                   // the key again puts it away
    CHECK(!t.medEquipped());
    t.medkitKey();
    t.click();                                       // click: treatment starts
    CHECK(!t.medEquipped() && t.healT() > 1.9);
    t.run(2.6);
    CHECK(t.player().health == 100 && t.medkits() == 1);
}

TEST(flashlight_and_laser_have_separate_switches) {
    GameTest t;
    t.setMap({});
    t.fitLaserKind(1);                               // a red laser
    t.toggleFlash();
    CHECK(t.laserOn());                              // no flashlight fitted: the flashlight key does nothing to the laser
    t.toggleLaser();
    CHECK(!t.laserOn());
    GameTest u;
    u.setMap({});
    u.fitLaserKind(4);                               // a flashlight
    u.toggleLaser();
    CHECK(u.flashlightOn());                         // the laser key leaves the flashlight alone
    u.toggleFlash();
    CHECK(!u.flashlightOn());
}

// The held-gun cache keeps its pixels across frames whose light differs by float noise, not by a visible step (#545).
TEST(held_gun_light_compare_ignores_float_noise_but_not_visible_change) {
    m3::Light a;
    a.ambient = 0.4123456;
    a.key[1] = 0.77;
    m3::Light b = a;
    b.ambient += 1e-7;
    b.key[1] -= 3e-6;
    b.dir.x += 1e-6;
    CHECK(m3::lightsMatch(a, b));
    b = a;
    b.ambient += 0.01;
    CHECK(!m3::lightsMatch(a, b));
    b = a;
    b.flash = 0.2;
    CHECK(!m3::lightsMatch(a, b));
    b = a;
    b.ambCol[2] = 0.5;
    CHECK(!m3::lightsMatch(a, b));
}

// Grid cells are indexed in size_t: a row past INT_MAX / gridW still lands on the right cell (#523).
TEST(grid_cell_index_does_not_overflow_int) {
    CHECK(raymath::gridIndex(3, 2, 10) == 23);
    const size_t big = raymath::gridIndex(7, 50000, 50000);
    CHECK(big == size_t{50000} * 50000 + 7);
    CHECK(big > static_cast<size_t>(std::numeric_limits<int>::max()));
}

TEST(f_opens_a_door_when_aimed_at_one) {
    std::vector<IRect> wall{{2000, 1200, 30, 545}, {2000, 1855, 30, 1000}};
    Door door(2000, 1745, 30, 110, 0, 120);
    // Door in front: the held key opens it.
    GameTest t;
    t.setMap(wall, {door});
    t.placePlayer(1880, 1800, 0);
    t.addEnemy(1500, 1800, 3.14159, bal::Personality::Cautious);   // behind the player's back
    t.game.interactKey();
    InputState hold;
    hold.interact = true;
    t.run(0.3, hold);
    CHECK(t.doors()[0].opening);
}

TEST(suppressor_is_a_muzzle_part_bought_in_the_gunsmith) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    t.profile().money = 5000;
    const int before = t.profile().money;
    CHECK(t.profile().buyOrFit(M4, attach::SUPPRESSOR));
    CHECK(t.profile().money == before - attach::def(attach::SUPPRESSOR).price);
    CHECK(t.profile().fit[M4][attach::MUZZLE] == attach::SUPPRESSOR);
    // Fitting a brake instead takes the can off: one muzzle device at a time.
    CHECK(t.profile().buyOrFit(M4, attach::MUZZLE_BRAKE));
    CHECK(!attach::suppressorFitted(M4, t.profile().fit[M4]));
    CHECK(t.profile().buyOrFit(M4, attach::SUPPRESSOR));
    Loadout k;
    k.secondary = REVOLVER;
    t.applyKit(k);
    CHECK(t.player().suppressors[0] && !t.player().suppressors[1]);
    CHECK(t.suppressed());
    CHECK(t.slotSuppressedDb(0) > 0);
    // It is saved with the profile like any other part.
    const std::string path = "build/test_supp_profile.txt";
    CHECK(t.profile().save(path));
    Profile p;
    CHECK(p.load(path));
    CHECK(attach::suppressorFitted(M4, p.fit[M4]) && !attach::suppressorFitted(M9, p.fit[M9]));
    std::remove(path.c_str());
    // A profile from before the change (a per-gun switch) comes back as an owned can on that gun.
    {
        const std::string old = "build/test_supp_old_profile.txt";
        std::ofstream out(old, std::ios::trunc);
        out << "money 100\nsupp_" << static_cast<int>(M4) << " 1\nsupp_" << static_cast<int>(REVOLVER) << " 1\n";
        out.close();
        Profile q;
        CHECK(q.load(old));
        CHECK(q.ownsAttachment(attach::SUPPRESSOR));
        CHECK(attach::suppressorFitted(M4, q.fit[M4]));
        CHECK(!attach::suppressorFitted(REVOLVER, q.fit[REVOLVER]));   // cannot take one: ignored
        std::remove(old.c_str());
    }
}

namespace {
struct MeshBox { float x0, x1, y0, y1, z0, z1; };
MeshBox meshBounds(const w3d::MeshData& m) {
    MeshBox b{1e9f, -1e9f, 1e9f, -1e9f, 1e9f, -1e9f};
    for (const w3d::Vert& v : m.v) {
        b.x0 = std::min(b.x0, v.x); b.x1 = std::max(b.x1, v.x);
        b.y0 = std::min(b.y0, v.y); b.y1 = std::max(b.y1, v.y);
        b.z0 = std::min(b.z0, v.z); b.z1 = std::max(b.z1, v.z);
    }
    return b;
}
bool sameBounds(const MeshBox& a, const MeshBox& b) {
    auto near = [](float p, float q) { return std::fabs(p - q) <= 0.01f; };
    return near(a.x0, b.x0) && near(a.x1, b.x1) && near(a.y0, b.y0) && near(a.y1, b.y1) && near(a.z0, b.z0) && near(a.z1, b.z1);
}
uint32_t matBits(const w3d::MeshData& m) {
    uint32_t bits = 0;
    for (const w3d::Vert& v : m.v) bits |= 1u << static_cast<int>(v.mat);
    return bits;
}
constexpr uint32_t bit(w3d::Mat m) { return 1u << m; }
} // namespace

// The exact counts and bounds in these world-mesh tests pin the R09 builders as a renderer-seam guard. Change them only
// together with a mesh manifest or tools/mesh_reference_compare.sh diff that the same block explains.
// Each material helper, beyond scanned-model range: exact triangle count, bounds (the 160 x 60 footprint at
// 2000,2000 plus each helper's own overhang; the tree on its 20 x 20 trunk), world materials and glow. Foliage leaf
// cards carry glow 1; nothing else glows but a car's lights. No vertex uses a scanned texture layer.
TEST(world_mesh_material_helpers_cover_the_wall_footprint) {
    using namespace w3d;
    GameTest t(0, 1);
    t.setMap({{2000, 2000, 160, 60}});
    t.player().x = t.player().y = 0; // Exercise the procedural geometry beyond scanned-model range.
    struct Example { WallMat material; size_t triangles; MeshBox box; uint32_t mats; };
    const Example examples[] = {
        {WallMat::Concrete, 32, {2000, 2160, 1998, 2062, 0, 170}, bit(kConcrete)},
        {WallMat::Brick, 32, {2000, 2160, 1998, 2062, 0, 170}, bit(kBrick) | bit(kConcrete)},
        {WallMat::Plaster, 200, {2000, 2160, 1998, 2062, 0, 170}, bit(kPlastic) | bit(kConcrete) | bit(kPlaster)},
        {WallMat::Rack, 196, {2000, 2160, 2000, 2060, 0, 170}, bit(kPlastic) | bit(kPlanks)},
        {WallMat::Container, 168, {1999, 2162.2f, 1999, 2061, 0, 170.5f}, bit(kPlastic) | bit(kDiamond) | bit(kCorrugated)},
        {WallMat::Crate, 92, {1999, 2161, 1999, 2061, 0, 170.5f}, bit(kPlanks)},
        {WallMat::Car, 2076, {1995, 2162.6f, 1994, 2066, 0, 180}, bit(kPlastic) | bit(kDiamond) | bit(kGlass) | bit(kRubber)},
        {WallMat::Sandbag, 9226, {2000.27f, 2159.85f, 2000.9f, 2059.1f, -1.13f, 171.13f}, bit(kFabric)},
        {WallMat::Desk, 170, {1999.5f, 2160.5f, 1999.5f, 2060.5f, 0, 174}, bit(kPlastic) | bit(kPlanks)},
        {WallMat::Planter, 418, {1985.21f, 2174.79f, 1999, 2061, 0, 249.9f}, bit(kConcrete) | bit(kGravel) | bit(kLeaves)},
        {WallMat::Barrier, 46, {2000, 2160, 2000, 2060, 0, 170}, bit(kPlastic) | bit(kConcrete)},
        {WallMat::Lamp, 54, {2070, 2090, 2020, 2040, 0, 174}, bit(kPlastic)},
        {WallMat::Barrel, 488, {2050.3f, 2109.7f, 2000.3f, 2059.7f, 0, 171.6f}, bit(kPlastic)},
        {WallMat::Dumpster, 232, {1998, 2162, 1998, 2062, 0.16f, 170}, bit(kPlastic) | bit(kDiamond) | bit(kCorrugated) | bit(kRubber)},
        {WallMat::Hedge, 774, {1993.01f, 2166.99f, 1986.8f, 2073.2f, 0, 177.04f}, bit(kLeaves) | bit(kFoliage)},
        {WallMat::Cardboard, 34, {1999.7f, 2160.3f, 1999.7f, 2060.3f, 0, 170.4f}, bit(kPlastic)},
        {WallMat::Cooler, 240, {2000, 2160, 1999.5f, 2060, 0, 163.2f}, bit(kPlastic) | bit(kGlass)},
        {WallMat::Water, 10, {2000, 2160, 2000, 2060, 0, 170}, bit(kWater)},
        {WallMat::Rock, 60, {2001.45f, 2158.97f, 2000.52f, 2059.43f, 0, 179.9f}, bit(kRockSoil)},
        {WallMat::Tree, 350, {2036.24f, 2124.38f, 1991.25f, 2071.98f, 0, 180.68f}, bit(kLeaves) | bit(kFoliage) | bit(kBark)},
    };
    for (const auto& ex : examples) {
        if (ex.material == WallMat::Tree) t.setMap({{2070, 2020, 20, 20}}); // Trunk footprint.
        t.setWallMat(4, ex.material);
        const auto mesh = t.wallMesh(4);
        const int kind = static_cast<int>(ex.material);
        CHECK_MSG(mesh.idx.size() == 3 * ex.triangles, "material %d indices %zu", kind, mesh.idx.size());
        CHECK(std::all_of(mesh.idx.begin(), mesh.idx.end(), [&](uint32_t i) { return i < mesh.v.size(); }));
        const MeshBox b = meshBounds(mesh);
        CHECK_MSG(sameBounds(b, ex.box), "material %d bounds x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]", kind, b.x0, b.x1,
                  b.y0, b.y1, b.z0, b.z1);
        CHECK_MSG(matBits(mesh) == ex.mats, "material %d world materials %x", kind, matBits(mesh));
        // Leaf cards (MeshData::card) come as four corners, the card's u in glow and its v in alpha.
        bool cards = true, glow = true;
        size_t cardCount = 0;
        for (size_t k = 0; k < mesh.v.size();) {
            if (mesh.v[k].mat != kFoliage) {
                const float g = mesh.v[k].glow;
                glow = glow && (g == 0 || (ex.material == WallMat::Car && (g == 0.4f || g == 0.6f)));
                ++k;
                continue;
            }
            static constexpr float kU[4] = {0, 1, 1, 0};
            static constexpr uint8_t kV[4] = {0, 0, 255, 255};
            for (int c = 0; c < 4; ++c) {
                cards = cards && k + c < mesh.v.size() && mesh.v[k + c].mat == kFoliage && mesh.v[k + c].glow == kU[c] &&
                        mesh.v[k + c].a == kV[c];
            }
            ++cardCount;
            k += 4;
        }
        CHECK_MSG(glow, "material %d glow", kind);
        CHECK_MSG(cards, "material %d leaf-card corners", kind);
        CHECK_MSG((cardCount > 0) == ((ex.mats & bit(kFoliage)) != 0), "material %d has %zu leaf cards", kind, cardCount);
        CHECK_MSG(std::all_of(mesh.v.begin(), mesh.v.end(), [](const Vert& v) { return v.modelTex == -1; }),
                  "material %d uses a scanned texture beyond scanned range", kind);
    }
}

// Up close (the player at 2300,2300) the helpers with a scanned model use it: exact triangle count, bounds that
// stay inside the collision box (a planter's plants and a tree's crown reach out of it), scanned vertices on the
// plastic world material, and cutout layers (-(layer + 2)) only where the model has alpha-cut leaves. The site cabin
// and the truck are scanned at any distance. The 120-long barrier and rock lie just past 350 units, so they take
// the reduced level of detail.
TEST(world_mesh_material_helpers_use_scanned_models_up_close) {
    using namespace w3d;
    GameTest t(0, 1);
    struct Example { WallMat material; IRect r; float height; uint8_t tint; size_t triangles; MeshBox box; bool cut; };
    const IRect wide{2000, 2000, 160, 60}, small{2000, 2000, 120, 60}, trunk{2070, 2020, 20, 20};
    const Example examples[] = {
        {WallMat::Rack, wide, 1, 0, 4348, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Crate, wide, 1, 0, 2872, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Desk, wide, 1, 0, 952, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Planter, wide, 1, 0, 3234, {1993.74f, 2160, 2000, 2060, 0, 204}, false},
        {WallMat::Lamp, wide, 1, 0, 2188, {2000, 2160, 2000, 2060, 0, 170}, true},
        {WallMat::Barrel, wide, 1, 0, 2682, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Cardboard, wide, 1, 0, 1424, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Tree, trunk, 1, 0, 15666, {1969.5f, 2190.5f, 1945, 2115, 0, 170}, true},
        {WallMat::Barrier, small, 0.4f, 0, 474, {2000, 2120, 2000, 2060, 0, 68}, false},
        {WallMat::Rock, small, 0.4f, 0, 790, {2000, 2120, 2000, 2060, 0, 68}, false},
        {WallMat::Container, wide, 1, kTintSiteCabin, 2272, {2000, 2160, 2000, 2060, 0, 170}, false},
        {WallMat::Car, wide, 1, kTintTruck, 53722, {2000, 2160, 2000, 2060, 0, 170}, false},
    };
    for (const auto& ex : examples) {
        t.setMap({ex.r}, {}, ZoneType::Street, {ex.height});
        t.player().x = t.player().y = 2300;
        t.setWallMat(4, ex.material);
        t.setTint(4, ex.tint);
        const auto mesh = t.wallMesh(4);
        const int kind = static_cast<int>(ex.material);
        CHECK_MSG(mesh.idx.size() == 3 * ex.triangles, "material %d indices %zu", kind, mesh.idx.size());
        CHECK(std::all_of(mesh.idx.begin(), mesh.idx.end(), [&](uint32_t i) { return i < mesh.v.size(); }));
        const MeshBox b = meshBounds(mesh);
        CHECK_MSG(sameBounds(b, ex.box), "material %d bounds x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]", kind, b.x0, b.x1,
                  b.y0, b.y1, b.z0, b.z1);
        size_t scanned = 0, cut = 0;
        const auto layers = worldmodel::texturePaths().size();
        bool plastic = true, inRange = true;
        for (const Vert& v : mesh.v) {
            const bool isCut = v.modelTex <= -2;
            if (v.modelTex >= 0 || isCut) {
                ++scanned;
                cut += isCut;
                plastic = plastic && v.mat == kPlastic && v.glow == 0;
                const float layer = isCut ? -v.modelTex - 2 : v.modelTex;
                inRange = inRange && layer == std::floor(layer) && layer < static_cast<float>(layers);
            }
        }
        CHECK_MSG(scanned > 0, "material %d has no scanned vertices", kind);
        CHECK_MSG(plastic && inRange, "material %d scanned vertex attributes", kind);
        CHECK_MSG((cut > 0) == ex.cut, "material %d cutout vertices %zu", kind, cut);
    }
}

TEST(long_racks_repeat_scanned_bays_and_cargo_in_both_directions) {
    GameTest t(0, 1);
    for (IRect r : {IRect{2000, 2000, 465, 45}, IRect{2000, 2000, 45, 465}}) {
        t.setMap({r}, {}, ZoneType::Warehouse);
        t.player().x = t.player().y = 2100;
        t.setWallMat(4, WallMat::Rack);
        std::vector<w3d::ModelPlacement> models;
        {
            worldmodel::Recorder record(&models);
            t.wallMesh(4);
        }
        CHECK(models.size() == 9);
        int shelves = 0;
        for (const auto& model : models) {
            CHECK(model.x0 >= r.x && model.x1 <= r.x + r.width);
            CHECK(model.y0 >= r.y && model.y1 <= r.y + r.height);
            if (model.file.find("steel_frame_shelves") != std::string::npos) ++shelves;
            else CHECK(model.z0 > 0);
        }
        CHECK(shelves == 3);
        t.setMap({r}, {}, ZoneType::Yard, {0.55f}); // The refinery represents outdoor pipes as low racks.
        t.setWallMat(4, WallMat::Rack);
        models.clear();
        worldmodel::Recorder record(&models);
        t.wallMesh(4);
        CHECK(models.empty());
    }
}

TEST(world_mesh_perimeter_panels_follow_the_wall) {
    GameTest t(0, 1);
    t.setMap({{2000, 2000, 370, 30}}, {}, ZoneType::Street, {0.72f});
    const auto bare = t.wallMesh(4);
    t.setCompoundFootprint({2000, 2000, 370, 400});
    const auto fenced = t.wallMesh(4);
    CHECK(fenced.idx.size() > bare.idx.size());
    if (fenced.v.size() <= bare.v.size()) { CHECK(false); return; }
    const size_t added = fenced.v.size() - bare.v.size();
    CHECK(added > 0 && added < fenced.v.size());
    CHECK(std::all_of(fenced.v.begin(), fenced.v.begin() + added, [](const w3d::Vert& v) {
        return v.x >= 1999 && v.x <= 2371 && v.y >= 1997 && v.y <= 2033 && v.z > 90 && v.z < 261;
    }));
}

TEST(world_mesh_openings_and_ceiling_light_bounds) {
    GameTest t(0, 1);
    t.setMap({}, {{800, 900, 100, 20, 100, 0}}, ZoneType::Interior);
    t.archList().clear();
    const auto frame = t.openingMesh();
    CHECK(frame.idx.size() == 36 * 2 + 30 * 3);   // the wall over the door and the head; jambs and threshold
    CHECK(std::all_of(frame.v.begin(), frame.v.end(), [](const w3d::Vert& v) {
        return v.x >= 797 && v.x <= 903 && v.y >= 899 && v.y <= 921 && v.z >= 0 && v.z <= cfg::WALL_WORLD_HEIGHT;
    }));
    const auto panel = t.ceilingLightFixture({});
    CHECK(panel.v.size() == 4 && panel.idx.size() == 6);
    CHECK(std::all_of(panel.v.begin(), panel.v.end(), [](const w3d::Vert& v) {
        return (v.x == 70 || v.x == 130) && (v.y == 189 || v.y == 211) && v.glow == 1;
    }));
    CHECK(t.ceilingLightFixture({{80, 190, 40, 20}}).idx.empty());
}

// A facade along x at y 900-920, street on the low side: a doorway (800-900) and a doorless arch (1100-1200)
// between three walls. One storey: the wall over the door, its casing (two jambs, a head), threshold and street
// lintel, the wall over the arch from 0.78 storey to the roof, and a gutter (two bars) carried across each gap on
// the street face, under the coping. Two storeys: the neighbouring wall's storey is carried over the doorway, the
// arch wall and both gutters go up to the second roof.
TEST(world_mesh_openings_carry_the_storey_and_gutter) {
    using namespace w3d;
    GameTest t(0, 1);
    t.setMap({{600, 900, 200, 20}, {900, 900, 200, 20}, {1200, 900, 200, 20}}, {{800, 900, 100, 20, 100, 0}},
             ZoneType::Interior);
    t.addZone({0, 0, cfg::MAP_W, 900}, ZoneType::Street);
    t.archList() = {{1100, 900, 100, 20}};
    const float H = static_cast<float>(cfg::WALL_WORLD_HEIGHT);
    for (const bool storey : {false, true}) {
        for (size_t w = 4; w < 7; ++w) t.setTint(w, storey ? kTintStorey : 0);
        const auto mesh = t.openingMesh();
        const float top = storey ? 2 * H : H;
        // over the door, head, lintel, storey over the door, arch wall, gutters; then the jambs and threshold, which
        // stand on the floor (no bottom face)
        const size_t boxes = 1 + 1 + 1 + (storey ? 1 : 0) + 1 + 2 * 2, floorBoxes = 3;
        CHECK_MSG(mesh.idx.size() == 36 * boxes + 30 * floorBoxes, "storey %d indices %zu", storey, mesh.idx.size());
        CHECK(std::all_of(mesh.idx.begin(), mesh.idx.end(), [&](uint32_t i) { return i < mesh.v.size(); }));
        const MeshBox b = meshBounds(mesh);
        CHECK_MSG(sameBounds(b, {792, 1200, 894, 921, 0, top}),
                  "storey %d bounds x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]", storey, b.x0, b.x1, b.y0, b.y1, b.z0, b.z1);
        size_t gutterDoor = 0, gutterArch = 0, overDoor = 0, archWall = 0;
        for (const Vert& v : mesh.v) {
            const bool gutter = v.mat == kPlastic && v.y <= 900 && v.z >= top - 10 && v.z <= top - 5;
            gutterDoor += gutter && v.x >= 800 && v.x <= 900;
            gutterArch += gutter && v.x >= 1100 && v.x <= 1200;
            overDoor += storey && v.x >= 800 && v.x <= 900 && v.y >= 900 && v.z > H - 0.01f && v.mat != kPlaster && v.mat != kPlastic;
            archWall += v.mat != kPlastic && v.x >= 1100 && v.x <= 1200 && v.y >= 900 && v.z >= H * 0.78f - 0.01f && v.z <= top + 0.01f;
        }
        CHECK_MSG(gutterDoor == 2 * 24 && gutterArch == 2 * 24, "storey %d gutter vertices %zu %zu", storey, gutterDoor,
                  gutterArch);
        CHECK_MSG(!storey || overDoor == 24 + 12, "storey over the door %zu", overDoor);   // (+ the top of the wall under it)
        CHECK_MSG(archWall == 24, "storey %d arch wall vertices %zu", storey, archWall);
    }
    // Without a street face there is no gutter to carry.
    t.setMap({{600, 900, 200, 20}, {900, 900, 200, 20}, {1200, 900, 200, 20}}, {{800, 900, 100, 20, 100, 0}},
             ZoneType::Interior);
    t.archList() = {{1100, 900, 100, 20}};
    CHECK(t.openingMesh().idx.size() == 36 * 3 + 30 * 3);   // (no lintel either)
}

// ---- #185: a doorway's wall over it matches the wall it is in; a casing frames it on both faces; the leaf has
// raised panels and a lever handle
TEST(doorways_are_framed_in_their_own_wall) {
    using namespace w3d;
    GameTest t(0, 1);
    const float H = static_cast<float>(cfg::WALL_WORLD_HEIGHT), doorH = H * static_cast<float>(cfg::DOOR_HEIGHT_FRAC);
    for (const WallMat wm : {WallMat::Brick, WallMat::Plaster}) {
        t.setMap({{600, 900, 200, 20}, {900, 900, 200, 20}}, {{800, 900, 100, 20, 100, 0}}, ZoneType::Interior);
        t.addZone({0, 0, cfg::MAP_W, 900}, ZoneType::Street);
        t.setMaterial(wm);
        Mat wallMat;
        uint32_t wallRgb;
        t.wallLookOf(4, wallMat, wallRgb);
        const MeshData mesh = t.openingMesh();
        size_t over = 0, wrongOver = 0, jambLow = 0, jambHigh = 0, lintel = 0;
        const Mat trim = wm == WallMat::Brick ? kPlastic : kPlanks;
        for (const Vert& v : mesh.v) {
            const uint32_t rgb = uint32_t(v.r) << 16 | uint32_t(v.g) << 8 | v.b;
            // The faces of the wall over the door, above the head (not the street gutter carried across it).
            if (v.mat != kPlastic && std::fabs(v.ny) > 0.9f && v.x >= 800 && v.x <= 900 && v.z > doorH + 4 && (v.y == 900 || v.y == 920)) {
                ++over;
                wrongOver += v.mat != wallMat || rgb != wallRgb;
            }
            // The jambs: trim standing a unit proud of each face, beside the opening.
            if (v.mat == trim && v.x >= 797 && v.x <= 800.5f && v.z < 1) {
                jambLow += v.y == 899;
                jambHigh += v.y == 921;
            }
            lintel += v.mat == kConcrete && v.y < 899 && v.z > doorH;
        }
        CHECK_MSG(over > 0 && wrongOver == 0, "wall %d: %zu over-door verts, %zu not the wall's look", int(wm), over, wrongOver);
        CHECK_MSG(jambLow > 0 && jambHigh > 0, "wall %d: casing on both faces %zu %zu", int(wm), jambLow, jambHigh);
        // A stone lintel on the street face of brick; plaster has none.
        CHECK_MSG((lintel > 0) == (wm == WallMat::Brick), "wall %d: lintel verts %zu", int(wm), lintel);
    }
    // The leaf: raised panels proud of both faces, darker than the leaf, and a lever handle on both faces.
    MeshData leaf;
    worldsprites::doors(leaf, {Door(800, 900, 100, 20, 100, 0)}, 0);
    size_t panels = 0, lever = 0;
    for (const Vert& v : leaf.v) {
        panels += v.mat == kPlanks && (v.y < 900.75f - 0.5f || v.y > 919.25f + 0.5f) && v.z > 5;
        lever += v.mat == kPlastic && (v.y <= 897.76f || v.y >= 922.24f);
    }
    CHECK_MSG(panels >= 16 && lever >= 8, "leaf panels %zu, lever %zu", panels, lever);
}

TEST(gpu_world_mesh_is_a_valid_triangle_list) {
    GameTest t(0, 3);
    const w3d::MeshData m = t.worldMesh();
    CHECK(m.v.size() > 1000);
    CHECK(!m.idx.empty() && m.idx.size() % 3 == 0);
    bool inRange = true;
    for (uint32_t i : m.idx) {
        inRange = inRange && i < m.v.size();
    }
    CHECK(inRange);
}

TEST(fractured_rock_mesh_has_unit_normals_and_walkable_flat_top) {
    w3d::MeshData a, b;
    a.rock(0, 0, 0, 40, 25, 18, 0x9a9488, w3d::kConcrete, 12345, true);
    b.rock(0, 0, 0, 40, 25, 18, 0x9a9488, w3d::kConcrete, 12345, true);
    CHECK(!a.idx.empty() && a.idx.size() % 3 == 0);
    CHECK(a.idx == b.idx && a.v.size() == b.v.size());
    bool unit = true, flat = true, repeat = true;
    for (size_t i = 0; i < a.v.size(); ++i) {
        const auto& v = a.v[i];
        unit &= std::fabs(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz - 1.0f) < 1e-3f;
        flat &= v.z >= -1e-4f && v.z <= 18.0001f;
        repeat &= v.x == b.v[i].x && v.y == b.v[i].y && v.z == b.v[i].z;
    }
    CHECK(unit && flat && repeat);
}

TEST(scanned_world_models_load_with_uvs_and_lod) {
    w3d::MeshData full, far, tree, trunk;
    CHECK(worldmodel::append(full, "assets/models/world/wooden_crate_01.mdl", 10, 20, 0, 50, 60, 35));
    CHECK(worldmodel::append(far, "assets/models/world/wooden_crate_01.mdl", 10, 20, 0, 50, 60, 35, true));
    CHECK(worldmodel::append(tree, "assets/models/world/jacaranda_tree.mdl", 0, 0, 0, 120, 120, 150));
    CHECK(worldmodel::append(trunk, "assets/models/world/searsia_lucida.mdl", 0, 0, 0, 120, 120, 150, false, true));
    CHECK(!worldmodel::append(far, "assets/models/world/no_such_model.mdl", 0, 0, 0, 1, 1, 1));
    CHECK(full.idx.size() > far.idx.size());
    CHECK(!tree.v.empty() && !worldmodel::texturePaths().empty());
    bool textured = false, cutout = false, valid = true;
    for (const auto& v : tree.v) {
        textured |= v.modelTex >= 0;
        cutout |= v.modelTex < -1.5f;
        valid &= std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)
              && std::isfinite(v.u) && std::isfinite(v.v);
    }
    CHECK(textured && cutout && valid);
    bool trunkSolid = !trunk.v.empty();
    for (const auto& v : trunk.v) trunkSolid &= v.modelTex >= 0;
    CHECK(trunkSolid);
}

TEST(mesh_ellipsoid_and_frustum_are_closed_valid_solids) {
    w3d::MeshData m;
    m.ellipsoid(0, 0, 10, 5, 4, 3, 8, 5, 0xffffff, w3d::kPlastic);
    m.frustum(20, 0, 1, 9, 4, 2, 12, 0xffffff, w3d::kPlastic);
    CHECK(!m.idx.empty() && m.idx.size() % 3 == 0);
    bool inRange = true, unit = true;
    for (uint32_t i : m.idx) {
        inRange = inRange && i < m.v.size();
    }
    for (const w3d::Vert& v : m.v) {
        const float l = std::sqrt(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);
        unit = unit && std::fabs(l - 1.0f) < 1e-3f;
    }
    CHECK(inRange);
    CHECK(unit);
}

TEST(gpu_world_mesh_stays_within_triangle_budget) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 3);
        const w3d::MeshData m = t.worldMesh();
        std::printf("    layout %d: %zu world triangles\n", layout, m.idx.size() / 3);
        CHECK(m.idx.size() / 3 < 400000);   // detail on props must not blow up the frame
    }
}

TEST(building_walls_carry_gutters_pipes_and_lintels_on_their_outside_face_only) {
    // Count mesh points standing clear of a wall's two faces (more than 4.5 units out) along its length.
    auto standOut = [](const w3d::MeshData& m, float faceLo, float faceHi, float a0, float a1) {
        int lo = 0, hi = 0;
        for (const w3d::Vert& v : m.v) {
            if (v.x < a0 || v.x > a1 || v.z < 1) {
                continue;
            }
            lo += v.y < faceLo - 4.5f && v.y > faceLo - 20 ? 1 : 0;   // (sills stand 4 out on both sides)
            hi += v.y > faceHi + 4.5f && v.y < faceHi + 20 ? 1 : 0;
        }
        return std::make_pair(lo, hi);
    };
    // A room below y = 1000 (the wall 985..1000 is its north wall): the street is on the low side.
    GameTest t;
    t.setMap({{1000, 985, 600, 15}}, {}, ZoneType::Street);
    t.setWallMat(4, WallMat::Brick);
    const auto bare = standOut(t.worldMesh(), 985, 1000, 1000, 1600);
    CHECK(bare.first == 0 && bare.second == 0);   // out in the open on both sides: a free-standing wall, no detail
    t.addZone({1000, 1000, 600, 500}, ZoneType::Interior);
    const auto room = standOut(t.worldMesh(), 985, 1000, 1000, 1600);
    CHECK_MSG(room.first >= 8 * 4, "outside face: %d points", room.first);   // gutter, pipe, its brackets and shoe
    CHECK_MSG(room.second == 0, "inside face: %d points", room.second);
    // The same wall with windows: a lintel over each, still nothing on the room side.
    t.tagWindows(4);
    const w3d::MeshData wm = t.worldMesh();
    int lintelOut = 0, lintelIn = 0;   // faces 2.5 units proud of the wall
    for (const w3d::Vert& v : wm.v) {
        if (v.x >= 1000 && v.x <= 1600) {
            lintelOut += std::fabs(v.y - (985 - 2.5f)) < 0.01f ? 1 : 0;
            lintelIn += std::fabs(v.y - (1000 + 2.5f)) < 0.01f ? 1 : 0;
        }
    }
    CHECK(t.windowRow(4).count > 0);
    CHECK_MSG(lintelOut >= 8 * t.windowRow(4).count, "%d lintel points outside", lintelOut);
    CHECK(lintelIn == 0);
    CHECK(standOut(wm, 985, 1000, 1000, 1600).second == 0);
}

TEST(gpu_world_mesh_opens_broken_window_panes) {
    GameTest t;
    t.setMap({{400, 400, 600, 30}});
    t.tagWindows(4);
    const size_t whole = t.worldMesh().v.size();
    const uint64_t sig = t.worldSignature();
    t.breakPane(4 * 64 + windows::paneAt(t.windowRow(4), windows::paneCentre(t.windowRow(4), 0)));
    CHECK(t.worldSignature() != sig);   // the static mesh is rebuilt
    CHECK(t.worldMesh().v.size() < whole);   // that pane's glass is gone
}

TEST(gpu_world_mesh_keeps_ceilings_inside_rooms) {
    for (int layout = 0; layout < 4; layout++) {
        GameTest t(layout, 7);
        CHECK(t.ceilingsInsideRooms());
    }
}

// Every wall length gets only whole windows, centred, clear of both ends by the margin.
TEST(windows_are_whole_and_centred_on_every_wall) {
    for (double len = 0; len < 3000; len += 7) {
        const windows::Row row = windows::rowFor(250, 250 + len);
        CHECK(row.count >= 0 && row.count <= windows::kMaxPerWall);
        if (row.count == 0) {
            CHECK_MSG(len - 2 * windows::kMargin < windows::kWidth, "len %.0f", len);
            continue;
        }
        const double first = row.windowStart(0), last = row.windowStart(row.count - 1) + windows::kWidth;
        CHECK_MSG(first >= 250 + windows::kMargin - 1e-6 && last <= 250 + len - windows::kMargin + 1e-6, "len %.0f", len);
        CHECK_MSG(std::fabs((first - 250) - (250 + len - last)) < 1e-6, "centred, len %.0f", len);
        // One more window would not have fitted.
        CHECK_MSG(last - first + windows::kPitch > len - 2 * windows::kMargin, "len %.0f", len);
    }
}

TEST(short_window_wall_gets_no_half_window) {
    GameTest t;
    t.setMap({{400, 400, 150, 30}});   // too short for a whole window plus its margins
    t.tagWindows(4);
    CHECK(t.windowRow(4).count == 0);
    for (int x = 400; x < 550; x += 3) {
        CHECK(t.paneKey(4, x, 415) == -1);
    }
}

// The side walls of a building shell sit just inside the ends of the front wall (MapGenerator::building); with
// little slack they must not take the end windows out.
TEST(corner_walls_keep_the_end_windows) {
    GameTest t;
    t.setMap({{400, 400, 717, 30}, {400, 430, 30, 400}, {1087, 430, 30, 400}});
    for (size_t i = 4; i < 7; i++) {
        t.setWallMat(i, WallMat::Brick);
    }
    t.tagWindows(4);
    const windows::Row row = t.windowRow(4);
    CHECK(row.count == 3);
    CHECK(row.has(0) && row.has(1) && row.has(2));
}

TEST(partition_meeting_a_window_wall_takes_out_that_window) {
    GameTest t;
    t.setMap({{400, 400, 1000, 30}});
    t.tagWindows(4);
    const windows::Row open = t.windowRow(4);
    CHECK(open.count == 4);
    // A partition meeting the wall from inside right where the middle window would be.
    const int mid = static_cast<int>(open.windowStart(1) + windows::kWidth / 2);
    t.setMap({{400, 400, 1000, 30}, {mid - 11, 430, 22, 300}});
    t.setWallMat(5, WallMat::Plaster);
    t.tagWindows(4);
    const windows::Row cut = t.windowRow(4);
    CHECK(cut.count == 4 && cut.has(0) && !cut.has(1) && cut.has(2) && cut.has(3));
    CHECK(t.paneKey(4, windows::paneCentre(cut, 2), 415) == -1);   // pane 2 is window 1's left pane
    CHECK(t.paneKey(4, windows::paneCentre(cut, 0), 415) == 4 * 64 + 0);
}

TEST(gpu_world_signature_follows_sealed_doors) {
    GameTest t(0, 3);
    CHECK(t.doorCount() > 0);
    if (t.doorCount() > 0) {
        const uint64_t sig = t.worldSignature();
        t.toggleSeal(0);
        CHECK(t.worldSignature() != sig);
    }
}

namespace {
double lowestPoint(const m3::Model& m) {
    double lo = 1e9;
    for (const m3::Poly3& q : m.polys) {
        for (int i = 0; i < q.n; i++) {
            lo = std::min(lo, q.p[i].y);
        }
    }
    return lo;
}
} // namespace

TEST(soldiers_run_with_longer_quicker_strides_than_they_walk) {
    CHECK(runBlend(bal::SPEED_PATROL) == 0.0);
    CHECK(runBlend(bal::SPEED_RUN) == 1.0);
    const double walkRate = gaitRate(bal::SPEED_PATROL, 0), runRate = gaitRate(bal::SPEED_RUN, 1);
    CHECK(gaitRate(0, 0) == 0.0);   // standing still, the legs do not tread air
    CHECK(runRate > walkRate * 1.2);   // quicker steps
    // Ground covered per cycle (two steps) is longer running than walking.
    CHECK(bal::SPEED_RUN / runRate > bal::SPEED_PATROL / walkRate * 1.3);
    // Natural cadences: about 2-3 steps a second walking, 3-4 running.
    CHECK(walkRate / cfg::kPi > 2.0 && walkRate / cfg::kPi < 3.2);
    CHECK(runRate / cfg::kPi > 3.0 && runRate / cfg::kPi < 4.2);
}

TEST(soldier_feet_stay_on_the_ground_through_the_gait) {
    SoldierLook lk{RGBA(120, 112, 84), RGBA(84, 78, 58), RGBA(110, 104, 80), RGBA(96, 90, 66), RGBA(104, 98, 74),
                   RGBA(52, 50, 44), RGBA(198, 150, 112)};
    for (int gait = 0; gait < 3; gait++) {
        for (int k = 0; k < 16; k++) {
            SoldierPose p;
            p.walk = k * 2 * cfg::kPi / 16;
            p.idle = k * 1.7;
            p.speed01 = gait == 0 ? 0 : gait == 1 ? 0.68 : 1;
            p.run = gait == 2 ? 1 : 0;
            const double lo = lowestPoint(buildSoldierModel(p, lk, false));
            CHECK(lo > -0.03 && lo < (gait == 2 ? 0.06 : 0.02));   // one foot down (a runner may be in flight)
        }
    }
}

TEST(a_dead_soldier_stops_moving) {
    GameTest t(-1, 1, true);
    CHECK(t.enemyCount() > 0);
    if (t.enemyCount() > 0) {
        Enemy& e = t.enemy(0);
        e.vx = 150;
        e.vy = 40;
        t.kill(e);
        CHECK(e.vx == 0 && e.vy == 0);
    }
}

TEST(a_soldier_standing_still_is_never_frozen) {
    SoldierLook lk{RGBA(120, 112, 84), RGBA(84, 78, 58), RGBA(110, 104, 80), RGBA(96, 90, 66), RGBA(104, 98, 74),
                   RGBA(52, 50, 44), RGBA(198, 150, 112)};
    SoldierPose a, b;
    a.idle = 1.0;
    b.idle = 2.2;
    const m3::Model ma = buildSoldierModel(a, lk, false), mb = buildSoldierModel(b, lk, false);
    CHECK(ma.polys.size() == mb.polys.size());
    double moved = 0;
    for (size_t i = 0; i < ma.polys.size() && i < mb.polys.size(); i++) {
        moved = std::max(moved, m3::length(ma.polys[i].p[0] - mb.polys[i].p[0]));
    }
    CHECK(moved > 0.004 && moved < 0.08);   // breathing and the rifle's weight: visible, not a twitch
}

// ============================================================


TEST(simplify_cuts_a_heavy_model_to_its_budget_and_keeps_its_shape) {
    // A finely cut sphere of radius 1: 2 * 120 * 240 triangles.
    std::vector<gltf::Tri> tris;
    const int nu = 240, nv = 120;
    auto at = [&](int i, int j) {
        const double u = i * 2 * cfg::kPi / nu, v = j * cfg::kPi / nv - cfg::kPi / 2;
        return m3::V3{std::cos(v) * std::cos(u), std::sin(v), std::cos(v) * std::sin(u)};
    };
    for (int i = 0; i < nu; i++) {
        for (int j = 0; j < nv; j++) {
            gltf::Tri a, b;
            a.p[0] = at(i, j); a.p[1] = at(i, j + 1); a.p[2] = at(i + 1, j + 1);
            b.p[0] = at(i, j); b.p[1] = at(i + 1, j + 1); b.p[2] = at(i + 1, j);
            for (int c = 0; c < 3; c++) {
                a.n[c] = a.p[c];   // a unit sphere's normals are its points
                b.n[c] = b.p[c];
            }
            a.hasNormals = b.hasNormals = true;
            tris.push_back(a);
            tris.push_back(b);
        }
    }
    const size_t kept = gltf::simplify(tris, 2000);
    CHECK(kept > 300 && kept <= 2000 && kept == tris.size());
    double rMin = 9, rMax = 0;
    for (const gltf::Tri& t : tris) {
        CHECK(t.hasNormals);
        for (const m3::V3& q : t.p) {
            rMin = std::min(rMin, m3::length(q));
            rMax = std::max(rMax, m3::length(q));
        }
    }
    CHECK(rMin > 0.9 && rMax < 1.01);                               // still a sphere
    // A model without normals keeps reporting none (its faces stay two-sided).
    std::vector<gltf::Tri> bare = tris;
    for (int k = 0; k < 4; k++) bare.insert(bare.end(), bare.begin(), bare.end());
    for (gltf::Tri& t : bare) t.hasNormals = false;
    gltf::simplify(bare, 1000);
    CHECK(!bare.empty() && !bare[0].hasNormals);
    std::vector<gltf::Tri> small(tris.begin(), tris.begin() + 10);
    CHECK(gltf::simplify(small, 2000) == 10);                       // under budget: left alone
}

TEST(attachment_model_files_are_turned_scaled_and_placed_on_the_gun) {
    using attachmodel::Part;
    // The suppressor: back end at z = 0 on the bore, about 18 cm long.
    const Part* can = attachmodel::get(attach::SUPPRESSOR);
    CHECK(can != nullptr);
    if (can == nullptr) return;
    auto box = [](const Part& p, m3::V3& lo, m3::V3& hi) {
        lo = {1e9, 1e9, 1e9};
        hi = {-1e9, -1e9, -1e9};
        for (const m3::Poly3& q : p.model.polys) {
            for (int c = 0; c < q.n; c++) {
                lo = {std::min(lo.x, q.p[c].x), std::min(lo.y, q.p[c].y), std::min(lo.z, q.p[c].z)};
                hi = {std::max(hi.x, q.p[c].x), std::max(hi.y, q.p[c].y), std::max(hi.z, q.p[c].z)};
            }
        }
    };
    m3::V3 lo, hi;
    box(*can, lo, hi);
    CHECK_MSG(can->length > 15 && can->length < 21 && can->model.polys.size() <= 4000 && can->fileTriangles > 500,
              "length %.1f, %zu polys, %zu in the file", can->length, can->model.polys.size(), can->fileTriangles);
    CHECK(std::fabs(lo.z) < 1e-4 && std::fabs(lo.x + hi.x) < 1e-3 && std::fabs(lo.y + hi.y) < 1e-3);
    // The laser module: a flat box, longer than it is tall, clamp at y = 0, beam at the front.
    const Part* peq = attachmodel::get(attach::LASER_GREEN);
    CHECK(peq != nullptr && peq == attachmodel::get(attach::LASER_RED));   // one model for all three lasers
    if (peq != nullptr) {
        box(*peq, lo, hi);
        CHECK(std::fabs(lo.y) < 1e-4 && hi.y - lo.y < 0.045 && hi.z - lo.z > 0.07);
        CHECK(std::fabs(peq->lens.z - hi.z) < 1e-4);
    }
    // The ACOG: the objective, the wider end, faces forward.
    const Part* acog = attachmodel::get(attach::ACOG);
    CHECK(acog != nullptr);
    if (acog != nullptr) {
        box(*acog, lo, hi);
        double frontW = 0, backW = 0;
        for (const m3::Poly3& q : acog->model.polys) {
            for (int c = 0; c < q.n; c++) {
                if (q.p[c].y > acog->sightY * 0.01 * 0.6) {   // the scope body, not the mount
                    if (q.p[c].z > hi.z - 0.015) frontW = std::max(frontW, std::fabs(q.p[c].x));
                    if (q.p[c].z < lo.z + 0.015) backW = std::max(backW, std::fabs(q.p[c].x));
                }
            }
        }
        CHECK(frontW > backW);
        CHECK(acog->sightY > 3 && acog->sightY < 7 && acog->model.polys.size() <= 4000);
    }
    // On the gun: a model can moves the muzzle out to its own front end.
    gunmodel::Params p;
    p.weapon = loadout::AK;
    p.suppressor = true;
    const gunmodel::Result withFile = gunmodel::build(p);
    p.fileAttachments = false;
    const gunmodel::Result builtIn = gunmodel::build(p);
    CHECK(withFile.model.polys.size() > builtIn.model.polys.size() + 1000);
    CHECK(withFile.muzzle.z > 0.3);
}

// The generated models (tools/modelgen): every gun, attachment, melee weapon and grenade has a file, within the
// triangle budget, and the parts the game animates move.
TEST(generated_models_cover_every_gun_attachment_melee_weapon_and_grenade) {
    using namespace loadout;
    if (std::getenv("FPS_MODELS") != nullptr) {
        return;   // model files turned off or read from elsewhere
    }
    auto lowZ = [](const gunmodel::Result& r) { return r.muzzle.z; };
    for (int w = 0; w < WEAPON_COUNT; w++) {
        CHECK_MSG(gunmodel::hasModelFiles(w), "%s has no model files", def(w).name);
        gunmodel::Params p;
        p.weapon = w;
        const gunmodel::Result g = gunmodel::build(p);
        size_t gunPolys = 0;
        for (const m3::Poly3& q : g.model.polys) {
            gunPolys += q.layer == 0;
        }
        CHECK_MSG(gunPolys < 16000, "%s: %zu polygons", def(w).name, gunPolys);
        CHECK_MSG(lowZ(g) > 0.1 && std::fabs(g.muzzle.y) < 0.02, "%s: muzzle %.3f %.3f", def(w).name, g.muzzle.y, g.muzzle.z);
    }
    for (int id = attach::RED_DOT; id < attach::COUNT; id++) {
        if (attachmodel::folder(id)[0] == '\0') {
            continue;   // magazines belong to the guns; the retired rail kit has no model
        }
        const attachmodel::Part* part = attachmodel::get(id);
        CHECK_MSG(part != nullptr && part->model.polys.size() <= 3000, "%s", attach::def(id).name);
    }
    for (int k = 0; k < MELEE_COUNT; k++) {
        const m3::Model* m = gunmodel::meleeModel(k);
        CHECK_MSG(m != nullptr && !m->polys.empty() && m->polys.size() <= 3000, "melee %d", k);
    }
    for (int k = 0; k < UTIL_COUNT; k++) {
        CHECK_MSG(gunmodel::grenadeModel(k) != nullptr, "grenade %d", k);
        CHECK(gunmodel::grenadeRadius(k) > 0.02 && gunmodel::grenadeRadius(k) < 0.09);
    }
}

TEST(model_file_guns_rack_the_pump_kick_the_slide_and_fit_the_extended_magazine) {
    using namespace loadout;
    auto box = [](const gunmodel::Result& r, double& zLo, double& yLo) {
        zLo = 1e9;
        yLo = 1e9;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer != 0) continue;
            for (int i = 0; i < q.n; i++) {
                zLo = std::min(zLo, q.p[i].z);
                yLo = std::min(yLo, q.p[i].y);
            }
        }
    };
    // Shotgun: the forend's polygons move back with the pump.
    gunmodel::Params sp;
    sp.weapon = SHOTGUN;
    const gunmodel::Result s0 = gunmodel::build(sp);
    sp.pump = 6.0;
    const gunmodel::Result s1 = gunmodel::build(sp);
    double moved = 0;
    for (size_t i = 0; i < std::min(s0.model.polys.size(), s1.model.polys.size()); i++) {
        moved = std::max(moved, s0.model.polys[i].p[0].z - s1.model.polys[i].p[0].z);
    }
    CHECK_MSG(std::fabs(moved - 0.06) < 0.002, "pump moved %.3f", moved);
    // Extended magazine: longer, so the gun reaches lower.
    for (int w : {M4, AK, SMG, M9, MACHINE_PISTOL}) {
        gunmodel::Params p;
        p.weapon = w;
        double z, yStd, yExt;
        box(gunmodel::build(p), z, yStd);
        p.fit[attach::MAG] = attach::EXTENDED_MAG;
        box(gunmodel::build(p), z, yExt);
        CHECK_MSG(yExt < yStd - 0.02, "%s: extended magazine %.3f vs %.3f", def(w).name, yExt, yStd);
    }
    // Pistol slide: kicked back 2 cm, its polygons move back by that much.
    gunmodel::Params pp;
    pp.weapon = M9;
    const gunmodel::Result p0 = gunmodel::build(pp);
    pp.slide = 2.0;
    const gunmodel::Result p1 = gunmodel::build(pp);
    double kick = 0;
    for (size_t i = 0; i < std::min(p0.model.polys.size(), p1.model.polys.size()); i++) {
        if (p0.model.polys[i].layer == 0) {
            kick = std::max(kick, p0.model.polys[i].p[0].z - p1.model.polys[i].p[0].z);
        }
    }
    CHECK_MSG(std::fabs(kick - 0.02) < 0.002, "slide %.3f", kick);
    // A foregrip lands under the model's handguard, between its rail ends.
    gunmodel::Params gp;
    gp.weapon = M4;
    gp.fit[attach::GRIP] = attach::VERTICAL_GRIP;
    const gunmodel::Result g = gunmodel::build(gp);
    // (The imported M4's handguard rail runs from about 0.10 to 0.265 m ahead of the grip origin: align.txt.)
    CHECK_MSG(g.gripMid.z > 0.10 && g.gripMid.z < 0.265, "grip at %.3f", g.gripMid.z);
    // And clamps to its underside (about 3.1 cm under the bore), not hanging in the air below it.
    CHECK_MSG(g.gripMid.y < -0.03 && g.gripMid.y > -0.12, "grip middle %.3f below the bore", g.gripMid.y);
}

// The revolver model: cocking draws the hammer back, a reload swings the cylinder out to the left.
TEST(the_model_revolver_cocks_its_hammer_back_and_swings_its_cylinder_left) {
    using namespace loadout;
    if (!gunmodel::hasModelFiles(REVOLVER)) {
        return;
    }
    auto box = [](const gunmodel::Result& r, double& zLo, double& xLo) {
        zLo = 1e9;
        xLo = 1e9;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer != 0) continue;
            for (int i = 0; i < q.n; i++) {
                if (q.p[i].y > 0.003) {
                    zLo = std::min(zLo, q.p[i].z);   // the rearmost point above the bore: the hammer spur
                }
                xLo = std::min(xLo, q.p[i].x);
            }
        }
    };
    gunmodel::Params p;
    p.weapon = REVOLVER;
    double z0, x0, z1, x1;
    box(gunmodel::build(p), z0, x0);
    p.hammer = 1.0;
    box(gunmodel::build(p), z1, x1);
    CHECK_MSG(z1 < z0 - 0.003, "hammer back: rear %.4f -> %.4f", z0, z1);
    p.hammer = 0;
    p.reload = 0.5;
    box(gunmodel::build(p), z1, x1);
    CHECK_MSG(x1 < x0 - 0.03, "cylinder out left: %.4f -> %.4f", x0, x1);
}

TEST(iron_sights_replace_the_stock_red_dot_and_scope_and_a_finish_is_kept_per_part) {
    using namespace loadout;
    // Only the guns that come with a red dot or a scope have open sights to go back to; they are free and always owned.
    CHECK(attach::fits(M4, attach::IRON_SIGHTS) && attach::fits(SNIPER, attach::IRON_SIGHTS));
    CHECK(!attach::fits(AK, attach::IRON_SIGHTS) && !attach::fits(M9, attach::IRON_SIGHTS));
    Profile p;
    CHECK(p.ownsAttachment(attach::IRON_SIGHTS) && attach::def(attach::IRON_SIGHTS).price == 0);
    // The sniper rifle loses its scope: no scope view, and the view of an ordinary rifle.
    attach::Fit iron;
    iron[attach::OPTIC] = attach::IRON_SIGHTS;
    const WeaponDef stockSniper = attach::effective(SNIPER, attach::Fit{});
    const WeaponDef openSniper = attach::effective(SNIPER, iron);
    CHECK(stockSniper.scoped && !openSniper.scoped && openSniper.adsFov > stockSniper.adsFov * 2.0);
    CHECK(!attach::effective(M4, iron).scoped);
    // The model has no red dot or scope on top, and the sight line is the open sight's.
    gunmodel::Params gp;
    gp.weapon = M4;
    const gunmodel::Result stock = gunmodel::build(gp);
    gp.fit = iron;
    const gunmodel::Result open = gunmodel::build(gp);
    CHECK(open.model.polys.size() != stock.model.polys.size());
    CHECK(std::fabs(open.sight.y - open.sightHeight) < 1e-6 && open.sightHeight > 0.03);
    // Saved and loaded without owning anything; and a finish survives saving, and goes when the part does.
    Profile q;
    q.fit[M4] = iron;
    q.fit[M4][attach::LASER] = attach::LASER_GREEN;
    q.attOwned |= uint64_t{1} << attach::LASER_GREEN;
    q.fit[M4].skin[attach::LASER] = 2;
    q.fit[M4].clampMounts(M4);
    const std::string path = "build/test_profile_skin.txt";
    CHECK(q.save(path));
    Profile r;
    CHECK(r.load(path));
    CHECK(r.fit[M4][attach::OPTIC] == attach::IRON_SIGHTS);
    CHECK(r.fit[M4][attach::LASER] == attach::LASER_GREEN && r.fit[M4].skin[attach::LASER] == 2);
    r.fit[M4].clearPart(attach::LASER);
    CHECK(r.fit[M4].skin[attach::LASER] == 0);
    std::remove(path.c_str());
    // A laser and a light on the two side rails are not level with each other (they would look like one part from the
    // side) where the rail is long enough for both, and neither takes the under rail the foregrip wants.
    for (int w = 0; w < WEAPON_COUNT; w++) {
        const attach::RailGeom rg = attach::railGeom(w);
        attach::Fit f;
        f[attach::LASER] = attach::LASER_RED;
        f[attach::LIGHT] = attach::FLASHLIGHT;
        if (attach::fits(w, attach::RAIL_KIT)) {
            f[attach::RAIL] = attach::RAIL_KIT;   // a gun without rails wears the handguard rail here
        }
        f.clampMounts(w);
        if (!(f.rails(w) & attach::RAIL_SIDES) || !attach::fits(w, attach::LASER_RED)) {
            continue;   // no side rails (M24, AUG, the pistols), or no laser for it (the scoped rifles): not both
        }
        // Fitted the way the gunsmith fits them: each placed where there is room, the light clear of the laser.
        f.placeAnywhere(w, attach::LASER);
        f.placeAnywhere(w, attach::LIGHT);
        const bool room = rg.r1 - rg.r0 > 6.5 + 9.6 + 0.01;
        if (room) {
            CHECK_MSG(f[attach::LASER] != attach::NONE && f[attach::LIGHT] != attach::NONE, "%s", def(w).name);
            CHECK_MSG(!attach::partSpan(w, attach::LASER_RED, f.laserSlide).overlaps(attach::partSpan(w, attach::FLASHLIGHT, f.lightSlide)),
                      "%s: laser and light level with each other", def(w).name);
            CHECK_MSG(f.laserSide != attach::SIDE_BOTTOM && f.lightSide != attach::SIDE_BOTTOM, "%s", def(w).name);
        }
    }
}

// Walk `dist` units at walking pace in 1/60 s frames; the number of footstep noises made meanwhile.
static size_t walkSteps(GameTest& t, double dist) {
    const size_t before = t.sounds().size();
    const double dt = 1.0 / 60;
    for (double d = 0; d < dist; d += 4) {
        t.stepMoved(std::min(4.0, dist - d), dt);
    }
    return t.sounds().size() - before;
}

TEST(footstep_after_a_stop_comes_within_a_quarter_stride) {
    GameTest t;
    t.setMap({});
    t.player().crouched = false;
    t.player().sprinting = false;
    walkSteps(t, bal::STRIDE_WALK * 3 + 2);   // just past a step
    for (int i = 0; i < 60; i++) {
        t.stepMoved(0, 1.0 / 60);              // stopped for a second
    }
    t.sounds().clear();
    size_t steps = 0;
    double walked = 0;
    while (steps == 0 && walked < bal::STRIDE_WALK) {
        steps = walkSteps(t, 2);
        walked += 2;
    }
    CHECK_MSG(steps == 1 && walked <= bal::STRIDE_WALK * 0.25 + 2, "steps %zu after %.0f units", steps, walked);
}

TEST(a_nudge_after_stopping_just_before_a_step_makes_no_full_step) {
    GameTest t;
    t.setMap({});
    t.player().crouched = false;
    t.player().sprinting = false;
    walkSteps(t, bal::STRIDE_WALK * 3 - 2);   // two units short of a step
    for (int i = 0; i < 60; i++) {
        t.stepMoved(0, 1.0 / 60);
    }
    t.sounds().clear();
    t.stepMoved(4, 1.0 / 60);   // the old leftover distance (78) plus 4 would have crossed the 80-unit stride
    CHECK(t.sounds().empty());
}

TEST(stopping_after_a_stride_scuffs_quietly_without_ai_noise) {
    GameTest t;
    t.setMap({});
    t.player().crouched = false;
    t.player().sprinting = false;
    walkSteps(t, bal::STRIDE_WALK * 2 + bal::STRIDE_WALK * 0.6);
    t.sounds().clear();
    for (int i = 0; i < 60; i++) {
        t.stepMoved(0, 1.0 / 60);
    }
    CHECK(t.sounds().empty());                                   // the scuff is for your ears only
    CHECK(std::fabs(t.player().stepAccum - bal::STEP_STOP_PHASE) < 1e-9);
}

int main(int argc, char** argv) {
    return test::runTests(argc, argv);
}

TEST(the_tilted_camera_maps_sprites_where_the_tilted_world_and_soldiers_are) {
    GameTest t;
    t.setMap({});
    CHECK(std::fabs(t.pitchMax() - cfg::PITCH_MAX_TILT) < 1e-12);     // the GPU camera tilts, up to about 80 degrees, from the first frame
    t.setGpuFailed(true);
    CHECK(std::fabs(t.pitchMax() - cfg::PITCH_MAX) < 1e-12);          // the raycaster slides, up to 0.7
    t.setGpuFailed(false);
    t.setTilt(true);
    const double W = cfg::WIDTH, H = cfg::HEIGHT;
    for (double p : {-1.3, -0.8, -0.2, 0.4, 1.0, 1.35}) {
        t.setPitchRaw(p);
        const double f = t.camFocal(), hz = t.camHorizon();
        double ox, oy, k;
        // The crosshair is the crosshair in both pictures, and the horizon stays where it was.
        CHECK(t.tiltPt(W / 2, H / 2, ox, oy, k) && std::fabs(ox - W / 2) < 1e-6 && std::fabs(oy - H / 2) < 1e-6);
        CHECK(std::fabs(k - std::cos(p)) < 1e-9);
        if (std::fabs(hz) < 1e5) {
            CHECK(t.tiltPt(W / 2 + 200, hz, ox, oy, k) && std::fabs(oy - hz) < 1e-6);
        }
        // Points round the view: the slid picture's point, mapped, lands where the soldiers' camera (rotX(-pitch),
        // centred) puts the same direction, and the depth matches the tilted axis.
        for (double r : {-0.6, 0.0, 0.5}) {
            for (double u : {-3.0, -0.7, 0.0, 0.6, 2.5}) {
                const m3::V3 v = m3::Mat3::rotX(-p).mul(m3::V3{r, u, 1.0});
                if (v.z < 0.05) {
                    CHECK(!t.tiltPt(W / 2 + f * r, hz - f * u, ox, oy, k) || v.z > 0.019);
                    continue;
                }
                CHECK(t.tiltPt(W / 2 + f * r, hz - f * u, ox, oy, k));
                CHECK_MSG(std::fabs(ox - (W / 2 + f * v.x / v.z)) < 1e-6 && std::fabs(oy - (H / 2 - f * v.y / v.z)) < 1e-6,
                          "p %.2f r %.2f u %.2f", p, r, u);
                CHECK(std::fabs(t.tiltDepthAt(W / 2 + f * r, hz - f * u, 100.0) - 100.0 * v.z) < 1e-6);
            }
        }
    }
    // A point on the floor right under a steep look (closer than the slid picture's size cap) maps exactly too.
    t.setPitchRaw(-1.3);
    {
        const double f = t.camFocal();
        const double eyeH = t.eyeHeightUnits();
        for (double d : {25.0, 40.0, 70.0}) {
            const Projection pr = t.projectAt(d, 0.0);
            double ox, oy, k;
            CHECK(t.tiltPt(cfg::WIDTH / 2.0, pr.y, ox, oy, k));
            const m3::V3 v = m3::Mat3::rotX(1.3).mul(m3::V3{0.0, -eyeH, d});
            CHECK_MSG(std::fabs(oy - (cfg::HEIGHT / 2.0 - f * v.y / v.z)) < 2.0, "d %.0f: %.1f vs %.1f", d, oy,
                      cfg::HEIGHT / 2.0 - f * v.y / v.z);
        }
    }
    // Without the tilt nothing moves.
    t.setTilt(false);
    double ox, oy, k;
    CHECK(t.tiltPt(123, 456, ox, oy, k) && ox == 123 && oy == 456 && k == 1);
}

TEST(gltf_models_load_with_their_node_transforms_and_normals) {
    // A one-triangle .gltf with an embedded buffer, under a node moved 2 up and turned 90 degrees about y.
    const float pos[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const float nrm[9] = {0, 0, 1, 0, 0, 1, 0, 0, 1};
    std::string bytes(reinterpret_cast<const char*>(pos), sizeof pos);
    bytes.append(reinterpret_cast<const char*>(nrm), sizeof nrm);
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string b64;
    for (size_t i = 0; i < bytes.size(); i += 3) {
        uint32_t v = static_cast<uint8_t>(bytes[i]) << 16;
        if (i + 1 < bytes.size()) v |= static_cast<uint8_t>(bytes[i + 1]) << 8;
        if (i + 2 < bytes.size()) v |= static_cast<uint8_t>(bytes[i + 2]);
        b64 += k[(v >> 18) & 63];
        b64 += k[(v >> 12) & 63];
        b64 += i + 1 < bytes.size() ? k[(v >> 6) & 63] : '=';
        b64 += i + 2 < bytes.size() ? k[v & 63] : '=';
    }
    const std::string path = "build/test_tri.gltf";
    {
        std::ofstream out(path);
        out << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
            << R"("nodes":[{"mesh":0,"translation":[0,2,0],"rotation":[0,0.7071068,0,0.7071068]}],)"
            << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1},"material":0}]}],)"
            << R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0.5,0,1]}}],)"
            << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
            << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"}],)"
            << R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36}],)"
            << R"("buffers":[{"byteLength":72,"uri":"data:application/octet-stream;base64,)" << b64 << R"("}]})";
    }
    std::vector<gltf::Tri> tris;
    std::string err;
    CHECK_MSG(gltf::load(path, tris, &err), "%s", err.c_str());
    CHECK(tris.size() == 1);
    if (tris.size() == 1) {
        const gltf::Tri& t = tris[0];
        // (1, 0, 0) turned 90 degrees about y goes to (0, 0, -1), then up 2.
        CHECK(std::fabs(t.p[1].x) < 1e-5 && std::fabs(t.p[1].y - 2) < 1e-5 && std::fabs(t.p[1].z + 1) < 1e-5);
        CHECK(t.hasNormals && std::fabs(t.n[0].x - 1) < 1e-5);   // the normal turns with it
        CHECK(t.color.r == 255 && t.color.g == 128 && t.color.b == 0);
    }
    std::remove(path.c_str());
    CHECK(!gltf::load("build/no_such_model.gltf", tris, &err));
}

TEST(a_turned_heavy_model_file_gun_is_cut_down_and_lined_up) {
    if (!gunmodel::hasModelFiles(loadout::SNIPER)) {
        return;   // nothing in assets/models/m24: the built-in M24 is used
    }
    // The M24 files: a metre-long rifle, cut down to the triangle budget if heavy, lined up on the bore.
    gunmodel::Params p;
    p.weapon = loadout::SNIPER;
    const gunmodel::Result g = gunmodel::build(p);
    CHECK_MSG(g.model.polys.size() < 20000u, "%zu polys", g.model.polys.size());
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (const m3::Poly3& q : g.model.polys) {
        if (q.layer != 0) {
            continue;
        }
        for (int i = 0; i < q.n; i++) {
            const double v[3] = {q.p[i].x, q.p[i].y, q.p[i].z};
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], v[k]);
                hi[k] = std::max(hi[k], v[k]);
            }
        }
    }
    CHECK(hi[2] - lo[2] > 1.0 && hi[0] - lo[0] < 0.2);   // a metre-long rifle along the bore, not across it
    CHECK(g.muzzle.z > 0.5 && std::fabs(g.muzzle.y) < 0.01);
    CHECK(hi[0] > -lo[0] + 0.02);                          // the bolt handle sticks out on the right
    // The scope sits on the model's rail, so its sight line is a few cm over the bore, not floating high above it.
    CHECK_MSG(g.sightHeight > 0.04 && g.sightHeight < 0.09, "%.3f", g.sightHeight);
}

TEST(a_gun_from_model_files_moves_its_magazine_and_charging_handle) {
    if (!gunmodel::hasModelFiles(loadout::AK)) {
        return;   // nothing in assets/models/ak74: the built-in AK is used
    }
    gunmodel::Params p;
    p.weapon = loadout::AK;
    const gunmodel::Result rest = gunmodel::build(p);
    // Laid out like the game's guns: muzzle well ahead on the bore axis, the sight line a few cm over the bore.
    CHECK(rest.muzzle.z > 0.4 && std::fabs(rest.muzzle.y) < 0.01);
    CHECK(rest.sightHeight > 0.02 && rest.sightHeight < 0.12);
    auto lowest = [](const gunmodel::Result& r) {
        double y = 1e9;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer == 0) {
                for (int i = 0; i < q.n; i++) {
                    y = std::min(y, q.p[i].y);
                }
            }
        }
        return y;
    };
    p.reload = 0.45;   // the old magazine on its way out
    CHECK(lowest(gunmodel::build(p)) < lowest(rest) - 0.05);
    p.reload = 0.9;    // racking the handle: the magazine is home again, only the handle has moved (back along the bore)
    const gunmodel::Result racked = gunmodel::build(p);
    std::vector<const m3::Poly3*> a, b;
    for (const m3::Poly3& q : rest.model.polys) if (q.layer == 0) a.push_back(&q);
    for (const m3::Poly3& q : racked.model.polys) if (q.layer == 0) b.push_back(&q);
    CHECK(a.size() == b.size());
    int moved = 0, wrong = 0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) {
        const double dz = b[i]->p[0].z - a[i]->p[0].z, dy = b[i]->p[0].y - a[i]->p[0].y, dx = b[i]->p[0].x - a[i]->p[0].x;
        if (std::fabs(dz) > 1e-6 || std::fabs(dy) > 1e-6 || std::fabs(dx) > 1e-6) {
            moved++;
            wrong += !(dz < -0.01 && std::fabs(dy) < 1e-6 && std::fabs(dx) < 1e-6 && a[i]->p[0].x > 0.0);   // back, on the right
        }
    }
    CHECK_MSG(moved > 20 && wrong == 0, "moved %d, wrong %d", moved, wrong);
}

TEST(rail_parts_slide_notch_by_notch_and_stop_flush_where_another_part_is) {
    using namespace loadout;
    attach::Fit f;
    f[attach::RAIL] = attach::RAIL_KIT;   // the AK-74's handguard rail
    f[attach::GRIP] = attach::VERTICAL_GRIP;
    f[attach::LIGHT] = attach::FLASHLIGHT;
    f.clampMounts(AK);
    CHECK(f.place(AK, attach::LIGHT, attach::SIDE_BOTTOM));
    // A light nudged by a fraction of a centimetre stays on a whole notch.
    attach::Fit g = f;
    const double start = g.lightSlide;
    g.slideTo(AK, attach::LIGHT, start + 0.3);
    CHECK(g.lightSlide == start);
    // Dragged hard at the grip (or the rail's end) it stops flush: free where it is, blocked a notch further on
    // (the grip has no room left to be shoved either way).
    for (double want : {-60.0, 60.0}) {
        attach::Fit h = f;
        h.slideTo(AK, attach::LIGHT, want);
        CHECK(h.spotFree(AK, attach::LIGHT, attach::SIDE_BOTTOM, h.lightSlide));
        CHECK(h.lightSlide == std::round(h.lightSlide));
        attach::Fit k = h;
        CHECK(!k.shove(AK, attach::LIGHT, want > 0 ? 1 : -1));
    }
    // The optic, on its mount, moves along the top in whole notches.
    attach::Fit o;
    o[attach::MOUNT] = attach::OPTIC_MOUNT;
    o[attach::OPTIC] = attach::HOLO;
    o.opticSlide = 2.37;
    o.clampMounts(AK);
    CHECK(o.opticSlide == 2);
}

// The M24 is a bolt action: after a shot the bolt must be worked (lifted, drawn back, pushed home) before the next one,
// the model shows it, and a swap stops the stroke (it starts over with the rifle back in hand).
TEST(the_bolt_action_rifle_works_its_bolt_after_every_shot) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Loadout k;
    k.primary = SNIPER;
    t.applyKit(k);
    Player& p = t.player();
    t.select(0);
    const int full = p.mag[0];
    t.shoot();
    CHECK(p.mag[0] == full - 1 && t.boltOwed());
    t.shoot();   // straight away: nothing chambered
    CHECK(p.mag[0] == full - 1);
    // Part-way through the stroke the handle is up and back in the model too.
    double maxBack = 0, maxLift = 0;
    bool shotDuring = false;
    gunmodel::Params mid;
    for (double s = 0; s < bal::BOLT_DELAY + bal::BOLT_CYCLE - 0.05; s += 0.02) {
        t.run(0.02);
        const gunmodel::Params vp = t.viewParams();
        if (vp.boltBack > maxBack) {
            maxBack = vp.boltBack;
            mid = vp;
        }
        maxLift = std::max(maxLift, vp.boltLift);
        const int before = p.mag[0];
        t.shoot();
        shotDuring = shotDuring || p.mag[0] != before;
    }
    CHECK(!shotDuring);
    CHECK_MSG(maxBack > bal::BOLT_TRAVEL * 0.9 && maxLift > 0.95, "back %.2f lift %.2f", maxBack, maxLift);
    {
        gunmodel::Params rest;
        rest.weapon = SNIPER;
        rest.fit = mid.fit;
        auto handleRear = [](const gunmodel::Result& r) {
            double zLo = 1e9;
            for (const m3::Poly3& q : r.model.polys) {
                if (q.layer != 0) continue;
                for (int i = 0; i < q.n; i++) {
                    if (q.p[i].x > 0.03) zLo = std::min(zLo, q.p[i].z);   // the handle sticks out on the right
                }
            }
            return zLo;
        };
        gunmodel::Params back = rest;
        back.boltBack = mid.boltBack;
        back.boltLift = mid.boltLift;
        const double z0 = handleRear(gunmodel::build(rest)), z1 = handleRear(gunmodel::build(back));
        CHECK_MSG(z1 < z0 - 0.04, "bolt handle back: %.4f -> %.4f", z0, z1);
    }
    t.run(0.2);
    CHECK(!t.boltOwed());
    t.shoot();
    CHECK(p.mag[0] == full - 2);
    // A swap mid-stroke: back in hand, the stroke runs again from the top before the rifle fires.
    t.run(0.1);
    t.select(1);
    t.run(1.0);
    t.select(0);
    CHECK(t.boltOwed());
    t.shoot();
    CHECK(p.mag[0] == full - 2);   // the stroke was cut short by the swap: still nothing chambered
    t.run(bal::BOLT_DELAY + bal::BOLT_CYCLE + 0.1);
    CHECK(!t.boltOwed());
    // Other guns have no bolt to work.
    k.primary = M4;
    t.applyKit(k);
    t.select(0);
    t.shoot();
    CHECK(!t.boltOwed());
}

// The revolver: the cylinder swings out, the spent cases come out, one round per empty chamber, then it swings shut.
TEST(the_revolver_loads_round_by_round_and_can_be_stopped_to_fire) {
    using namespace loadout;
    GameTest t;
    t.setMap({});
    Loadout k;
    k.secondary = REVOLVER;
    t.applyKit(k);
    t.select(1);
    Player& p = t.player();
    const double rt = def(REVOLVER).reloadTime;
    const ShellPlan full = loadout::revolverPlan(rt, 0, 6, 30);
    const ShellPlan two = loadout::revolverPlan(rt, 4, 6, 30);
    CHECK(std::fabs(full.total() - rt) < 1e-9 && two.total() < full.total() && !full.racks);
    p.mag[1] = 4;
    const int spare = p.reserve[1];
    t.game.startReload();
    CHECK(p.reloading && p.shellReload && p.reloadShells == 2 && std::fabs(p.reloadTotal - two.total()) < 1e-9);
    t.run(two.start * 0.9);
    CHECK(p.mag[1] == 4);                                  // still swinging it out and punching the cases out
    t.run(two.start * 0.1 + two.each + 0.02);
    CHECK(p.mag[1] == 5 && p.reserve[1] == spare - 1);    // one round in
    t.run(two.each);
    CHECK(p.mag[1] == 6);
    t.run(two.end + 0.05);
    CHECK(!p.reloading);
    // From empty, firing after two rounds stops the loading: the cylinder is shut first, then it fires.
    p.mag[1] = 0;
    t.game.startReload();
    t.run(full.start + full.each * 2 + 0.02);
    CHECK(p.mag[1] == 2);
    t.shoot();
    CHECK(p.mag[1] == 2 && p.reloading && p.reloadShells == 2);
    t.run(full.end + 0.05);
    CHECK(!p.reloading && p.mag[1] == 2);
    t.shoot();
    CHECK(p.mag[1] == 1);
    // The model: swung out to the left mid-reload, a spent case drops, a fresh round rises into its chamber.
    gunmodel::Params gp;
    gp.weapon = REVOLVER;
    gp.shells = 2;
    gp.liveRounds = 4;
    gp.shellFrom = two.start / two.total();
    gp.shellTo = two.shellsDone() / two.total();
    auto lowestLoose = [](const gunmodel::Result& r) {   // the loose rounds and cases are drawn with the hands
        double y = 1e9;
        int n = 0;
        for (const m3::Poly3& q : r.model.polys) {
            if (q.layer != 1 || q.color.r < 140 || q.color.b > 90) continue;   // brass
            n++;
            for (int i = 0; i < q.n; i++) y = std::min(y, q.p[i].y);
        }
        return n > 0 ? y : 1e9;
    };
    gp.reload = gp.shellFrom * 0.92;   // the cases falling out
    CHECK(lowestLoose(gunmodel::build(gp)) < -0.05);
    gp.reload = gp.shellFrom + (gp.shellTo - gp.shellFrom) * 0.15;   // the first fresh round on its way up
    CHECK(lowestLoose(gunmodel::build(gp)) < 0.0);
    gp.reload = gp.shellTo + 0.001;   // all in, about to close: nothing loose
    CHECK(lowestLoose(gunmodel::build(gp)) > 1e8);
}

// Smoke: the grenade pops into a cloud that soldiers cannot see through (or out of), that spreads, hangs for about
// fifteen seconds and thins away; a line that only grazes its edge still sees.
TEST(smoke_grenades_make_a_cloud_that_blocks_soldiers_sight) {
    using namespace loadout;
    CHECK(UTIL_SMOKE < UTIL_COUNT && std::string(utilDef(UTIL_SMOKE).name) == "SMOKE GRENADE");
    GameTest t;
    t.setMap({});
    t.clearAllSoldiers();
    t.placePlayer(1000, 1000, 0);
    // The cloud's maths on its own.
    SmokeCloud c;
    c.x = 500;
    c.y = 500;
    c.age = bal::SMOKE_GROW + 1;
    const std::vector<SmokeCloud> one = {c};
    CHECK(smoke::blocks(one, 200, 500, 800, 500));                                     // straight through the middle
    CHECK(smoke::blocks(one, 500, 500, 900, 500));                                     // from inside, looking out
    CHECK(!smoke::blocks(one, 200, 500 + bal::SMOKE_RADIUS * 0.97, 800, 500 + bal::SMOKE_RADIUS * 0.97));   // grazing the rim
    CHECK(!smoke::blocks(one, 200, 900, 800, 900));                                    // nowhere near it
    // A thrown smoke grenade goes off into a cloud after its fuse; soldiers lose sight of the player behind it.
    Enemy& e = t.addEnemy(1700, 1000, cfg::kPi, bal::Personality::Cautious);
    CHECK(t.sightClear(e.x, e.y, 1000, 1000));
    t.addGrenade(UTIL_SMOKE, 1350, 1000, 0.2);
    t.run(0.3);
    CHECK(t.grenades().empty() && t.smokes().size() == 1);
    t.run(bal::SMOKE_GROW);
    CHECK(!t.sightClear(e.x, e.y, 1000, 1000));
    CHECK(t.sightClear(e.x, e.y + 600, 1000, 1000 + 600));   // a line well clear of it is not
    t.run(1.0);
    CHECK(e.visibleFor == 0);                                 // the soldier facing the player through it does not see him
    // It thins and is gone after its time. (The soldier goes: alerted by the pop he might shoot blind and end the run.)
    t.clearAllSoldiers();
    t.player().health = 100;
    // (Game time, read from the cloud's own clock: a long test run can be stepped coarser than wall seconds.)
    double lastAge = 0, lastDensity = 1, fadeSeen = 1;
    for (int i = 0; i < 400 && !t.smokes().empty(); i++) {
        lastAge = t.smokes()[0].age;
        lastDensity = t.smokes()[0].density();
        if (lastAge > bal::SMOKE_DURATION - bal::SMOKE_FADE * 0.5) fadeSeen = std::min(fadeSeen, lastDensity);
        t.run(0.1);
    }
    CHECK_MSG(t.smokes().empty() && lastAge > bal::SMOKE_DURATION - 0.3, "last age %.2f", lastAge);
    CHECK(fadeSeen < 0.6);   // thinned out before it went
    CHECK(t.sightClear(1700, 1000, 1000, 1000));
    // The utility is in the kit and the profile keeps how many you take.
    Profile prof;
    for (int& u : prof.kit.utils) u = 0;   // a kit that fits: utilities past the belt's three take pack slots
    prof.kit.utils[UTIL_SMOKE] = 2;
    const std::string path = "build/test_profile_smoke.txt";
    CHECK(prof.save(path));
    Profile back;
    CHECK(back.load(path) && back.kit.utils[UTIL_SMOKE] == 2);
    std::remove(path.c_str());
    CHECK(gunmodel::grenadeModel(UTIL_SMOKE) != nullptr);
}

TEST(mounts_save_and_load_on_whole_notches) {
    using namespace loadout;
    Profile p;
    p.attOwned |= (uint64_t{1} << attach::HOLO) | (uint64_t{1} << attach::VERTICAL_GRIP) | (uint64_t{1} << attach::LASER_RED);
    p.fit[M4][attach::OPTIC] = attach::HOLO;
    p.fit[M4][attach::GRIP] = attach::VERTICAL_GRIP;
    p.fit[M4].opticSlide = 3.25;
    p.fit[M4].gripSlide = -1.5;
    const std::string path = "build/test_profile_fracmount.txt";
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    CHECK(q.fit[M4].opticSlide == 3 && q.fit[M4].gripSlide == -2);   // onto whole notches
    {
        std::ofstream out(path);
        out << "att_owned " << ((uint64_t{1} << attach::HOLO) | (uint64_t{1} << attach::VERTICAL_GRIP) | (uint64_t{1} << attach::LASER_RED))
            << "\nfit_0_" << attach::OPTIC << " " << attach::HOLO << "\nfit_0_" << attach::GRIP << " " << attach::VERTICAL_GRIP
            << "\nfit_0_" << attach::LASER << " " << attach::LASER_RED << "\nmount_0_0 4\nmount_0_3 -2\nmount_0_2 1\nmount_0_1 5\n";
    }
    Profile r;
    CHECK(r.load(path));
    CHECK(r.fit[M4].opticSlide == 4 && r.fit[M4].gripSlide == -2 && r.fit[M4].laserSide == 1);
    std::remove(path.c_str());
}

// An old profile with the flashlight in the laser slot: it moves to the light slot with its place on the rail, and
// the laser slot is left empty at its default place (#528).
TEST(an_old_flashlight_in_the_laser_slot_moves_whole_to_the_light_slot) {
    using namespace loadout;
    const std::string path = "build/test_profile_oldlight.txt";
    {
        std::ofstream out(path);
        out << "att_owned " << (uint64_t{1} << attach::FLASHLIGHT) << "\nfit_0_" << attach::LASER << " " << attach::FLASHLIGHT
            << "\nmount_0_1 3\nmount_0_2 " << attach::SIDE_LEFT << "\n";
    }
    Profile p;
    CHECK(p.load(path));
    CHECK(p.fit[M4][attach::LIGHT] == attach::FLASHLIGHT);
    CHECK(p.fit[M4][attach::LASER] == attach::NONE);
    attach::Fit want;
    want[attach::LIGHT] = attach::FLASHLIGHT;
    want.lightSlide = 3;
    want.lightSide = attach::SIDE_LEFT;
    want.clampMounts(M4);   // (onto the light's own stretch of this gun's rail)
    CHECK_MSG(p.fit[M4].lightSlide == want.lightSlide && p.fit[M4].lightSide == want.lightSide, "%f %d", p.fit[M4].lightSlide, p.fit[M4].lightSide);
    CHECK(p.fit[M4].lightSide == attach::SIDE_LEFT && p.fit[M4].lightSlide != attach::Fit{}.lightSlide);
    CHECK(p.fit[M4].laserSlide == attach::Fit{}.laserSlide && p.fit[M4].laserSide == attach::Fit{}.laserSide);
    std::remove(path.c_str());
}

// The support hand holds a foregrip wherever it is slid on the under rail (#511); with no foregrip it stays put.
TEST(the_support_hand_follows_a_slid_foregrip) {
    auto frontHandZ = [](int grip, double slide) {
        gunmodel::Params p;
        p.weapon = loadout::M4;
        p.fit[attach::GRIP] = grip;
        p.fit.gripSlide = slide;
        p.fit.clampMounts(p.weapon);
        const gunmodel::Result g = gunmodel::build(p);
        double front = -1e9;   // the hands' foremost point (the support hand is the one ahead)
        for (const m3::Poly3& q : g.model.polys)
            if (q.layer >= 1 && q.color.r == p.glove.r && q.color.g == p.glove.g && q.color.b == p.glove.b)
                for (int i = 0; i < q.n; ++i) front = std::max(front, q.p[i].z);
        return std::make_pair(front * 100.0, p.fit.gripSlide);   // (the model is in metres, slides in cm)
    };
    for (int grip : {attach::VERTICAL_GRIP, attach::ANGLED_GRIP}) {
        const auto home = frontHandZ(grip, 0), back = frontHandZ(grip, -30);
        CHECK(back.second < home.second);   // the rail let it go back
        CHECK_MSG(std::fabs((home.first - back.first) - (home.second - back.second)) < 0.75, "grip %d: hand %.2f, grip %.2f",
                  grip, home.first - back.first, home.second - back.second);
    }
    CHECK(frontHandZ(attach::NONE, 0).first == frontHandZ(attach::NONE, -30).first);
}

TEST(where_a_part_sits_on_its_rail_changes_the_handling_a_little) {
    using namespace loadout;
    attach::Fit f;
    f[attach::OPTIC] = attach::HOLO;
    f[attach::GRIP] = attach::VERTICAL_GRIP;
    f[attach::LASER] = attach::LASER_RED;
    const WeaponDef home = attach::effective(AK, f);
    attach::Fit fwd = f;
    fwd.opticSlide = 6;
    fwd.gripSlide = 4;
    fwd.laserSlide = 4;
    const WeaponDef moved = attach::effective(AK, fwd);
    CHECK(moved.adsFov > home.adsFov);        // further from the eye: a narrower view
    CHECK(moved.adsSpeed < home.adsSpeed);    // slower to line up and to bring round
    CHECK(moved.recoil < home.recoil);        // the foregrip further forward steadies the gun
    attach::Fit back = f;
    back.gripSlide = -4;
    CHECK(attach::effective(AK, back).recoil > home.recoil);
    // A part left at its default place changes nothing beyond its own numbers.
    attach::Fit stock;
    stock[attach::OPTIC] = attach::HOLO;
    CHECK(std::fabs(attach::effective(AK, stock).adsFov - loadout::def(AK).adsFov * attach::def(attach::HOLO).adsFov) < 1e-9);
}

TEST(handgun_red_dot_is_the_small_generated_model_and_the_gunsmith_spots_exist_for_every_gun) {
    using namespace loadout;
    const attachmodel::Part* micro = attachmodel::micro();
    CHECK(micro != nullptr);
    if (micro != nullptr) {
        CHECK(micro->length > 3.0 && micro->length < 6.0);   // a slide-sized sight, not the 7+ cm rifle one
        CHECK(micro->sightY > 1.0 && micro->sightY < 2.5);
        for (int w : {M9, MACHINE_PISTOL, REVOLVER}) {
            gunmodel::Params gp;
            gp.weapon = w;
            gp.fit[attach::OPTIC] = attach::RED_DOT;
            const gunmodel::Result with = gunmodel::build(gp);
            gp.fileAttachments = false;
            const gunmodel::Result builtin = gunmodel::build(gp);
            CHECK_MSG(with.model.polys.size() != builtin.model.polys.size(), "gun %d", w);
            CHECK_MSG(with.sight.y > 0.03 && with.sight.y < 0.08, "gun %d sight %.3f", w, with.sight.y);
        }
    }
    for (int w = 0; w < WEAPON_COUNT; w++) {
        gunmodel::Params gp;
        gp.weapon = w;
        const gunmodel::Result r = gunmodel::build(gp);
        const bool muzzleSet = r.muzzleSpot.x != 0 || r.muzzleSpot.y != 0 || r.muzzleSpot.z != 0;
        const bool magSet = r.magSpot.x != 0 || r.magSpot.y != 0 || r.magSpot.z != 0;
        CHECK_MSG(muzzleSet && magSet, "gun %d", w);
    }
}

// =====================================================
// TOUGHER SOLDIERS, ENEMY TYPES, MACHINE-GUN NESTS
// ============================================================

TEST(soldiers_hit_twice_as_hard_fire_faster_and_aim_tighter_up_close) {
    CHECK(bal::ENEMY_DAMAGE_MIN >= 10.0 && bal::ENEMY_DAMAGE_MAX >= 19.0);   // double the old 5.25 to 9.75
    CHECK(bal::SHOT_INTERVAL < 0.13 && bal::BURST_PAUSE_MAX < 1.3);
    CHECK(bal::AIM_CLOSE_MULT < 1.0 && bal::AIM_CLOSE_RANGE > 0);
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1600, 1800, cfg::kPi, bal::Personality::Cautious);
    for (int i = 0; i < 40; i++) {
        t.fireAt(0, 1000, 1800, 0);
    }
    double lo = 1e9, hi = 0;
    for (const Bullet& b : t.enemyRounds()) {
        lo = std::min(lo, b.damage);
        hi = std::max(hi, b.damage);
    }
    CHECK(lo >= bal::ENEMY_DAMAGE_MIN - 1e-9 && hi <= bal::ENEMY_DAMAGE_MAX + 1e-9 && hi > lo);
    // Rushing an alert rifleman across open ground: he puts you down before you reach him.
    GameTest r;
    r.setMap({});
    r.placePlayer(1000, 1800, 0);
    r.addEnemy(1900, 1800, cfg::kPi, bal::Personality::Aggressive);
    r.enemy(0).aw.alarm();
    InputState rush;
    rush.forward = true;
    rush.sprint = true;
    r.run(1.5, {}, nullptr);                            // he sees you and opens up
    r.run(2.5, rush);
    CHECK(r.player().health < 60);
}

TEST(enemy_types_have_their_own_stats_and_spawnEnemy_sets_them_up) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Enemy& rifle = t.spawnType(EnemyType::Rifleman, 2400, 1800);
    CHECK(rifle.type == EnemyType::Rifleman && !rifle.posted() && rifle.health == bal::typeStats(0).health);
    CHECK(rifle.tactic == Tactic::Patrol && rifle.ammo == bal::ENEMY_MAG && rifle.id > 0);
    Enemy& mg = t.spawnType(EnemyType::MachineGunner, 2400, 1200);
    CHECK(mg.type == EnemyType::MachineGunner && mg.posted() && mg.tactic == Tactic::Guard);
    CHECK(mg.health == bal::typeStats(1).health && mg.health > 2 * bal::typeStats(0).health && mg.ammo == bal::typeStats(1).mag);
    Enemy& sn = t.spawnType(EnemyType::Sniper, 2400, 2400);
    CHECK(sn.type == EnemyType::Sniper && sn.posted() && sn.tactic == Tactic::Guard);
    CHECK(t.enemyCount() == 3 && t.enemy(0).id != t.enemy(1).id && t.enemy(1).id != t.enemy(2).id);
    // The gunner fires faster and in longer bursts, turns slower; the sniper hits hardest and reaches furthest.
    const bal::TypeStats &R = bal::typeStats(0), &M = bal::typeStats(1), &S = bal::typeStats(2);
    CHECK(M.shotInterval < R.shotInterval && M.burstMin > R.burstMax && M.turn < R.turn && M.suppressWindow > R.suppressWindow);
    CHECK(S.damage > 3 * R.damage && S.range > R.range && S.aim < R.aim && S.burstMax == 1);
    // A sniper's round flies fast and hits hard.
    GameTest d;
    d.setMap({});
    d.placePlayer(1000, 1800, 0);
    d.spawnType(EnemyType::Sniper, 2400, 1800);
    d.fireAt(0, 1000, 1800, 0);
    CHECK(d.enemyRounds().back().damage >= bal::ENEMY_DAMAGE_MIN * S.damage - 1e-9 && d.enemyRounds().back().speed > 2000);
}

TEST(a_sniper_aims_with_a_visible_glint_before_one_heavy_shot) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Enemy& s = t.spawnType(EnemyType::Sniper, 2600, 1800);
    s.facing = s.postFacing = cfg::kPi;
    s.aw.alarm();
    double maxAim = 0;
    size_t firstShot = 0;
    int frame = 0, shotFrame = -1;
    t.run(4.0, {}, [&] {
        frame++;
        maxAim = std::max(maxAim, t.enemy(0).aimT);
        if (shotFrame < 0 && t.enemyShots() > 0) {
            shotFrame = frame;
            firstShot = t.enemyShots();
        }
    });
    CHECK(shotFrame > 0);
    CHECK(shotFrame / 60.0 >= bal::SNIPER_AIM_TIME);              // never before the aim has built up
    CHECK(maxAim >= bal::SNIPER_AIM_TIME * bal::SNIPER_GLINT_MIN); // long enough for the glint to show
    CHECK(firstShot == 1);                                         // one round, not a burst
    CHECK(std::hypot(t.enemy(0).x - 2600, t.enemy(0).y - 1800) < 50);   // and he stays where he is
    // Out of sight the aim fades.
    GameTest o;
    o.setMap({{1700, 300, 40, 3000}});   // a wall between them
    o.placePlayer(1000, 1800, 0);
    o.spawnType(EnemyType::Sniper, 2600, 1800);
    o.enemy(0).aimT = 1.0;
    o.run(1.0);
    CHECK(o.enemy(0).aimT < 0.2 && o.enemyShots() == 0);
}

TEST(a_machine_gunner_holds_his_post_and_fires_long_bursts) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.putNest(2200, 1800, cfg::kPi);
    Enemy& g = t.spawnType(EnemyType::MachineGunner, 2200, 1800);
    g.nest = 0;
    t.setupPost(0);
    CHECK(std::fabs(normAng(t.enemy(0).postFacing - cfg::kPi)) < 1e-9);   // looks down the nest's gun
    t.enemy(0).aw.alarm();
    size_t most = 0;
    t.run(1.6, {}, [&] { most = std::max(most, t.enemyShots()); });
    CHECK(most >= static_cast<size_t>(bal::typeStats(1).burstMin));   // a long burst in well under two seconds
    t.setHealth(100000);                                              // keep the player alive and watching
    t.run(6.0);
    CHECK(std::hypot(t.enemy(0).x - 2200, t.enemy(0).y - 1800) < 50); // still at the nest
    // Shot and alerted out of sight, he still does not leave to hunt.
    GameTest h;
    h.setMap({{1600, 1300, 40, 1000}});
    h.placePlayer(1000, 1800, 0);
    h.spawnType(EnemyType::MachineGunner, 2200, 1800);
    h.damage(0, 10);
    h.run(8.0);
    CHECK(h.enemy(0).aw.atLeast(AwareState::Alert));
    CHECK(std::hypot(h.enemy(0).x - 2200, h.enemy(0).y - 1800) < 50);
}

TEST(the_garrison_mixes_riflemen_with_a_few_gunners_and_snipers) {
    int rifle = 0, mg = 0, sniper = 0, manned = 0, nestsSeen = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed : {3ull, 11ull}) {
            GameTest t(layout, seed, true);
            for (const Enemy& e : t.enemies()) {
                rifle += e.type == EnemyType::Rifleman;
                mg += e.type == EnemyType::MachineGunner;
                sniper += e.type == EnemyType::Sniper;
                if (e.nest >= 0) {
                    const Game::Nest& n = t.nests()[static_cast<size_t>(e.nest)];
                    CHECK(e.type == EnemyType::MachineGunner && std::hypot(e.x - n.spot.x, e.y - n.spot.y) < 50);
                    manned++;
                }
            }
            nestsSeen += static_cast<int>(t.nests().size());
        }
    }
    CHECK(rifle > 3 * (mg + sniper));          // riflemen are the bulk
    CHECK(mg > 0 && sniper > 0);
    CHECK(nestsSeen > 0 && manned > 0);
    // Later sections of a staged map field more of the posted types.
    GameTest t;
    t.setMap({});
    t.seedRand(7);
    int early = 0, late = 0;
    for (int i = 0; i < 4000; i++) {
        early += t.rollType(0) != EnemyType::Rifleman;
        late += t.rollType(3) != EnemyType::Rifleman;
    }
    CHECK(late > early * 1.3);
}

TEST(machine_gun_nests_are_sandbag_cover_that_never_blocks_doors_stairs_or_paths) {
    int total = 0;
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed : {1ull, 5ull, 9ull}) {
            GameTest t(layout, seed, false);
            for (const Game::Nest& n : t.nests()) {
                total++;
                int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
                for (int w : n.walls) {
                    CHECK(w >= 0 && w < static_cast<int>(t.walls().size()));
                    const IRect& r = t.walls()[static_cast<size_t>(w)];
                    CHECK(t.wallMats()[static_cast<size_t>(w)] == WallMat::Sandbag);
                    CHECK(std::fabs(t.wallHeights()[static_cast<size_t>(w)] - bal::NEST_HEIGHT) < 1e-6);
                    CHECK(!t.isFree(r.x + r.width / 2.0, r.y + r.height / 2.0, 4));   // solid: blocks movement
                    x0 = std::min(x0, r.x);
                    y0 = std::min(y0, r.y);
                    x1 = std::max(x1, r.x + r.width);
                    y1 = std::max(y1, r.y + r.height);
                }
                const double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
                // Nowhere near a doorway, an arch or a staircase.
                for (const Door& d : t.doors()) {
                    CHECK(std::hypot(d.centerX() - cx, d.centerY() - cy) > bal::NEST_DOOR_CLEAR);
                }
                for (const IRect& a : t.archList()) {
                    CHECK(!a.intersects(IRect{x0 - 100, y0 - 100, x1 - x0 + 200, y1 - y0 + 200}));
                }
                for (const Stair& st : t.stairList()) {
                    CHECK(std::hypot(st.rect.x + st.rect.width / 2.0 - cx, st.rect.y + st.rect.height / 2.0 - cy) > bal::NEST_DOOR_CLEAR);
                }
                CHECK(std::hypot(cx - t.spawnPoint().x, cy - t.spawnPoint().y) > bal::NEST_SPAWN_CLEAR);
                // Walkable ground all round it, all one connected area with the gunner's spot.
                const int main = t.nav().largestComponent();
                CHECK(t.nav().componentAt(n.spot.x, n.spot.y) == main);
                const double m = bal::NEST_CLEARANCE * 0.8;
                for (double u = 0; u <= 1.0; u += 0.125) {
                    const double px[4] = {x0 - m + (x1 - x0 + 2 * m) * u, x0 - m + (x1 - x0 + 2 * m) * u, x0 - m, x1 + m};
                    const double py[4] = {y0 - m, y1 + m, y0 - m + (y1 - y0 + 2 * m) * u, y0 - m + (y1 - y0 + 2 * m) * u};
                    for (int k = 0; k < 4; k++) {
                        int qx, qy;
                        CHECK_MSG(t.nav().nearestWalkable(px[k], py[k], 1, qx, qy) && t.nav().component(qx, qy) == main, "layout %d seed %d at %.0f,%.0f", layout, (int)seed, px[k], py[k]);
                    }
                }
                // Partial cover: the bags stop a low line (a crouched man, a low round) but not a line at head height.
                const IRect& front = t.walls()[static_cast<size_t>(n.walls[0])];
                const double fx = front.x + front.width / 2.0, fy = front.y + front.height / 2.0;
                const double ox = std::cos(n.facing) * 85, oy = std::sin(n.facing) * 85;   // just across the bags, within the nest's clear ground
                CHECK(!t.losAt(fx - ox, fy - oy, fx + ox, fy + oy, 0.2));
                CHECK(t.losAt(fx - ox, fy - oy, fx + ox, fy + oy, 0.45));
            }
            // Take the nests away again: the main walkable area grows back by no more than the ground they stood on,
            // so they never cut anywhere off.
            if (!t.nests().empty()) {
                auto mainCells = [&]() {
                    int c = 0;
                    for (int cy = 0; cy < t.nav().height(); cy++) {
                        for (int cx = 0; cx < t.nav().width(); cx++) {
                            c += t.nav().component(cx, cy) == t.nav().largestComponent();
                        }
                    }
                    return c;
                };
                const int with = mainCells();
                int footprint = 0;
                for (const Game::Nest& n : t.nests()) {
                    for (int w : n.walls) {
                        IRect& r = t.walls()[static_cast<size_t>(w)];
                        footprint += (r.width / NavGrid::CELL + 4) * (r.height / NavGrid::CELL + 4);
                        r = IRect{2, 2, 10, 10};   // tucked into the map's corner, inside the border wall
                    }
                }
                t.rebuild();
                CHECK(mainCells() - with <= footprint);
            }
            for (size_t a = 0; a < t.nests().size(); a++) {
                for (size_t b = a + 1; b < t.nests().size(); b++) {
                    CHECK(std::hypot(t.nests()[a].spot.x - t.nests()[b].spot.x, t.nests()[a].spot.y - t.nests()[b].spot.y) >= bal::NEST_SPACING);
                }
            }
        }
    }
    CHECK(total >= 10);   // most maps get one
}

TEST(shelving_racks_are_seen_through_both_ways_but_still_block_movement) {
    GameTest t;
    t.setMap({{1500, 1500, 60, 600}}, {}, ZoneType::Street, {0.82f});   // a warehouse rack between the two
    t.setWallMat(4, WallMat::Rack);
    t.rebuild();
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(2000, 1800, cfg::kPi, bal::Personality::Cautious);
    CHECK(t.los(1000, 1800, 2000, 1800));                     // sight through the gaps, at any height
    CHECK(t.losAt(1000, 1800, 2000, 1800, 0.2));
    CHECK(t.partlyVisible({1000, 1800}, 2000, 1800));     // so the soldier behind it is drawn
    CHECK(!t.isFree(1530, 1800, 10));                          // but nobody walks through it
    t.run(2.0);
    CHECK(t.enemy(0).aw.atLeast(AwareState::Suspicious));      // and he can see you through it too
    // The face has both open spots (empty bays, the space over the cartons) and solid ones (uprights, beams).
    int open = 0, solid = 0;
    for (double a = 0; a < 1700; a += 7) {
        for (double v = 0.01; v < 1.0; v += 0.05) {
            (GameTest::rackOpen(a, v) ? open : solid)++;
        }
    }
    CHECK(open > 0 && solid > 0);
    CHECK(!GameTest::rackOpen(5, 0.5));                            // an upright
    // A solid wall of the same height still blocks.
    GameTest c;
    c.setMap({{1500, 1500, 60, 600}}, {}, ZoneType::Street, {0.82f});
    CHECK(!c.los(1000, 1800, 2000, 1800));
}

// ============================================================
// THE REINFORCEMENT HELICOPTER
// ============================================================

TEST(the_reinforcement_heli_has_1750_hp_and_carries_10_to_25_by_stage) {
    CHECK(bal::HELI_HEALTH == 1750 && bal::HELI_CAPACITY == 25);
    CHECK(bal::heliCargo(0) == 10 && bal::heliCargo(1) > bal::heliCargo(0) && bal::heliCargo(2) > bal::heliCargo(1));
    CHECK(bal::heliCargo(-1) >= 10 && bal::heliCargo(-1) <= 25);
    for (int s = -1; s < 20; s++) {
        CHECK_MSG(bal::heliCargo(s) >= 1 && bal::heliCargo(s) <= bal::HELI_CAPACITY, "stage %d", s);
    }
    CHECK(bal::heliCargo(9) == 25);
    CHECK(bal::HELI_DELAY_MIN >= 8 && bal::HELI_DELAY_MAX <= 15 && bal::HELI_DROP_MIN >= 0.5 && bal::HELI_DROP_MAX <= 0.8);
    // The generated model: a body, a main rotor and a tail rotor, light enough to draw in software.
    for (const char* part : {"body", "rotor", "tail_rotor"}) {
        std::vector<gltf::Tri> tris;
        const bool ok = gltf::load(std::string("assets/models/vehicles/heli/") + part + ".glb", tris);
        CHECK_MSG(ok && !tris.empty() && tris.size() <= 9000, "heli part %s: %zu triangles", part, tris.size());
    }
}

TEST(a_full_alert_bar_calls_the_heli_exactly_once_and_stealth_never_does) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.addEnemy(3500, 1800, cfg::kPi, bal::Personality::Cautious);
    t.run(1.0);
    CHECK(t.heli().phase == Game::Heli::Phase::None && t.heliCalls().empty());   // quiet: no heli
    t.enemy(0).aw.alarm();                                                        // an alert soldier alone calls nothing
    t.game.addAlert(0.9);                                                         // nor does an almost full bar
    t.run(0.5);
    CHECK(t.heli().phase == Game::Heli::Phase::None && t.heliCalls().empty());
    t.game.addAlert(0.2);                                                         // full
    t.run(0.2);
    CHECK(t.heli().phase == Game::Heli::Phase::Waiting && t.heliCalls().size() == 1);
    CHECK(t.heli().t >= bal::HELI_DELAY_MIN - 0.3 && t.heli().t <= bal::HELI_DELAY_MAX);
    CHECK(t.heli().cargo == bal::heliCargo(-1) && t.heli().health == bal::HELI_HEALTH);
    // More alarms on a full bar: still the one heli.
    t.game.addAlert(1.0);
    t.run(0.2);
    CHECK(t.heliCalls().size() == 1);
    // Even once it has been and gone, this map (no stages) gets no second one.
    t.heli().phase = Game::Heli::Phase::Gone;
    t.game.addAlert(1.0);
    t.run(0.5);
    CHECK(t.heli().phase == Game::Heli::Phase::Gone && t.heliCalls().size() == 1);
    t.game.callHeli(true);
    CHECK(t.heli().phase == Game::Heli::Phase::Gone);

    // Switched off (the tests' default), a raid calls nothing.
    GameTest off;
    off.setMap({});
    off.placePlayer(1500, 1800, 0);
    off.addEnemy(3500, 1800, cfg::kPi, bal::Personality::Cautious);
    off.game.addAlert(1.0);
    off.run(0.5);
    CHECK(off.heli().phase == Game::Heli::Phase::None);
}

TEST(the_heli_flies_in_hovers_over_open_ground_and_ropes_its_soldiers_down_onto_free_spots) {
    GameTest t;
    // A few walls round about: the hover point must keep clear of them.
    t.setMap({{2200, 1500, 60, 600}, {800, 1300, 500, 60}, {1700, 2400, 60, 400}});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    Vec2 spot;
    CHECK(t.heliSpot(spot));
    CHECK(t.enemyFreeAt(spot.x, spot.y, bal::HELI_SPOT_CLEAR));
    const double sd = std::hypot(spot.x - 1500, spot.y - 1800);
    CHECK(sd >= bal::HELI_HOVER_MIN - 1 && sd <= bal::HELI_HOVER_MAX + 1);

    t.game.callHeli(true);
    t.heli().cargo = 6;   // a short load keeps the test quick
    std::vector<Vec2> landed;
    std::vector<int> seen;
    bool hovered = false;
    int stillAboardAtHover = -1;
    t.run(30.0, {}, [&]() {
        t.player().health = 100;   // they shoot back: keep the player standing
        if (t.heli().phase == Game::Heli::Phase::Hover && !hovered) {
            hovered = true;
            stillAboardAtHover = t.heli().cargo;
            CHECK(std::hypot(t.heli().x - t.heli().hover.x, t.heli().y - t.heli().hover.y) < 1.0);
            CHECK(t.heli().z > 300);   // up in the air, over the rooftops
        }
        for (size_t i = 0; i < t.enemyCount(); i++) {
            const Enemy& e = t.enemy(i);
            if (e.heliborne && std::find(seen.begin(), seen.end(), e.id) == seen.end()) {
                seen.push_back(e.id);
                landed.push_back({e.x, e.y});
                CHECK(e.aw.atLeast(AwareState::Alert));   // they come in knowing the fight is on
            }
        }
    });
    CHECK(hovered && stillAboardAtHover == 6);   // nobody gets out before the hover
    CHECK_MSG(landed.size() == 6 && t.heli().dropped == 6, "landed %zu", landed.size());
    CHECK(t.heli().cargo == 0 && t.heli().ropers.empty());
    for (const Vec2& p : landed) {
        CHECK_MSG(t.enemyFreeAt(p.x, p.y, 30), "landed in a wall at %.0f %.0f", p.x, p.y);
        CHECK(std::hypot(p.x - t.heli().hover.x, p.y - t.heli().hover.y) < 400);
    }
    // Empty, it lingers a moment and flies off.
    CHECK(t.heli().phase == Game::Heli::Phase::Leaving || t.heli().phase == Game::Heli::Phase::Gone);
    t.run(15.0, {}, [&]() { t.player().health = 100; });
    CHECK(t.heli().phase == Game::Heli::Phase::Gone);
}

TEST(shooting_down_the_heli_kills_everyone_still_aboard_and_the_wreck_spawns_nobody) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.heliForShot();
    CHECK(t.heli().phase == Game::Heli::Phase::Hover);
    const int aboard = t.heli().cargo;
    CHECK(aboard == bal::heliCargo(-1));
    const int money = t.money(), score = t.player().score, kills = t.killCount();
    const size_t before = t.enemyCount();
    CHECK(t.game.damageHeli(bal::HELI_HEALTH - 1));
    CHECK(t.heli().phase == Game::Heli::Phase::Hover && t.heli().health > 0);
    CHECK(t.game.damageHeli(5));
    CHECK(t.heli().phase == Game::Heli::Phase::Falling && t.heli().cargo == 0 && t.heli().ropers.empty());
    CHECK(t.killCount() == kills + aboard);                 // they count as kills...
    CHECK(t.money() + t.pot() == money + bal::HELI_REWARD && t.player().score >= score);   // ...and nothing is taken off
    CHECK(!t.game.damageHeli(100));                         // already going down
    t.run(6.0, {}, [&]() { t.player().health = 100; });
    CHECK(t.heli().phase == Game::Heli::Phase::Wreck && t.heli().z == 0);
    CHECK(t.enemyCount() == before);                        // no one got out
    CHECK(t.game.heliPending(-1) == 0);

    // Soldiers already on the ground stay; only those still aboard or on a rope die.
    GameTest u;
    u.setMap({});
    u.heliOn(true);
    u.placePlayer(1500, 1800, 0);
    u.game.heliForShot();
    u.run(4.0, {}, [&]() { u.player().health = 100; });
    int down = 0;
    for (size_t i = 0; i < u.enemyCount(); i++) {
        down += u.enemy(i).heliborne && !u.enemy(i).dead;
    }
    CHECK(down >= 2 && u.heli().cargo > 0);
    const int left = u.heli().cargo + static_cast<int>(u.heli().ropers.size());
    const int k0 = u.killCount();
    u.game.damageHeli(bal::HELI_HEALTH);
    CHECK(u.killCount() == k0 + left);
    int stillUp = 0;
    for (size_t i = 0; i < u.enemyCount(); i++) {
        stillUp += u.enemy(i).heliborne && !u.enemy(i).dead;
    }
    CHECK(stillUp == down);
}

TEST(rounds_and_blasts_that_reach_the_hull_hurt_the_heli) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.heliForShot();
    const Game::Heli& h = t.heli();
    const double cz = h.z + 1.5 * bal::HELI_SCALE;
    CHECK(t.heliHit(h.x - 2000, h.y, cz, h.x + 2000, h.y, cz) >= 0);          // straight through the cabin
    CHECK(t.heliHit(h.x - 2000, h.y, cz + 600, h.x + 2000, h.y, cz + 600) < 0);   // well over the rotor
    CHECK(t.heliHit(h.x - 2000, h.y, 60, h.x + 2000, h.y, 60) < 0);           // along the ground under it
    // A grenade far off does nothing; one going off right under it does.
    t.blastAt(h.x + 2000, h.y, bal::GRENADE_RADIUS, bal::GRENADE_DAMAGE);
    CHECK(h.health == bal::HELI_HEALTH);
    t.blastAt(h.x, h.y, bal::GRENADE_RADIUS * 2, bal::GRENADE_DAMAGE);
    CHECK(h.health < bal::HELI_HEALTH);

    // The player's own rounds, aimed up at it, take hit points off.
    const double hp = h.health;
    const Vec2 e = t.eyePos();
    const double d = std::hypot(h.x - e.x, h.y - e.y);
    t.player().angle = std::atan2(h.y - e.y, h.x - e.x);
    t.player().pitch = std::atan2(cz - 0.5 * cfg::WALL_WORLD_HEIGHT, d);
    InputState fire;
    fire.fireHeld = true;
    t.run(0.6, fire, [&]() {
        t.player().health = 100;
        t.player().pitch = std::atan2(cz - 0.5 * cfg::WALL_WORLD_HEIGHT, d);
        t.player().angle = std::atan2(h.y - e.y, h.x - e.x);
    });
    CHECK_MSG(h.health < hp, "heli health %.0f of %.0f", h.health, hp);
}

TEST(the_last_enemy_marks_include_soldiers_aboard_the_heli_or_on_its_ropes) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.heliForShot();
    CHECK(t.heli().phase == Game::Heli::Phase::Hover && t.heli().cargo > 0);
    // All still aboard: one mark each, at the heli, and as many as LEFT counts.
    auto marks = t.lastMarks(-1);
    CHECK_MSG(static_cast<int>(marks.size()) == t.stageLeft(-1), "%zu marks, %d left", marks.size(), t.stageLeft(-1));
    CHECK(static_cast<int>(marks.size()) == t.heli().cargo);
    for (const auto& m : marks) {
        CHECK(m.x == t.heli().x && m.y == t.heli().y && m.dz == 0);
    }
    // Once one is on a rope he is marked at its foot, and the count still agrees.
    bool roping = false;
    t.run(4.0, {}, [&]() {
        t.player().health = 100;
        if (roping || t.heli().ropers.empty()) {
            return;
        }
        roping = true;
        const Game::Heli::Roper& r = t.heli().ropers.front();
        marks = t.lastMarks(-1);
        CHECK_MSG(static_cast<int>(marks.size()) == t.stageLeft(-1), "%zu marks, %d left", marks.size(), t.stageLeft(-1));
        CHECK(std::any_of(marks.begin(), marks.end(),
                          [&](const auto& m) { return m.x == r.ground.x && m.y == r.ground.y; }));
    });
    CHECK(roping);
}

TEST(a_blast_on_another_floor_or_indoors_does_not_reach_the_heli) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.heliForShot();
    const Game::Heli& h = t.heli();
    CHECK(h.phase == Game::Heli::Phase::Hover);
    t.setCurLevel(1);   // the same spot on an upper floor's map
    t.blastAt(h.x, h.y, bal::GRENADE_RADIUS * 2, bal::GRENADE_DAMAGE);
    CHECK(h.health == bal::HELI_HEALTH);
    t.setCurLevel(0);
    t.blastAt(h.x, h.y, bal::GRENADE_RADIUS * 2, bal::GRENADE_DAMAGE);
    CHECK(h.health < bal::HELI_HEALTH);
}

TEST(a_heli_with_nowhere_to_hover_keeps_looking_then_frees_its_stage) {
    GameTest t;
    t.setMap({}, {}, ZoneType::Interior);   // all indoors: no hover spot anywhere
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.callHeli(true);
    CHECK(t.heli().phase == Game::Heli::Phase::Waiting && t.heliCalls().size() == 1);
    t.run(3.0, {}, [&]() { t.player().health = 100; });
    CHECK(t.heli().phase == Game::Heli::Phase::Waiting);   // still trying a few seconds in
    t.heliOn(false);   // no new call from the raid once it gives up
    t.run(7.0, {}, [&]() { t.player().health = 100; });
    CHECK(t.heli().phase == Game::Heli::Phase::Gone && t.heliCalls().empty());   // gave up, stage freed
}

TEST(a_body_fades_out_over_its_last_seconds) {
    CHECK(bal::bodyFade(0, 100) == 1.0);
    CHECK(bal::bodyFade(100 - bal::BODY_FADE_TIME, 100) == 1.0);
    CHECK(std::fabs(bal::bodyFade(100 - bal::BODY_FADE_TIME / 2, 100) - 0.5) < 1e-9);
    CHECK(bal::bodyFade(100, 100) == 0.0 && bal::bodyFade(120, 100) == 0.0);
}

// The camera orbit is its own action on the middle button; no two default actions share a key; a version 6 file
// with the magnifier on the middle button moves it to its new key, and a magnifier the player moved stays (#119).
TEST(the_camera_orbit_has_its_own_binding_and_old_magnifier_keys_migrate) {
    CHECK(settings::defaultKey(settings::ACT_ORBIT) == settings::kMouseBase + 2);
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        for (int b = a + 1; b < settings::ACTION_COUNT; b++) {
            const int ka = settings::defaultKey(a);
            CHECK_MSG(ka == settings::kKeyNone || ka != settings::defaultKey(b), "%s and %s share a key",
                      settings::actionName(a), settings::actionName(b));
        }
    }
    auto loadV6 = [](int magKey) {
        const std::string path = "build/test_settings_orbit.txt";
        {
            std::ofstream out(path);
            out << "settings_version 6\n";
            for (int a = 0; a <= settings::ACT_SHOUT; a++) {
                out << "key_" << a << " " << (a == settings::ACT_MAGNIFIER ? magKey : settings::defaultKey(a)) << "\n";
            }
            out << "key_" << settings::ACT_RELOAD << " " << int('G' + 1) << "\n";   // a custom key elsewhere
        }
        settings::Settings st;
        CHECK(st.load(path));
        std::remove(path.c_str());
        return st;
    };
    const settings::Settings moved = loadV6(settings::kMouseBase + 2);
    CHECK(moved.keys[settings::ACT_MAGNIFIER] == settings::defaultKey(settings::ACT_MAGNIFIER));
    CHECK(moved.keys[settings::ACT_ORBIT] == settings::kMouseBase + 2);
    CHECK(moved.keys[settings::ACT_RELOAD] == int('G' + 1));   // a version 6 file's own keys are kept
    const settings::Settings own = loadV6(int('9'));
    CHECK(own.keys[settings::ACT_MAGNIFIER] == int('9'));
    CHECK(own.keys[settings::ACT_ORBIT] == settings::kMouseBase + 2);
}

// The wheel is bindable; by default it cycles weapons (primary, secondary, melee, belt utilities), and while aiming a
// variable scope it changes the scope's power instead (#114).
// One notch is one step; a trackpad swipe of small fractions over many frames is one step per notch's worth, never
// more than one every WheelSteps::kCooldown; held actions cannot go on the wheel; with empty hands the wheel draws
// the gun (#114 review).
TEST(the_wheel_steps_once_per_notch_and_only_presses_go_on_it) {
    WheelSteps w;
    CHECK(w.step(1.0, 1.0 / 60) == 1);
    CHECK(w.step(0.0, 1.0 / 60) == 0);
    WheelSteps pad;
    int steps = 0;
    for (int i = 0; i < 30; ++i) steps += pad.step(-0.05, 1.0 / 60);   // half a second of a slow swipe: 1.5 notches
    CHECK(steps == -1);
    WheelSteps fast;
    steps = 0;
    for (int i = 0; i < 6; ++i) steps += fast.step(2.0, 1.0 / 60);      // a burst of inertia within 0.1 s
    CHECK(steps == 1);
    settings::Settings st;
    const int fwd = st.keys[settings::ACT_FORWARD];
    st.rebind(settings::ACT_FORWARD, settings::kWheelUp);
    CHECK(st.keys[settings::ACT_FORWARD] == fwd);
    st.rebind(settings::ACT_INVENTORY, settings::kWheelUp);
    CHECK(st.keys[settings::ACT_INVENTORY] == settings::kWheelUp);
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.game.toggleHolster();
    t.game.cycleWeapon(1);
    CHECK(!t.player().holstered && t.player().weapon == 0);
}

TEST(the_mouse_wheel_cycles_weapons_and_can_be_rebound) {
    settings::Settings st;
    CHECK(st.keys[settings::ACT_NEXT_WEAPON] == settings::kWheelDown && st.keys[settings::ACT_PREV_WEAPON] == settings::kWheelUp);
    st.rebind(settings::ACT_RELOAD, settings::kWheelUp);
    st.clamp();
    CHECK(st.keys[settings::ACT_RELOAD] == settings::kWheelUp);
    const std::string path = "build/test_settings_wheel.txt";
    CHECK(st.save(path));
    settings::Settings back;
    CHECK(back.load(path) && back.keys[settings::ACT_RELOAD] == settings::kWheelUp);
    std::remove(path.c_str());
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    CHECK(t.player().weapon == 0);
    t.game.cycleWeapon(1);
    CHECK(t.player().weapon == 1);
    t.game.cycleWeapon(1);
    CHECK(t.meleeOut());
    t.game.cycleWeapon(-1);
    CHECK(!t.meleeOut() && t.player().weapon == 1);
    t.game.cycleWeapon(-1);
    t.game.cycleWeapon(-1);   // back past the primary: round to the last item (melee, or a belt utility)
    CHECK(t.meleeOut() || t.equipped());
    CHECK(!t.game.wheelZoomsNow());   // the rifle at the hip: the wheel is for weapons
}

// Keybinds survive an update that changes default keys: only keys still on the old default move (#79).
TEST(an_update_keeps_the_players_own_keybinds_and_moves_only_untouched_defaults) {
    using namespace settings;
    const std::string path = "build/test_settings_upgrade.txt";
    auto loadFile = [&](int version, std::initializer_list<std::pair<int, int>> custom) {
        {
            std::ofstream out(path);
            out << "settings_version " << version << "\nmouse_sens 1.7\n";
            for (int a = 0; a <= ACT_AIM_TOGGLE; a++) {
                int k = defaultKeyIn(version, a);
                for (const auto& c : custom) {
                    if (c.first == a) k = c.second;
                }
                out << "key_" << a << " " << k << "\n";
            }
        }
        Settings st;
        CHECK(st.load(path));
        std::remove(path.c_str());
        return st;
    };
    // Version 5, untouched: every key is today's default, with no notice.
    const Settings plain = loadFile(5, {});
    CHECK(plain.upgraded && !plain.keysChanged && plain.mouseSens == 1.7);
    for (int a = 0; a < ACTION_COUNT; a++) {
        CHECK_MSG(plain.keys[a] == defaultKey(a), "%s did not take today's default", actionName(a));
    }
    // Version 5 with crouch on Ctrl and melee on Alt: kept; the untouched utility key still moves from 3 to 4.
    const Settings own = loadFile(5, {{ACT_CROUCH, 341}, {ACT_MELEE, 342}});
    CHECK(own.keys[ACT_CROUCH] == 341 && own.keys[ACT_MELEE] == 342);
    CHECK(own.keys[ACT_UTIL1] == '4' && own.keys[ACT_UTIL2] == kKeyNone);
    CHECK(!own.keysChanged);
    // Reload on 3 (swapped with the utility key): melee's new default 3 is taken, so melee is unbound and the
    // menu shows the notice.
    const Settings clash = loadFile(5, {{ACT_RELOAD, '3'}, {ACT_UTIL1, 'R'}});
    CHECK(clash.keys[ACT_RELOAD] == '3' && clash.keys[ACT_UTIL1] == 'R');
    CHECK(clash.keys[ACT_MELEE] == kKeyNone);
    CHECK(clash.keysChanged);
    // Version 4 had lean right on T and the aim toggle on E: both move, and a custom key stays.
    const Settings v4 = loadFile(4, {{ACT_JUMP, 'Z'}});
    CHECK(v4.keys[ACT_LEAN_RIGHT] == 'E' && v4.keys[ACT_AIM_TOGGLE] == 'B' && v4.keys[ACT_JUMP] == 'Z');
    // Version 3 files are kept too; a current file is not "upgraded".
    CHECK(loadFile(3, {{ACT_FORWARD, 'O'}}).keys[ACT_FORWARD] == 'O');
    const Settings now = loadFile(kSettingsVersion, {});
    CHECK(!now.upgraded && !now.keysChanged);
    // No two actions share a key after any of these.
    for (const Settings* st : {&plain, &own, &clash, &v4}) {
        for (int a = 0; a < ACTION_COUNT; a++) {
            for (int b = a + 1; b < ACTION_COUNT; b++) {
                CHECK(st->keys[a] == kKeyNone || st->keys[a] != st->keys[b]);
            }
        }
    }
}

TEST(an_old_settings_file_never_leaves_two_actions_on_one_key) {
    const std::string path = "build/test_settings_magdup.txt";
    {
        std::ofstream out(path);
        out << "settings_version " << settings::kSettingsVersion << "\n";
        for (int a = 0; a < settings::ACT_MAGNIFIER; a++) {   // a file from before the magnifier action
            const int k = a == settings::ACT_LASER ? settings::defaultKey(settings::ACT_MAGNIFIER) : settings::defaultKey(a);
            out << "key_" << a << " " << k << "\n";
        }
    }
    settings::Settings st;
    CHECK(st.load(path));
    CHECK(st.keys[settings::ACT_LASER] == settings::defaultKey(settings::ACT_MAGNIFIER));   // the player's own binding stays
    CHECK(st.keys[settings::ACT_MAGNIFIER] == settings::kKeyNone);         // the new action's default would clash
    std::remove(path.c_str());
}

TEST(soldiers_stay_drawn_while_the_player_stands_on_a_crate) {
    // Standing on a crate puts the eye inside the crate's footprint: the crate itself must not count as cover
    // between the player and every soldier (the heli's men vanished until the player stepped down).
    GameTest t;
    t.setMap({{940, 1740, 120, 120}, {2600, 1500, 40, 600}}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.placePlayer(1000, 1800, 0);
    t.player().jumpH = 0.6;                                   // up on top of it
    const Vec2 e = t.eyePos();
    CHECK(!t.los(e.x, e.y, 2000, 1800));                      // the plain sight line starts inside the crate...
    CHECK(t.partlyVisible(e, 2000, 1800));                    // ...but a soldier out in the open is drawn
    CHECK(!t.partlyVisible(e, 3000, 1800));                   // a full-height wall still hides one behind it
    t.player().jumpH = 0;
    t.placePlayer(800, 1800, 0);                              // on the ground beside it the crate is cover again
    CHECK(!t.partlyVisible(t.eyePos(), 1200, 1800));
}

TEST(the_heli_lands_on_a_helipad_away_from_the_player_and_its_soldiers_step_out) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.buildPads();
    CHECK(t.pads().size() >= 2);
    t.placePlayer(1500, 1800, 0);
    t.game.callHeli(true);
    t.heli().cargo = 3;
    bool grounded = false;
    t.run(40.0, {}, [&]() {
        t.player().health = 100;
        if (t.heli().landed() && !grounded) {
            grounded = true;
            const Vec2 h = t.heli().hover;
            bool onPad = false;
            for (const Vec2& p : t.pads()) {
                onPad |= std::hypot(p.x - h.x, p.y - h.y) < 1.0;
            }
            CHECK(onPad);
            CHECK(std::hypot(h.x - 1500, h.y - 1800) >= bal::HELI_PAD_MIN_DIST - 1);
        }
    });
    CHECK(grounded);
    CHECK(t.heli().dropped == 3);
}

// C08d: on the OGRE path the soldiers on the fast ropes are in the dynamic mesh, at their places on the ropes, hands up
// above their heads (the legacy CPU model's rope pose), and gone when nobody is on a rope.
TEST(ogre_rope_soldiers_hang_where_the_ropes_put_them) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    w3d::MeshData none;
    t.appendRopers(none);
    CHECK(none.v.empty());
    t.game.heliForShot();
    t.run(2.0, {}, [&]() { t.player().health = 100; });
    CHECK(!t.heli().ropers.empty());
    t.heli().dropT = 100;
    for (auto& r : t.heli().ropers) r.t = 0.5 * bal::HELI_ROPE_TIME;
    w3d::MeshData m;
    t.appendRopers(m);
    CHECK(!m.v.empty() && m.idx.size() % 3 == 0);
    const size_t each = m.v.size() / t.heli().ropers.size();
    CHECK(each * t.heli().ropers.size() == m.v.size());
    for (size_t i = 0; i < t.heli().ropers.size(); ++i) {
        Vec2 at;
        double feetZ = 0;
        t.roperAt(i, at, feetZ);
        double lo = 1e9, hi = -1e9, cx = 0, cy = 0;
        for (size_t k = i * each; k < (i + 1) * each; ++k) {
            lo = std::min(lo, double(m.v[k].z));
            hi = std::max(hi, double(m.v[k].z));
            cx += m.v[k].x;
            cy += m.v[k].y;
        }
        cx /= each;
        cy /= each;
        const double tall = 0.52 * cfg::WALL_WORLD_HEIGHT;
        CHECK_MSG(std::hypot(cx - at.x, cy - at.y) < 25, "roper %zu centred %.1f units off his place", i,
                  std::hypot(cx - at.x, cy - at.y));
        CHECK_MSG(std::abs(lo - feetZ) < 6, "feet at %.1f, rope place %.1f", lo, feetZ);
        CHECK_MSG(hi > feetZ + tall, "top %.1f: hands not above the head (%.1f)", hi, feetZ + tall);   // hands up
    }
}

TEST(soldiers_on_the_fast_rope_can_be_shot_and_blasted) {
    GameTest t;
    t.setMap({});
    t.heliOn(true);
    t.placePlayer(1500, 1800, 0);
    t.game.heliForShot();
    CHECK(t.heli().phase == Game::Heli::Phase::Hover);
    t.run(2.0, {}, [&]() { t.player().health = 100; });
    CHECK(!t.heli().ropers.empty());
    const auto hold = [&]() {   // keep the first man halfway down and nobody else stepping out
        t.player().health = 100;
        t.heli().dropT = 100;
        for (auto& r : t.heli().ropers) {
            r.t = 0.5 * bal::HELI_ROPE_TIME;
        }
    };
    hold();
    Vec2 at;
    double feetZ = 0;
    t.roperAt(0, at, feetZ);
    const double midZ = feetZ + 0.3 * cfg::WALL_WORLD_HEIGHT;
    CHECK(feetZ > 50);                                                          // off the ground
    CHECK(t.roperHit(at.x - 800, at.y, midZ, at.x + 800, at.y, midZ) >= 0);    // through his body
    CHECK(t.roperHit(at.x - 800, at.y + 200, midZ, at.x + 800, at.y + 200, midZ) < 0);   // past him
    // Rounds and a kill: he drops dead under the rope and counts like any kill.
    const size_t ropers = t.heli().ropers.size(), bodies = t.enemyCount();
    const int kills = t.killCount();
    const double hp = t.heli().ropers[0].health;
    CHECK(hp > 0);
    CHECK(!t.hurtRoper(0, 1));
    CHECK(t.heli().ropers[0].health == hp - 1);
    const int moneyBefore = t.money() + t.pot(), scoreBefore = t.player().score;
    CHECK(t.hurtRoper(0, 1e6));
    // Paid once (into the mission's pot, #103), with no undetected bonus: he saw you on the way down.
    CHECK_MSG(t.money() + t.pot() == moneyBefore + bal::REWARD_KILL, "money +%d", t.money() + t.pot() - moneyBefore);
    CHECK(t.player().score == scoreBefore + 100);
    CHECK(t.heli().ropers.size() == ropers - 1 && t.killCount() == kills + 1);
    CHECK(t.enemyCount() == bodies + 1 && t.enemy(bodies).dead && t.enemy(bodies).heliborne);

    // The player's own rounds, aimed at a man on the rope, hit him.
    GameTest u;
    u.setMap({});
    u.heliOn(true);
    u.placePlayer(1500, 1800, 0);
    u.game.heliForShot();
    u.run(2.0, {}, [&]() { u.player().health = 100; });
    CHECK(!u.heli().ropers.empty());
    const auto aim = [&]() {
        u.player().health = 100;
        u.heli().dropT = 100;
        for (auto& r : u.heli().ropers) {
            r.t = 0.5 * bal::HELI_ROPE_TIME;
        }
        if (u.heli().ropers.empty()) {
            return;
        }
        Vec2 p;
        double fz = 0;
        u.roperAt(0, p, fz);
        const Vec2 ue = u.eyePos();
        const double d = std::hypot(p.x - ue.x, p.y - ue.y);
        u.player().angle = std::atan2(p.y - ue.y, p.x - ue.x);
        u.player().pitch = std::atan2(fz + 0.3 * cfg::WALL_WORLD_HEIGHT - 0.5 * cfg::WALL_WORLD_HEIGHT, d);
    };
    aim();
    const size_t r0 = u.heli().ropers.size();
    // Two men on the same door's rope hang at the same spot here: a round may take either one.
    const auto ropeHealth = [&]() {
        double sum = 0;
        for (const auto& r : u.heli().ropers) {
            sum += r.health;
        }
        return sum;
    };
    const double h0 = ropeHealth();
    const int k0 = u.killCount();
    InputState fire;
    fire.fireHeld = true;
    u.run(1.0, fire, aim);
    const bool hurt = u.heli().ropers.size() < r0 || ropeHealth() < h0;
    CHECK_MSG(hurt, "ropers %zu of %zu, health %.0f of %.0f", u.heli().ropers.size(), r0, ropeHealth(), h0);
    CHECK(u.heli().health == bal::HELI_HEALTH || u.killCount() >= k0);

    // A grenade at the foot of the rope catches a man about to land.
    GameTest b;
    b.setMap({});
    b.heliOn(true);
    b.placePlayer(1500, 1800, 0);
    b.game.heliForShot();
    b.run(2.0, {}, [&]() { b.player().health = 100; });
    CHECK(!b.heli().ropers.empty());
    b.heli().ropers[0].t = 0.95 * bal::HELI_ROPE_TIME;
    const double bh = b.heli().ropers[0].health;
    const size_t bn = b.heli().ropers.size();
    Vec2 g;
    double gz = 0;
    b.roperAt(0, g, gz);
    b.blastAt(g.x, g.y, bal::GRENADE_RADIUS, bal::GRENADE_DAMAGE);
    CHECK(b.heli().ropers.size() < bn || b.heli().ropers[0].health < bh);
}

TEST(parallel_for_runs_every_index_once_even_nested_or_from_two_threads) {
    for (int n : {1, 2, 7, 64, 1000, 4097}) {
        std::vector<int> hits(static_cast<size_t>(n), 0);
        parallelFor(0, n, [&](int b, int e) {
            for (int i = b; i < e; i++) {
                hits[static_cast<size_t>(i)]++;
            }
        });
        CHECK_MSG(std::all_of(hits.begin(), hits.end(), [](int h) { return h == 1; }), "n %d", n);
    }
    // A call from inside a body (the pool is busy) runs in the caller, still covering everything.
    std::vector<std::atomic<int>> grid(64 * 64);
    parallelFor(0, 64, [&](int b, int e) {
        for (int y = b; y < e; y++) {
            parallelFor(0, 64, [&](int xb, int xe) {
                for (int x = xb; x < xe; x++) {
                    grid[static_cast<size_t>(y * 64 + x)]++;
                }
            });
        }
    });
    CHECK(std::all_of(grid.begin(), grid.end(), [](const std::atomic<int>& h) { return h.load() == 1; }));
    // Two threads at once.
    std::vector<int> a(5000, 0), b(5000, 0);
    std::thread other([&] {
        for (int k = 0; k < 50; k++) {
            parallelFor(0, 5000, [&](int s, int e) {
                for (int i = s; i < e; i++) {
                    b[static_cast<size_t>(i)]++;
                }
            });
        }
    });
    for (int k = 0; k < 50; k++) {
        parallelFor(0, 5000, [&](int s, int e) {
            for (int i = s; i < e; i++) {
                a[static_cast<size_t>(i)]++;
            }
        });
    }
    other.join();
    CHECK(std::all_of(a.begin(), a.end(), [](int h) { return h == 50; }));
    CHECK(std::all_of(b.begin(), b.end(), [](int h) { return h == 50; }));
}

TEST(rasterising_a_gun_gives_the_same_pixels_whatever_was_rasterised_before) {
    // The rasteriser keeps its sample buffers between calls (not cleared): what an earlier, different model left in
    // them must not show through.
    m3::Camera cam;
    cam.f = 782;
    cam.cx = 600;
    cam.cy = 400;
    m3::Light light;
    light.perPixel = true;
    m3::RasterClip clip;
    clip.alwaysSupersample = true;
    auto shot = [&](int weapon) {
        gunmodel::Params p;
        p.weapon = weapon;
        const gunmodel::Result gun = gunmodel::build(p);
        const gunmodel::Pose hp = gunmodel::hipPose(weapon);
        const m3::Xform xf = gunmodel::tiltedPose(hp.pitch, hp.yaw, 0, hp.pos, gunmodel::reloadTilt(weapon, 0));
        m3::RasterOut out;
        m3::rasterize(gun.model, xf, cam, light, 1200, 800, nullptr, 1.0, out, clip);
        return out;
    };
    const m3::RasterOut first = shot(loadout::M4);
    shot(loadout::M9);
    const m3::RasterOut again = shot(loadout::M4);
    CHECK(first.w > 0 && first.h > 0);
    CHECK(first.x0 == again.x0 && first.y0 == again.y0 && first.w == again.w && first.h == again.h);
    CHECK(first.rgba == again.rgba);
}

// ============================================================
// THE OUTSIDE
// ============================================================

TEST(outside_surrounds_every_layout) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        for (uint64_t seed : {1ull, 6ull}) {
            Rng r1(seed), r2(seed);
            const MapLayout L = MapGenerator::generate(r1, layout);
            const MapLayout L2 = MapGenerator::generate(r2, layout);
            // Same seed, same map.
            CHECK(L.walls.size() == L2.walls.size() && L.spawn.x == L2.spawn.x && L.spawn.y == L2.spawn.y);
            const IRect& c = L.compound;
            CHECK_MSG(c.width > 0 && c.height > 0, "layout %d", layout);
            // Open country on every side, and a deep field on one.
            CHECK(c.x >= 1000 && c.y >= 1000 && L.width - c.x - c.width >= 1000 && L.height - c.y - c.height >= 1000);
            const int margins[4] = {c.y, L.width - c.x - c.width, L.height - c.y - c.height, c.x};
            CHECK_MSG(margins[L.fieldSide] > 2000, "layout %d field %d", layout, L.fieldSide);
            CHECK(L.baseZone == ZoneType::Field && !L.zones.empty() && L.zones[0].r.x == c.x && L.zones[0].r.width == c.width);
            int fieldTrucks = 0, fieldCabins = 0;
            for (size_t i = 0; i < L.walls.size(); ++i) {
                if (L.wallMat[i] == WallMat::Car && (L.wallTint[i] & kTintTruck)) {
                    ++fieldTrucks;
                    CHECK(!c.intersects(L.walls[i]));
                }
                if (L.wallMat[i] == WallMat::Container && (L.wallTint[i] & kTintSiteCabin)) {
                    ++fieldCabins;
                    CHECK(!c.intersects(L.walls[i]));
                    CHECK(L.walls[i].width == 480 && L.walls[i].height == 216);
                }
            }
            CHECK_MSG(fieldTrucks == 1, "layout %d seed %llu: %d parked field trucks", layout,
                      static_cast<unsigned long long>(seed), fieldTrucks);
            CHECK_MSG(fieldCabins <= 1, "layout %d seed %llu: %d field offices", layout,
                      static_cast<unsigned long long>(seed), fieldCabins);
            // The start is outside, out in the field half of the map.
            CHECK_MSG(!c.contains(L.spawn.x, L.spawn.y), "layout %d", layout);
            const double toField[4] = {L.spawn.y, L.width - L.spawn.x, L.height - L.spawn.y, L.spawn.x};
            CHECK_MSG(toField[L.fieldSide] < 1000, "layout %d spawn %.0f %.0f", layout, L.spawn.x, L.spawn.y);
            // A staged map's first section takes in the start.
            if (!L.stages.empty()) {
                CHECK_MSG(L.stages[0].area.contains(L.spawn.x, L.spawn.y), "layout %d", layout);
            }
            // Mountains seal the whole map edge: tall rock over every point a few units in.
            auto rockAt = [&](double x, double y) {
                for (size_t i = 0; i < L.walls.size(); i++) {
                    if (L.wallMat[i] == WallMat::Rock && L.wallHeight[i] >= 1.4f && L.walls[i].contains(x, y)) {
                        return true;
                    }
                }
                return false;
            };
            bool sealed = true;
            for (int x = 5; x < L.width - 5 && sealed; x += 97) {
                sealed = rockAt(x, 5) && rockAt(x, L.height - 6);
            }
            for (int y = 5; y < L.height - 5 && sealed; y += 97) {
                sealed = sealed && rockAt(5, y) && rockAt(L.width - 6, y);
            }
            CHECK_MSG(sealed, "layout %d", layout);
            // Cover out in the country: bushes, trees and rocks; and at least two vantage ledges you can jump up on.
            int bushes = 0, trees = 0, ledges = 0;
            for (size_t i = 0; i < L.walls.size(); i++) {
                const IRect& w = L.walls[i];
                if (c.intersects(w)) {
                    continue;
                }
                bushes += L.wallMat[i] == WallMat::Hedge;
                trees += L.wallMat[i] == WallMat::Tree;
                ledges += L.wallMat[i] == WallMat::Rock && L.wallHeight[i] >= 0.55f && L.wallHeight[i] <= bal::PERCH_MAX;
            }
            CHECK_MSG(bushes > 20 && trees > 5 && ledges >= 2, "layout %d: %d bushes %d trees %d ledges", layout, bushes, trees, ledges);
            // Nothing out there blocks a body right against the perimeter: a walk all round the outside.
            const IRect band{c.x - 300, c.y - 300, c.width + 600, c.height + 600};
            for (size_t i = 0; i < L.walls.size(); i++) {
                const IRect& w = L.walls[i];
                if (!c.intersects(w) && band.intersects(w)) {
                    CHECK_MSG(false, "layout %d: wall %zu crowds the perimeter", layout, i);
                    break;
                }
            }
        }
    }
}

TEST(perimeter_wall_cannot_be_jumped_but_ledges_see_over_it) {
    Rng r(3);
    const MapLayout L = MapGenerator::generate(r, 0);
    const IRect& c = L.compound;
    int perimeter = 0;
    for (size_t i = 0; i < L.walls.size(); i++) {
        const IRect& w = L.walls[i];
        if (L.wallMat[i] == WallMat::Concrete && ((w.y == c.y && w.height == 30) || (w.x == c.x && w.width == 30))) {
            perimeter++;
            // A standing jump peaks at 3^2 / (2 * 7) of a wall: the perimeter is higher than that.
            CHECK(L.wallHeight[i] > 9.0 / 14.0);
            // From a ledge (PERCH_MAX) the gun clears it.
            CHECK(0.47 + bal::PERCH_MAX + 0.03 > L.wallHeight[i] || L.wallHeight[i] > 0.99f);
        }
    }
    CHECK(perimeter >= 4);
}

TEST(outside_start_reaches_the_compound_and_guards_walk_the_wall) {
    for (int layout = 0; layout < MapGenerator::kLayoutCount; layout++) {
        GameTest t(layout, 4, true);
        const IRect c = t.compoundRect();
        CHECK(c.width > 0);
        const Player& p = t.player();
        CHECK_MSG(!c.contains(p.x, p.y), "layout %d: starts inside the compound", layout);
        NavGrid& nav = t.nav();
        const int main = nav.largestComponent();
        CHECK_MSG(nav.componentAt(p.x, p.y) == main, "layout %d", layout);
        // The compound's open floor is on the same walkable area as the start: you can walk in.
        int inside = 0, insideMain = 0;
        for (int x = c.x + 100; x < c.x + c.width - 100; x += 211) {
            for (int y = c.y + 100; y < c.y + c.height - 100; y += 211) {
                if (t.isFree(x, y, 30)) {
                    inside++;
                    insideMain += nav.componentAt(x, y) == main;
                }
            }
        }
        CHECK_MSG(insideMain * 2 > inside, "layout %d: %d of %d", layout, insideMain, inside);
        // Soldiers: the garrison inside, a few guards outside on no stage.
        int in = 0, out = 0;
        for (const Enemy& e : t.enemies()) {
            if (e.dead) {
                continue;
            }
            if (c.contains(e.x, e.y)) {
                in++;
            } else {
                out++;
                CHECK(e.stage == -1);
            }
        }
        CHECK_MSG(in >= bal::ENEMY_COUNT && out >= 1 && out <= 6, "layout %d: %d in %d out", layout, in, out);
    }
}

TEST(standing_on_a_ledge_shows_your_head_over_low_cover) {
    GameTest t;
    t.setMap({});
    const double ground = t.headHeight();
    t.player().jumpH = 0.6;
    CHECK(t.headHeight() > ground + 0.5);
}



// ---- W01: OGRE coordinate, winding and projection rules (platform/ogre/OgreSpace.h)
namespace {
double ogreDot(const ogrespace::V3& a, const ogrespace::V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}

TEST(ogre_space_maps_game_z_up_to_ogre_y_up_without_mirroring) {
    const ogrespace::V3 p = ogrespace::toOgre(1, 2, 3);
    CHECK(p.x == 1 && p.y == 3 && p.z == 2);
    // The legacy camera's screen right at yaw 0 is game +y. OGRE's camera right is +X local; looking down
    // OGRE +X with +Y up, right is OGRE +Z, which must be game +y (no left-right mirror).
    w3d::View v;
    v.yaw = 0;
    v.pitch = 0;
    const ogrespace::Basis b = ogrespace::cameraBasis(v);
    CHECK(std::abs(b.right.z - 1) < 1e-6 && std::abs(b.up.y - 1) < 1e-6 && std::abs(b.back.x + 1) < 1e-6);
}

TEST(ogre_space_camera_basis_is_a_proper_rotation_for_any_yaw_and_pitch) {
    for (double yaw : {-2.9, -1.0, 0.0, 0.6, 2.2}) {
        for (double pitch : {-1.2, -0.3, 0.0, 0.5, 1.3}) {
            w3d::View v;
            v.yaw = yaw;
            v.pitch = pitch;
            const ogrespace::Basis b = ogrespace::cameraBasis(v);
            const ogrespace::V3 c = ogrespace::cross(b.right, b.up);
            CHECK_MSG(ogreDot(c, b.back) > 0.999999, "yaw %g pitch %g", yaw, pitch);   // det +1
            CHECK(std::abs(ogreDot(b.right, b.up)) < 1e-6 && std::abs(ogreDot(b.up, b.back)) < 1e-6);
            // Forward (-back) is the legacy forward, mapped.
            const ogrespace::V3 fwd = ogrespace::toOgre(std::cos(yaw) * std::cos(pitch),
                                                        std::sin(yaw) * std::cos(pitch), std::sin(pitch));
            CHECK(ogreDot(fwd, b.back) < -0.999999);
        }
    }
}

TEST(ogre_lean_matches_clockwise_canvas_transform) {
    w3d::View v;
    v.yaw = 0.2;
    v.pitch = -0.1;
    double x, y;
    CHECK(w3d::project(v, 120, 46, 10, x, y));
    for (double roll : {-0.1, 0.1}) {
        v.roll = roll;
        v.rollZoom = std::cos(roll) + 1.5 * std::abs(std::sin(roll));
        const double dx = x - v.cx, dy = y - v.cy;
        const double wantX = v.cx + v.rollZoom * (dx * std::cos(roll) - dy * std::sin(roll));
        const double wantY = v.cy + v.rollZoom * (dx * std::sin(roll) + dy * std::cos(roll));
        double ox, oy, hx, hy;
        CHECK(ogrespace::ogrePixel(v, 120, 46, 10, ox, oy));
        CHECK(w3d::project(v, 120, 46, 10, hx, hy));
        CHECK(std::hypot(ox-wantX, oy-wantY) < 1e-8);
        CHECK(std::hypot(hx-wantX, hy-wantY) < 1e-8);
    }
}

TEST(ogre_space_projects_like_the_legacy_pinhole) {
    w3d::View v;
    v.w = 1200;
    v.h = 800;
    v.focal = 781.935;
    v.cx = 640;   // off-centre axis
    v.cy = 380;
    v.ex = 100;
    v.ey = 200;
    v.ez = 50;
    v.yaw = 0.6;
    v.pitch = -0.2;
    const ogrespace::Extents e = ogrespace::extents(v);
    CHECK(std::abs(e.left + 640 / 781.935) < 1e-9 && std::abs(e.right - 560 / 781.935) < 1e-9);
    CHECK(std::abs(e.top - 380 / 781.935) < 1e-9 && std::abs(e.bottom + 420 / 781.935) < 1e-9);
    // A point projected through the OGRE camera (basis + extents) lands on the legacy pixel.
    const double pts[][3] = {{400, 500, 60}, {300, 150, 10}, {500, 420, 140}};
    for (const auto& p : pts) {
        double lx, ly;
        CHECK(ogrespace::legacyPixel(v, p[0], p[1], p[2], lx, ly));
        double ox, oy;
        CHECK(ogrespace::ogrePixel(v, p[0], p[1], p[2], ox, oy));
        CHECK_MSG(std::abs(lx - ox) < 1e-6 && std::abs(ly - oy) < 1e-6, "%g,%g vs %g,%g", lx, ly, ox, oy);
    }
    // Straight ahead lands on (cx, cy).
    double ax, ay;
    CHECK(ogrespace::legacyPixel(v, v.ex + 100 * std::cos(0.6) * std::cos(-0.2), v.ey + 100 * std::sin(0.6) * std::cos(-0.2),
                                 v.ez + 100 * std::sin(-0.2), ax, ay));
    CHECK(std::abs(ax - 640) < 1e-6 && std::abs(ay - 380) < 1e-6);
    CHECK(std::abs(ogrespace::fovY(v) - 2 * std::atan(400 / 781.935)) < 1e-12);
}

TEST(ogre_space_orients_each_triangle_by_its_normals_and_drops_degenerates) {
    w3d::MeshData m;
    const float up[3] = {0, 0, 1};
    const float a[3] = {0, 0, 0}, b[3] = {10, 0, 0}, c[3] = {10, 10, 0}, d[3] = {0, 10, 0};
    m.quad(a, b, c, d, up, 0xffffff, w3d::kConcrete);
    m.quad(a, d, c, b, up, 0xffffff, w3d::kConcrete);   // same face, opposite winding
    const uint32_t base = static_cast<uint32_t>(m.v.size());
    m.v.push_back(m.v[0]);
    m.v.push_back(m.v[0]);
    m.v.push_back(m.v[1]);
    m.idx.insert(m.idx.end(), {base, base + 1, base + 2});   // zero area
    ogrespace::OrientStats s;
    const std::vector<uint32_t> out = ogrespace::orient(m, s);
    CHECK(out.size() == 12 && s.degenerate == 1);
    CHECK(s.flipped == 2);
    for (size_t i = 0; i < out.size(); i += 3) {
        const w3d::Vert &p = m.v[out[i]], &q = m.v[out[i + 1]], &r = m.v[out[i + 2]];
        const ogrespace::V3 g = ogrespace::cross(ogrespace::toOgre(q.x - p.x, q.y - p.y, q.z - p.z),
                                                 ogrespace::toOgre(r.x - p.x, r.y - p.y, r.z - p.z));
        CHECK(ogreDot(g, ogrespace::toOgre(0, 0, 1)) > 0);   // counter-clockwise seen from the normal's side
    }
}

TEST(ogre_axis_fixture_checker_accepts_the_legacy_picture_and_rejects_a_mirror) {
    const w3d::View v = axisfixture::view();
    // Paint each box's expected silhouette box (2x scale, as the HiDPI capture is) and check it.
    auto paint = [&](bool mirrored) {
        platform::Image image{2400, 1600, std::vector<uint8_t>(size_t(2400) * 1600 * 4, 30)};
        for (const auto& b : axisfixture::boxes()) {
            axisfixture::Rect r;
            CHECK(axisfixture::expected(v, b, r));   // every box is fully in view
            if (mirrored) {
                const double x0 = r.x0;
                r.x0 = v.w - r.x1;
                r.x1 = v.w - x0;
            }
            for (int y = int(std::ceil(r.y0 * 2)); y < int(r.y1 * 2); ++y)
                for (int x = int(std::ceil(r.x0 * 2)); x < int(r.x1 * 2); ++x) {
                    uint8_t* p = &image.pixels[(size_t(y) * 2400 + x) * 4];
                    p[0] = uint8_t(b.rgb >> 16);
                    p[1] = uint8_t(b.rgb >> 8);
                    p[2] = uint8_t(b.rgb);
                }
        }
        return image;
    };
    std::string report;
    CHECK_MSG(axisfixture::check(paint(false), report), "%s", report.c_str());
    report.clear();
    CHECK(!axisfixture::check(paint(true), report));
}

// ---- W02: the static world split into per-datablock groups (platform/ogre/WorldGroups.h)
TEST(ogre_world_groups_keep_every_triangle_vertex_and_bound_of_the_level) {
    for (int layout : {0, 5}) {
        GameTest t(layout, 1);
        w3d::MeshData m;
        CHECK(t.syncStaticMeshInto(m));
        w3d::MeshData again;
        CHECK(!t.syncStaticMeshInto(again));   // unchanged level: nothing is re-sent
        worldgroups::Stats s;
        const auto groups = worldgroups::split(m, s);
        CHECK(s.sourceTriangles == m.idx.size() / 3 && s.triangles + s.degenerate == s.sourceTriangles);
        // Every source vertex a kept triangle uses is in its group once; bounds match the mapped source.
        size_t tris = 0;
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (const auto& [name, g] : groups) {
            CHECK(!g.idx.empty() && g.idx.size() % 3 == 0);
            tris += g.idx.size() / 3;
            for (uint32_t i : g.idx) CHECK(i < g.verts.size());
            for (int c = 0; c < 3; ++c) {
                lo[c] = std::min(lo[c], g.lo[c]);
                hi[c] = std::max(hi[c], g.hi[c]);
            }
            CHECK(name.rfind("world/", 0) == 0);
            CHECK(name.find("unregistered-layer") == std::string::npos);
        }
        CHECK(tris == s.triangles);
        float slo[3] = {1e30f, 1e30f, 1e30f}, shi[3] = {-1e30f, -1e30f, -1e30f};
        for (uint32_t i : m.idx) {
            const w3d::Vert& v = m.v[i];
            const ogrespace::V3 p = ogrespace::toOgre(v.x, v.y, v.z);
            const float q[3] = {float(p.x), float(p.y), float(p.z)};
            for (int c = 0; c < 3; ++c) {
                slo[c] = std::min(slo[c], q[c]);
                shi[c] = std::max(shi[c], q[c]);
            }
        }
        for (int c = 0; c < 3; ++c) CHECK_MSG(lo[c] == slo[c] && hi[c] == shi[c], "layout %d axis %d", layout, c);
        CHECK(groups.count("world/glass") && groups.count("world/foliage"));
        CHECK_MSG(s.triangles <= 500000, "layout %d: %zu triangles", layout, s.triangles);   // R12f budget
        std::printf("    layout %d: %zu groups, %zu triangles, %zu reoriented, %zu undecided, %zu degenerate, %zu mixed\n",
                    layout, groups.size(), s.triangles, s.flipped, s.undecided, s.degenerate, s.mixedMaterial);
    }
}

// ---- W03: rebuilds after destruction, and the per-frame dynamic mesh
TEST(ogre_world_resends_the_level_after_a_pane_breaks_and_sends_doors_every_frame) {
    GameTest t(0, 1);
    auto glassTriangles = [](const w3d::MeshData& m) {
        worldgroups::Stats s;
        const auto groups = worldgroups::split(m, s);
        const auto it = groups.find("world/glass");
        return it == groups.end() ? size_t(0) : it->second.idx.size() / 3;
    };
    w3d::MeshData before, after;
    CHECK(t.syncStaticMeshInto(before));
    t.game.shatterEveryOtherPane();
    CHECK(t.syncStaticMeshInto(after));   // the broken panes change the level: it is sent again
    CHECK_MSG(glassTriangles(after) < glassTriangles(before), "%zu glass triangles before, %zu after",
              glassTriangles(before), glassTriangles(after));
    w3d::MeshData doors;
    t.syncDynamicMeshInto(doors);
    CHECK(!doors.idx.empty() && doors.idx.size() % 3 == 0);
    w3d::MeshData again;
    t.syncDynamicMeshInto(again);   // sent every frame, the same while nothing moves
    CHECK(again.idx.size() == doors.idx.size() && again.v.size() == doors.v.size());
}

// ---- W03b: the grouping checked against an independent pass over the source triangles
TEST(ogre_world_groups_match_an_independent_count_and_position_checksum_per_key) {
    for (int layout : {0, 4, 5}) {
        GameTest t(layout, 1);
        w3d::MeshData m;
        CHECK(t.syncStaticMeshInto(m));
        const worldgroups::Reference ref = worldgroups::reference(m);
        worldgroups::Stats s;
        const auto groups = worldgroups::split(m, s);
        // Only triangles of exactly zero area are dropped.
        CHECK_MSG(s.degenerate == ref.zeroArea, "layout %d: %zu dropped, %zu of zero area", layout, s.degenerate,
                  ref.zeroArea);
        CHECK(groups.size() == ref.keys.size());
        for (const auto& [name, g] : groups) {
            const auto it = ref.keys.find(name);
            CHECK_MSG(it != ref.keys.end(), "%s not in the reference", name.c_str());
            if (it == ref.keys.end()) continue;
            const worldgroups::Checksum c = worldgroups::checksum(g.verts, g.idx);
            CHECK_MSG(c.triangles == it->second.triangles, "%s: %zu vs %zu triangles", name.c_str(), c.triangles,
                      it->second.triangles);
            CHECK_MSG(std::abs(c.sum - it->second.sum) <= 1e-9 * it->second.magnitude, "%s: checksum %.6f vs %.6f",
                      name.c_str(), c.sum, it->second.sum);
        }
    }
}

// ---- W03c: orientation edge cases and a door that actually moves
namespace {
w3d::MeshData oneTriangle(const float (&p)[3][3], const float (&n)[3][3]) {
    w3d::MeshData m;
    for (int i = 0; i < 3; ++i) {
        w3d::Vert v{};
        v.x = p[i][0], v.y = p[i][1], v.z = p[i][2];
        v.nx = n[i][0], v.ny = n[i][1], v.nz = n[i][2];
        v.modelTex = -1;
        m.v.push_back(v);
    }
    m.idx = {0, 1, 2};
    return m;
}
} // namespace

TEST(ogre_space_keeps_thin_and_tiny_triangles_and_counts_undecided_windings) {
    const float up[3][3] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    // A sliver far from the origin: 900 units long, 0.05 wide, at x ~ 9000. Visible: kept.
    const float sliver[3][3] = {{9000, 9000, 0}, {9900, 9000, 0}, {9900, 9000.05f, 0}};
    // A tiny triangle near the origin (0.002 units): kept.
    const float tiny[3][3] = {{1, 1, 0}, {1.002f, 1, 0}, {1.002f, 1.002f, 0}};
    // Collinear far from the origin: no area, dropped.
    const float line[3][3] = {{9000, 9000, 0}, {9100, 9000, 0}, {9200, 9000, 0}};
    for (const auto* p : {&sliver, &tiny}) {
        ogrespace::OrientStats s;
        CHECK(ogrespace::orient(oneTriangle(*p, up), s).size() == 3 && s.degenerate == 0 && s.undecided == 0);
    }
    ogrespace::OrientStats s;
    CHECK(ogrespace::orient(oneTriangle(line, up), s).empty() && s.degenerate == 1);
    // Normals that cancel out, or lie in the face's plane, cannot decide the winding: kept as given, counted.
    const float cancel[3][3] = {{0, 0, 1}, {0, 0, -1}, {0, 0, 0}};
    const float inPlane[3][3] = {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    const float flat[3][3] = {{0, 0, 0}, {10, 0, 0}, {10, 10, 0}};
    for (const auto* n : {&cancel, &inPlane}) {
        ogrespace::OrientStats u;
        const std::vector<uint32_t> out = ogrespace::orient(oneTriangle(flat, *n), u);
        CHECK(out == std::vector<uint32_t>({0, 1, 2}) && u.undecided == 1 && u.flipped == 0);
    }
}

TEST(ogre_world_dynamic_mesh_follows_a_door_as_it_opens) {
    GameTest t(0, 1);
    CHECK(t.doorCount() > 0);
    if (t.doorCount() == 0) return;
    size_t door = 0;
    while (door < t.doorCount() && (t.door(door).broken || t.door(door).open01 > 0)) ++door;
    CHECK(door < t.doorCount());
    w3d::MeshData shut, open;
    t.syncDynamicMeshInto(shut);
    t.door(door).open01 = 1;   // swung fully open
    t.syncDynamicMeshInto(open);
    CHECK(shut.idx.size() == open.idx.size());   // the same leaf, moved
    worldgroups::Stats a, b;
    const auto before = worldgroups::split(shut, a), after = worldgroups::split(open, b);
    double moved = 0;
    for (const auto& [name, g] : before) {
        const auto it = after.find(name);
        CHECK(it != after.end());
        if (it == after.end()) continue;
        moved += std::abs(worldgroups::checksum(g.verts, g.idx).sum - worldgroups::checksum(it->second.verts, it->second.idx).sum);
    }
    CHECK_MSG(moved > 1, "door leaf positions changed by %g", moved);
}

// ---- W04: material UVs, tangents and colours as the OGRE world uploads them (platform/ogre/WorldGroups.h)
TEST(ogre_world_vertices_project_uvs_and_tangents_like_the_legacy_shader) {
    // The legacy fragment shader's T and B for a normal (World3D.cpp main program).
    auto legacyTB = [](float nx, float ny, float nz, float* T, float* B) {
        const float ax = std::abs(nx), ay = std::abs(ny), az = std::abs(nz);
        if (az >= ax && az >= ay) { T[0] = 1, T[1] = 0, T[2] = 0, B[0] = 0, B[1] = 1, B[2] = 0; }
        else if (ax >= ay) { T[0] = 0, T[1] = 1, T[2] = 0, B[0] = 0, B[1] = 0, B[2] = -1; }
        else { T[0] = 1, T[1] = 0, T[2] = 0, B[0] = 0, B[1] = 0, B[2] = -1; }
    };
    const float normals[6][3] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (const auto& n : normals) {
        w3d::Vert v{};
        v.x = 310, v.y = 125, v.z = 40;
        v.nx = n[0], v.ny = n[1], v.nz = n[2];
        v.r = 10, v.g = 20, v.b = 30, v.a = 255;
        v.mat = w3d::kBrick;
        v.modelTex = -1;
        const worldgroups::GpuVert o = worldgroups::gpuVert(v);
        float T[3], B[3];
        legacyTB(n[0], n[1], n[2], T, B);
        // OGRE's bitangent: cross(N, T) * w, all in OGRE space; it must be the legacy B mapped.
        const ogrespace::V3 bo = ogrespace::cross({o.nx, o.ny, o.nz}, {o.tx, o.ty, o.tz});
        const ogrespace::V3 want = ogrespace::toOgre(B[0], B[1], B[2]), t = ogrespace::toOgre(T[0], T[1], T[2]);
        CHECK(o.tx == float(t.x) && o.ty == float(t.y) && o.tz == float(t.z));
        CHECK_MSG(std::abs(bo.x * o.tw - want.x) < 1e-6 && std::abs(bo.y * o.tw - want.y) < 1e-6 &&
                      std::abs(bo.z * o.tw - want.z) < 1e-6,
                  "normal %g %g %g", n[0], n[1], n[2]);
        // UV: the two in-plane coordinates of the legacy rule over the brick photo's size (62 units).
        const float s = w3d::kPhotoScale[w3d::kBrick];
        const float u = T[0] * v.x + T[1] * v.y + T[2] * v.z, vv = B[0] * v.x + B[1] * v.y + B[2] * v.z;
        CHECK(std::abs(o.u - u / s) < 1e-5 && std::abs(o.v - vv / s) < 1e-5);
        CHECK(o.r == 255 && o.g == 255 && o.b == 255 && o.a == 255);   // brick keeps the photo's own colour
    }
    w3d::Vert painted{};
    painted.nz = 1, painted.r = 200, painted.g = 100, painted.b = 50, painted.a = 255;
    painted.mat = w3d::kPlaster, painted.modelTex = -1;
    const worldgroups::GpuVert p = worldgroups::gpuVert(painted);
    CHECK(p.r == 200 && p.g == 100 && p.b == 50);   // painted plaster: the game's colour tints the grey photo
    w3d::Vert model = painted;
    model.modelTex = 3, model.u = 0.25f, model.v = 0.75f;
    const worldgroups::GpuVert m = worldgroups::gpuVert(model);
    CHECK(m.u == 0.25f && m.v == 0.75f && m.modelTex == 3 && m.r == 255 && m.g == 255 && m.b == 255);
    model.modelTex = -5, model.glow = 1;
    const auto cutout = worldgroups::gpuVert(model);
    CHECK(cutout.u == model.u && cutout.v == model.v && cutout.glow == 0);
    w3d::Vert card = painted;
    card.mat = w3d::kFoliage, card.glow = 0.4f, card.a = 51;
    const worldgroups::GpuVert c = worldgroups::gpuVert(card);
    CHECK(std::abs(c.u - 0.4f) < 1e-6 && std::abs(c.v - 0.2f) < 1e-6);   // leaf cards' own UVs
    CHECK(c.glow == 0 && c.a == 255);
    CHECK(m.detile < 0 && p.detile == 1 && c.detile == 0);
    CHECK(worldgroups::key(card) == "world/foliage");
    w3d::Vert lamp = painted;
    lamp.glow = 1;
    CHECK(worldgroups::key(lamp) == "world/mat/" + std::to_string(int(w3d::kPlaster)) + "+glow");
}

// ---- W13b: a triangle whose corners carry different materials takes legacy's provoking (last) corner's
TEST(ogre_world_mixed_material_triangles_follow_the_legacy_provoking_vertex) {
    // A wheel's side caps: a grey plastic hub centre (each triangle's first corner) fanned to a black rubber rim.
    // Legacy reads the material flat from the last corner (OpenGL's default), so the whole cap is rubber, and rubber's
    // photo ignores the vertex colour. The cap must not land in the plastic group with a white-to-grey colour.
    w3d::MeshData m;
    m.wheel(0, 0, 20, 20, 6, true, 12, 0x18181a, w3d::kRubber);
    worldgroups::Stats s;
    const auto groups = worldgroups::split(m, s);
    const std::string rubber = "world/mat/" + std::to_string(int(w3d::kRubber));
    CHECK_MSG(groups.size() == 1 && groups.count(rubber), "%zu groups", groups.size());
    CHECK(s.mixedMaterial == 24);   // 12 cap triangles a side
    for (const auto& [name, g] : groups) {
        for (const auto& v : g.verts) {
            CHECK_MSG(v.mat == float(w3d::kRubber) && v.r == 255 && v.g == 255 && v.b == 255, "%s: mat %g colour %d %d %d",
                      name.c_str(), v.mat, v.r, v.g, v.b);
        }
    }
    // The independent W03b reference keys triangles the same way.
    const worldgroups::Reference ref = worldgroups::reference(m);
    CHECK(ref.keys.size() == 1 && ref.keys.count(rubber) && ref.keys.at(rubber).triangles == s.triangles);
}

TEST(ogre_leaf_card_upload_keeps_all_uv_corners_and_clears_packed_channels) {
    const float center[] = {5, 10, 15}, u[] = {3, 0, 0}, v[] = {0, 2, 0};
    w3d::MeshData mesh;
    mesh.card(center, u, v, 0x66994d);
    worldgroups::Stats stats;
    auto groups = worldgroups::split(mesh, stats);
    const auto& card = groups.at("world/foliage");
    CHECK(stats.triangles == 2 && card.verts.size() == 4);
    for (const auto& corner : card.verts) {
        CHECK(corner.u == (corner.px > center[0] ? 1 : 0));
        CHECK(corner.v == (corner.pz > center[1] ? 1 : 0));
        CHECK(corner.glow == 0 && corner.a == 255);
    }
}

TEST(procedural_world_materials_preserve_legacy_albedo_relief_gloss_and_coverage) {
    constexpr size_t bytes = w3d::procedural::kTex * w3d::procedural::kTex * 4;
    std::vector<uint8_t> albedo(bytes), normal(bytes);
    for (auto mat : {w3d::kPlastic, w3d::kStuds, w3d::kLeaves, w3d::kWater, w3d::kFoliage}) {
        w3d::procedural::generate(mat, albedo.data(), normal.data());
        int lo = 255, hi = 0, minAlpha = 255, maxAlpha = 0;
        bool relief = false;
        for (size_t i = 0; i < bytes; i += 4) {
            lo = std::min(lo, int(albedo[i]));
            hi = std::max(hi, int(albedo[i]));
            minAlpha = std::min(minAlpha, int(albedo[i + 3]));
            maxAlpha = std::max(maxAlpha, int(albedo[i + 3]));
            // Plastic's small gradient only survives quantisation in the blue channel.
            relief |= normal[i] != 127 || normal[i + 1] != 127 || normal[i + 2] != 255;
        }
        CHECK_MSG(hi > lo && relief, "%s has colour and normal detail", w3d::kMatName[mat]);
        CHECK(minAlpha == (mat == w3d::kFoliage ? 0 : 255) && maxAlpha == 255);
        const int gloss = mat == w3d::kPlastic ? 114 : mat == w3d::kStuds ? 127 : mat == w3d::kWater ? 255 : 63;
        CHECK(normal[3] == gloss);
    }
}

TEST(ogre_painted_photo_albedo_is_grey_detail_around_0_82_like_the_legacy_loader) {
    // Two pixels: luminances 0.2 and 0.6 -> mean 0.4, k = min(0.82 / 0.4, 1.5) = 1.5.
    const uint8_t in[8] = {51, 51, 51, 9, 153, 153, 153, 9};
    const std::vector<uint8_t> out = matimages::paintedAlbedo(in, 2);
    const float l0 = 0.82f + (0.2f - 0.4f) * 1.5f, l1 = 0.82f + (0.6f - 0.4f) * 1.5f;   // 0.52, 1.12 -> 1
    CHECK(out[0] == out[1] && out[1] == out[2] && out[3] == 255);
    CHECK(std::abs(out[0] - l0 * 255) <= 1.5f);
    CHECK(out[4] == 255);   // clamped
    (void)l1;
}

TEST(ogre_material_board_shows_every_family_in_view_with_its_own_datablock) {
    w3d::MeshData m;
    const auto entries = materialboard::build(m, "assets");
    CHECK(entries.size() == size_t(w3d::kMatCount) + 3);   // 23 families, glow, a scanned model and a cutout
    const w3d::View v = materialboard::view();
    for (const auto& e : entries) {
        for (int corner = 0; corner < 8; ++corner) {
            double px, py;
            const bool ahead = ogrespace::legacyPixel(v, e.cx + (corner & 1 ? 30 : -30), e.cy + (corner & 2 ? 30 : -30),
                                                      e.cz + (corner & 4 ? 30 : -30), px, py);
            CHECK_MSG(ahead && px >= 0 && px <= v.w && py >= 0 && py <= v.h, "%s off screen", e.label.c_str());
        }
    }
    worldgroups::Stats s;
    const auto groups = worldgroups::split(m, s);
    for (int mat = 0; mat < w3d::kMatCount; ++mat) {
        w3d::Vert probe{};
        probe.mat = float(mat), probe.modelTex = -1;
        CHECK_MSG(groups.count(worldgroups::key(probe)), "no group for %s", w3d::kMatName[mat]);
    }
    w3d::Vert lamp{};
    lamp.mat = w3d::kPlastic, lamp.modelTex = -1, lamp.glow = 1;
    CHECK(groups.count(worldgroups::key(lamp)));
    bool model = false, cutout = false;
    for (const auto& [name, g] : groups) {
        model = model || name.rfind("world/model/", 0) == 0;
        cutout = cutout || name.rfind("world/model-cutout/", 0) == 0;
    }
    CHECK(model && cutout);
}

// ---- #169: ambient beds under everything, by time, weather, map and indoors
TEST(ambient_beds_follow_time_weather_and_indoors) {
    using namespace ambient;
    for (int time = 0; time < env::TIME_COUNT; ++time) {
        for (int weather = 0; weather < env::WEATHER_COUNT; ++weather) {
            for (const bool urban : {false, true}) {
                for (const double in : {0.0, 0.5, 1.0}) {
                    for (const double gust : {0.0, 1.0}) {
                        const auto l = levels({time, weather, urban, in, gust});
                        for (float v : l) CHECK(v >= 0.0f && v <= 1.0f);
                        // Something is always heard: no dead silence.
                        CHECK(*std::max_element(l.begin(), l.end()) > 0.05f);
                    }
                }
            }
        }
    }
    // Night: crickets and no birds; a clear day: birds and no crickets.
    const auto night = levels({env::NIGHT, env::CLEAR, false, 0, 0}), day = levels({env::DAY, env::CLEAR, false, 0, 0});
    CHECK(night[INSECTS] > 0.1f && night[BIRDS] == 0.0f);
    CHECK(day[BIRDS] > 0.1f && day[INSECTS] == 0.0f);
    // Rain and storms silence the birds; fog quiets the wind; a storm and a gust raise it.
    CHECK(levels({env::DAY, env::RAIN, false, 0, 0})[BIRDS] == 0.0f);
    CHECK(levels({env::DAY, env::FOG, false, 0, 0})[WIND] < day[WIND]);
    CHECK(levels({env::DAY, env::STORM, false, 0, 0})[WIND] > day[WIND]);
    CHECK(levels({env::DAY, env::CLEAR, false, 0, 1})[WIND] > day[WIND]);
    // The city is louder on the town, office and complex maps.
    CHECK(levels({env::DAY, env::CLEAR, true, 0, 0})[URBAN] > day[URBAN]);
    CHECK(urbanLayout(3) && urbanLayout(2) && urbanLayout(8) && !urbanLayout(0) && !urbanLayout(4));
    // Indoors: room tone rises, every outdoor bed drops.
    const auto inside = levels({env::DAY, env::CLEAR, false, 1, 0});
    CHECK(day[ROOM] == 0.0f && inside[ROOM] > 0.1f);
    for (int b : {WIND, BIRDS, URBAN}) CHECK(inside[b] < day[b] && inside[b] > 0.0f);

    // The game asks for them by where the player is, and the (silent) audio keeps what it was asked for.
    GameTest t(3, 2, false);
    t.setEnvironment(env::NIGHT, env::CLEAR);
    t.setIndoorMix(0);
    const auto out = t.ambientBeds();
    CHECK(out[INSECTS] > 0.1f && out[BIRDS] == 0.0f && out[URBAN] > levels({env::NIGHT, env::CLEAR, false, 0, 0})[URBAN]);
    t.setIndoorMix(1);
    CHECK(t.ambientBeds()[ROOM] > 0.1f && t.ambientBeds()[INSECTS] < out[INSECTS]);
    t.run(0.1);
    CHECK(t.audio.bedTarget(ROOM) > 0.0f);
}

// ---- W12c: the dirt track's paint, as the game writes it and as both renderers' isPath tests recognise it
TEST(path_paint_matches_both_renderers_path_predicates) {
    // Every path cell of a generated outside carries exactly w3d::kPathPaint (0xAABBGGRR).
    GameTest t(0, 9, false);
    const GameTest::Grids g = t.syncFloorGridsInto();
    const std::vector<uint8_t>& codes = t.paintCodes();
    const uint32_t want = uint32_t(w3d::kPathPaint[3]) << 24 | uint32_t(w3d::kPathPaint[2]) << 16 |
                          uint32_t(w3d::kPathPaint[1]) << 8 | w3d::kPathPaint[0];
    size_t paths = 0;
    CHECK(g.sent && g.paint.size() >= codes.size());
    for (size_t i = 0; i < codes.size() && i < g.paint.size(); ++i) {
        if (codes[i] != kPaintPath) continue;
        ++paths;
        CHECK_MSG(g.paint[i] == want, "path cell %zu painted %08x", i, g.paint[i]);
    }
    CHECK_MSG(paths > 60, "%zu path cells", paths);
    // A path cell with other ground on its +x side: where the soft edge shows (for captures).
    for (size_t i = 0; i + 1 < codes.size() && g.paintW > 0; ++i) {
        if (codes[i] == kPaintPath && codes[i + 1] != kPaintPath && (i + 1) % size_t(g.paintW) != 0) {
            std::printf("    layout 0 seed 9: path edge at x %.0f, y %.0f\n", (double(i % g.paintW) + 1) * g.paintCell,
                        (double(i / g.paintW) + 0.5) * g.paintCell);
            break;
        }
    }
    // The OGRE predicate names the same four values (to within its 0.002 tolerance, i.e. exactly). The classic
    // renderer softens the path as one of the soft paints (#186, soft_floor_paint_...).
    CHECK(w3d::isSoftPaint(want));
    for (const char* file : {"assets/ogre/hlms/DeadzoneWorld_piece_ps.metal"}) {
        std::ifstream in(file);
        const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const size_t at = src.find(file[0] == 's' ? "bool isPath(vec4 c)" : "bool dzIsPath(float4 c)");
        CHECK_MSG(at != std::string::npos, "%s: no path predicate", file);
        if (at == std::string::npos) continue;
        const std::string body = src.substr(at, src.find(';', at) - at);
        const char channel[4] = {'r', 'g', 'b', 'a'};
        for (int c = 0; c < 4; ++c) {
            const std::string term = std::string("c.") + channel[c] + " - " + std::to_string(w3d::kPathPaint[c]) + ".0 / 255.0";
            CHECK_MSG(body.find(term) != std::string::npos, "%s: predicate lacks \"%s\"", file, term.c_str());
        }
    }
}

// ---- #182: carpets are their own floor of the carpet material, not a flat tint in the paint grid
TEST(carpet_rects_merge_cells_and_bind_only_open_edges) {
    // An L of blue (3x2 block plus one cell below its left end) beside a sand cell, on a 6x4 grid.
    const int pw = 6, ph = 4;
    std::vector<uint8_t> p(pw * ph, kPaintNone);
    for (int y = 0; y < 2; ++y)
        for (int x = 1; x < 4; ++x) p[y * pw + x] = kPaintCarpetBlue;
    p[2 * pw + 1] = kPaintCarpetBlue;
    p[0 * pw + 4] = kPaintCarpetSand;
    const std::vector<w3d::CarpetRect> rs = w3d::carpetRects(p, pw, ph);
    CHECK(rs.size() == 3);   // the 3x2 block, the cell under it, the sand cell
    int cells = 0;
    for (const w3d::CarpetRect& r : rs) cells += (r.x1 - r.x0) * (r.y1 - r.y0);
    CHECK(cells == 8);
    CHECK(rs[0].x0 == 1 && rs[0].y0 == 0 && rs[0].x1 == 4 && rs[0].y1 == 2 && rs[0].code == kPaintCarpetBlue);
    // The block's +y edge is bound only over x 2..4: the blue cell below x 1 continues the rug.
    bool openBelow = false, sandSide = false;
    for (const w3d::CarpetEdge& e : rs[0].edges) {
        if (e.side == 2) openBelow = e.a == 2 && e.b == 4;
        if (e.side == 1) sandSide = e.a == 0 && e.b == 2;   // sand beside it is a different rug: bound
    }
    CHECK(openBelow && sandSide);
    CHECK(w3d::carpetRects(p, pw, ph + 1).empty());   // (a grid smaller than it says: nothing)
    // The paint grid no longer tints carpets; every other code it did paint is unchanged.
    CHECK(w3d::paintTexel(kPaintCarpetBlue, 0, 0) == 0 && w3d::paintTexel(kPaintCarpetSand, 3, 5) == 0);
    CHECK(w3d::paintTexel(kPaintWhite, 0, 0) != 0 && w3d::paintTexel(kPaintBlood, 0, 0) != 0);
}

TEST(office_carpets_are_carpet_material_floors) {
    GameTest t(3, 2, false);
    const std::vector<uint8_t>& codes = t.paintCodes();
    const int pw = t.mapWidth() / PAINT_CELL;
    const w3d::MeshData m = t.worldMesh();
    // Upward kCarpet quads just over the floor, in the carpet's colour, indexed by the cells they cover.
    std::vector<uint32_t> cover(codes.size(), 0);
    size_t rugVerts = 0;
    for (size_t k = 0; k + 2 < m.idx.size(); k += 3) {
        const w3d::Vert& a = m.v[m.idx[k]];
        if (a.mat != w3d::kCarpet || a.nz < 0.9f || a.z <= 0.0f || a.z >= 1.0f) continue;
        ++rugVerts;
        CHECK(a.paintSurface == w3d::PaintSurface::Floor);
        float x0 = a.x, x1 = a.x, y0 = a.y, y1 = a.y;
        for (int j = 1; j < 3; ++j) {
            const w3d::Vert& b = m.v[m.idx[k + j]];
            x0 = std::min(x0, b.x); x1 = std::max(x1, b.x); y0 = std::min(y0, b.y); y1 = std::max(y1, b.y);
        }
        const uint32_t rgb = uint32_t(a.r) << 16 | uint32_t(a.g) << 8 | a.b;
        for (int cy = int(y0) / PAINT_CELL; cy * PAINT_CELL < int(y1); ++cy)
            for (int cx = int(x0) / PAINT_CELL; cx * PAINT_CELL < int(x1); ++cx)
                if (a.z < 0.6f) cover[size_t(cy) * pw + cx] = rgb;   // (the rug itself, not its binding)
    }
    size_t carpets = 0;
    for (size_t i = 0; i < codes.size(); ++i) {
        if (!w3d::isCarpetPaint(codes[i])) continue;
        ++carpets;
        CHECK_MSG(cover[i] == w3d::carpetRgb(codes[i]), "carpet cell %zu: rug colour %06x", i, cover[i]);
    }
    CHECK_MSG(carpets > 20 && rugVerts > 0, "%zu carpet cells, %zu rug triangles", carpets, rugVerts);
}

// ---- #186: stains, cracks, puddles, gravel and grass are soft paint: no squares, no checkerboard
TEST(soft_floor_paint_is_the_translucent_kinds_and_has_no_per_cell_pattern) {
    for (int code = kPaintWhite; code <= kPaintScorch; ++code) {
        const bool soft = code == kPaintStain || code == kPaintScuff || code == kPaintCrack || code == kPaintGrass ||
                          code == kPaintGravel || code == kPaintPuddle || code == kPaintPath || code == kPaintScorch;
        CHECK_MSG(w3d::isSoftPaint(w3d::paintTexel(uint8_t(code), 3, 5)) == soft, "paint %d", code);
        if (soft) {   // one colour wherever it lies: the shader's noise varies it, not the cell index
            for (int cx = 0; cx < 6; ++cx)
                for (int cy = 0; cy < 6; ++cy)
                    CHECK_MSG(w3d::paintTexel(uint8_t(code), cx, cy) == w3d::paintTexel(uint8_t(code), 0, 0), "paint %d", code);
        }
    }
    CHECK(!w3d::isSoftPaint(w3d::paintTexel(kPaintNone, 0, 0)) && !w3d::isSoftPaint(w3d::paintTexel(kPaintBlood, 0, 0)));
    // The main program's isSoft test uses the same threshold.
    std::ifstream in("src/gfx/World3D.cpp");
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string term = "c.a < " + std::to_string(w3d::kSoftPaintMaxAlpha) + ".5 / 255.0";
    const size_t at = src.find("bool isSoft(vec4 c)");
    CHECK(at != std::string::npos && src.substr(at, src.find(';', at) - at).find(term) != std::string::npos);
}

// ---- W06: floor paint and zones for the OGRE world (Game::syncFloorGrids)
TEST(floor_contact_fades_away_from_a_wall_and_moves_with_it) {
    GameTest t;
    t.setMap({{640, 640, 24, 512}}, {}, ZoneType::Interior);
    const auto g = t.syncFloorGridsInto();
    const size_t i = 14 * g.zoneW + 10;
    CHECK((g.zones.at(i) >> 24) < (g.zones.at(i + 2) >> 24));
    CHECK((g.zones.at(i + 2) >> 24) == 255);
    t.setMap({{960, 640, 24, 512}}, {}, ZoneType::Interior);
    const auto moved = t.syncFloorGridsInto();
    CHECK((moved.zones.at(i) >> 24) == 255);
    CHECK((moved.zones.at(i + 5) >> 24) < 255);
}

TEST(ogre_floor_grids_stack_each_floor_without_bleeding_and_resend_only_on_change) {
    GameTest t(0, 1);
    const GameTest::Grids g = t.syncFloorGridsInto();
    CHECK(g.sent && g.paintW > 0 && g.paintH % 2 == 0 && g.zoneW > 0 && g.zoneH % 2 == 0);
    if (!g.sent || g.paintH < 2) return;
    const size_t half = size_t(g.paintW) * (g.paintH / 2), zhalf = size_t(g.zoneW) * (g.zoneH / 2);
    size_t painted = 0, codes = 0;
    for (size_t i = 0; i < half; ++i) painted += g.paint[i] >> 24 != 0;
    for (uint8_t c : t.paintCodes()) codes += c != 0;
    CHECK_MSG(painted > 0 && painted <= codes, "%zu painted texels for %zu paint cells", painted, codes);
    if (t.otherFloorDrawn() < 0) {
        // No other floor: its half is clear paint, and its zones repeat this floor's.
        for (size_t i = half; i < 2 * half; ++i) CHECK(g.paint[i] == 0);
        for (size_t i = 0; i < zhalf; ++i) CHECK(g.zones[zhalf + i] == g.zones[i]);
    }
    CHECK(!t.syncFloorGridsInto().sent);   // nothing changed: nothing re-sent
    // Upstairs, the ground below keeps its own paint in the lower half (the texels the ground floor sends as its
    // own), and nothing of it shows in this floor's upper half unless the upper floor paints the same cell.
    int checked = 0;
    for (int layout = 0; layout <= 8 && checked == 0; ++layout) {
        GameTest ground(layout, 1), up(layout, 1);
        if (!up.climbToUpperFloor() || up.otherFloorDrawn() < 0) continue;
        const GameTest::Grids gg = ground.syncFloorGridsInto(), u = up.syncFloorGridsInto();
        CHECK(u.sent && u.paintW == gg.paintW && u.paintH == gg.paintH && u.paint.size() == gg.paint.size());
        if (u.paint.size() != gg.paint.size()) continue;
        const size_t h = size_t(u.paintW) * (u.paintH / 2);
        CHECK(std::equal(u.paint.begin() + h, u.paint.end(), gg.paint.begin()));
        size_t upperOnly = 0, groundOnly = 0;
        for (size_t i = 0; i < h; ++i) {
            upperOnly += (u.paint[i] >> 24) != 0;
            groundOnly += (gg.paint[i] >> 24) != 0 && u.paint[i] != gg.paint[i];
        }
        CHECK_MSG(groundOnly > 0, "layout %d: the ground's paint shows upstairs", layout);
        std::printf("    layout %d: upper floor paints %zu cells; %zu ground cells stay in the lower half only\n",
                    layout, upperOnly, groundOnly);
        ++checked;
    }
    CHECK(checked == 1);
}

// ---- W07: the game's sun and sky light as OGRE lights (platform/ogre/WorldLighting.h)
TEST(ogre_cluster_lamps_use_game_positions_positive_reach_and_separate_room_and_street) {
    for (float radius : {-160.f, 160.f}) {
        auto lamp = worldlighting::lamp({30, 50, 12, radius, 1, 0.7f, 0.4f});
        CHECK(lamp.position.x == 30 && lamp.position.y == 12 && lamp.position.z == 50);
        CHECK(lamp.reach == 160 && lamp.indoor == (radius < 0));
    }
    CHECK(worldlighting::kMaxLamps == 32);
}

TEST(the_tone_curve_rolls_off_highlights_instead_of_clipping) {
    const float knee = static_cast<float>(bal::TONE_KNEE);
    CHECK(tonemap::apply(0.0f) == 0.0f);
    CHECK(tonemap::apply(-1.0f) == 0.0f);
    for (float x : {0.05f, 0.2f, 0.5f, knee}) {
        CHECK(std::abs(tonemap::apply(x) - x) < 1e-6f);   // the picture below the knee is unchanged
    }
    float prev = 0;
    for (int i = 1; i <= 4000; ++i) {
        const float x = i * 0.01f;
        const float y = tonemap::apply(x);
        CHECK(x < 3.0f ? y > prev : y >= prev);   // monotonic (strictly while float precision can show it)
        CHECK(x < 4.0f ? y < 1.0f : y <= 1.0f);    // approaches white, never past it
        prev = y;
    }
    // Continuous with the same slope at the knee.
    CHECK(std::abs((tonemap::apply(knee + 1e-3f) - tonemap::apply(knee)) / 1e-3f - 1.0f) < 0.01f);
    // Sunlit pale concrete (linear 1.0 to 2.0, all one white before) keeps visible steps between its shades.
    CHECK(tonemap::apply(1.5f) - tonemap::apply(1.0f) > 0.04f);
    CHECK(tonemap::apply(2.0f) - tonemap::apply(1.5f) > 0.01f);
    // Exposure scales the light before the curve.
    CHECK(std::abs(tonemap::apply(0.3f, 2.0f) - 0.6f) < 1e-6f);
    // The shader carries the same curve and knee.
    const std::string g = tonemap::glsl();
    CHECK(g.find("#define TONE_KNEE " + std::to_string(knee)) == 0);
    CHECK(g.find("uniform float uExposure;") != std::string::npos);
    CHECK(g.find("vec3 toneMap(vec3 c)") != std::string::npos);
    CHECK(g.find("exp(-(c - TONE_KNEE) / w)") != std::string::npos);
}

// The profile carries its format version (#519): this build's files read back as current, a file from before the
// version line still loads, and one from a newer build is played from but never written over.
TEST(the_profile_records_its_version_and_a_newer_one_is_not_overwritten) {
    const std::string path = "build/test_profile_version.txt";
    Profile p;
    p.money = 77;
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path) && q.fileVersion == Profile::kVersion && !q.fromNewerBuild() && q.money == 77);
    {
        std::ofstream out(path);
        out << "money 55\n";
    }
    CHECK(q.load(path) && q.fileVersion == 0 && !q.fromNewerBuild() && q.money == 55);
    {
        std::ofstream out(path);
        out << "profile_version " << (Profile::kVersion + 1) << "\nmoney 66\nsome_future_key 3\n";
    }
    CHECK(q.load(path) && q.fromNewerBuild() && q.money == 66);
    {
        GameOptions o = GameTest::options(0, 1, false);
        o.profilePath = path;
        Audio audio;
        Game game(audio, "assets", o);
        CHECK(game.profile().money == 66);
        game.profile().money = 1;
        game.saveProfile();
    }
    std::ifstream in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("some_future_key 3") != std::string::npos && text.find("money 66") != std::string::npos);
    std::remove(path.c_str());
}

TEST(world_exposure_follows_the_time_of_day) {
    float exposure[3] = {};
    for (int time : {0, 1, 2}) {
        GameOptions o = GameTest::options(0, 1, false);
        o.env.time = time;
        o.env.weather = env::CLEAR;
        Audio audio;
        Game game(audio, "assets", o);
        w3d::View v;
        game.worldView(v);
        exposure[time] = v.exposure;
        CHECK(v.exposure == tonemap::exposureFor(time));
    }
    CHECK(exposure[0] == static_cast<float>(bal::EXPOSURE_DAY));
    CHECK(exposure[2] == static_cast<float>(bal::EXPOSURE_NIGHT));
    CHECK(exposure[2] > exposure[0]);   // night is lifted a little so it does not crush to black
}

TEST(ogre_world_light_follows_the_games_time_of_day) {
    for (int time : {0, 1, 2}) {
        GameOptions o = GameTest::options(0, 1, false);
        o.env.time = time;
        o.env.weather = env::CLEAR;
        Audio audio;
        Game game(audio, "assets", o);
        w3d::View v;
        game.worldView(v);
        const worldlighting::Light l = worldlighting::fromView(v);
        // The light travels away from the sun: opposite the game's sun direction, mapped (W01).
        const double len = std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                     double(v.sunDir[2]) * v.sunDir[2]);
        const ogrespace::V3 sun = ogrespace::toOgre(v.sunDir[0] / len, v.sunDir[1] / len, v.sunDir[2] / len);
        CHECK(std::abs(l.direction.x + sun.x) < 1e-6 && std::abs(l.direction.y + sun.y) < 1e-6 &&
              std::abs(l.direction.z + sun.z) < 1e-6);
        for (int c = 0; c < 3; ++c) {
            CHECK(std::abs(l.sun[c] - std::pow(v.sunCol[c], 2.2f)) < 1e-5);
            CHECK(std::abs(l.upper[c] - std::pow(v.ambOut[c], 2.2f)) < 1e-5);
            CHECK(l.lower[c] <= l.upper[c]);
        }
        std::printf("    time %d: sun towards (%.2f %.2f %.2f) colour %.3f %.3f %.3f, sky %.3f %.3f %.3f\n", time,
                    v.sunDir[0], v.sunDir[1], v.sunDir[2], l.sun[0], l.sun[1], l.sun[2], l.upper[0], l.upper[1],
                    l.upper[2]);
    }
    // Day is brighter than dusk, dusk than night (sun luminance).
    auto sunLum = [](int time) {
        GameOptions o = GameTest::options(0, 1, false);
        o.env.time = time;
        o.env.weather = env::CLEAR;
        Audio audio;
        Game game(audio, "assets", o);
        w3d::View v;
        game.worldView(v);
        const worldlighting::Light l = worldlighting::fromView(v);
        return 0.2126f * l.sun[0] + 0.7152f * l.sun[1] + 0.0722f * l.sun[2];
    };
    CHECK(sunLum(0) > sunLum(1) && sunLum(1) > sunLum(2));
}

// ---- F01: the height fog the OGRE world pieces apply (platform/ogre/WorldFog.h)
TEST(ogre_height_fog_matches_the_legacy_formula_and_the_game_fog) {
    for (int weather = 0; weather < env::WEATHER_COUNT; ++weather) {
        GameOptions o = GameTest::options(0, 1, false);
        o.env.time = 0;
        o.env.weather = weather;
        Audio audio;
        Game game(audio, "assets", o);
        w3d::View v;
        game.worldView(v);
        const worldfog::Params p = worldfog::fromView(v);
        const env::Look look = env::look(o.env);
        // On a level line at eye height it is the fog the soldiers and veils use (env::Look::fogAmount).
        for (double d : {0.0, 200.0, 1500.0, 6000.0, 40000.0})
            CHECK(std::abs(worldfog::amount(p, float(d), 0) - look.fogAmount(d)) < 1e-4);
        // Thinner up high, thicker low down, never past the cap.
        CHECK(worldfog::amount(p, 3000, 600) < worldfog::amount(p, 3000, 0));
        CHECK(worldfog::amount(p, 3000, -80) > worldfog::amount(p, 3000, 0) ||
              worldfog::amount(p, 3000, 0) == p.max);
        CHECK(worldfog::amount(p, 1e7f, -80) <= p.max + 1e-6f);
        // The sun's direction is mapped like the light's (W01) and brightens the fog toward it by 0.45 x its colour.
        const ogrespace::V3 toward = p.sun;
        CHECK(std::abs(std::sqrt(ogrespace::dot(toward, toward)) - 1) < 1e-6);
        CHECK(std::abs(toward.y * std::sqrt(double(v.sunDir[0]) * v.sunDir[0] + double(v.sunDir[1]) * v.sunDir[1] +
                                            double(v.sunDir[2]) * v.sunDir[2]) - v.sunDir[2]) < 1e-5);
        float c[3], away[3];
        worldfog::colour(p, toward, c);
        worldfog::colour(p, {-toward.x, -toward.y, -toward.z}, away);
        for (int k = 0; k < 3; ++k) {
            CHECK(std::abs(c[k] - (v.fog[k] + 0.45f * v.sunCol[k])) < 1e-5);
            CHECK(std::abs(away[k] - v.fog[k]) < 1e-6);
        }
    }
    // The legacy formula, written out as World3D.cpp's kMainFs has it, at a few heights and distances.
    w3d::View v;
    v.ez = 85;
    v.fogPerUnit = 0.0006f;
    v.fogMax = 0.9f;
    const worldfog::Params p = worldfog::fromView(v);
    for (double rise : {-120.0, -40.0, 0.5, 30.0, 400.0, 2500.0}) {
        for (double dist : {50.0, 900.0, 4000.0}) {
            const double Hf = 260, zE = std::max(85.0, -50.0), zP = std::max(85.0 + rise, -50.0), dz = zP - zE;
            const double heightK = std::abs(dz) > 1 ? Hf * (std::exp(-zE / Hf) - std::exp(-zP / Hf)) / dz : std::exp(-zE / Hf);
            const double legacy = std::min(0.9, dist * double(v.fogPerUnit) * heightK / std::exp(-zE / Hf));
            CHECK(std::abs(worldfog::amount(p, float(dist), float(rise)) - legacy) < 1e-4);
        }
    }
    // The display-space mix: no fog leaves the colour; full fog gives the fog colour; sRGB round trips.
    for (float x : {0.0f, 0.002f, 0.2f, 0.5f, 1.0f}) CHECK(std::abs(worldfog::decode(worldfog::encode(x)) - x) < 1e-5);
    const float in[3] = {0.05f, 0.3f, 0.8f};
    float out[3];
    worldfog::apply(p, {0, 0, -1}, 0, in, out);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(out[k] - in[k]) < 1e-5);
    // The pass buffer's 12 floats: fog colour and density, sun and eye height, sun colour and the on switch.
    float buf[worldfog::kFloats + 1];
    buf[worldfog::kFloats] = -7;
    CHECK(worldfog::pack(p, true, buf) == buf + worldfog::kFloats && buf[worldfog::kFloats] == -7);
    CHECK(buf[3] == v.fogPerUnit && buf[7] == 85 && buf[11] == 1);
    worldfog::pack(p, false, buf);
    CHECK(buf[11] == 0);
}

// ---- F02a: the sky the OGRE world pieces draw (platform/ogre/WorldSky.h)
TEST(ogre_sky_matches_the_legacy_sky_formula) {
    w3d::View v;
    v.sunDir[0] = 0, v.sunDir[1] = 0.6f, v.sunDir[2] = 0.8f;
    v.time = 23456;
    const worldsky::Params p = worldsky::fromView(v);
    CHECK(std::abs(p.cloudTime - 3456) < 1e-2f);   // wrapped as legacy wraps uCloudTime
    CHECK(std::abs(p.sun.y - 0.8) < 1e-6 && std::abs(p.sun.z - 0.6) < 1e-6);   // W01: OGRE y is game z
    // Straight up: the top colour (a sky with no sun disc, stars or clouds in that direction).
    worldsky::Params plain = p;
    plain.sunDisc = 0;
    float c[3];
    // At the horizon the horizon colour, straight up the top colour, and below it toward the fog colour.
    worldsky::colour(plain, {1, 0, 0}, c);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(c[k] - v.skyHorizon[k]) < 1e-5);
    worldsky::colour(plain, {0, -1, 0}, c);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(c[k] - v.fog[k]) < 1e-5);
    // Just under the cloud line (rising 0.008): sqrt(0.008) of the way from the horizon to the top, as legacy's mix.
    const double r = 0.008;
    worldsky::colour(plain, {std::sqrt(1 - r * r), r, 0}, c);
    const float t = std::sqrt(float(r));
    for (int k = 0; k < 3; ++k) CHECK(std::abs(c[k] - (v.skyHorizon[k] + (v.skyTop[k] - v.skyHorizon[k]) * t)) < 1e-5);
    // Looking into the sun the disc adds 3.43 x its colour; with the disc off, nothing.
    float sun[3], off[3];
    worldsky::colour(p, p.sun, sun);
    worldsky::colour(plain, p.sun, off);
    for (int k = 0; k < 3; ++k) CHECK(std::abs(sun[k] - off[k] - 3.43f * v.sunCol[k]) < 1e-4);
    // Stars only with stars on, and only above the horizon.
    worldsky::Params night = plain;
    night.stars = 1;
    int stars = 0, below = 0;
    for (int i = 0; i < 20000; ++i) {
        const double a = i * 0.000314, e = 0.05 + (i % 97) * 0.009;
        const ogrespace::V3 up{std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)};
        const ogrespace::V3 down{up.x, -up.y, up.z};
        float n[3], d[3];
        worldsky::colour(night, up, n);
        worldsky::colour(plain, up, d);
        stars += n[0] > d[0] + 0.01f;
        worldsky::colour(night, down, n);
        worldsky::colour(plain, down, d);
        below += n[0] != d[0];
    }
    CHECK(stars > 20 && stars < 200 && below == 0);
    // The pass buffer's 12 floats and the box's group.
    float buf[worldsky::kFloats];
    CHECK(worldsky::pack(night, buf) == buf + worldsky::kFloats);
    CHECK(buf[3] == 1 && buf[7] == 0 && buf[8] == v.clouds && std::abs(buf[10] - 3456) < 1e-2f);
    w3d::Vert sky{};
    sky.mat = worldsky::kSky;
    CHECK(worldgroups::key(sky) == "world/sky");
}

// ---- F02b: clouds in the OGRE sky (platform/ogre/WorldSky.h)
TEST(ogre_sky_clouds_cover_more_when_overcast_and_drift_with_time) {
    w3d::View v;
    v.sunDisc = false;
    auto cover = [&](float clouds, float time, float& bright) {
        v.clouds = clouds;
        v.time = time;
        const worldsky::Params p = worldsky::fromView(v);
        worldsky::Params clear = p;
        int covered = 0, n = 0;
        bright = 0;
        for (int i = 0; i < 4000; ++i) {
            const double a = i * 0.0157, e = 0.2 + (i % 37) * 0.02;
            const ogrespace::V3 ray{std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)};
            float c[3], g[3];
            worldsky::colour(p, ray, c);
            // The same ray's gradient alone: its colour with the cloud cover forced away (clouds below the line).
            const float t = std::sqrt(float(ray.y));
            for (int k = 0; k < 3; ++k) g[k] = v.skyHorizon[k] + (v.skyTop[k] - v.skyHorizon[k]) * t;
            covered += std::abs(c[2] - g[2]) > 0.02f;
            bright += c[0] + c[1] + c[2];
            ++n;
        }
        bright /= n;
        (void)clear;
        return covered / double(n);
    };
    float b0, b1, b2;
    const double clear = cover(0.35f, 100, b0), overcast = cover(0.95f, 100, b1);
    CHECK(clear > 0.05 && overcast > clear + 0.2);
    // A minute later the same rays see different cloud (legacy drifts 0.006 and 0.002 per second on the cloud plane).
    v.clouds = 0.95f;
    v.time = 100;
    const worldsky::Params early = worldsky::fromView(v);
    v.time = 160;
    const worldsky::Params late = worldsky::fromView(v);
    int changed = 0;
    for (int i = 0; i < 500; ++i) {
        const double a = i * 0.0125, e = 0.3;
        const ogrespace::V3 ray{std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e)};
        float c0[3], c1[3];
        worldsky::colour(early, ray, c0);
        worldsky::colour(late, ray, c1);
        changed += std::abs(c0[0] - c1[0]) > 0.005f;
    }
    CHECK(changed > 100);
    (void)b2;
}

// Splashes stay where their drops landed (#58): turning or stepping does not move a splash, it only shows or hides it.
TEST(rain_splashes_stay_put_when_the_camera_turns_or_moves) {
    GameTest a(0, 1, false);
    a.setEnv(0, env::RAIN);
    std::vector<Game::RainRing> before, after;
    a.game.rainRings(before);
    CHECK(before.size() > 10);
    auto has = [](const std::vector<Game::RainRing>& v, const Game::RainRing& r) {
        for (const auto& o : v) {
            if (o.x == r.x && o.y == r.y && o.radius == r.radius) return true;
        }
        return false;
    };
    // Turn a little and step a little: every splash still in view is one that was there, in the same spot.
    a.player().angle += 0.15;
    a.player().x += 20;
    a.game.rainRings(after);
    int shared = 0;
    for (const auto& r : after) {
        const double ang = std::atan2(r.y - a.player().y, r.x - (a.player().x - 20));
        const double rr = std::hypot(r.x - (a.player().x - 20), r.y - a.player().y);
        const bool wasInView = std::fabs(normAng(ang - (a.player().angle - 0.15))) < a.viewFov() * 0.55 - 0.01 && rr > 61 && rr < 479;
        if (wasInView) {
            CHECK(has(before, r));
            ++shared;
        }
    }
    CHECK(shared > 5);
}

// ---- F02c: legacy's rain drops and splash rings as OGRE effect geometry (Game::appendRain)
TEST(ogre_rain_drops_and_rings_become_effect_geometry_out_of_doors) {
    auto make = [](int weather) {
        GameOptions o = GameTest::options(0, 1, false);
        o.env.time = 0;
        o.env.weather = weather;
        return o;
    };
    Audio audio;
    Game rain(audio, "assets", make(env::RAIN)), clear(audio, "assets", make(env::CLEAR));
    std::vector<Game::RainDrop> drops;
    std::vector<Game::RainRing> rings;
    rain.rainDrops(drops);
    rain.rainRings(rings);
    CHECK(drops.size() > 100 && rings.size() > 10);
    for (const auto& d : drops) CHECK(d.h >= 0 && d.h <= 2.8 && d.len > 0.05 && d.len < 0.1 && d.light >= 0.25);
    for (const auto& r : rings) CHECK(r.phase >= 0 && r.phase < 1 && r.radius >= 1.5 && r.radius <= 6.5);
    w3d::View view;
    rain.worldView(view);
    w3d::MeshData mesh, none;
    rain.appendRain(mesh, view);
    clear.appendRain(none, view);
    CHECK(none.v.empty());
    // One quad per streak whose drop is at least 30 units ahead; 14 per ring, one fan per fresh fleck.
    size_t ahead = 0;
    const double ca = std::cos(view.yaw), sa = std::sin(view.yaw);
    for (const auto& d : drops) ahead += (d.x - view.ex) * ca + (d.y - view.ey) * sa >= 30;
    CHECK(mesh.idx.size() >= 6 * (ahead + 14 * rings.size()));
    for (const auto& v : mesh.v) CHECK(int(v.mat + 0.5f) == w3d::kEffect && v.glow == 0);
    // Streaks hang between the drop's height and a frame's fall above it, never under the ground.
    for (const auto& v : mesh.v) CHECK(v.z > -1 && v.z < 3.0 * 170);
}

// ---- F02d/e: wet ground and lamp glow inputs for the OGRE world pieces (platform/ogre/WorldWet.h)
TEST(ogre_wet_ground_inputs_carry_every_lamp_and_the_puddles_stay_on_the_ground) {
    w3d::View v;
    v.wet = true;
    v.rain = 0.55f;
    v.fogGlow = 0.4f;
    for (int i = 0; i < 40; ++i) v.lights.push_back({float(i), float(2 * i), 150, i % 2 ? -300.0f : 450.0f, 1, 0.5f, 0.25f});
    std::vector<float> buf(worldwet::kFloats + 1, -9);
    CHECK(worldwet::pack(v, buf.data()) == buf.data() + worldwet::kFloats && buf.back() == -9);
    CHECK(buf[0] == 1 && buf[1] == 0.55f && buf[2] == 32 && buf[3] == 0.4f);   // legacy's 32-light limit
    CHECK(buf[4 + 4 * 5] == 5 && buf[4 + 4 * 5 + 1] == 10 && buf[4 + 4 * 5 + 3] == -300);   // room lights keep the sign
    CHECK(buf[4 + 4 * 32 + 4 * 7] == 1 && buf[4 + 4 * 32 + 4 * 7 + 2] == 0.25f);
    v.lights.resize(3);
    v.wet = false;
    worldwet::pack(v, buf.data());
    CHECK(buf[0] == 0 && buf[2] == 3 && buf[4 + 4 * 3 + 3] == 0);   // unused lamps cleared
    // Puddles: none off the ground, some but not everywhere on it, and the same as legacy's noise threshold.
    int wet = 0, dry = 0;
    for (int i = 0; i < 4000; ++i) {
        const float x = float(i % 80) * 37.0f, y = float(i / 80) * 41.0f;
        const float p = worldwet::puddle(x, y, 0.5f);
        CHECK(p >= 0 && p <= 1);
        CHECK(worldwet::puddle(x, y, 40) == 0 && worldwet::puddle(x, y, -5) == 0);
        wet += p > 0.5f;
        dry += p == 0;
    }
    CHECK(wet > 100 && dry > 1000);
}

// ---- F02f: mist banks and lamp dust reach the OGRE dynamic mesh as veils (Game::syncDynamicMesh)
TEST(ogre_mist_and_dust_veils_reach_the_dynamic_mesh) {
    struct Sink final : w3d::WorldMeshSink {
        size_t veils = 0, mist = 0;
        bool wantsWorldSprites() const override { return true; }
        void setStatic(const w3d::MeshData&) override {}
        void setDynamic(const w3d::MeshData& m) override {
            veils = mist = 0;
            for (const auto& v : m.v)
                if (int(v.mat + 0.5f) == w3d::kVeil) ++veils, mist += v.glow == 0;
        }
    };
    int layoutsWithMist = 0;
    for (int layout = 0; layout <= 8; ++layout) {
        for (int weather : {env::CLEAR, env::FOG}) {
            GameOptions o = GameTest::options(layout, 1, false);
            o.env.time = weather == env::FOG ? env::DUSK : env::DAY;
            o.env.weather = weather;
            Audio audio;
            Game game(audio, "assets", o);
            Sink sink;
            game.syncDynamicMesh(sink);
            if (weather == env::CLEAR) CHECK(sink.mist == 0);   // a clear day burns the mist off
            else if (sink.mist > 0) {
                ++layoutsWithMist;
                std::printf("    layout %d: %zu veil vertices (%zu mist)\n", layout, sink.veils, sink.mist);
            }
        }
    }
    CHECK(layoutsWithMist >= 1);
    {
        GameTest t(0, 1, false);
        CHECK(!t.mistBanks().empty());
        for (const auto& b : t.mistBanks()) std::printf("    layout 0 mist bank at (%.0f, %.0f), radius %.0f\n", b.x, b.y, b.r);
    }
    w3d::Vert v{};
    v.mat = w3d::kVeil;
    v.glow = 0.6f;
    CHECK(worldgroups::key(v) == "world/veil");
}

// ---- F04: the colour pipeline's reference ramp can tell a missing or doubled sRGB conversion (ColourRamp.h)
TEST(ogre_colour_ramp_tells_missing_and_doubled_conversions_apart) {
    CHECK(colourramp::value(0) == 0 && colourramp::value(colourramp::kSteps - 1) == 255);
    CHECK(colourramp::missing(128) == 188 && colourramp::doubled(128) == 55);
    for (int i = 1; i < colourramp::kSteps - 1; ++i) {
        const int v = colourramp::value(i);
        CHECK(colourramp::missing(v) >= v + 3 && colourramp::doubled(v) <= v - 1);
    }
    // Every world step lies inside the view, left to right, in the top half; the Canvas steps in the bottom part.
    const w3d::View view = colourramp::view();
    double last = -1;
    for (int i = 0; i < colourramp::kSteps; ++i) {
        float y0, y1, z0, z1;
        colourramp::square(i, y0, y1, z0, z1);
        double px, py;
        CHECK(ogrespace::ogrePixel(view, colourramp::kDistance, (y0 + y1) / 2, (z0 + z1) / 2, px, py));
        CHECK(px > last && px > 0 && px < view.w && py > 0 && py < view.h / 2);
        last = px;
        int x, y, w, h;
        colourramp::rect(i, x, y, w, h);
        CHECK(x >= 0 && x + w <= view.w && y > view.h / 2 && y + h <= view.h);
    }
    CHECK(colourramp::mesh().idx.size() == size_t(6 * colourramp::kSteps));
}

// ---- F05a: the lens pass's reference geometry and glare (platform/ogre/LensReference.h)
TEST(ogre_lens_reference_keeps_the_middle_darkens_the_corners_and_glares_round_bright_things) {
    platform::Image img{120, 80, std::vector<uint8_t>(120 * 80 * 4, 0)};
    for (int y = 0; y < 80; ++y)
        for (int x = 0; x < 120; ++x)
            for (int c = 0; c < 3; ++c) img.pixels[(size_t(y) * 120 + x) * 4 + c] = uint8_t((x * 2 + y + c * 40) % 256);
    const float aspect = 1.5f;
    // Identity: no distortion, fringe or vignette leaves every pixel as it was.
    lens::Params none;
    none.vigMax = 0;
    for (int y = 0; y < 80; y += 7)
        for (int x = 0; x < 120; x += 7) {
            float out[3];
            lensref::pixel(img, none, aspect, x, y, out);
            for (int c = 0; c < 3; ++c) CHECK(std::abs(out[c] * 255 - img.pixels[(size_t(y) * 120 + x) * 4 + c]) < 0.01f);
        }
    // The full lens: the middle stays put, the corners darken, the side edge midpoints keep their place (warp).
    const lens::Params full = lens::params(lens::LENS_FULL, 0, false, 0);
    float mid[3], corner[3], cornerFlat[3];
    lensref::pixel(img, full, aspect, 60, 40, mid);
    CHECK(std::abs(mid[1] * 255 - img.pixels[(size_t(40) * 120 + 60) * 4 + 1]) < 2.5f);
    lensref::pixel(img, full, aspect, 1, 1, corner);
    lensref::pixel(img, none, aspect, 1, 1, cornerFlat);
    CHECK(corner[1] < cornerFlat[1] * 0.9f || cornerFlat[1] < 0.05f);
    // Glare: a bright dot lifts its surroundings more than far corners; nothing bright, no glare.
    platform::Image dark{120, 80, std::vector<uint8_t>(120 * 80 * 4, 20)};
    auto chain0 = lensref::brightChain(dark, 120, 80);
    float g[3];
    lensref::glare(chain0, full, aspect, 120, 80, 60, 40, g);
    CHECK(g[0] == 0 && g[1] == 0 && g[2] == 0);
    for (int y = 36; y < 44; ++y)
        for (int x = 56; x < 64; ++x)
            for (int c = 0; c < 3; ++c) dark.pixels[(size_t(y) * 120 + x) * 4 + c] = 255;
    auto chain = lensref::brightChain(dark, 120, 80);
    float nearG[3], farG[3];
    lensref::glare(chain, full, aspect, 120, 80, 66, 40, nearG);
    lensref::glare(chain, full, aspect, 120, 80, 2, 2, farG);
    CHECK(nearG[1] > 2 * farG[1] && nearG[1] > 0.01f);
}

// ---- F05b: --hurt puts the hurt look and a drop on the lens, which the Metal lens now draws
TEST(hurt_screenshot_option_marks_the_lens_and_drains_the_picture) {
    GameTest t(0, 1, false);
    CHECK(!t.game.lensParams().injured());
    t.game.hurtForShot(60);
    const lens::Params p = t.game.lensParams();
    CHECK(p.injured() && p.drops >= 1 && p.desat > 0 && t.player().health == 40);
    t.game.hurtForShot(500);   // never kills
    CHECK(t.player().health == 1);
}

// ---- F05c: under night vision the lightning goes through the tube (lens::Params::flash), not over it
TEST(lightning_goes_through_the_night_vision_tube) {
    GameTest t(0, 1, false);
    t.setLightning(1.0);
    CHECK(t.game.lensParams().flash == 0);   // no goggles: over the picture, after the lens (F07c)
    CHECK(t.game.lensParams().flashOver > 0.2f);
    t.wearNvgOn();
    const lens::Params p = t.game.lensParams();
    CHECK(p.nvg && p.flash > 0.2f && p.flash <= 1.0f && p.flashOver == 0);
    t.setLightning(0);
    CHECK(t.game.lensParams().flash == 0);
}

// ---- 1.5: night-vision battery
TEST(nvg_battery_drains_recharges_flickers_and_gates_turn_on) {
    CHECK(std::fabs(nvgbat::step(1.0, true, bal::NVG_DRAIN_SECONDS / 2) - 0.5) < 1e-9);
    CHECK(nvgbat::step(1.0, true, 1e6) == 0.0);
    CHECK(std::fabs(nvgbat::step(0.0, false, bal::NVG_RECHARGE_SECONDS / 4) - 0.25) < 1e-9);
    CHECK(nvgbat::step(0.9, false, 1e6) == 1.0);
    CHECK(bal::NVG_RECHARGE_SECONDS > bal::NVG_DRAIN_SECONDS);   // slower to refill than to empty
    CHECK(!nvgbat::canTurnOn(0.0) && nvgbat::canTurnOn(0.5));
    CHECK(nvgbat::flicker(0.8, 3.3) == 1.0);
    double lo = 1.0;
    for (int i = 0; i < 600; i++) {
        const double f = nvgbat::flicker(0.05, i * 0.01);
        CHECK(f > 0 && f <= 1.0);
        lo = std::min(lo, f);
    }
    CHECK(lo < 0.7);
}

TEST(nvg_battery_runs_out_switches_off_and_refuses_until_charged) {
    GameTest t(0, 1, false);
    t.wearNvgOn();
    CHECK(t.nvgChargeNow() == 1.0);
    t.stepInjury(10.0);
    CHECK(std::fabs(t.nvgChargeNow() - (1.0 - 10.0 / bal::NVG_DRAIN_SECONDS)) < 1e-9);
    t.setNvgCharge(0.001);
    t.stepInjury(1.0);
    CHECK(!t.nvgIsOn() && t.nvgChargeNow() == 0.0);
    t.nvgToggle();
    CHECK(!t.nvgIsOn());   // dead: refuses
    t.stepInjury(bal::NVG_RECHARGE_SECONDS * 0.1);   // off: recharges
    CHECK(t.nvgChargeNow() > bal::NVG_MIN_ON);
    t.nvgToggle();
    CHECK(t.nvgIsOn());
    t.setNvgCharge(0.05);   // low: the tube dims and flickers
    float lo = 9;
    for (int i = 0; i < 300; i++) {
        t.stepInjury(0.0);
        lo = std::min(lo, t.game.lensParams().nvgGain);
    }
    CHECK(lo > 0);
}

// ---- F05d: --flashbang blinds the player (the white-out drawFlashOverlay paints on both paths)
TEST(flashbang_screenshot_option_blinds_the_player) {
    GameTest t(0, 1, false);
    t.game.moveToCenter();
    // Face a way with nothing (a parked car, a desk) in the 150 units to where it goes off.
    const double px = t.player().x, py = t.player().y;
    double clear = 0;
    for (int k = 0; k < 16; k++) {
        const double a = k * 3.14159265358979 / 8;
        bool open = true;
        for (size_t w = 0; w < t.walls().size() && open; w++) {
            for (int d = 0; d <= 16 && open; d++) {
                open = !(t.wallHeights()[w] > 0 && t.walls()[w].contains(px + std::cos(a) * d * 11, py + std::sin(a) * d * 11));
            }
        }
        if (open) {
            clear = a;
            break;
        }
    }
    t.placePlayer(px, py, clear);
    CHECK(t.player().blindT <= 0);
    t.game.flashbangForShot();
    CHECK(t.player().blindT > 0.5 && t.player().blindTotal >= t.player().blindT);
}

// ---- F05e: the old screen vignette and the aim focus as numbers a GPU renderer can draw
TEST(screen_vignette_and_aim_focus_follow_the_sights_and_the_lens) {
    GameTest t(0, 1, false);
    auto s = t.game.settings();
    s.lens = lens::LENS_OFF;
    t.game.setSettings(s);
    double r0, r1, a;
    CHECK(t.game.screenVignette(r0, r1, a));
    CHECK(std::abs(r0 - 0.62) < 1e-9 && std::abs(r1 - 1.38) < 1e-9 && std::abs(a - 120 / 255.0) < 1e-9);
    CHECK(t.game.aimFocusStrength() == 0);
    t.setAds(1);
    CHECK(t.game.screenVignette(r0, r1, a));
    CHECK(std::abs(r0 - 0.38) < 1e-9 && std::abs(r1 - 1.13) < 1e-9 && std::abs(a - 190 / 255.0) < 1e-9);
    CHECK(std::abs(t.game.aimFocusStrength() - 0.6) < 1e-9);
    s.lens = lens::LENS_FULL;   // the lens has its own vignette
    t.game.setSettings(s);
    CHECK(!t.game.screenVignette(r0, r1, a));
    s.lens = lens::LENS_OFF;
    t.game.setSettings(s);
    t.wearNvgOn();              // and the tube its round view
    CHECK(!t.game.screenVignette(r0, r1, a));
}

// ---- W09: the sun's shadow map layout (platform/ogre/ShadowPlan.h)
TEST(ogre_sun_shadow_splits_share_one_atlas_without_overlap) {
    CHECK(shadowplan::plan(0).splits == 0 && shadowplan::plan(0).atlasWidth == 0);
    for (int splits = 1; splits <= 4; ++splits) {
        const shadowplan::Plan p = shadowplan::plan(splits);
        CHECK(p.splits == splits && p.size[0] == 2048);
        for (int i = 0; i < splits; ++i) {
            CHECK(p.start[i][0] + p.size[i] <= p.atlasWidth && p.start[i][1] + p.size[i] <= p.atlasHeight);
            for (int j = 0; j < i; ++j) {
                const bool apart = p.start[i][0] >= p.start[j][0] + p.size[j] || p.start[j][0] >= p.start[i][0] + p.size[i] ||
                                   p.start[i][1] >= p.start[j][1] + p.size[j] || p.start[j][1] >= p.start[i][1] + p.size[i];
                CHECK_MSG(apart, "splits %d and %d overlap", i, j);
            }
        }
    }
    const shadowplan::Plan s12 = shadowplan::plan(3);   // S12: 2048 at (0,0), 1024 at (0,2048) and (1024,2048)
    CHECK(s12.start[1][0] == 0 && s12.start[1][1] == 2048 && s12.start[2][0] == 1024 && s12.start[2][1] == 2048);
    CHECK(s12.atlasWidth == 2048 && s12.atlasHeight == 3072);
    CHECK(shadowplan::plan(9).splits == 4);
}

// ---- W10: scanned models as instances (worldmodel::Recorder, WorldMeshSink::setModels)
TEST(ogre_instanced_models_put_back_the_same_triangles_the_baked_level_has) {
    for (int layout : {0, 5}) {
        GameTest baked(layout, 1), instanced(layout, 1);
        w3d::MeshData full, rest;
        std::vector<w3d::ModelPlacement> models;
        CHECK(baked.syncStaticMeshInto(full));
        CHECK(instanced.syncInstancedInto(rest, models));
        CHECK(!models.empty() && rest.idx.size() < full.idx.size());
        const size_t staticTriangles = rest.idx.size() / 3;
        // Bake the placements back in: the same triangles, per material key, as the baked level.
        for (const w3d::ModelPlacement& p : models)
            CHECK(worldmodel::append(rest, p.file, p.x0, p.y0, p.z0, p.x1, p.y1, p.z1, false, p.solidOnly, p.turns));
        const worldgroups::Reference a = worldgroups::reference(full), b = worldgroups::reference(rest);
        CHECK(a.zeroArea == b.zeroArea && a.keys.size() == b.keys.size());
        for (const auto& [key, c] : a.keys) {
            const auto it = b.keys.find(key);
            CHECK_MSG(it != b.keys.end() && it->second.triangles == c.triangles &&
                          std::abs(it->second.sum - c.sum) <= 1e-9 * c.magnitude,
                      "layout %d %s", layout, key.c_str());
        }
        // Repeated props: how many placements share a model and a size (one instanced mesh each).
        std::set<std::string> shapes;
        for (const auto& p : models)
            shapes.insert(p.file + "|" + std::to_string(int(p.solidOnly)) + "|" + std::to_string(std::lround((p.x1 - p.x0) * 100)) +
                          "x" + std::to_string(std::lround((p.y1 - p.y0) * 100)) + "x" +
                          std::to_string(std::lround((p.z1 - p.z0) * 100)));
        std::set<std::string> files;
        for (const auto& p : models) files.insert(p.file);
        std::printf("    layout %d: %zu placements of %zu model files (%zu file/size shapes); %zu of %zu triangles "
                    "instanced\n", layout, models.size(), files.size(), shapes.size(), full.idx.size() / 3 - staticTriangles,
                    full.idx.size() / 3);
    }
}

TEST(ogre_billboard_faces_the_camera_and_stands_on_its_floor) {
    w3d::MeshData mesh;
    w3d::billboard(mesh, 20, 30, -170, 8, 12, 1.57079632679, 0xffffff);
    CHECK(mesh.v.size() == 4 && mesh.idx.size() == 6);
    CHECK(mesh.v[0].x == 24 && mesh.v[2].x == 16);
    CHECK(mesh.v[0].z == -170 && mesh.v[2].z == -158);
    for (const auto& vertex : mesh.v) {
        CHECK(vertex.y == 30 && std::abs(vertex.nx) < 1e-5 && vertex.ny == -1);
    }
}

TEST(ogre_world_sprites_follow_live_and_stored_floor_state) {
    GameTest t(0, 1);
    t.itemDrops().push_back({1234, 2345, int(inv::Kind::Medkit), 0, 0, 0});
    auto crossHeight = [&](bool sprites) {
        w3d::MeshData mesh;
        t.syncDynamicMeshInto(mesh, sprites);
        float top = -1000;
        for (const auto& v : mesh.v)
            if (std::abs(v.x-1234) < 4 && std::abs(v.y-2345) < 4 && v.r == 200 && v.g == 30 && v.b == 30)
                top = std::max(top, v.z);
        return top;
    };
    CHECK(crossHeight(false) == -1000);
    CHECK(std::abs(crossHeight(true) - 4.25) < 0.001);
    CHECK(t.climbToUpperFloor());
    CHECK(std::abs(crossHeight(true) - (4.25 - cfg::WALL_WORLD_HEIGHT - 0.5)) < 0.001);
    t.itemDrops().push_back({1234, 2345, int(inv::Kind::Medkit), 0, 0, 0});
    CHECK(std::abs(crossHeight(true) - 4.25) < 0.001);
    t.itemDrops().pop_back();
    CHECK(std::abs(crossHeight(true) - (4.25 - cfg::WALL_WORLD_HEIGHT - 0.5)) < 0.001);
}

// #167: only tracers are seen in flight: a machine gunner loads one every TRACER_EVERY_MACHINE_GUNNER rounds,
// riflemen and snipers none; a tracer is a thin streak that thins and fades with distance.
TEST(enemy_tracers_are_every_few_rounds_from_machine_gunners_only) {
    GameTest t(0, 1);
    t.enemies().clear();
    t.spawnType(EnemyType::MachineGunner, 2400, 1200);
    t.spawnType(EnemyType::Rifleman, 2400, 1300);
    t.spawnType(EnemyType::Sniper, 2400, 1400);
    auto tracers = [&](size_t who, int rounds) {
        t.enemyRounds().clear();
        for (int i = 0; i < rounds; ++i) t.fireAt(who, 2000, 1200, 0.01);
        int n = 0;
        for (const Bullet& b : t.enemyRounds()) n += b.tracer ? 1 : 0;
        return n;
    };
    const int rounds = bal::TRACER_EVERY_MACHINE_GUNNER * 10;
    CHECK(bal::TRACER_EVERY_MACHINE_GUNNER >= 3 && bal::TRACER_EVERY_MACHINE_GUNNER <= 5);
    CHECK(tracers(0, rounds) == 10);
    CHECK(tracers(1, rounds) == rounds / std::max(1, bal::TRACER_EVERY_RIFLEMAN) * (bal::TRACER_EVERY_RIFLEMAN > 0));
    CHECK(tracers(2, 10) == 0);
    // Thin: under 2 px at its nearest, thinner and fainter far off.
    const auto nearL = GameTest::tracerLook(150), farL = GameTest::tracerLook(2600);
    CHECK(nearL.core <= 2.0 && nearL.glow < 6);
    CHECK(farL.core < nearL.core && farL.coreAlpha < nearL.coreAlpha);
}

// #143: a blast is many soft puffs that spread out and roll upward (not concentric discs on one point), a dust ring
// that runs out along the ground, and a flash that lights its surroundings for a moment.
TEST(blast_is_scattered_rising_puffs_with_a_dust_ring) {
    std::vector<blastfx::Puff> at;
    blastfx::puffs(1, 0, 7, at);
    CHECK(at.empty());   // nothing has any size at the instant of the blast
    blastfx::puffs(1, 0.05, 7, at);
    CHECK(!at.empty() && at.back().color.r == 255 && at.back().color.b > 200);   // the white flash on top
    auto fire = [](double t, uint32_t seed) {
        std::vector<blastfx::Puff> all, out;
        blastfx::puffs(1, t, seed, all);
        for (const auto& p : all)
            if (p.color.r > 130 && p.color.r > p.color.b + 40) out.push_back(p);   // fire, not smoke or dust
        return out;
    };
    const auto early = fire(0.15, 7), late = fire(0.6, 7);
    CHECK(early.size() >= 8);
    double minOff = 1e9, maxOff = 0, minR = 1e9, maxR = 0;
    for (const auto& p : early) {
        const double off = std::hypot(p.dx, p.dy);
        minOff = std::min(minOff, off);
        maxOff = std::max(maxOff, off);
        minR = std::min(minR, p.radius);
        maxR = std::max(maxR, p.radius);
    }
    CHECK(maxOff - minOff > 20 && maxR > minR * 1.3);   // scattered and of different sizes, not stacked on one point
    auto meanZ = [](const std::vector<blastfx::Puff>& v) {
        double z = 0;
        for (const auto& p : v) z += p.z;
        return v.empty() ? 0.0 : z / v.size();
    };
    CHECK(!late.empty() && meanZ(late) > meanZ(early) + 10);   // the fire rolls upward
    CHECK(late.front().color.g < early.front().color.g);       // and cools from yellow-white to orange-red
    auto a = fire(0.15, 7), b = fire(0.15, 8);
    CHECK(a.front().dx != b.front().dx);   // each blast its own shape
    auto dustReach = [](double t) {
        std::vector<blastfx::Puff> all;
        blastfx::puffs(1, t, 7, all);
        double reach = 0;
        for (const auto& p : all)
            if (p.z < 20) reach = std::max(reach, std::hypot(p.dx, p.dy));
        return reach;
    };
    CHECK(dustReach(0.1) > 0 && dustReach(0.5) > dustReach(0.1) * 1.4);   // the dust ring runs out along the ground
    blastfx::puffs(1, blastfx::LIFE, 7, at);
    CHECK(at.empty());

    // The flash: bright at once, fading, gone after BLAST_LIGHT_TIME; a bigger blast reaches further.
    const auto l0 = blastfx::light(1, 0), l1 = blastfx::light(1, bal::BLAST_LIGHT_TIME * 0.5);
    CHECK(l0.radius > 300 && l0.r > 1.5 && l0.r > l0.b);
    CHECK(l1.radius > 0 && l1.r < l0.r * 0.5);
    CHECK(blastfx::light(1, bal::BLAST_LIGHT_TIME).radius == 0);
    CHECK(blastfx::light(1.8, 0).radius > l0.radius);

    // It reaches the world lighting, ahead of every lamp, and is gone once the flash has died.
    GameTest t(0, 1);
    const size_t lamps = t.worldView().lights.size();
    t.addFireball(t.player().x + 200, t.player().y);
    t.stepEffects(0.02);
    const auto v = t.worldView();
    CHECK(!v.lights.empty() && v.lights.front().x == static_cast<float>(t.player().x + 200));
    CHECK(std::fabs(v.lights.front().radius) > 300 && v.lights.front().r > 1.5f);
    CHECK(v.lights.size() == std::min<size_t>(lamps + 1, w3d::kMaxLights));
    t.stepEffects(bal::BLAST_LIGHT_TIME);
    CHECK(t.worldView().lights.size() == lamps);
}

TEST(ogre_effects_follow_live_entities_and_simulation_lifetimes) {
    GameTest t(0, 1);
    auto effects = [&](bool sprites = true) {
        w3d::MeshData mesh;
        t.syncDynamicMeshInto(mesh, sprites);
        std::vector<w3d::Vert> vertices;
        for (const auto& v : mesh.v)
            if (v.mat == w3d::kEffect) vertices.push_back(v);
        return vertices;
    };
    t.particles().emplace_back(250, 40, 10, 20, 0.5, RGBA(250, 80, 10), 6);
    CHECK(effects(false).empty());
    auto start = effects();
    t.stepEffects(0.25);
    auto moved = effects();
    CHECK(!start.empty() && moved.size() == start.size());
    CHECK(moved.front().x == start.front().x + 2.5 && moved.front().y == start.front().y + 5);
    CHECK(moved.front().a > 0 && moved.front().a < start.front().a);
    t.particles().front().blood = true;
    CHECK(effects().size() == 4); // velocity-aligned droplet
    t.stepEffects(0.3);
    CHECK(effects().empty());

    t.addFireball(250, 40);
    t.impacts().emplace_back(250, 40);
    auto impact = effects(); // blast has zero radius at birth
    t.stepEffects(0.1);
    CHECK(!impact.empty() && effects().size() > impact.size());
    t.stepEffects(0.2);
    CHECK(t.impacts().empty() && !effects().empty());
    t.stepEffects(1.4);
    CHECK(effects().empty());
    t.smokes().push_back({250, 40, 1, 0, 7});
    CHECK(!effects().empty());
    t.smokes().front().level = 1;
    CHECK(effects().empty());
    t.smokes().clear();

    t.bullets().emplace_back(200, 30, 0);
    t.bullets().back().x += 60;
    CHECK(!effects().empty());
    t.bullets().clear();
    t.enemyBullets().push_back(Bullet::enemyShot(200, 30, 0));
    t.enemyBullets().back().x += 20;
    CHECK(effects().empty());   // an ordinary enemy round is not seen in flight (#167)
    t.enemyBullets().back().tracer = true;
    CHECK(!effects().empty());
    t.enemyBullets().clear();
    SpentStreak tail;
    tail.x = 200;
    tail.y = 30;
    tail.len = 40;
    t.spentStreaks().push_back(tail);
    CHECK(!effects().empty());
    t.stepEffects(tail.life);
    CHECK(effects().empty());
    t.setPreview(true);
    CHECK(!effects().empty());
    t.setPreview(false);
    CHECK(effects().empty());
    Rng rng(5);
    t.enemies().emplace_back(200, 30, rng);
    auto& sniper = t.enemies().back();
    sniper.type = EnemyType::Sniper;
    sniper.aimT = bal::SNIPER_AIM_TIME;
    CHECK(!effects().empty());
    sniper.dead = true;
    CHECK(effects().empty());
}

TEST(blast_smoke_lingers_thin_and_does_not_block_sight) {
    SmokeCloud c = smoke::blastSmoke(500, 500, 0, 1.0);
    std::vector<SmokeCloud> clouds{c};
    clouds[0].age = 3.0;
    CHECK(!clouds[0].done());
    CHECK(clouds[0].density() > 0);
    CHECK(!smoke::blocks(clouds, 300, 500, 700, 500, 0));   // see-through: the AI still sees across it
    int puffs = 0;
    bool dark = true;
    clouds[0].forEachPuff([&](double, double, double, double, double, int shade) { ++puffs; dark = dark && shade < 0; });
    CHECK(puffs > 0 && dark);
    clouds[0].age = bal::BLAST_SMOKE_DURATION;
    CHECK(clouds[0].done());
    clouds[0].burning = true;   // over a wreck it keeps going, thinner
    clouds[0].age = 60;
    CHECK(!clouds[0].done() && clouds[0].density() > 0.1);
    SmokeCloud grenade;
    grenade.x = 500; grenade.y = 500; grenade.age = bal::SMOKE_GROW + 0.5;
    std::vector<SmokeCloud> g{grenade};
    CHECK(smoke::blocks(g, 300, 500, 700, 500, 0));        // grenade smoke still blocks
}

TEST(an_explosion_scorches_the_floor_round_it_and_nowhere_else) {
    GameTest t(0, 1);
    const int pw = t.mapWidth() / PAINT_CELL;
    const double x = t.playerSpot().x, y = t.playerSpot().y;   // the spawn: open floor
    const auto cellAt = [&](double wx, double wy) { return t.paintCodes()[size_t(int(wy) / PAINT_CELL) * pw + size_t(int(wx) / PAINT_CELL)]; };
    const auto far = cellAt(x + 6.5 * PAINT_CELL, y);
    t.explodeAt(x, y);
    int scorched = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            scorched += cellAt(x + dx * PAINT_CELL, y + dy * PAINT_CELL) == kPaintScorch;
        }
    }
    CHECK_MSG(scorched >= 4, "%d of 9 centre cells scorched", scorched);
    CHECK(cellAt(x + 6.5 * PAINT_CELL, y) == far);
}

TEST(ogre_ground_marks_follow_hills_and_keep_visible_floors_separate) {
    GameTest t(0, 1);
    const Vec2 top = t.stainHilltop();
    const auto initial = t.syncFloorGridsInto();
    const int x = int(top.x) / PAINT_CELL, y = int(top.y) / PAINT_CELL;
    CHECK(initial.paint.at(size_t(y) * initial.paintW + x) == w3d::paintTexel(kPaintBlood, x, y));
    const auto terrain = t.worldMesh();
    CHECK(std::any_of(terrain.v.begin(), terrain.v.end(), [](const auto& v) {
        return v.z > 2 && v.nz > 0.5f && v.paintSurface == w3d::PaintSurface::Floor;
    }));
    bool foundTread = false;
    for (size_t i = 0; i < t.walls().size(); ++i) {
        if (!(t.wallTints()[i] & kTintStep) || (t.wallTints()[i] & kTintVoid)) continue;
        const auto& r = t.walls()[i];
        const bool tread = std::any_of(t.stairs().begin(), t.stairs().end(), [&](const Stair& st) {
            return st.up && st.rect.contains(r.x + r.width/2, r.y + r.height/2);
        });
        const auto step = t.wallMesh(i);
        const bool receives = std::any_of(step.v.begin(), step.v.end(), [](const auto& v) {
            return v.nz > 0.5f && v.paintSurface == w3d::PaintSurface::Floor;
        });
        CHECK(receives == tread);
        foundTread |= tread;
    }
    CHECK(foundTread);
    const size_t cell = t.markVisibleUpper();
    CHECK(cell != SIZE_MAX);
    if (cell == SIZE_MAX) return;
    const auto all = t.syncFloorGridsInto(true);
    const size_t plane = size_t(initial.paintW) * initial.paintH / 2;
    CHECK(all.paint.size() == 3 * plane);
    CHECK(all.paint.at(cell) == w3d::paintTexel(kPaintScuff, 0, 0));
    CHECK(all.paint.at(plane * 2 + cell) == w3d::paintTexel(kPaintManhole, 0, 0));
    CHECK(!t.syncFloorGridsInto(true).sent);
    const auto legacy = t.syncFloorGridsInto(false);
    CHECK(legacy.paint.size() == 2 * plane);
}

// C10b: the level's looks (and each one's hit-flash variant) reach the sink once, before any soldier is sent.
TEST(soldier_looks_are_prewarmed_once_per_level_with_their_flash_variants) {
    GameTest t;
    t.setMap({}, {}, ZoneType::Street, {0.6f, 1.0f});
    t.placePlayer(1000, 1000, 0);
    t.enemies().clear();
    t.heliOn(false);
    t.addEnemy(1200, 1000, 0.0, bal::Personality::Cautious).variant = 0;
    t.addEnemy(1300, 1000, 0.0, bal::Personality::Cautious).variant = 2;
    t.addEnemy(1400, 1000, 0.0, bal::Personality::Cautious).type = EnemyType::Sniper;
    const auto calls = t.prewarmCalls(3);
    CHECK_MSG(calls.size() == 1, "%zu prewarm calls over three syncs", calls.size());
    if (calls.empty()) return;
    const auto& looks = calls[0];
    for (size_t i = 0; i < t.enemies().size(); ++i) {
        SoldierLook look = t.lookFor(t.enemy(i));
        CHECK(std::find(looks.begin(), looks.end(), soldiergpu::colors(look)) != looks.end());
        look.skin = pal::White;
        CHECK(std::find(looks.begin(), looks.end(), soldiergpu::colors(look)) != looks.end());
    }
    CHECK(looks.size() == 6);   // three distinct looks, each plain and flashing; no reinforcements
    for (size_t i = 0; i < looks.size(); ++i)
        for (size_t j = i + 1; j < looks.size(); ++j) CHECK(looks[i] != looks[j]);
}

TEST(soldier_prewarm_covers_every_reinforcement_type_and_variant) {
    GameTest t;
    t.enemies().clear();
    t.heliOn(true);
    const auto calls = t.prewarmCalls(1);
    CHECK(calls.size() == 1);
    if (calls.empty()) return;
    Rng spare(1);
    Enemy probe(0, 0, spare);
    for (int type = 0; type <= static_cast<int>(EnemyType::Sniper); ++type)
        for (int variant = 0; variant < 3; ++variant) {
            probe.type = static_cast<EnemyType>(type);
            probe.variant = variant;
            SoldierLook look = t.lookFor(probe);
            CHECK(std::find(calls[0].begin(), calls[0].end(), soldiergpu::colors(look)) != calls[0].end());
            look.skin = pal::White;
            CHECK(std::find(calls[0].begin(), calls[0].end(), soldiergpu::colors(look)) != calls[0].end());
        }
}

TEST(sprint_needs_forward_and_no_back_and_diagonal_is_not_faster) {
    auto speedOf = [](bool fwd, bool back, bool left, bool right, bool& sprinting) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState in;
        in.forward = fwd;
        in.back = back;
        in.left = left;
        in.right = right;
        in.sprint = true;
        t.run(1.0, in);
        sprinting = t.player().sprinting;
        return t.planarSpeed();
    };
    bool sBack = true, sFwd = false, sSide = true, sDiag = false, sFwdBack = true;
    const double back = speedOf(false, true, false, false, sBack);
    const double fwd = speedOf(true, false, false, false, sFwd);
    speedOf(false, false, true, false, sSide);
    const double diag = speedOf(true, false, true, false, sDiag);
    speedOf(true, true, false, false, sFwdBack);
    CHECK(!sBack && !sSide && !sFwdBack);
    CHECK(sFwd && sDiag);
    CHECK_MSG(back < bal::WALK_SPEED, "backward with Shift ran at %.0f", back);
    CHECK_MSG(fwd > bal::WALK_SPEED, "forward sprint %.0f", fwd);
    CHECK_MSG(diag <= fwd + 1.0, "diagonal sprint %.0f vs straight %.0f", diag, fwd);
}

// ---- ranks and unlocks (#104) ----

TEST(rank_from_experience_at_every_boundary) {
    CHECK(prog::rankForXp(0) == 1 && prog::rankForXp(-50) == 1);
    CHECK(prog::xpForRank(1) == 0 && prog::xpForRank(2) == 600 && prog::xpForRank(3) == 1350);
    CHECK(prog::xpForRank(bal::RANK_COUNT) == 78300);
    for (int r = 2; r <= bal::RANK_COUNT; r++) {
        const int at = prog::xpForRank(r);
        CHECK_MSG(prog::rankForXp(at - 1) == r - 1, "xp %d gave rank %d, want %d", at - 1, prog::rankForXp(at - 1), r - 1);
        CHECK_MSG(prog::rankForXp(at) == r, "xp %d gave rank %d, want %d", at, prog::rankForXp(at), r);
    }
    CHECK(prog::rankForXp(999999999) == bal::RANK_COUNT && prog::rankProgress(999999999) == 1.0);
    CHECK(std::fabs(prog::rankProgress(300) - 0.5) < 1e-9);
}

TEST(every_rank_unlocks_something_and_the_starter_kit_is_open) {
    for (int r = 2; r <= bal::RANK_COUNT; r++) {
        CHECK_MSG(!prog::unlocksAt(r).empty(), "rank %d unlocks nothing", r);
    }
    const loadout::Loadout starter;
    CHECK(prog::requiredRank(prog::GUN, starter.primary) == 1 && prog::requiredRank(prog::GUN, starter.secondary) == 1);
    CHECK(prog::requiredRank(prog::MELEE, starter.melee) == 1 && prog::requiredRank(prog::BACKPACK, starter.backpack) == 1);
    for (int t = 0; t < loadout::UTIL_COUNT; t++) {
        CHECK(starter.utils[t] == 0 || prog::requiredRank(prog::UTIL, t) == 1);
    }
    CHECK(prog::requiredRank(prog::GUN, loadout::M82) > prog::requiredRank(prog::GUN, loadout::AWM));
    CHECK(prog::requiredRank(prog::ATTACH, attach::IRON_SIGHTS) == 1 && prog::requiredRank(prog::ATTACH, attach::OPTIC_MOUNT) == 1);
}

TEST(a_locked_weapon_cannot_go_into_the_loadout) {
    Profile p;
    p.locks = true;
    loadout::Loadout k;
    k.primary = loadout::AWM;
    k.secondary = loadout::DEAGLE;
    k.melee = loadout::TOMAHAWK;
    k.utils[loadout::UTIL_DECOY] = 2;
    k.backpack = pack::LARGE;
    p.sanitizeKit(k);
    const loadout::Loadout starter;
    CHECK(k.primary == starter.primary && k.secondary == starter.secondary && k.melee == starter.melee);
    CHECK(k.utils[loadout::UTIL_DECOY] == 0 && k.backpack == starter.backpack);
    // At the rank that unlocks it, it stays.
    p.xp = prog::xpForRank(prog::requiredRank(prog::GUN, loadout::AWM));
    loadout::Loadout k2;
    k2.primary = loadout::AWM;
    p.sanitizeKit(k2);
    CHECK(k2.primary == loadout::AWM);
    // Without locks (tests, screenshots, --unlock-all) anything goes.
    Profile open;
    loadout::Loadout k3;
    k3.primary = loadout::M82;
    open.sanitizeKit(k3);
    CHECK(k3.primary == loadout::M82);
}

TEST(locked_gear_cannot_be_bought) {
    Profile p;
    p.locks = true;
    p.money = 100000;
    CHECK(!p.buyOrEquipHelmet(5) && !p.ownsHelmet(5));
    CHECK(!p.buyOrEquipNvg(2) && !p.ownsNvg(2));
    CHECK(!p.buyOrFit(loadout::M4, attach::SCOPE8) && !p.ownsAttachment(attach::SCOPE8));
    CHECK(!p.buySkin(attach::RED_DOT, 7));
    CHECK(p.money == 100000);
    p.fit[loadout::M4] = attach::Fit();
    CHECK(p.buyOrFit(loadout::M4, attach::VERTICAL_GRIP) && p.ownsAttachment(attach::VERTICAL_GRIP));   // rank 1 part
    p.xp = prog::xpForRank(24);
    CHECK(p.buyOrEquipHelmet(5) && p.helmet == 5);
}

TEST(an_old_profile_keeps_its_kit_and_gets_the_rank_its_experience_reaches) {
    const std::string path = "build/test_profile_old.txt";
    {
        std::ofstream out(path);
        out << "money 50\nxp 9000\nuniform 5\nkit_primary " << loadout::M82 << "\nkit_secondary " << loadout::DEAGLE
            << "\nkit_melee " << loadout::TOMAHAWK << "\natt_owned " << (uint64_t{1} << attach::SCOPE8) << "\n";
    }
    Profile p;
    CHECK(p.load(path));
    p.locks = true;
    CHECK(p.rank() == prog::rankForXp(9000) && p.rank() > 1);
    CHECK(p.unlocked(prog::GUN, loadout::M82) && p.unlocked(prog::GUN, loadout::DEAGLE));   // kept from before
    CHECK(p.unlocked(prog::MELEE, loadout::TOMAHAWK) && p.unlocked(prog::UNIFORM, 5));
    CHECK(p.unlocked(prog::ATTACH, attach::SCOPE8));                                        // bought, so usable
    CHECK(p.unlocked(prog::GUN, loadout::AK));                                              // within its rank
    CHECK(!p.unlocked(prog::GUN, loadout::AWM));                                            // above it, never held
    loadout::Loadout k = p.kit;
    p.sanitizeKit(k);
    CHECK(k.primary == loadout::M82 && k.secondary == loadout::DEAGLE);
    // Saved again, the migration does not run twice: a newly picked gun above the rank is not granted.
    p.kit.primary = loadout::AWM;
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    q.locks = true;
    CHECK(q.unlocked(prog::GUN, loadout::M82) && !q.unlocked(prog::GUN, loadout::AWM));
    std::remove(path.c_str());
}

TEST(unlock_all_is_never_saved) {
    const std::string path = "build/test_profile_open.txt";
    Profile p;
    p.locks = false;
    p.kit.primary = loadout::M82;
    CHECK(p.save(path));
    Profile q;
    CHECK(q.load(path));
    q.locks = true;
    CHECK(!q.unlocked(prog::GUN, loadout::M82));   // a fresh (ranked) save grants nothing
    std::remove(path.c_str());
}

TEST(a_locked_gun_never_deploys) {
    GameTest t;
    t.profile().locks = true;
    t.profile().xp = 0;
    loadout::Loadout k;
    k.primary = loadout::AWM;
    k.secondary = loadout::DEAGLE;
    t.applyKit(k);
    CHECK(t.game.currentLoadout().primary == loadout::Loadout().primary);
    CHECK(t.game.currentLoadout().secondary == loadout::Loadout().secondary);
}

TEST(kills_pay_experience_with_headshot_and_undetected_bonuses) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1800, 1800, 0, bal::Personality::Cautious);   // facing away: never sees you
    t.profile().xp = 0;
    t.damage(t.activeEnemies()[0], 1000, true);
    CHECK_MSG(t.profile().xp == bal::XP_KILL + bal::XP_HEADSHOT + bal::XP_UNDETECTED, "xp %d", t.profile().xp);
    CHECK(t.game.missionStats().headshots == 1 && t.game.missionStats().undetectedKills == 1);
    CHECK(t.game.missionStats().xp == t.profile().xp);
}

TEST(the_mission_counts_money_and_experience_by_source_and_the_debrief_follows) {
    GameTest t(7, 2, true);
    CHECK(t.stageCount() == 3);
    const int money0 = t.money(), xp0 = t.profile().xp;
    t.damage(0, 1000);   // one paid kill
    for (int s = 0; s < 3; s++) {
        t.killStage(s);
        t.run(0.2);
    }
    const Vec2 ex = t.extraction();
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD + 0.3);   // (extracting takes a moment, #89)
    CHECK(t.missionDone());
    const prog::MissionStats& m = t.game.missionStats();
    CHECK_MSG(m.moneyTotal() == t.money() - money0, "counted %d, profile gained %d", m.moneyTotal(), t.money() - money0);
    // (each section's pay, plus its stealth bonus: GHOST, SILENT or none, #99)
    CHECK(m.money[prog::MONEY_STAGES] >= 150 + 300 + 450 && m.money[prog::MONEY_STAGES] <= 150 + 300 + 450 + 3 * bal::STAGE_GHOST_BONUS
          && m.money[prog::MONEY_EXTRACT] == 500 && m.money[prog::MONEY_KILLS] > 0);
    CHECK_MSG(m.xp == t.profile().xp - xp0, "counted %d, profile gained %d", m.xp, t.profile().xp - xp0);
    CHECK(m.xp >= bal::XP_KILL + bal::XP_STAGE * 6 + bal::XP_EXTRACT);
    CHECK(m.ghost == !m.raid);
    CHECK(!t.game.debriefReady());
    t.run(bal::DEBRIEF_DELAY_WIN - 0.5);
    CHECK(!t.game.debriefReady());
    t.run(0.7);
    CHECK(t.game.debriefReady());
    const Game::Debrief d = t.game.debrief();
    CHECK(d.won && d.mission.xpStart == xp0 && d.xpAfter == t.profile().xp);
    // A new level starts the count again.
    t.game.newLevel(7);
    CHECK(t.game.missionStats().moneyTotal() == 0 && t.game.missionStats().xp == 0 && !t.game.debriefReady());
}

TEST(the_mission_grade_follows_stealth_accuracy_precision_and_speed) {
    prog::GradeInput g;
    g.won = true;
    g.kills = 8; g.headshots = 8; g.undetectedKills = 8;
    g.shotsFired = 40; g.shotsHit = 30;
    g.time = 300;
    prog::MissionGrade r = prog::gradeMission(g);
    CHECK_MSG(r.score == 100 && r.grade == prog::GRADE_S, "ghost score %d", r.score);   // a ghost extraction
    CHECK(std::string(prog::gradeName(r.grade)) == "S" && prog::gradeBonus(prog::GRADE_S) == bal::GRADE_BONUS_S);
    CHECK(prog::gradeBonus(prog::GRADE_A) == bal::GRADE_BONUS_A && prog::gradeBonus(prog::GRADE_B) == 0);
    // Nothing fired, nothing killed: still full marks for those parts.
    prog::GradeInput quiet;
    quiet.won = true;
    CHECK(prog::gradeMission(quiet).grade == prog::GRADE_S);
    // Each detection costs; the raid alarm voids the stealth part.
    g.detections = 1;
    r = prog::gradeMission(g);
    CHECK_MSG(r.stealth == bal::GRADE_STEALTH_MAX - bal::GRADE_DETECTION_COST && r.score == 92 && r.grade == prog::GRADE_S, "score %d", r.score);
    g.detections = 3;
    CHECK(prog::gradeMission(g).grade == prog::GRADE_A);   // 76
    g.raid = true;
    r = prog::gradeMission(g);
    CHECK(r.stealth == 0 && r.score == 70 && r.grade == prog::GRADE_B);
    // Slow and wild: three times the par time gives no speed points; poor accuracy gives few.
    g.time = bal::GRADE_PAR_TIME * 3;
    g.shotsHit = 4;
    r = prog::gradeMission(g);
    CHECK(r.speed == 0 && r.accuracy < 5);
    // Boundaries of the letters.
    const int cuts[4] = {bal::GRADE_MIN_S, bal::GRADE_MIN_A, bal::GRADE_MIN_B, bal::GRADE_MIN_C};
    CHECK(cuts[0] > cuts[1] && cuts[1] > cuts[2] && cuts[2] > cuts[3]);
    // A loud failed run is a D whatever else it scored, and the parts are still reported.
    prog::GradeInput loud;
    loud.won = false;
    loud.raid = true; loud.detections = 9;
    loud.kills = 12; loud.headshots = 0; loud.undetectedKills = 0;
    loud.shotsFired = 300; loud.shotsHit = 30;
    loud.time = 1500;
    r = prog::gradeMission(loud);
    CHECK(r.grade == prog::GRADE_D && r.base == 0 && r.stealth == 0);
    loud.won = true;
    CHECK(prog::gradeMission(loud).grade == prog::GRADE_D);   // and even won, that mess is a D (score < 45)
}

TEST(extraction_fixes_the_grade_and_pays_its_bonus_in_the_money_breakdown) {
    GameTest t(7, 2, true);
    const int money0 = t.money();
    for (int s = 0; s < 3; s++) {
        t.killStage(s);
        t.run(0.2);
    }
    const Vec2 ex = t.extraction();
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD + 0.3);   // (extracting takes a moment, #89)
    CHECK(t.missionDone());
    const prog::MissionStats& m = t.game.missionStats();
    CHECK(m.graded);
    CHECK(m.money[prog::MONEY_GRADE] == prog::gradeBonus(m.grade.grade));
    CHECK(m.moneyTotal() == t.money() - money0);
    t.run(bal::DEBRIEF_DELAY_WIN + 1);
    CHECK(t.game.debrief().grade.grade == m.grade.grade && t.game.debrief().grade.score == m.grade.score);
    // Dying is a D with no bonus.
    GameTest u(7, 2, true);
    u.game.forceMissionEnd(false);
    CHECK(u.game.debrief().grade.grade == prog::GRADE_D && u.game.missionStats().money[prog::MONEY_GRADE] == 0);
}

TEST(the_debrief_opens_a_moment_after_death) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.game.forceMissionEnd(false);
    CHECK(t.game.debriefReady() && !t.game.debrief().won);
    GameTest u;
    u.setMap({});
    u.placePlayer(1000, 1800, 0);
    u.hit(1000);
    u.run(0.2);
    CHECK(u.player().health <= 0);
    CHECK(!u.game.debriefReady());
    u.run(bal::DEBRIEF_DELAY_DEAD);
    CHECK(u.game.debriefReady());
}

TEST(retry_and_next_map_do_not_pin_the_random_map_choice) {
    GameTest t(-1, 3, false);
    t.game.replayLayout(3);
    CHECK(t.game.playedLayout() == 3);
    CHECK(t.game.chosenLayout() == -1);   // pause RESTART and later rounds still roll a random layout
}

// RESTART MAP / RETRY build the level in play again from the same draws; NEW MAP builds a fresh one (#76).
TEST(restart_map_builds_the_same_level_and_new_map_a_different_one) {
    for (const int layout : {-1, 1}) {
        GameTest t(layout, 7, true);
        auto snapshot = [&t]() {
            std::vector<double> v;
            v.push_back(t.game.playedLayout());
            v.push_back(t.envResolved().time);
            v.push_back(t.envResolved().weather);
            for (const IRect& w : t.walls()) {
                v.insert(v.end(), {double(w.x), double(w.y), double(w.width), double(w.height)});
            }
            for (const Enemy& e : t.enemies()) {
                v.insert(v.end(), {e.x, e.y});
            }
            v.push_back(t.player().x);
            v.push_back(t.player().y);
            return v;
        };
        const std::vector<double> first = snapshot();
        CHECK(!t.enemies().empty());
        t.run(2.0);   // play a little: the random stream moves on
        t.game.restartMap();
        CHECK(snapshot() == first);
        CHECK(t.game.chosenLayout() == layout);   // a random choice stays random
        t.game.restartMap();
        CHECK(snapshot() == first);
        t.game.regenerateMap();
        CHECK(snapshot() != first);
        // RESTART after NEW MAP restarts the new map.
        const std::vector<double> second = snapshot();
        t.run(1.0);
        t.game.restartMap();
        CHECK(snapshot() == second);
    }
}

// ---- one seed, one game: sound and gore never move the gameplay random stream (#220) ----

namespace {
std::vector<double> playedOut(bool sound, bool gore, uint64_t& nextRand) {
    GameTest t(-1, 11, false, sound);
    t.setGore(gore);
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.addEnemy(1500, 1800, cfg::kPi, bal::Personality::Aggressive);     // in front, facing you: a firefight
    t.addEnemy(1700, 1650, cfg::kPi, bal::Personality::Cautious);
    t.addEnemy(1700, 1950, cfg::kPi, bal::Personality::Aggressive);
    // Fire on fixed frames (the fire delay is wall-clock time, which would make the runs differ by machine speed).
    InputState fire;
    fire.fireHeld = true;
    int frame = 0;
    t.game.pressTrigger();
    t.run(2.0, fire, [&] {
        if (++frame % 6 == 0) t.readyGun();
        else t.holdGun();
    });
    t.game.releaseTrigger();
    t.run(4.0);
    // The other sounds: a melee swing, a door kick, a frag going off.
    t.game.meleeKey();
    t.run(1.0);
    t.game.kickDoor();
    t.game.dropDemoGrenade();
    t.run(4.0);
    std::vector<double> v = {t.player().x, t.player().y, t.player().health, static_cast<double>(t.killCount())};
    for (const Enemy& e : t.activeEnemies()) {
        v.insert(v.end(), {e.x, e.y, e.health, static_cast<double>(e.aw.state), e.dead ? 1.0 : 0.0});
    }
    nextRand = t.peekRand();
    return v;
}
} // namespace

TEST(the_same_seed_plays_out_the_same_with_and_without_sound_or_gore) {
    uint64_t rSilent = 0, rSound = 0, rNoGore = 0;
    const std::vector<double> silent = playedOut(false, true, rSilent);
    const std::vector<double> sound = playedOut(true, true, rSound);
    const std::vector<double> noGore = playedOut(false, false, rNoGore);
    // A real fight happened: someone was hit (the sound and blood paths ran).
    bool hurt = silent[2] < 100;
    for (size_t i = 4; i + 4 < silent.size(); i += 5) hurt = hurt || silent[i + 2] < 99 || silent[i + 4] > 0;
    CHECK(hurt);
    CHECK_MSG(silent == sound, "with sound the fight went differently (%zu vs %zu values)", silent.size(), sound.size());
    CHECK(rSilent == rSound);
    CHECK_MSG(silent == noGore, "with gore off the fight went differently");
    CHECK(rSilent == rNoGore);
}

// ---- the game keeps real time at any frame rate (#198) ----

TEST(a_slow_frame_rate_does_not_slow_the_game_down) {
    // One real second as 15 frames of 66.7 ms and as 144 frames of 6.9 ms: the same simulated second, and a grenade
    // dropped at the start goes off at the same moment.
    auto run = [](int frames, double& boomAt) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        t.addGrenade(loadout::UTIL_FRAG, 1400, 1800, 2.0);
        const double t0 = t.simTime();
        boomAt = -1;
        for (int i = 0; i < frames * 4; i++) {   // four seconds: the fuse runs out in between
            t.game.advance(1.0 / frames);
            if (boomAt < 0 && t.liveGrenades() == 0) boomAt = t.simTime() - t0;
            if (i == frames - 1) {
                CHECK_MSG(std::fabs(t.simTime() - t0 - 1.0) < 1e-6, "%d frames a second: %.4f s simulated", frames, t.simTime() - t0);
            }
        }
    };
    double slow = 0, fast = 0;
    run(15, slow);
    run(144, fast);
    CHECK(slow > 0 && fast > 0);
    CHECK_MSG(std::fabs(slow - fast) <= 1.0 / 15 + 1e-9, "grenade went off at %.3f s (15 fps) and %.3f s (144 fps)", slow, fast);
}

TEST(a_long_stall_is_not_caught_up_in_one_burst) {
    GameTest t;
    t.setMap({});
    const double t0 = t.simTime();
    t.game.advance(2.0);   // a window drag or a level load
    CHECK_MSG(std::fabs(t.simTime() - t0 - bal::MAX_FRAME_TIME) < 1e-9, "a 2 s stall ran %.3f s", t.simTime() - t0);
}

TEST(a_long_frame_runs_as_the_same_short_steps) {
    // From rest, sprinting: one 0.2 s frame must move you exactly as six 1/30 s frames do (it is split, not one big step).
    auto ranFor = [](int frames, double each) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState in;
        in.forward = true;
        in.sprint = true;
        t.game.setInput(in);
        for (int i = 0; i < frames; i++) t.game.advance(each);
        return t.player().x;
    };
    const double one = ranFor(1, 0.2), six = ranFor(6, 0.2 / 6);
    CHECK_MSG(std::fabs(one - six) < 1e-6, "one 0.2 s frame: x %.4f, six 1/30 s frames: x %.4f", one, six);
}

TEST(auto_smoothing_still_drops_at_28_fps) {
    GameTest t;
    t.setMap({});
    settings::Settings s = t.game.settings();
    s.smoothing = settings::SMOOTH_AUTO;
    t.game.setSettings(s);
    for (int i = 0; i < 60; i++) t.game.advance(0.035);   // two seconds at 28 fps, each frame two sub-steps
    CHECK_MSG(t.game.worldScale() == 1, "scale %d", t.game.worldScale());
}

TEST(an_orbit_held_through_a_slow_frame_does_not_drift_back) {
    GameTest t;
    t.setMap({});
    t.game.toggleCamera();
    t.game.setOrbit(0.6);
    for (int i = 0; i < 10; i++) {
        t.game.addOrbit(0, 0);   // the drag is held this frame
        t.game.advance(0.1);     // 20 fps or worse: several sub-steps
    }
    CHECK_MSG(std::fabs(t.orbitYaw() - 0.6) < 1e-9, "orbit %.4f", t.orbitYaw());
}

TEST(the_first_frame_of_a_new_level_does_not_run_the_load_time) {
    GameTest t;
    t.game.newLevel(3);
    const double t0 = t.simTime();
    t.game.advance(0.25);   // the frame that included building the level
    CHECK_MSG(t.simTime() - t0 < 1.0 / 60 + 1e-9, "ran %.3f s", t.simTime() - t0);
}

// ---- movement feels the same at any frame rate (#168) ----

namespace {
// Runs `seconds` of updateGame at `fps` with input `in`.
void runAt(GameTest& t, int fps, double seconds, const InputState& in) {
    t.game.setInput(in);
    const int frames = static_cast<int>(std::lround(seconds * fps));
    for (int i = 0; i < frames; i++) t.game.updateGame(1.0 / fps);
}
} // namespace

TEST(speeding_up_and_slowing_down_take_the_same_time_at_any_frame_rate) {
    // Speed 0.1 s after starting to walk, and 0.1 s after letting go: these are where the easing shows (the distance
    // over a start and stop hides it, the faster start and the faster stop cancel out).
    auto speeds = [](int fps, double& afterStop) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState fwd;
        fwd.forward = true;
        runAt(t, fps, 0.1, fwd);
        const double up = t.planarSpeed();
        runAt(t, fps, 0.5, fwd);
        runAt(t, fps, 0.1, {});
        afterStop = t.planarSpeed();
        return up;
    };
    double s30 = 0, s60 = 0, s144 = 0;
    const double u30 = speeds(30, s30), u60 = speeds(60, s60), u144 = speeds(120, s144);
    CHECK_MSG(std::fabs(u30 - u60) < 0.01 * u60 && std::fabs(u144 - u60) < 0.01 * u60, "speeding up: %.2f / %.2f / %.2f", u30, u60, u144);
    CHECK_MSG(std::fabs(s30 - s60) < 0.02 * s60 + 0.5 && std::fabs(s144 - s60) < 0.02 * s60 + 0.5, "slowing down: %.2f / %.2f / %.2f",
              s30, s60, s144);
}

TEST(a_jump_peaks_at_the_same_height_at_any_frame_rate) {
    auto apex = [](int fps) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        t.game.jump();
        double top = 0;
        for (int i = 0; i < fps * 2; i++) {
            t.game.updateGame(1.0 / fps);
            top = std::max(top, t.player().jumpH);
        }
        return top;
    };
    const double a20 = apex(20), a60 = apex(60), a240 = apex(240);
    CHECK_MSG(std::fabs(a20 - a240) < 0.005, "apex %.4f at 20 fps, %.4f at 240 fps", a20, a240);
    CHECK_MSG(std::fabs(a60 - 0.15) < 0.003, "apex %.4f at 60 fps (0.15 since #147)", a60);
    CHECK(a20 + 0.01 > bal::MANTLE_MIN_RISE);   // what the jump cannot reach is climbed (#147)
}

TEST(lean_and_crouch_ease_the_same_at_any_frame_rate_and_unchanged_at_60) {
    auto after = [](int fps, double& crouch) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState in;
        in.leanLeft = true;
        in.crouch = true;
        runAt(t, fps, 0.25, in);
        crouch = t.player().crouchAmount;
        return std::fabs(t.player().lean);
    };
    double c20 = 0, c60 = 0, c144 = 0;
    const double l20 = after(20, c20), l60 = after(60, c60), l144 = after(144, c144);
    CHECK_MSG(std::fabs(l20 - l60) < 0.01 * l60 && std::fabs(l144 - l60) < 0.01 * l60, "lean %.4f / %.4f / %.4f", l20, l60, l144);
    CHECK_MSG(std::fabs(c20 - c60) < 0.01 * c60 && std::fabs(c144 - c60) < 0.01 * c60, "crouch %.4f / %.4f / %.4f", c20, c60, c144);
    CHECK_MSG(std::fabs(c60 - (1 - std::pow(1 - 12.0 / 60, 15))) < 1e-9, "crouch at 60 fps %.6f changed", c60);
}

TEST(aiming_down_sights_eases_in_the_same_at_any_frame_rate) {
    auto adsAfter = [](int fps) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState aim;
        aim.aimHeld = true;
        runAt(t, fps, 0.1, aim);
        return t.adsNow();
    };
    const double a30 = adsAfter(30), a60 = adsAfter(60), a144 = adsAfter(120);
    CHECK(a60 > 0.05 && a60 < 0.95);   // mid-way: where the easing shows
    CHECK_MSG(std::fabs(a30 - a60) < 0.01 && std::fabs(a144 - a60) < 0.01, "ads %.4f / %.4f / %.4f", a30, a60, a144);
}

// ---- aim sensitivity follows the zoom you actually see (#172) ----

namespace {
// Yaw turned by one mouse movement, given time to settle, aiming (`aim`) or not.
double yawFrom(GameTest& t, bool aim) {
    InputState in;
    in.aimHeld = aim;
    if (aim) t.setAds(1.0);
    t.run(0.3, in);   // settle
    const double a0 = t.player().angle;
    t.look(20, 0);
    t.run(1.0, in);
    return t.player().angle - a0;
}
double fovScale(double fov) { return std::tan(fov / 2) / std::tan(cfg::FOV / 2); }
} // namespace

TEST(aim_sensitivity_is_unchanged_from_the_hip) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    const double hip = yawFrom(t, false);
    CHECK_MSG(std::fabs(hip - 20 * cfg::MOUSE_SENS * t.game.settings().mouseSens) < 1e-6, "hip turn %.6f", hip);
}

TEST(aim_sensitivity_follows_the_lpvo_power_setting) {
    double hip = 0;
    {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        hip = yawFrom(t, false);
    }
    double yaw[3] = {};
    for (int step = 0; step < 3; step++) {
        GameTest t;
        t.setMap({});
        t.profile().fit[loadout::M4] = attach::Fit();
        t.profile().attOwned |= uint64_t{1} << attach::LPVO;
        t.profile().fit[loadout::M4][attach::OPTIC] = attach::LPVO;
        loadout::Loadout k;
        k.primary = loadout::M4;
        t.applyKit(k);
        t.placePlayer(1000, 1800, 0);
        t.setLpvoStep(step);
        const double aimed = yawFrom(t, true);
        yaw[step] = aimed;
        const double want = hip * fovScale(t.viewFov());
        CHECK_MSG(std::fabs(aimed - want) < 0.01 * want, "LPVO step %d: yaw %.5f, want %.5f (fov %.3f)", step, aimed, want,
                  t.viewFov());
    }
    CHECK(yaw[2] > yaw[1] && yaw[1] > yaw[0]);   // turned down, it turns faster
}

TEST(aim_sensitivity_scales_pitch_too_and_takes_the_aim_setting_on_top) {
    auto turned = [](bool aim, double aimSens, double& pitch) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        settings::Settings s = t.game.settings();
        s.aimSens = aimSens;
        t.game.setSettings(s);
        InputState in;
        in.aimHeld = aim;
        if (aim) t.setAds(1.0);
        t.run(0.3, in);
        const double p0 = t.player().pitch;
        t.look(0, -20);   // up a little
        t.run(1.0, in);
        pitch = t.player().pitch - p0;
        return t.viewFov();
    };
    double hip = 0, aimed = 0, aimed2 = 0;
    turned(false, 1.0, hip);
    const double fov = turned(true, 1.0, aimed);
    turned(true, 2.0, aimed2);
    CHECK_MSG(std::fabs(aimed - hip * fovScale(fov)) < 0.01 * std::fabs(hip * fovScale(fov)), "pitch hip %.5f aimed %.5f", hip, aimed);
    CHECK_MSG(std::fabs(aimed2 - 2 * aimed) < 0.01 * std::fabs(aimed), "aim sensitivity 2: %.5f vs %.5f", aimed2, aimed);
}

TEST(aim_sensitivity_follows_the_magnifier) {
    auto aimed = [](bool flipIn, double& fov) {
        GameTest t;
        t.setMap({});
        t.profile().fit[loadout::M4] = attach::Fit();
        t.profile().attOwned |= (uint64_t{1} << attach::RED_DOT) | (uint64_t{1} << attach::MAGNIFIER_3X);
        t.profile().fit[loadout::M4][attach::OPTIC] = attach::RED_DOT;
        t.profile().fit[loadout::M4][attach::MAGNIFIER] = attach::MAGNIFIER_3X;
        loadout::Loadout k;
        k.primary = loadout::M4;
        t.applyKit(k);
        t.placePlayer(1000, 1800, 0);
        t.setAds(1.0);
        if (flipIn) t.magnifierKey();   // (it only flips in while aiming)
        const double y = yawFrom(t, true);
        fov = t.viewFov();
        return y;
    };
    double fovOut = 0, fovIn = 0;
    const double out = aimed(false, fovOut), in = aimed(true, fovIn);
    CHECK_MSG(fovIn < fovOut * 0.5, "magnifier fov %.3f vs %.3f", fovIn, fovOut);
    CHECK_MSG(std::fabs(in / out - fovScale(fovIn) / fovScale(fovOut)) < 0.01 * (in / out), "turn ratio %.4f, zoom ratio %.4f", in / out,
              fovScale(fovIn) / fovScale(fovOut));
}

TEST(a_scope_on_low_power_turns_faster_than_on_full_power) {
    auto aimedAt = [](int step) {
        GameTest t;
        t.setMap({});
        loadout::Loadout k;
        k.primary = loadout::SNIPER;
        t.applyKit(k);
        t.placePlayer(1000, 1800, 0);
        t.setScopeStep(step);
        return yawFrom(t, true);
    };
    const double full = aimedAt(0), low = aimedAt(2);
    CHECK_MSG(low > full * 2.0, "scope yaw: full power %.5f, lowest power %.5f", full, low);
}

// ---- guns fire at their table rate at any frame rate (#117) ----

namespace {
int roundsIn(int weapon, int fps, double seconds) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    loadout::Loadout k;
    k.primary = weapon;
    t.applyKit(k);
    t.game.skipFade();
    t.run(1.0);   // the gun is up
    const int before = t.shotsFired();
    InputState fire;
    fire.fireHeld = true;
    t.game.setInput(fire);
    t.game.pressTrigger();
    const int frames = static_cast<int>(std::lround(seconds * fps));
    for (int i = 0; i < frames; i++) t.game.updateGame(1.0 / fps);
    return t.shotsFired() - before;
}
} // namespace

TEST(automatic_guns_fire_at_their_table_rate_at_any_frame_rate) {
    for (int gun : {loadout::HK416, loadout::P90, loadout::VECTOR}) {
        const double want = 1.0 + 1.0 / loadout::def(gun).fireDelay;   // in one second: the first round at 0, then the rate
        for (int fps : {30, 60, 144}) {
            const int got = roundsIn(gun, fps, 1.0);
            CHECK_MSG(std::fabs(got - want) <= 1.0 + 1e-9, "%s at %d fps: %d rounds in 1 s, table rate %.1f", loadout::def(gun).name,
                      fps, got, want);
        }
    }
    // Sold as different guns: in two seconds the P90 fires more than the HK416.
    CHECK(roundsIn(loadout::P90, 60, 2.0) > roundsIn(loadout::HK416, 60, 2.0));
}

namespace {
// The simulated time of every round fired while `step` runs `seconds` of frames (after an optional idle wait).
std::vector<double> roundTimes(int weapon, double seconds, double idle, const std::function<void(GameTest&)>& step) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    loadout::Loadout k;
    k.primary = weapon;
    t.applyKit(k);
    t.game.skipFade();
    t.run(1.0 + idle);
    std::vector<double> at;
    double seen = t.lastShotAt();
    const double end = t.simTime() + seconds;
    while (t.simTime() < end - 1e-9) {
        step(t);
        if (t.lastShotAt() != seen) {
            seen = t.lastShotAt();
            at.push_back(seen);
        }
    }
    return at;
}
bool gapsAtLeast(const std::vector<double>& at, double minGap, double maxGap, std::string& why) {
    for (size_t i = 1; i < at.size(); i++) {
        const double g = at[i] - at[i - 1];
        if (g < minGap - 1e-9 || g > maxGap + 1e-9) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "gap %zu is %.4f s (allowed %.4f to %.4f)", i, g, minGap, maxGap);
            why = buf;
            return false;
        }
    }
    return true;
}
} // namespace

TEST(held_fire_spaces_every_round_by_the_fire_delay_even_after_a_pause) {
    // Held through the game's own frame path (advance), after two seconds off the trigger: no banked rounds, no early
    // second round, and no round later than one step past its time.
    for (int fps : {30, 60, 144}) {
        const double fd = loadout::def(loadout::HK416).fireDelay;
        bool pressed = false;
        const std::vector<double> at = roundTimes(loadout::HK416, 1.0, 2.0, [&](GameTest& t) {
            InputState fire;
            fire.fireHeld = true;
            t.game.setInput(fire);
            if (!pressed) {
                t.game.pressTrigger();   // the click, before the frame runs (as the front ends do)
                CHECK(t.lastShotAt() == t.simTime());
                pressed = true;
            }
            t.game.advance(1.0 / fps);
        });
        std::string why;
        CHECK_MSG(at.size() >= 10, "%d fps: %zu rounds", fps, at.size());
        CHECK_MSG(gapsAtLeast(at, fd, fd + 1.0 / fps, why), "%d fps: %s", fps, why.c_str());
    }
}

TEST(clicking_a_pistol_every_frame_fires_no_faster_than_its_fire_delay) {
    const double fd = loadout::def(loadout::M9).fireDelay;
    const std::vector<double> at = roundTimes(loadout::M4, 2.0, 0.0, [&](GameTest& t) {
        if (t.player().weapon != 1) t.game.selectWeapon(1);   // the sidearm (an M9 by default)
        InputState fire;
        fire.fireHeld = true;
        t.game.setInput(fire);
        const int before = t.shotsFired();
        t.game.pressTrigger();   // a fresh click every frame
        if (t.shotsFired() > before) {
            CHECK(t.lastShotAt() == t.simTime());   // a click's round is timed at the click, not a step earlier
        }
        t.game.advance(1.0 / 30);
        t.game.setInput({});
        t.game.releaseTrigger();
    });
    std::string why;
    CHECK_MSG(at.size() >= 5, "%zu rounds", at.size());
    CHECK_MSG(gapsAtLeast(at, fd, 1e9, why), "%s", why.c_str());
}

TEST(a_fast_gun_drawn_after_a_slow_one_is_not_held_up_by_it) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    loadout::Loadout k;
    k.primary = loadout::SHOTGUN;   // 0.85 s between shots
    t.applyKit(k);
    t.game.skipFade();
    t.run(1.0);
    t.game.pressTrigger();
    t.run(0.05);
    const int afterShotgun = t.shotsFired();
    CHECK(afterShotgun >= 1);
    t.game.selectWeapon(1);   // the pistol
    t.run(0.5);               // well under the shotgun's delay, over the pistol's delay and its draw (0.35 s)
    t.game.pressTrigger();
    CHECK_MSG(t.shotsFired() == afterShotgun + 1, "the pistol did not fire 0.5 s after the shotgun");
}

TEST(no_gun_fires_faster_than_one_round_per_simulation_step) {
    // The trigger block counts on at most one round falling due per step (rounds in one step would share aim).
    for (int w = 0; w < loadout::WEAPON_COUNT; w++) {
        CHECK_MSG(loadout::def(w).fireDelay >= bal::MAX_SIM_STEP - 1e-9,
                  "%s: %.3f s", loadout::def(w).name, loadout::def(w).fireDelay);
    }
}

// ---- the main menu does not rebuild the level for a new sky, and PLAY keeps the level it shows (#202) ----

TEST(a_new_time_or_weather_relights_the_level_without_rebuilding_it) {
    GameTest t(1, 5, true);   // WAREHOUSE: a ground floor and floors above and below
    CHECK(t.levelCount() > 1);
    t.game.changeEnvironment({0, 0});   // day, clear
    const std::string name = t.mapName();
    const std::vector<IRect> walls = t.walls();
    const size_t enemies = t.activeEnemies().size();
    std::vector<size_t> fWalls, fEnemies, fLights;
    for (size_t i = 1; i < t.levelCount(); i++) {
        fWalls.push_back(t.stashedWalls(i));
        fEnemies.push_back(t.stashedEnemies(i));
        fLights.push_back(t.stashedLights(i));
    }
    const std::vector<uint8_t> dayShade = t.shadeGrid();
    t.game.changeEnvironment({1, 0});   // dusk: a low sun, long shadows
    CHECK(t.envNow().time == 1 && t.envNow().weather == 0);
    bool same = t.walls().size() == walls.size();
    for (size_t i = 0; same && i < walls.size(); i++) {
        same = t.walls()[i].x == walls[i].x && t.walls()[i].y == walls[i].y && t.walls()[i].width == walls[i].width;
    }
    CHECK(same && t.mapName() == name && t.activeEnemies().size() == enemies);
    for (size_t i = 1; i < t.levelCount(); i++) {   // every other floor came back whole from the stash
        CHECK(t.stashedWalls(i) == fWalls[i - 1] && t.stashedEnemies(i) == fEnemies[i - 1] && t.stashedLights(i) == fLights[i - 1]);
    }
    CHECK(t.shadeGrid() != dayShade);   // the shadows moved with the sun
}

TEST(play_keeps_the_backdrop_level_and_starts_a_fresh_round_on_it) {
    GameTest t(3, 5, true);   // TOWN, as the menu built it
    const env::Setting sky{1, 0};
    t.game.changeEnvironment(sky);
    CHECK(t.game.levelReusable(3, sky));
    CHECK(!t.game.levelReusable(4, sky));                // another map was picked
    CHECK(!t.game.levelReusable(3, env::Setting{2, 0}));  // another sky was picked
    const uint64_t sig = t.worldSig();
    const size_t enemies = t.activeEnemies().size();
    CHECK(enemies > 0);
    loadout::Loadout k;
    k.primary = loadout::MP7;
    t.game.startRoundOnThisLevel(k);
    CHECK(t.worldSig() == sig);                          // the same map
    CHECK(t.activeEnemies().size() == enemies);          // a full garrison, not added to the old one
    CHECK(t.player().health == 100 && t.game.currentLoadout().primary == loadout::MP7);
    CHECK(t.game.missionStats().xp == 0 && t.game.missionStats().moneyTotal() == 0);
    t.run(0.1);
    CHECK(!t.game.levelReusable(3, sky));                // played: the next PLAY builds afresh
    t.game.newLevel(3);
    CHECK(t.game.levelReusable(3, sky));
}


// ---- the held gun is not copied every frame (#204) ----

TEST(the_viewmodel_setup_shares_the_cached_gun_instead_of_copying_it) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    const auto a = t.viewmodelGun();
    const auto b = t.viewmodelGun();
    CHECK(a && b && a.get() == b.get());   // the same model, not a copy per frame
    CHECK(!a->model.polys.empty());
    loadout::Loadout k;
    k.primary = loadout::AK;
    t.applyKit(k);
    const auto c = t.viewmodelGun();
    CHECK(c.get() != a.get());             // another gun: built again
    CHECK(!a->model.polys.empty());        // ... and the old one is still whole for whoever holds it
}

// ---- text is fitted to a box by measured width, with an ellipsis only when cut (#173) ----

namespace {
const textfit::Measure kMono = [](const std::string& s) { return 7.0 * static_cast<double>(s.size()); };   // 7 px a character
}

TEST(wrapped_text_stays_inside_its_box_and_keeps_words_whole) {
    const std::string text = "Variable low-power scope: the wheel steps it from no zoom up to its full power.";
    const std::vector<std::string> lines = textfit::wrap(text, 140, 10, kMono);   // 20 characters a line
    CHECK(lines.size() > 1);
    std::string joined;
    for (const std::string& l : lines) {
        CHECK_MSG(kMono(l) <= 140, "line too wide: '%s'", l.c_str());
        CHECK(l.empty() || (l.front() != ' ' && l.back() != ' '));
        joined += (joined.empty() ? "" : " ") + l;
    }
    CHECK(joined == text);   // every word, whole and in order: nothing cut, so no ellipsis
}

TEST(text_that_does_not_fit_ends_in_an_ellipsis) {
    const std::string text = "Lands and makes noise for several seconds. Pulls enemies to it from far away.";
    const std::vector<std::string> two = textfit::wrap(text, 140, 2, kMono);
    CHECK(two.size() == 2);
    CHECK(kMono(two[1]) <= 140 && two[1].size() >= 3 && two[1].substr(two[1].size() - 3) == "...");
    CHECK(two[0].find("...") == std::string::npos);
    // One line: cut to fit with the ellipsis; short text comes back as it was.
    const std::string one = textfit::fit("NO UTILITY EQUIPPED", 70, kMono);
    CHECK_MSG(one == "NO UTIL...", "'%s'", one.c_str());                       // the short prefix is not thrown away
    CHECK(textfit::fit("SMOKE GRENADE BELT", 112, kMono) == "SMOKE GRENADE...");  // a cut on a word's end keeps the word
    CHECK(textfit::fit("FRAG GRENADE", 14, kMono).empty());                  // not even "..." fits
    CHECK(textfit::fit("FRAG", 70, kMono) == "FRAG");
    // A single word longer than the box is cut, not left to spill out.
    const std::vector<std::string> longWord = textfit::wrap("ANTIDISESTABLISHMENTARIANISM", 70, 3, kMono);
    for (const std::string& l : longWord) CHECK(kMono(l) <= 70);
    CHECK(textfit::wrap("", 70, 3, kMono).empty());
    CHECK(textfit::wrap("ONE TWO", 70, 0, kMono).empty());
    const std::vector<std::string> oneLine = textfit::wrap("ANTIDISESTABLISHMENTARIANISM AND MORE", 70, 1, kMono);
    CHECK(oneLine.size() == 1 && kMono(oneLine[0]) <= 70 && oneLine[0].substr(oneLine[0].size() - 3) == "...");
    const std::vector<std::string> spaced = textfit::wrap("ONE   TWO\nTHREE", 140, 3, kMono);   // runs and breaks collapse
    CHECK(spaced.size() == 1 && spaced[0] == "ONE TWO THREE");
}

// Breach charge: stuck on the door you face, goes off after its fuse, the door is gone, a soldier right behind it is
// stunned, and the bang is the loudest sound there is.
TEST(a_breach_charge_blows_the_door_off_and_stuns_the_soldier_behind_it) {
    using namespace loadout;
    CHECK(UTIL_BREACH < UTIL_COUNT && std::string(utilDef(UTIL_BREACH).name) == "BREACH CHARGE");
    CHECK(prog::requiredRank(prog::UTIL, UTIL_BREACH) > 1 && gunmodel::grenadeModel(UTIL_BREACH) != nullptr);
    const std::vector<IRect> wall{{1700, 700, 30, 240}, {1700, 1080, 30, 700}};
    const Door door(1700, 940, 30, 140, 0, 140);
    GameTest t;
    t.setMap(wall, {door});
    t.clearAllSoldiers();
    Enemy& e = t.addEnemy(1850, 1010, cfg::kPi, bal::Personality::Cautious);
    // Facing a wall, not the door: nothing is placed and nothing is spent.
    t.placePlayer(1640, 760, 0);
    t.player().util[UTIL_BREACH] = 1;
    t.throwKind(UTIL_BREACH);
    CHECK(t.grenades().empty() && t.player().util[UTIL_BREACH] == 1);
    // Facing the door: it is stuck on the door, on this side, and spent.
    t.placePlayer(1640, 1010, 0);
    t.player().util[UTIL_BREACH] = 1;
    t.throwKind(UTIL_BREACH);
    CHECK(t.grenades().size() == 1 && t.grenades()[0].kind == UTIL_BREACH && t.grenades()[0].door == 0);
    CHECK(t.grenades()[0].x < 1700 && t.grenades()[0].fuse == bal::BREACH_FUSE);
    CHECK(t.player().util[UTIL_BREACH] == 0);
    // It does not fly or move, and the door holds until the fuse runs out.
    t.placePlayer(1000, 1010, 0);   // stepped well back
    t.sounds().clear();
    e.stun = 0;
    t.run(bal::BREACH_FUSE - 0.3);
    CHECK(!t.door(0).broken && t.door(0).closed() && t.grenades().size() == 1 && t.grenades()[0].x < 1700);
    CHECK(e.stun <= 0);
    t.run(0.5);
    CHECK(t.grenades().empty());
    CHECK(t.door(0).broken && !t.door(0).closed());
    CHECK(e.stun > 1.0 || e.dead);
    CHECK(e.blindT > 0 || e.dead);
    bool loud = false;
    for (const SoundEvent& s : t.sounds()) {
        loud = loud || (s.cat == sound::Category::Explosion && s.db >= bal::NOISE_BREACH - 1e-6);
    }
    CHECK(loud);
}

TEST(a_breach_charge_does_not_stun_a_soldier_out_of_line_or_range) {
    using namespace loadout;
    const std::vector<IRect> wall{{1700, 700, 30, 240}, {1700, 1080, 30, 700}};
    GameTest t;
    t.setMap(wall, {Door(1700, 940, 30, 140, 0, 140)});
    t.clearAllSoldiers();
    t.addEnemy(2400, 1010, cfg::kPi, bal::Personality::Cautious);       // beyond the radius
    t.addEnemy(1850, 1300, cfg::kPi, bal::Personality::Cautious);       // behind the wall beside the doorway
    // (by index: a reference from the first addEnemy dangles once the second one grows the list)
    t.placePlayer(1000, 1010, 0);
    Grenade& g = t.addGrenade(UTIL_BREACH, 1696, 1010, 0.1);
    g.door = 0;
    t.enemy(0).stun = t.enemy(1).stun = 0;
    t.run(0.3);
    CHECK(t.door(0).broken);
    CHECK(t.enemy(0).stun <= 0 && t.enemy(1).stun <= 0);
}

TEST(breach_charges_are_saved_in_the_profile_kit) {
    using namespace loadout;
    Profile prof;
    for (int& u : prof.kit.utils) u = 0;
    prof.kit.utils[UTIL_BREACH] = 2;
    const std::string path = "build/test_profile_breach.txt";
    CHECK(prof.save(path));
    Profile back;
    CHECK(back.load(path) && back.kit.utils[UTIL_BREACH] == 2);
    std::remove(path.c_str());
}

// Extracting takes a moment (#89): stay at the point EXTRACT_HOLD; stepping away starts it over.
TEST(extraction_takes_a_moment_at_the_point_and_leaving_starts_it_over) {
    GameTest t(7, 2, true);
    t.clearEnemies();
    t.killStage(0); t.killStage(1); t.killStage(2);
    t.run(0.3);
    const Vec2 ex = t.extraction();
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD - 0.6);
    CHECK(!t.missionDone());
    CHECK(t.game.objectiveText().rfind("EXTRACTING", 0) == 0);
    t.placePlayer(ex.x + 1200, ex.y, 0);   // away: it starts over
    t.run(0.2);
    t.placePlayer(ex.x, ex.y, 0);
    t.run(bal::EXTRACT_HOLD - 0.6);
    CHECK(!t.missionDone());
    t.run(1.0);
    CHECK(t.missionDone());
}

// ---- the called extraction helicopter ----

TEST(extraction_is_called_by_radio_once_clear_and_the_bird_comes_after_a_delay) {
    GameTest t(7, 2, true);
    t.calledOn(true);
    t.game.callExtraction();                                   // sections still to clear: no call
    CHECK(t.game.extractState() == Game::Extract::Idle && !t.game.extractionAvailable());
    for (int s = 0; s < 3; s++) {
        t.killStage(s);
        t.run(0.2);
    }
    CHECK(t.game.extractionAvailable() && !t.missionDone());
    const Vec2 ex = t.extraction();
    t.placePlayer(ex.x, ex.y, 0);                              // standing on the point does nothing any more
    t.run(0.5);
    CHECK(!t.missionDone() && t.game.extractState() == Game::Extract::Idle);
    t.game.callExtraction();
    CHECK(t.game.extractState() == Game::Extract::Called);
    t.run(bal::EXTRACT_DELAY - 3.0);
    CHECK(t.heli().phase == Game::Heli::Phase::None);          // not yet
    t.run(6.0);
    CHECK(t.game.extractState() == Game::Extract::Inbound && t.heli().friendly && t.heli().phase == Game::Heli::Phase::Inbound);
    t.game.callExtraction();                                   // calling again changes nothing
    CHECK(t.game.extractState() == Game::Extract::Inbound);
}

TEST(extraction_completes_only_with_the_bird_on_the_ground_and_you_at_the_lz) {
    GameTest t(7, 2, true);
    t.calledOn(true);
    for (int s = 0; s < 3; s++) {
        t.killStage(s);
        t.run(0.2);
    }
    const Vec2 ex = t.extraction();
    t.game.callExtraction();
    t.run(bal::EXTRACT_DELAY + 1.0);
    CHECK(t.heli().friendly && !t.heli().landed());
    t.placePlayer(ex.x, ex.y, 0);
    t.run(2.0);
    CHECK(!t.missionDone());                                   // it is still in the air
    bool landedBeforeDone = false;
    for (int i = 0; i < 60 && !t.missionDone(); i++) {
        t.run(1.0, {}, [&]() { t.player().health = 100; t.placePlayer(ex.x, ex.y, 0); });
        landedBeforeDone = t.heli().landed();
    }
    CHECK(t.missionDone() && landedBeforeDone);

    // Away from the LZ while it sits on the ground: nothing, then it leaves, and the call can be made again.
    GameTest u(7, 2, true);
    u.calledOn(true);
    for (int s = 0; s < 3; s++) {
        u.killStage(s);
        u.run(0.2);
    }
    const Vec2 lz = u.extraction();
    u.placePlayer(lz.x + 900, lz.y, 0);
    u.game.callExtraction();
    for (int i = 0; i < 40 && !u.heli().landed(); i++) {
        u.run(1.0, {}, [&]() { u.player().health = 100; u.placePlayer(lz.x + 900, lz.y, 0); });
    }
    CHECK(u.heli().landed() && !u.missionDone());
    u.run(bal::EXTRACT_WAIT + 3.0, {}, [&]() { u.player().health = 100; });
    CHECK(!u.missionDone() && u.heli().phase == Game::Heli::Phase::Leaving);
    u.run(25.0, {}, [&]() { u.player().health = 100; });
    CHECK(u.game.extractState() == Game::Extract::Idle && !u.missionDone());
    u.game.callExtraction();
    CHECK(u.game.extractState() == Game::Extract::Called);
}

TEST(the_extraction_rotor_is_heard_at_the_lz_and_the_bird_cannot_be_shot_down) {
    GameTest t(7, 2, true);
    t.calledOn(true);
    for (int s = 0; s < 3; s++) {
        t.killStage(s);
        t.run(0.2);
    }
    const Vec2 ex = t.extraction();
    t.game.callExtraction();
    bool noise = false;
    auto sample = [&]() {
        t.player().health = 100;
        for (const SoundEvent& ev : t.sounds()) {
            noise = noise || (ev.source == -3 && std::hypot(ev.x - ex.x, ev.y - ex.y) < 1 && ev.db == bal::NOISE_EXTRACT_HELI);
        }
    };
    t.run(bal::EXTRACT_DELAY + 1.0, {}, sample);
    t.run(2.0, {}, sample);
    CHECK(noise);
    // A soldier within earshot goes to look at the LZ.
    t.addEnemy(ex.x + 400, ex.y, 0, bal::Personality::Cautious);
    bool heard = false;
    t.run(3.0, {}, [&]() {
        t.player().health = 100;
        const Enemy& e = t.soldiers().back();
        heard = heard || (e.hasHeard && std::hypot(e.heardPos.x - ex.x, e.heardPos.y - ex.y) < 400);
    });
    CHECK_MSG(heard, "soldier did not hear the rotor");
    // Rounds and blasts pass it by.
    const Game::Heli& h = t.heli();
    CHECK(h.friendly);
    const double cz = h.z + 1.5 * bal::HELI_SCALE;
    CHECK(t.heliHit(h.x - 2000, h.y, cz, h.x + 2000, h.y, cz) < 0);
    t.blastAt(h.x, h.y, bal::GRENADE_RADIUS * 2, bal::GRENADE_DAMAGE);
    CHECK(h.health == bal::HELI_HEALTH && !t.game.damageHeli(5000));
}

TEST(the_radio_key_is_a_rebindable_action_defaulting_to_l) {
    settings::Settings s;
    CHECK(s.keys[settings::ACT_RADIO] == 'L');
    for (int a = 0; a < settings::ACTION_COUNT; a++) {
        for (int b = a + 1; b < settings::ACTION_COUNT; b++) {
            CHECK_MSG(s.keys[a] != s.keys[b] || s.keys[a] == settings::kKeyNone, "actions %d and %d share a key", a, b);
        }
    }
}

TEST(the_called_extraction_lz_is_open_ground_outdoors_on_every_staged_layout) {
    GameTest::calledDefault = true;
    int staged = 0;
    for (int layout = 0; layout < 9; layout++) {
        for (uint64_t seed = 1; seed <= 3; seed++) {
            GameTest t(layout, seed, false);
            if (t.stageCount() == 0) {
                continue;
            }
            staged++;
            CHECK_MSG(t.lzOutdoor(), "layout %d seed %d: the LZ is indoors or cramped %s", layout, static_cast<int>(seed), t.lzDebug().c_str());
        }
    }
    GameTest::calledDefault = false;
    CHECK(staged > 0);
}

// ---- morale, falling back, surrender and arrest (GameMorale.cpp, core/Morale.h) ----

TEST(morale_drops_by_personality_recovers_slowly_and_clamps) {
    using bal::Personality;
    const double cautious = 1.0 - morale::after(1.0, Personality::Cautious, 0.2);
    const double flanker = 1.0 - morale::after(1.0, Personality::Flanker, 0.2);
    const double aggressive = 1.0 - morale::after(1.0, Personality::Aggressive, 0.2);
    const double sentry = 1.0 - morale::after(1.0, Personality::Sentry, 0.2);
    CHECK_MSG(cautious > flanker && flanker > aggressive && aggressive > sentry, "%.3f %.3f %.3f %.3f", cautious, flanker, aggressive, sentry);
    CHECK(sentry < 0.07 && std::fabs(flanker - 0.2) < 1e-9);
    CHECK(morale::after(0.1, Personality::Cautious, 5.0) == 0.0 && morale::after(0.5, Personality::Sentry, -5.0) == 1.0);
    // One scare that breaks a Cautious man's nerve leaves a Sentry steady.
    CHECK(morale::shouldRetreat(morale::after(1.0, Personality::Cautious, 0.4), Personality::Cautious));
    CHECK(!morale::shouldRetreat(morale::after(1.0, Personality::Sentry, 0.4), Personality::Sentry));
    // Recovery is slow (a Cautious man needs most of a minute to come back from a scare) and capped at 1.
    const double r = morale::recovered(0.3, Personality::Cautious, 10.0);
    CHECK(r > 0.3 && r < 0.6 && morale::recovered(0.99, Personality::Flanker, 100.0) == 1.0);
    CHECK(morale::recovered(0.3, Personality::Cautious, 10.0, bal::MORALE_RALLY_RATE) > r);
    // A man who has fallen back stays back until morale is clear of the line.
    const double line = bal::moraleProfile(Personality::Flanker).retreatBelow;
    CHECK(morale::stillRetreating(line + 0.05, Personality::Flanker) && !morale::shouldRetreat(line + 0.05, Personality::Flanker));
    // Cautious breaks first, a Sentry almost never.
    CHECK(bal::moraleProfile(Personality::Cautious).retreatBelow > bal::moraleProfile(Personality::Flanker).retreatBelow
          && bal::moraleProfile(Personality::Flanker).retreatBelow > bal::moraleProfile(Personality::Aggressive).retreatBelow
          && bal::moraleProfile(Personality::Aggressive).retreatBelow > bal::moraleProfile(Personality::Sentry).retreatBelow);
}

TEST(a_shout_works_more_often_on_a_low_morale_flashed_lone_or_unaware_soldier_up_close) {
    using bal::Personality;
    morale::YieldCase base;
    base.dist = 400;
    const double steady = morale::yieldChance(1.0, Personality::Flanker, base);
    const double shaken = morale::yieldChance(0.3, Personality::Flanker, base);
    const double broken = morale::yieldChance(0.0, Personality::Flanker, base);
    CHECK_MSG(steady < shaken && shaken < broken && broken <= bal::SHOUT_MAX, "%.2f %.2f %.2f", steady, shaken, broken);
    morale::YieldCase c = base;
    c.blind = true;
    CHECK(morale::yieldChance(1.0, Personality::Flanker, c) > steady);
    c = base;
    c.alone = true;
    CHECK(morale::yieldChance(1.0, Personality::Flanker, c) > steady);
    c = base;
    c.unaware = true;
    CHECK(morale::yieldChance(1.0, Personality::Flanker, c) > steady);
    c = base;
    c.dist = 150;
    CHECK(morale::yieldChance(0.5, Personality::Flanker, c) > morale::yieldChance(0.5, Personality::Flanker, base));
    c.dist = bal::SHOUT_RANGE;
    CHECK(morale::yieldChance(0.5, Personality::Flanker, c) < morale::yieldChance(0.5, Personality::Flanker, base));
    CHECK(morale::yieldChance(0.3, Personality::Cautious, base) > morale::yieldChance(0.3, Personality::Sentry, base));
    c = base;
    c.posted = true;
    CHECK(morale::yieldChance(0.3, Personality::Flanker, c) < shaken);

    // In the game: of two lines of soldiers in front of the player, the shaken line gives up far more often.
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    for (int k = 0; k < 20; k++) {
        Enemy& low = t.addEnemy(900, 1500 + k * 30.0, cfg::kPi, Personality::Flanker);
        low.morale = 0.1;
        Enemy& high = t.addEnemy(1100, 1500 + k * 30.0, cfg::kPi, Personality::Flanker);
        high.morale = 1.0;
    }
    t.shout();
    int lowYield = 0, highYield = 0;
    for (size_t i = 0; i < t.soldiers().size(); i++) {
        (i % 2 == 0 ? lowYield : highYield) += t.enemy(i).surrendered ? 1 : 0;
    }
    CHECK_MSG(lowYield >= 10 && lowYield > highYield + 5, "low %d high %d", lowYield, highYield);
    CHECK(t.shoutCooldown() > 0);
    const int before = lowYield + highYield;
    t.shout();   // still cooling down: nothing more happens
    int after = 0;
    for (const Enemy& e : t.soldiers()) after += e.surrendered ? 1 : 0;
    CHECK(after == before);
}

TEST(a_mate_dying_in_sight_or_close_lowers_morale_and_far_ones_keep_theirs) {
    using bal::Personality;
    GameTest t;
    t.setMap({{2150, 1500, 30, 600}});                              // a wall between the pair at x 2000 and 2300
    t.placePlayer(500, 500, 0);
    t.addEnemy(2000, 1800, 0, Personality::Flanker);                // sees the victim
    t.addEnemy(2300, 1800, 0, Personality::Flanker);                // the victim
    t.addEnemy(1300, 1800, 0, Personality::Flanker);                // sees him, 1000 away: out of the radius
    t.addEnemy(1700, 1800, 0, Personality::Flanker);                // on the near side of the wall, 600 away
    t.addEnemy(2200, 1400, 0, Personality::Cautious);               // 400 away, wall in the way but close: hears it
    t.addEnemy(2350, 1800, 0, Personality::Sentry);                 // right beside him
    t.enemy(0).x = 2400; t.enemy(0).y = 1800;                       // (same side of the wall as the victim)
    t.kill(t.enemy(1));
    CHECK_MSG(std::fabs(t.enemy(0).morale - (1.0 - bal::MORALE_MATE_DIED_SEEN)) < 1e-9, "seen %.3f", t.enemy(0).morale);
    CHECK(t.enemy(2).morale == 1.0);                                // too far
    CHECK(t.enemy(3).morale == 1.0);                                // wall, and beyond the near radius
    CHECK(t.enemy(4).morale < 1.0 && t.enemy(4).morale > 0.0);      // heard from close by (and Cautious takes it harder)
    CHECK(t.enemy(5).morale > 1.0 - bal::MORALE_MATE_DIED_SEEN * 0.3 && t.enemy(5).morale < 1.0);   // a Sentry hardly notices
    CHECK(t.enemy(0).moraleQuietT == 0);
}

TEST(a_hit_a_grenade_and_a_flashbang_each_cost_morale) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 500, 0);
    Enemy& a = t.addEnemy(2000, 1800, 0, Personality::Flanker);
    t.damage(a, 6.0);
    CHECK_MSG(std::fabs(a.morale - (1.0 - bal::MORALE_HIT - bal::MORALE_HIT_PER_HP * 6.0 / a.maxHealth)) < 1e-9, "morale %.3f", a.morale);
    t.moraleHit(a, bal::MORALE_FLASHBANG);
    CHECK(a.morale < 0.7);
    Enemy& b = t.addEnemy(3000, 1800, 0, Personality::Flanker);
    t.flash(3200, 1800);
    CHECK_MSG(b.morale < 1.0 && b.blindT > 0, "flash morale %.3f", b.morale);
}

TEST(a_soldier_alone_and_low_on_ammo_loses_heart_in_a_fight_and_a_mate_nearby_stops_the_drain) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    Enemy& lone = t.addEnemy(1500, 1800, cfg::kPi, Personality::Flanker);
    lone.aw.state = AwareState::Combat;
    lone.ammo = 2;
    t.run(5.0);
    CHECK_MSG(t.enemy(0).morale < 0.95, "alone morale %.3f", t.enemy(0).morale);
    GameTest u;
    u.setMap({});
    u.placePlayer(500, 1800, 0);
    u.addEnemy(1500, 1800, cfg::kPi, Personality::Flanker).aw.state = AwareState::Combat;
    u.addEnemy(1600, 1900, cfg::kPi, Personality::Flanker);
    u.run(5.0);
    CHECK(u.enemy(0).morale == 1.0);                               // a mate close by, a full magazine
}

TEST(a_soldier_with_broken_nerve_falls_back_toward_a_mate_and_a_steady_one_does_not) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    Enemy& shaky = t.addEnemy(1500, 1800, cfg::kPi, Personality::Cautious);
    shaky.aw.state = AwareState::Combat;
    shaky.morale = 0.3;
    t.addEnemy(3500, 1800, cfg::kPi, Personality::Cautious);        // a mate well behind him
    Enemy& steady = t.addEnemy(1000, 2400, cfg::kPi, Personality::Cautious);
    steady.aw.state = AwareState::Combat;
    steady.morale = 0.9;
    t.run(0.6);
    CHECK(t.tactic(t.enemy(0), Tactic::Retreat));
    CHECK(!t.tactic(t.enemy(2), Tactic::Retreat));
    t.run(4.0);
    CHECK_MSG(t.enemy(0).x > 1700, "fell back to x %.0f", t.enemy(0).x);
    CHECK(!t.enemy(0).surrendered);
    // A Sentry at the same morale holds (his line is far lower).
    GameTest s;
    s.setMap({});
    s.placePlayer(500, 1800, 0);
    Enemy& sentry = s.addEnemy(1500, 1800, cfg::kPi, Personality::Sentry);
    sentry.aw.state = AwareState::Combat;
    sentry.morale = 0.3;
    s.run(0.6);
    CHECK(!s.tactic(s.enemy(0), Tactic::Retreat));
}

TEST(a_broken_cornered_soldier_close_to_the_player_gives_up_unasked) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    Enemy& e = t.addEnemy(800, 1800, cfg::kPi, Personality::Cautious);   // alone, 300 away
    e.aw.state = AwareState::Combat;
    e.morale = 0.05;
    t.run(2.0);
    CHECK(t.enemy(0).surrendered);
    CHECK(t.killCount() == 0);
}

TEST(a_surrendered_soldier_is_out_of_the_fight_no_listener_no_alarm_no_radio) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 500, 0);
    Enemy& e = t.addEnemy(2000, 1800, cfg::kPi, Personality::Flanker);
    e.aw.state = AwareState::Combat;
    t.surrender(e);
    t.addEnemy(2200, 1800, cfg::kPi, Personality::Flanker);
    t.setAlertBar(0);
    t.run(3.0);
    CHECK(t.alertBar() < 0.01);                                     // a man with his hands up is not an alarm
    CHECK(t.enemy(0).vx == 0 && t.enemy(0).vy == 0 && !t.enemy(0).canSee);
    CHECK(std::fabs(normAng(t.enemy(0).facing - std::atan2(500 - 1800, 500 - 2000))) < 0.2);   // watching you
    // Deaf to noise: a loud shot beside him does not wake or move him.
    t.enemy(0).aw = Awareness{};
    t.noise(110);
    t.run(0.5);
    CHECK(t.enemy(0).aw.state == AwareState::Unaware && !t.enemy(0).hasHeard);
    // Not a radio recipient or reporter.
    t.enemy(1).aw.state = AwareState::Combat;
    t.radio(t.enemy(1));
    CHECK(!t.radioQueued(t.enemy(0).id));
    // Not a hunter in the squad logic, and the others' death does not alarm him.
    t.kill(t.enemy(1));
    CHECK(t.enemy(0).aw.state == AwareState::Unaware && t.enemy(0).surrendered);
}

// Left alone out of your sight, a surrendered man gets up, alert, and falls back; while you watch him he stays down
// (#507). His rifle lies in front of him while he kneels: the pose builds it on the ground in both renderers.
TEST(a_surrendered_soldier_left_unwatched_gets_up_and_falls_back) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Enemy& e = t.addEnemy(1400, 1800, cfg::kPi, Personality::Flanker);
    e.aw.state = AwareState::Combat;
    t.surrender(e);
    const double facing = t.enemy(0).facing;
    t.run(bal::SURRENDER_STAND_DOWN + 5);
    CHECK(t.enemy(0).surrendered);                 // watched from 400 units: he stays on his knees
    CHECK(t.enemy(0).facing == facing);            // and still, over his rifle
    t.placePlayer(1000 - bal::SURRENDER_WATCH_DIST - 400, 1800, 0);
    t.run(bal::SURRENDER_STAND_DOWN - 1);
    CHECK(t.enemy(0).surrendered);
    t.run(1.5);
    CHECK(!t.enemy(0).surrendered);
    CHECK(t.enemy(0).aw.atLeast(AwareState::Alert));
    CHECK_MSG(t.enemy(0).tactic == Tactic::Retreat, "tactic %d morale %.3f aw %d", static_cast<int>(t.enemy(0).tactic), t.enemy(0).morale, static_cast<int>(t.enemy(0).aw.state));
    SoldierPose kneel;
    kneel.armed = false;
    kneel.handsUp = true;
    CHECK(!buildSoldierWeapon(kneel, 1).polys.empty());   // the rifle, on the ground
    SoldierPose bare;
    bare.armed = false;
    CHECK(buildSoldierWeapon(bare, 1).polys.empty());
}

// Gunners and snipers lose heart too (#507): a broken one leaves his post and falls back like a rifleman.
TEST(a_posted_soldier_who_loses_heart_falls_back) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    Enemy& e = t.addEnemy(1600, 1800, cfg::kPi, Personality::Flanker);
    e.type = EnemyType::MachineGunner;
    e.aw.state = AwareState::Combat;
    e.morale = 0.05;
    CHECK(e.posted());
    t.run(0.2);
    CHECK(t.enemy(0).tactic == Tactic::Retreat || t.enemy(0).surrendered);
}

TEST(holding_the_interact_key_restrains_a_kneeling_soldier_and_pays_more_than_a_kill) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    Enemy& e = t.addEnemy(600, 1800, cfg::kPi, Personality::Flanker);
    t.surrender(e);
    CHECK(t.arrestTarget() == 0);
    const int money = t.money(), xp = t.profile().xp, kills = t.killCount();
    InputState hold;
    hold.interact = true;
    t.run(bal::ARREST_TIME * 0.5, hold);
    CHECK(t.arrestProgress() > 0.3 && t.arrestProgress() < 0.7 && t.soldiers().size() == 1);
    t.run(0.2);                                                     // let go: the progress is lost
    CHECK(t.arrestProgress() == 0 && t.soldiers().size() == 1 && t.enemy(0).surrendered);
    t.run(bal::ARREST_TIME + 0.3, hold);
    CHECK_MSG(t.soldiers().empty(), "%zu soldiers left", t.soldiers().size());   // led away
    CHECK(t.money() + t.pot() == money + bal::REWARD_ARREST && t.profile().xp == xp + bal::XP_ARREST);
    CHECK(bal::REWARD_ARREST > bal::REWARD_KILL + bal::REWARD_HEADSHOT && bal::XP_ARREST > bal::XP_KILL + bal::XP_HEADSHOT);
    CHECK(t.killCount() == kills && t.game.missionStats().arrests == 1);
    CHECK(t.game.missionStats().money[prog::MONEY_ARRESTS] == bal::REWARD_ARREST);
    CHECK(t.game.missionStats().executions == 0);
    // Out of reach, behind you, or not surrendered: nothing to restrain.
    Enemy& far = t.addEnemy(1400, 1800, cfg::kPi, Personality::Flanker);
    t.surrender(far);
    CHECK(t.arrestTarget() < 0);
    Enemy& armed = t.addEnemy(600, 1800, cfg::kPi, Personality::Flanker);
    (void)armed;
    CHECK(t.arrestTarget() < 0);
    t.placePlayer(500, 1800, cfg::kPi);                              // turned away from the far one
    t.surrender(t.enemy(1));
    t.enemy(1).x = 600;
    CHECK(t.arrestTarget() < 0);
}

TEST(shooting_a_surrendered_soldier_pays_nothing_and_costs_grade_points) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 1800, 0);
    Enemy& e = t.addEnemy(900, 1800, cfg::kPi, Personality::Flanker);
    t.surrender(e);
    const int money = t.money(), xp = t.profile().xp, kills = t.killCount();
    t.setAlertBar(0);
    t.damage(t.enemy(0), 1000.0, true);                              // a headshot, even
    CHECK(t.enemy(0).dead);
    CHECK(t.money() == money && t.profile().xp == xp && t.killCount() == kills);
    CHECK(t.game.missionStats().executions == 1 && t.game.missionStats().headshots == 0
          && t.game.missionStats().money[prog::MONEY_KILLS] == 0);
    CHECK(t.game.gradeNow().penalty == bal::GRADE_EXECUTION_COST);
    // Wounding him counts once, and neither alarms the others nor stands him up.
    Enemy& w = t.addEnemy(900, 2000, cfg::kPi, Personality::Flanker);
    t.surrender(w);
    t.damage(t.enemy(1), 5.0);
    t.damage(t.enemy(1), 5.0);
    CHECK(t.game.missionStats().executions == 2 && t.enemy(1).surrendered && t.enemy(1).aw.state == AwareState::Unaware);
    // The grade: the penalty comes off the score, never below zero.
    prog::GradeInput in;
    in.won = true;
    const int clean = prog::gradeMission(in).score;
    in.executions = 2;
    const prog::MissionGrade g = prog::gradeMission(in);
    CHECK(g.penalty == 2 * bal::GRADE_EXECUTION_COST && g.score == clean - g.penalty);
    in.executions = 99;
    CHECK(prog::gradeMission(in).score == 0);
}

TEST(a_soldier_who_gives_up_in_sight_shakes_the_mates_who_see_it) {
    using bal::Personality;
    GameTest t;
    t.setMap({});
    t.placePlayer(500, 500, 0);
    t.addEnemy(2000, 1800, 0, Personality::Flanker);
    t.addEnemy(2300, 1800, 0, Personality::Flanker);
    t.surrender(t.enemy(0));
    CHECK(std::fabs(t.enemy(1).morale - (1.0 - bal::MORALE_MATE_SURRENDERED)) < 1e-9);
    CHECK(t.enemy(0).morale == 1.0);                                 // not on himself
}

// ---- security cameras ----

TEST(a_camera_sees_you_only_in_its_cone_and_with_a_clear_line) {
    GameTest t;
    t.setMap({{2300, 1000, 40, 1600}});
    t.addCam(2000, 1800, 0);   // looks along +x, away from the player
    t.placePlayer(1500, 1800, 0);
    CHECK(!t.camSees(0));   // the player is behind it
    t.cams()[0].aim = cfg::kPi;   // now it looks the player's way
    CHECK(t.camSees(0));
    t.cams()[0].aim = cfg::kPi + 0.2;   // within the half cone
    CHECK(t.camSees(0));
    t.cams()[0].aim = cfg::kPi + bal::CAM_FOV_HALF + 0.3;   // outside it
    CHECK(!t.camSees(0));
    t.cams()[0].aim = cfg::kPi;
    t.placePlayer(1500 - bal::CAM_RANGE, 1800, 0);   // too far
    CHECK(!t.camSees(0));
    // A wall between: no line.
    GameTest w;
    w.setMap({{1750, 1000, 40, 1600}});
    w.addCam(2000, 1800, 0).aim = cfg::kPi;
    w.placePlayer(1500, 1800, 0);
    CHECK(!w.camSees(0));
    // Not on the camera's wall side of a low prop: a low box does not hide a standing player.
    GameTest low;
    low.setMap({{1750, 1700, 40, 200}}, {}, ZoneType::Street, {0.3f});
    low.addCam(2000, 1800, 0).aim = cfg::kPi;
    low.placePlayer(1500, 1800, 0);
    CHECK(low.camSees(0));
}

TEST(crouching_darkness_and_closeness_change_how_fast_a_camera_fills) {
    auto rate = [](double dist, bool crouch, bool dark) {
        GameTest t;
        t.setMap({}, {}, ZoneType::Interior);
        t.addCam(2000, 1800, 0).aim = cfg::kPi;
        t.placePlayer(2000 - dist, 1800, 0);
        t.player().crouched = crouch;
        if (dark) {
            for (size_t i = 0; i < t.lightCount(); i++) {
                t.breakLight(i);
            }
        }
        double r = 0;
        CHECK(t.camSees(0, &r));
        return r;
    };
    const double stand = rate(300, false, false);
    CHECK(stand > 0);
    CHECK(rate(300, true, false) < stand * 0.7);
    CHECK(rate(300, false, true) < stand);
    CHECK(rate(550, false, false) < stand);   // far away is slower
    // Full light, close, standing: a few seconds, as the balance says.
    CHECK(rate(100, false, false) * bal::CAM_DETECT_TIME > 0.8);
}

TEST(a_camera_that_sees_you_long_enough_beeps_and_calls_the_nearest_squad) {
    GameTest t;
    t.setMap({{2300, 1000, 40, 1600}});
    t.addEnemy(2800, 1800, 0, bal::Personality::Aggressive);   // across a wall: sees nothing himself
    t.addEnemy(300, 300, 0, bal::Personality::Aggressive);     // far away: never hears
    t.addCam(2000, 1800, cfg::kPi);
    t.placePlayer(1500, 1800, 0);
    t.player().health = 1e9;
    const int detections = t.detections();
    t.run(1.0);
    CHECK(t.enemy(0).aw.state == AwareState::Unaware);   // not yet: it takes time
    t.run(6.0);
    CHECK(t.cams()[0].cooldown > 0);
    CHECK(t.detections() > detections);
    CHECK(t.enemy(0).aw.state >= AwareState::Suspicious);
    CHECK(t.enemy(0).hasLkp);
    CHECK(std::hypot(t.enemy(0).lkp.x - 1500, t.enemy(0).lkp.y - 1800) <= bal::RADIO_ERROR + 1);   // roughly where
    CHECK(t.enemy(1).aw.state == AwareState::Unaware);
}

TEST(a_camera_does_not_fill_while_the_player_is_out_of_its_view) {
    GameTest t;
    t.setMap({});
    t.addCam(2000, 1800, 0).aim = 0;
    t.placePlayer(1500, 1800, 0);   // behind it
    t.player().health = 1e9;
    t.run(4.0);
    CHECK(t.cams()[0].seen == 0 || t.cams()[0].cooldown == 0);
    CHECK(t.cams()[0].cooldown == 0);
}

TEST(a_round_or_a_blast_puts_a_camera_out_for_good) {
    GameTest t;
    t.setMap({});
    t.addCam(2000, 1800, cfg::kPi);
    t.addCam(3000, 1800, cfg::kPi);
    t.placePlayer(1500, 1800, 0);
    CHECK(!t.shootCams(1500, 1800, 2000, 1900, 0.8));      // misses it by 100
    CHECK(!t.shootCams(1500, 1800, 2000, 1800, 0.3));      // too low
    CHECK(!t.cams()[0].dead);
    CHECK(t.shootCams(1500, 1800, 2000, 1805, 0.8));
    CHECK(t.cams()[0].dead);
    CHECK(!t.camSees(0));
    t.player().health = 1e9;
    t.run(8.0);
    CHECK(t.cams()[0].cooldown == 0);   // never raised the alarm
    t.blastCams(2950, 1800, 200);
    CHECK(t.cams()[1].dead);
}

TEST(generated_interiors_get_a_few_cameras_on_their_walls_and_the_same_map_the_same_ones) {
    int withCams = 0;
    for (int layout = 0; layout < 6; layout++) {
        GameTest a(layout, 5, false);
        GameTest b(layout, 5, false);
        CHECK(a.cams().size() == b.cams().size());
        CHECK(static_cast<int>(a.cams().size()) <= bal::CAM_MAX);
        for (size_t i = 0; i < a.cams().size(); i++) {
            const GameTest::Cam& c = a.cams()[i];
            CHECK(c.x == b.cams()[i].x && c.y == b.cams()[i].y);
            CHECK(a.freeAt(c.x, c.y, 4));   // hangs in the open, off its wall
            for (size_t j = 0; j < i; j++) {
                CHECK(std::hypot(c.x - a.cams()[j].x, c.y - a.cams()[j].y) >= bal::CAM_SPACING);
            }
        }
        withCams += !a.cams().empty();
    }
    CHECK(withCams >= 1);
}

TEST(starting_a_medkit_and_changing_floor_play_no_synthesised_beep) {
    {
        GameTest t(-1, 1, false, true);   // every sample counts as loaded
        t.setMap({});
        t.placePlayer(1000, 1000, 0);
        t.setHealth(30);
        const int before = t.audio.toneRequests();
        t.medkit();
        CHECK(t.healT() > 1.9);
        CHECK(t.audio.toneRequests() == before);
    }
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    const Stair st = t->stairs()[0];
    const int before = t->audio.toneRequests();
    t->climb(st);
    CHECK(t->level() == st.toLevel);
    CHECK(t->audio.toneRequests() == before);
}

TEST(flinch_kick_scales_with_damage_is_capped_and_springs_back_exactly) {
    CHECK(flinch::Punch::magnitude(20, 1, bal::FLINCH_PER_DMG, bal::FLINCH_MAX) > flinch::Punch::magnitude(10, 1, bal::FLINCH_PER_DMG, bal::FLINCH_MAX));
    CHECK(flinch::Punch::magnitude(5000, 1, bal::FLINCH_PER_DMG, bal::FLINCH_MAX) == bal::FLINCH_MAX);
    CHECK(flinch::Punch::magnitude(20, 0, bal::FLINCH_PER_DMG, bal::FLINCH_MAX) == 0);
    // The same half second at 30 and at 240 frames a second leaves the same offset, and the sum of the steps is minus the kick.
    flinch::Punch a, b;
    const flinch::Delta ka = a.hit(0.02, 0.0, 0.7, bal::FLINCH_MAX_OFFSET);
    b.hit(0.02, 0.0, 0.7, bal::FLINCH_MAX_OFFSET);
    double sumA = ka.pitch;
    for (int i = 0; i < 15; i++) sumA += a.step(1.0 / 30, bal::FLINCH_RATE).pitch;
    for (int i = 0; i < 120; i++) b.step(1.0 / 240, bal::FLINCH_RATE);
    CHECK(std::fabs(a.pitch - b.pitch) < 1e-9);
    CHECK(a.pitch == 0 && std::fabs(sumA) < 1e-9);   // settled inside half a second, nets out to nothing
    flinch::Punch c;
    c.hit(0.02, 0.0, 0.7, bal::FLINCH_MAX_OFFSET);
    for (int i = 0; i < 3; i++) c.step(0.02, bal::FLINCH_RATE);
    CHECK(c.pitch > 0 && c.pitch < 0.02);   // a recovery, not a snap
    // A burst of hits never pushes the view past the cap.
    flinch::Punch d;
    for (int i = 0; i < 40; i++) d.hit(0.035, 1.0, 0.7, bal::FLINCH_MAX_OFFSET);
    CHECK(d.pitch <= bal::FLINCH_MAX_OFFSET && std::fabs(d.yaw) <= bal::FLINCH_MAX_OFFSET);
}

TEST(a_hit_knocks_the_players_aim_up_and_away_from_the_side_and_it_settles_back) {
    GameTest r, l;
    const double a0 = r.player().angle, p0 = r.player().pitch;
    r.hurt(20, r.player().angle + 1.5707963, true);   // from the right
    l.hurt(20, l.player().angle - 1.5707963, true);   // from the left
    CHECK(r.player().pitch > p0 && r.flinchPitch() > 0);
    CHECK(r.flinchYaw() < 0 && l.flinchYaw() > 0);   // pushed away from the side the round came from
    CHECK(r.player().angle < a0);
    GameTest big, small;
    big.hurt(40, big.player().angle + 3.14159, true);
    small.hurt(10, small.player().angle + 3.14159, true);
    CHECK(big.flinchPitch() > small.flinchPitch() && std::fabs(big.flinchYaw()) < 1e-6);   // from behind: straight up
    for (int i = 0; i < 40; i++) r.injuryStep(1.0 / 60);   // two thirds of a second
    CHECK(r.flinchPitch() == 0 && r.flinchYaw() == 0);
    CHECK(std::fabs(r.player().pitch - p0) < 1e-9 && std::fabs(r.player().angle - a0) < 1e-9);
}

TEST(hit_flinch_setting_scales_the_kick_and_zero_turns_it_off_and_saves) {
    GameTest full, half, off;
    half.setHitFlinch(0.5);
    off.setHitFlinch(0);
    full.hurt(30, 0, true);
    half.hurt(30, 0, true);
    const double p0 = off.player().pitch;
    off.hurt(30, 0, true);
    CHECK(half.flinchPitch() > 0 && std::fabs(half.flinchPitch() - full.flinchPitch() * 0.5) < 1e-12);
    CHECK(off.flinchPitch() == 0 && off.player().pitch == p0 && off.hurtPulse() > 0);   // the rest of the hurt still shows
    settings::Settings s;
    CHECK(s.hitFlinch == 1.0);
    s.hitFlinch = 7;
    s.clamp();
    CHECK(s.hitFlinch == 1.0);
    s.hitFlinch = 0.25;
    const std::string path = "build/test_flinch_settings.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && b.hitFlinch == 0.25);
    std::remove(path.c_str());
}

TEST(strafing_and_backpedalling_are_slower_than_walking_forward) {
    auto speedOf = [](bool fwd, bool back, bool left, bool sprint, bool crouch = false) {
        GameTest t;
        t.setMap({});
        t.placePlayer(2000, 1800, 0);
        InputState in;
        in.forward = fwd;
        in.back = back;
        in.left = left;
        in.sprint = sprint;
        in.crouch = crouch;
        t.run(1.0, in);
        return t.planarSpeed();
    };
    const double fwd = speedOf(true, false, false, false);
    const double side = speedOf(false, false, true, false);
    const double back = speedOf(false, true, false, false);
    const double diag = speedOf(true, false, true, false);
    CHECK_MSG(back < side && side < fwd, "back %.0f side %.0f fwd %.0f", back, side, fwd);
    CHECK_MSG(std::fabs(side / fwd - bal::STRAFE_SPEED_MUL) < 0.02, "side ratio %.3f", side / fwd);
    CHECK_MSG(std::fabs(back / fwd - bal::BACK_SPEED_MUL) < 0.02, "back ratio %.3f", back / fwd);
    CHECK_MSG(diag < fwd && diag > side, "diag %.0f", diag);   // forward-strafe sits between the two
    // Backward diagonal is between back and strafe-or-slower, never faster than a pure strafe.
    CHECK(bal::moveDirectionMul(-0.7071, 0.7071) < bal::moveDirectionMul(0, 1));
    CHECK(bal::moveDirectionMul(-0.7071, 0.7071) > bal::BACK_SPEED_MUL * bal::STRAFE_SPEED_MUL - 1e-9);
    CHECK(bal::moveDirectionMul(1, 0) == 1.0);
    // Sprint only exists going forward: back/strafe stay at walking pace; crouching keeps the ratios.
    CHECK_MSG(speedOf(false, true, false, true) < fwd * 1.01 && speedOf(false, false, true, true) < fwd * 1.01, "sprint off-axis");
    CHECK(speedOf(true, false, false, true) > fwd * 1.3);
    const double cf = speedOf(true, false, false, false, true), cb = speedOf(false, true, false, false, true);
    CHECK_MSG(std::fabs(cb / cf - bal::BACK_SPEED_MUL) < 0.02, "crouch back ratio %.3f", cb / cf);
}

TEST(land_dip_is_scaled_by_speed_capped_and_eases_back_exactly_at_any_frame_rate) {
    CHECK(landdip::Dip::depth(4, bal::LAND_DIP_PER_SPEED, bal::LAND_DIP_MAX) > landdip::Dip::depth(2, bal::LAND_DIP_PER_SPEED, bal::LAND_DIP_MAX));
    CHECK(landdip::Dip::depth(500, bal::LAND_DIP_PER_SPEED, bal::LAND_DIP_MAX) == bal::LAND_DIP_MAX);
    CHECK(landdip::Dip::depth(-3, bal::LAND_DIP_PER_SPEED, bal::LAND_DIP_MAX) == 0);
    landdip::Dip a, b;
    a.kick(0.06);
    b.kick(0.06);
    for (int i = 0; i < 30; i++) a.step(1.0 / 60, bal::LAND_DIP_RATE);
    for (int i = 0; i < 120; i++) b.step(1.0 / 240, bal::LAND_DIP_RATE);
    CHECK(std::fabs(a.d - b.d) < 1e-9);   // half a second either way: the same dip
    CHECK(a.d >= 0 && a.d < 0.002);       // and back up (never overshooting through the floor)
    for (int i = 0; i < 30; i++) a.step(1.0 / 60, bal::LAND_DIP_RATE);
    CHECK(!a.active());
    landdip::Dip c;
    c.kick(0.08);
    c.kick(0.03);
    CHECK(c.d == 0.08);   // a lighter landing never lifts a deeper dip
}

TEST(landing_dips_the_eye_harder_for_a_higher_drop_then_recovers_and_your_feet_land) {
    auto land = [](double fromH, double hitFlinch, double* pitchShift, double* stepVol, double* dipAt1s) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1000, 0);
        t.setHitFlinch(hitFlinch);
        const double eye0 = t.eyeFrac(), p0 = t.player().pitch;
        t.dropFrom(fromH);
        double peak = 0;
        double minEye = eye0;
        t.run(1.6, {}, [&] { peak = std::max(peak, t.landDip()); minEye = std::min(minEye, t.eyeFrac()); });
        *dipAt1s = t.landDip();
        *stepVol = t.landStepVol();
        *pitchShift = t.player().pitch - p0;
        CHECK(minEye < eye0);   // the eye itself went down
        return peak;
    };
    double ps1, sv1, d1, ps2, sv2, d2, ps3, sv3, d3;
    const double small = land(0.15, 1.0, &ps1, &sv1, &d1);
    const double big = land(0.9, 1.0, &ps2, &sv2, &d2);
    land(0.9, 0.0, &ps3, &sv3, &d3);
    CHECK(small > 0.01 && big > small && big <= bal::LAND_DIP_MAX);
    CHECK(d1 == 0 && d2 == 0);                  // recovered by 1.6 s (the fall itself takes about half)
    CHECK(sv1 > 0 && sv2 > sv1);                // a landing footstep, louder for a harder landing
    CHECK(std::fabs(ps2) < 1e-9);               // the view nod settled back with the flinch spring
    CHECK(sv3 == sv2 && d3 == 0);               // comfort setting only touches the view nod, not dip or sound
}

TEST(landing_nods_the_view_down_scaled_by_the_hit_flinch_comfort_setting) {
    auto nod = [](double flinch) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1000, 0);
        t.setHitFlinch(flinch);
        t.dropFrom(0.9);
        const double p0 = t.player().pitch;
        double low = 0;
        t.run(1.0, {}, [&] { low = std::min(low, t.player().pitch - p0); });
        return low;
    };
    CHECK(nod(1.0) < -0.001);
    CHECK(nod(0.0) == 0);
}

TEST(enemy_roles_use_their_own_recorded_reports) {
    CHECK(gunClassForEnemy(EnemyType::Rifleman) == GunClass::Rifle);
    CHECK(gunClassForEnemy(EnemyType::MachineGunner) == GunClass::Lmg);
    CHECK(gunClassForEnemy(EnemyType::Sniper) == GunClass::Sniper);
}

TEST(mouse_look_applies_immediately_unless_smoothing_is_enabled) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.look(20, 0);
    t.run(1.0 / 60, {});
    const double full = 20 * cfg::MOUSE_SENS * t.game.settings().mouseSens;
    CHECK(std::fabs(t.player().angle - full) < 1e-8);
    t.run(1.0 / 60, {});
    CHECK(std::fabs(t.player().angle - full) < 1e-8);
    auto s = t.game.settings();
    s.mouseSmoothing = true;
    t.game.setSettings(s);
    t.look(20, 0);
    t.run(1.0 / 60, {});
    CHECK(t.player().angle > full && t.player().angle < 2 * full);
    const double first = t.player().angle;
    t.run(1.0 / 60, {});
    CHECK(t.player().angle > first);
}

TEST(fast_mouse_flick_preserves_the_entire_frames_rotation) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.look(150, 0);
    t.look(50, 0);
    t.run(1.0 / 60, {});
    const double expected = 200 * cfg::MOUSE_SENS * t.game.settings().mouseSens;
    CHECK(std::fabs(t.player().angle - expected) < 1e-8);
    t.run(1.0 / 60, {});
    CHECK(std::fabs(t.player().angle - expected) < 1e-8);
}

TEST(movement_paces_follow_stance_after_acceleration) {
    for (int stance = 0; stance < 3; ++stance) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState in;
        in.forward = true;
        in.sprint = stance == 1;
        in.crouch = stance == 2;
        t.run(1, in);
        const double x = t.player().x;
        t.run(1, in);
        const double pace = in.crouch ? bal::CROUCH_SPEED : in.sprint ? bal::SPRINT_SPEED : bal::WALK_SPEED;
        const double expected = pace * pack::speedFactor(t.game.carryKg(), in.sprint) * t.wdef().moveSpeed;
        CHECK(std::fabs(t.player().x - x - expected) < 0.1);
    }
}

// Camera shake is trauma (#148): a blast next to you jolts harder than one far off, one behind a wall less than one in
// the open, and it dies away; the picture rolls a little as well as moving.
TEST(blast_trauma_follows_distance_and_walls_and_dies_away) {
    auto trauma = [](double dist, bool wall) {
        GameTest t;
        t.setMap(wall ? std::vector<IRect>{{1000 + static_cast<int>(dist / 2), 1700, 20, 200}} : std::vector<IRect>{});
        t.placePlayer(1000, 1800, 0);
        t.blastEffect(1000 + dist, 1800, 1.0);
        return t.shakeNow();
    };
    const double near = trauma(150, false), far = trauma(1500, false), walled = trauma(150, true);
    CHECK(near > far && far > 0);
    CHECK(walled < near * 0.6);
    CHECK(near <= 1.0);
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.blastEffect(1150, 1800, 1.0);
    bool rolled = false;
    for (int i = 0; i < 20; ++i) {
        t.run(1.0 / 60);
        rolled = rolled || std::fabs(t.leanRollNow()) > 1e-4;
    }
    CHECK(rolled);
    t.run(2.0);
    CHECK(t.shakeNow() == 0.0 && t.leanRollNow() == 0.0);
}

TEST(camera_shake_and_bob_comfort_settings_scale_only_the_picture) {
    auto blastShake = [](double setting, double* raw) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        t.setComfortMotion(setting, 1.0);
        t.blastEffect(1150, 1800, 1.0);
        *raw = t.shakeNow();
        return t.shownShake();
    };
    double rawFull = 0, rawOff = 0, rawHalf = 0;
    const double full = blastShake(1.0, &rawFull), off = blastShake(0.0, &rawOff), half = blastShake(0.5, &rawHalf);
    CHECK(rawFull > 0.1 && rawOff == rawFull && rawHalf == rawFull);   // the game's own trauma is unchanged
    CHECK(full > 0 && off == 0.0 && std::fabs(half - full * 0.5) < 1e-12);
    settings::Settings s;
    CHECK(s.cameraShake == 1.0 && s.viewBob == 1.0);
    s.cameraShake = -3;
    s.viewBob = 9;
    s.clamp();
    CHECK(s.cameraShake == 0.0 && s.viewBob == 1.0);
    s.cameraShake = 0.35;
    s.viewBob = 0.2;
    const std::string path = "build/test_comfort_motion_settings.txt";
    CHECK(s.save(path));
    settings::Settings b;
    CHECK(b.load(path) && b.cameraShake == 0.35 && b.viewBob == 0.2);
    std::remove(path.c_str());
}

// The gun has weight (#164): it drifts a little at rest, trails a sharp turn and springs back, and tilts with a
// sidestep.
TEST(the_held_gun_drifts_at_rest_trails_a_turn_and_tilts_with_a_sidestep) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    t.run(1.0);
    const m3::Xform a = t.heldPoseNow();
    double most = 0;
    for (int i = 0; i < 180; ++i) {
        t.run(1.0 / 60);
        const m3::Xform b = t.heldPoseNow();
        most = std::max(most, std::hypot(b.t.x - a.t.x, b.t.y - a.t.y));
    }
    CHECK_MSG(most > 1e-4 && most < 0.01, "idle drift %.5f", most);   // moves, but only a little
    // A sharp turn to the right: the gun lags to the left first, then settles.
    t.look(80, 0);
    t.run(1.0 / 60);
    const double lag = t.gunSwayYaw();
    CHECK(lag < -0.005);
    t.run(1.0);
    CHECK(std::fabs(t.gunSwayYaw()) < 0.002);
    // Stepping right tilts it one way, left the other.
    InputState right;
    right.right = true;
    t.run(0.6, right);
    const double rr = t.gunStrafeRoll();
    InputState left;
    left.left = true;
    t.run(0.8, left);
    CHECK(rr > 0.01 && t.gunStrafeRoll() < -0.01);
}

TEST(weapon_bob_dips_on_footsteps_at_each_pace) {
    for (int stance = 0; stance < 3; ++stance) {
        GameTest t;
        t.setMap({});
        t.placePlayer(1000, 1800, 0);
        InputState in;
        in.forward = true;
        in.sprint = stance == 1;
        in.crouch = stance == 2;
        t.run(1, in);
        double previous = t.verticalBob(), prior = previous;
        int lastPeak = -100, lastStep = -100, checked = 0;
        for (int frame = 0; frame < 180; ++frame) {
            const bool side = t.player().alternateStep;
            t.run(1.0 / 60, in);
            if (side != t.player().alternateStep) lastStep = frame;
            const double now = t.verticalBob();
            if (previous >= prior && previous > now) lastPeak = frame - 1;
            if (frame >= 4 && frame == lastStep + 2) {
                CHECK(std::abs(lastPeak - lastStep) <= 1);
                ++checked;
            }
            prior = previous;
            previous = now;
        }
        CHECK(checked >= 3);
    }
}

TEST(weapon_bob_turns_smoothly_at_the_top_of_the_stride) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    InputState in;
    in.forward = true;
    t.run(1, in);
    double a = t.verticalBob(), b = a, worst = 0, range = 0;
    for (int frame = 0; frame < 240; ++frame) {
        t.run(1.0 / 60, in);
        const double c = t.verticalBob();
        if (frame >= 2) {
            worst = std::max(worst, std::abs(c - 2 * b + a));   // second difference: a sharp turn spikes it
        }
        range = std::max(range, c);
        a = b;
        b = c;
    }
    CHECK(range > 2.0);            // still a visible bob
    CHECK(worst < range * 0.06);   // |cos| kinked about 0.20 of the range per frame; cos^2 stays near 0.02
}

TEST(walking_up_a_flight_keeps_the_kerb_ease_and_a_teleport_clears_it) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->eyeStepOffset() = -0.05;
    CHECK(t->changeFloorByFirstFlight(true));
    CHECK(std::abs(t->eyeStepOffset() + 0.05) < 1e-9);
    t->eyeStepOffset() = -0.05;
    CHECK(t->changeFloorByFirstFlight(false));
    CHECK(t->eyeStepOffset() == 0.0);
}

TEST(elevated_feet_lift_the_eye_by_the_full_support_height) {
    GameTest t;
    t.setMap({});
    t.placePlayer(1000, 1800, 0);
    const double base = t.eyeFrac();
    t.player().jumpH = 0.4;
    CHECK(std::fabs(t.eyeFrac() - base - 0.4) < 1e-9);
    t.shoot();
    CHECK(!t.bullets().empty());
    if (!t.bullets().empty()) {
        const Bullet& b = t.bullets().front();
        CHECK(std::fabs(b.height01 + b.vConv * b.convDist / b.speed - 0.92) < 1e-8);
    }
    t.player().jumpH = 0.62;
    CHECK(std::fabs(t.eyeFrac() - base - 0.62) < 1e-9);
    t.addZone({1005, 1790, 40, 40}, ZoneType::Interior);
    CHECK(std::fabs(t.eyeFrac() - base - 0.62) < 1e-9);   // same grid cell, outside the room
    t.placePlayer(1010, 1800, 0);
    CHECK(t.eyeFrac() < 1.0 && t.eyeFrac() > 0.9);
    t.setMap({}, {}, ZoneType::Interior);
    t.player().jumpH = 0.62;
    CHECK(t.eyeFrac() < 1.0 && t.eyeFrac() > 0.9);
}

TEST(low_steps_ease_the_eye_up_and_down_while_feet_snap_to_support) {
    GameTest t;
    t.setMap({{1100, 700, 600, 600}}, {}, ZoneType::Street, {0.05f});
    t.placePlayer(900, 1000, 0);
    const double base = t.eyeFrac();
    t.placePlayer(1200, 1000, 0);
    t.run(1.0 / 60);
    CHECK(std::fabs(t.player().jumpH - 0.05) < 1e-6);
    CHECK(std::fabs(t.eyeFrac() - base) < 0.01);
    t.run(0.25);
    CHECK(std::fabs(t.eyeFrac() - base - 0.05) < 0.002);
    t.placePlayer(900, 1000, 0);
    t.run(1.0 / 60);
    CHECK(t.player().jumpH == 0 && t.eyeFrac() > base + 0.04);
    t.run(0.25);
    CHECK(std::fabs(t.eyeFrac() - base) < 0.002);
}

TEST(lpvo_zoom_resets_on_restart_and_floor_change) {
    GameTest* tp = nullptr;
    CHECK(findMapWithFloors(tp));
    if (tp == nullptr) {
        return;
    }
    std::unique_ptr<GameTest> t(tp);
    t->profile().attOwned |= uint64_t{1} << attach::LPVO;
    t->profile().fit[loadout::M4] = attach::Fit{};
    t->profile().fit[loadout::M4][attach::OPTIC] = attach::LPVO;
    loadout::Loadout k;
    t->applyKit(k);
    t->setAds(1);
    const double low = t->scopeMul();
    CHECK(low > 1.5);
    t->game.adjustScopeZoom(1);
    t->game.adjustScopeZoom(1);
    CHECK(std::fabs(t->scopeMul() - 1.0) < 1e-9);

    t->game.restartMap();
    t->setAds(1);
    CHECK(std::fabs(t->scopeMul() - low) < 1e-9);

    t->game.adjustScopeZoom(1);
    t->game.adjustScopeZoom(1);
    CHECK(std::fabs(t->scopeMul() - 1.0) < 1e-9);

    CHECK(t->changeFloorByFirstFlight(false));
    t->setAds(1);
    CHECK(std::fabs(t->scopeMul() - low) < 1e-9);
}
