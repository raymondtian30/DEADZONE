#pragma once

#include "game/Game.h"
#include "audio/Audio.h"
#include "gfx/GunModels.h"
#include "gfx/Raster3D.h"
#include "world/Materials.h"

struct GameTest {
    Audio audio;  // never initialised: every sound call is a silent no-op
    Game game;

    static inline bool calledDefault = false;
    static inline bool freeRoamDefault = true;   // standard maps without their one-section operation, unless a test turns it on
    std::string lzDebug() { const Vec2 e = game.extraction; return std::to_string(e.x) + "," + std::to_string(e.y) + " out=" + std::to_string(outdoor(game.zoneAt(e.x, e.y))) + " free=" + std::to_string(game.enemyFree(e.x, e.y, bal::HELI_PAD_CLEAR)) + " free150=" + std::to_string(game.enemyFree(e.x, e.y, 150)); }
    bool lzOutdoor() { return outdoor(game.zoneAt(game.extraction.x, game.extraction.y)) && game.enemyFree(game.extraction.x, game.extraction.y, bal::HELI_SPOT_CLEAR); }
    static GameOptions options(int layout, uint64_t seed, bool enemies) {
        GameOptions o;
        o.layout = layout;
        o.seed = seed;
        o.enemies = enemies;
        o.calledExtraction = calledDefault;   // the old walk-to-the-point extraction, unless a test turns it on (calledOn)
        o.reinforcements = false;   // no helicopter turning up in tests that are about something else (heliOn)
        o.freeRoam = freeRoamDefault;
        return o;
    }

    explicit GameTest(int layout = -1, uint64_t seed = 1, bool enemies = false)
        : game(audio, "assets", options(layout, seed, enemies)) {
        game.freshLevel_ = false;   // tests time their frames from here (a real load clamps its first frame)
    }
    // `fakeAudio`: every sample counts as loaded (Audio::simulateLoadedForTest), as for a player with sound.
    GameTest(int layout, uint64_t seed, bool enemies, bool fakeAudio)
        : game(fakeAudio ? simulated(audio) : audio, "assets", options(layout, seed, enemies)) {
        game.freshLevel_ = false;
    }
    static Audio& simulated(Audio& a) {
        a.simulateLoadedForTest();
        return a;
    }
    uint64_t peekRand() const {
        Rng copy = game.rand;
        return static_cast<uint64_t>(copy.nextInt(1 << 30));
    }

    w3d::MeshData worldMesh() const {
        w3d::MeshData m;
        game.buildWorldMesh(m);
        return m;
    }
    // buildWorldMesh's passes one at a time, each into its own mesh, in the order buildWorldMesh runs them (#208).
    std::vector<std::pair<const char*, w3d::MeshData>> worldMeshPasses() const {
        std::vector<IRect> floorHoles, ceilHoles;
        for (const Stair& st : game.stairs) {
            (st.up ? ceilHoles : floorHoles).push_back(st.rect);
        }
        std::vector<std::pair<const char*, w3d::MeshData>> p = {{"surfaces", {}}, {"walls", {}}, {"openings", {}},
            {"decor", {}}, {"ceiling lights", {}}, {"warehouse roofs", {}}, {"adjacent floors", {}}};
        game.appendWorldSurfaces(p[0].second, floorHoles, ceilHoles);
        for (size_t i = 0; i < game.walls.size(); ++i) {
            game.appendWorldWall(p[1].second, i);
        }
        game.appendWorldOpenings(p[2].second);
        game.appendDecor(p[3].second);
        game.appendCeilingLights(p[4].second, ceilHoles);
        game.appendWarehouseRoofs(p[5].second);
        game.appendAdjacentFloors(p[6].second);
        return p;
    }
    w3d::MeshData wallMesh(size_t wall) const {
        w3d::MeshData mesh;
        game.appendWorldWall(mesh, wall);
        return mesh;
    }
    void setCompoundFootprint(IRect footprint) { game.compound = footprint; }
    void wallLookOf(size_t i, w3d::Mat& mat, uint32_t& rgb) const { game.wallLook(i, mat, rgb); }
    w3d::MeshData openingMesh() const {
        w3d::MeshData mesh;
        game.appendWorldOpenings(mesh);
        return mesh;
    }
    w3d::MeshData ceilingLightFixture(const std::vector<IRect>& holes) {
        game.lights = {{100, 200, 0, false, -1, false}, {400, 500, 0, true, -1, false}};
        w3d::MeshData mesh;
        game.appendCeilingLights(mesh, holes);
        return mesh;
    }
    uint64_t worldSignature() const { return game.worldSignature(); }
    // The level mesh as the Metal build receives it (Game::syncStaticMesh); false when nothing was sent.
    bool syncStaticMeshInto(w3d::MeshData& out) {
        struct Sink final : w3d::WorldMeshSink {
            w3d::MeshData* out = nullptr;
            void setStatic(const w3d::MeshData& m) override { *out = m; }
            void setDynamic(const w3d::MeshData&) override {}
        } sink;
        sink.out = &out;
        return game.syncStaticMesh(sink);
    }
    // The level as an instancing renderer receives it (W10): the static mesh without scanned models, and the
    // models as placements.
    bool syncInstancedInto(w3d::MeshData& out, std::vector<w3d::ModelPlacement>& models) {
        struct Sink final : w3d::WorldMeshSink {
            w3d::MeshData* out = nullptr;
            std::vector<w3d::ModelPlacement>* models = nullptr;
            bool wantsModelInstances() const override { return true; }
            void setModels(const std::vector<w3d::ModelPlacement>& m) override { *models = m; }
            void setStatic(const w3d::MeshData& m) override { *out = m; }
            void setDynamic(const w3d::MeshData&) override {}
        } sink;
        sink.out = &out;
        sink.models = &models;
        return game.syncStaticMesh(sink);
    }
    // Floor paint and zones as the Metal build receives them (Game::syncFloorGrids). False when nothing was sent.
    struct Grids {
        std::vector<uint32_t> paint, zones;
        int paintW = 0, paintH = 0, zoneW = 0, zoneH = 0;
        float paintCell = 0, zoneCell = 0;
        bool sent = false;
    };
    Grids syncFloorGridsInto(bool allFloors = false) {
        struct Sink final : w3d::WorldMeshSink {
            Grids g;
            bool allFloors = false;
            bool wantsWorldSprites() const override { return allFloors; }
            void setStatic(const w3d::MeshData&) override {}
            void setDynamic(const w3d::MeshData&) override {}
            void setPaint(const uint32_t* rgba, int w, int h, float cell, int) override {
                g.paint.assign(rgba, rgba + size_t(w) * h), g.paintW = w, g.paintH = h, g.paintCell = cell, g.sent = true;
            }
            void setZones(const uint32_t* rgba, int w, int h, float cell) override {
                g.zones.assign(rgba, rgba + size_t(w) * h), g.zoneW = w, g.zoneH = h, g.zoneCell = cell, g.sent = true;
            }
        } sink;
        sink.allFloors = allFloors;
        game.syncFloorGrids(sink);
        return sink.g;
    }
    Vec2 stainHilltop() {
        const Vec2 top = game.hilltops().at(0);
        game.stainBlood(top.x, top.y, 0, &top);
        return top;
    }
    // Put distinct marks at one XY on the street and an upper building visible from it.
    size_t markVisibleUpper() {
        for (size_t i = 1; i < game.levels.size(); ++i) {
            auto& level = game.levels[i];
            if (level.kind != 1 || level.paint.size() != game.paint.size()) continue;
            auto& r = level.footprint;
            game.player.x = r.x + r.width / 2;
            game.player.y = r.y + r.height / 2;
            game.refreshUpperMeshes();
            if (std::none_of(game.uppers_.begin(), game.uppers_.end(),
                             [i](const auto& u) { return size_t(u.level) == i; }))
                continue;
            const size_t cell =
                size_t(int(game.player.y) / PAINT_CELL) * (game.mapW / PAINT_CELL) + int(game.player.x) / PAINT_CELL;
            game.paint[cell] = kPaintScuff;
            level.paint[cell] = kPaintManhole;
            return cell;
        }
        return SIZE_MAX;
    }
    // How often the static mesh's map part was built (#31: an upper floor coming or changing does not rebuild it).
    int staticBaseBuilds() const { return game.gpuBaseBuilds_; }
    // Break pane `key` on level i without the sound or the glass (changes that floor's look signature).
    void markPaneBroken(size_t i, int key) { game.levels[i].brokenPanes.insert(key); }
    // The upper floors drawn from the street now, by level.
    std::vector<int> upperLevelsDrawn() const {
        std::vector<int> out;
        for (const auto& u : game.uppers_) out.push_back(u.level);
        return out;
    }
    // The other floor drawn with this one (-1 none), and a level's paint codes.
    int otherFloorDrawn() const { return game.belowLevel == game.curLevel ? game.otherLevel : -1; }
    const std::vector<uint8_t>& paintCodes() const { return game.paint; }
    // Up the first ground flight to an upper floor, the ground then drawn below it (as tests/mesh_reference.cpp).
    bool climbToUpperFloor() {
        for (const Stair& st : game.stairs) {
            const auto to = static_cast<size_t>(st.toLevel);
            if (to > 0 && to < game.levels.size() && game.levels[to].kind == 1) {
                game.switchLevel(st.toLevel, st.arrive);
                game.buildBelowMesh();
                return true;
            }
        }
        return false;
    }
    // Change floor by the first flight off this floor, walked (seamless) or by a teleporting exit.
    bool changeFloorByFirstFlight(bool seamless) {
        for (const Stair& st : game.stairs) {
            if (st.toLevel >= 0 && st.toLevel != game.curLevel && static_cast<size_t>(st.toLevel) < game.levels.size()) {
                game.switchLevel(st.toLevel, st.arrive, seamless);
                return true;
            }
        }
        return false;
    }
    double& eyeStepOffset() { return game.eyeStepOffset_; }
    // Doors, cars and bullet holes as the Metal build receives them each frame (Game::syncDynamicMesh).
    void syncDynamicMeshInto(w3d::MeshData& out, bool sprites = false) {
        struct Sink final : w3d::WorldMeshSink {
            w3d::MeshData* out = nullptr;
            bool sprites = false;
            bool wantsWorldSprites() const override { return sprites; }
            void setStatic(const w3d::MeshData&) override {}
            void setDynamic(const w3d::MeshData& m) override { *out = m; }
        } sink;
        sink.out = &out;
        sink.sprites = sprites;
        game.syncDynamicMesh(sink);
    }
    // C03: the soldiers a skinning sink receives with the dynamic mesh (Game::syncDynamicMesh).
    std::vector<w3d::SkinActor> syncSoldiersInto(w3d::MeshData& dynamic) {
        struct Sink final : w3d::WorldMeshSink {
            w3d::MeshData* out = nullptr;
            std::vector<w3d::SkinActor> actors;
            bool wantsSoldiers() const override { return true; }
            void setSoldiers(const std::vector<w3d::SkinActor>& a) override { actors = a; }
            void setStatic(const w3d::MeshData&) override {}
            void setDynamic(const w3d::MeshData& m) override { *out = m; }
        } sink;
        sink.out = &dynamic;
        game.syncDynamicMesh(sink);
        return sink.actors;
    }
    // C10b: what a skinning sink is told to prewarm over `syncs` dynamic-mesh syncs (one list per call).
    std::vector<std::vector<std::array<float, 18>>> prewarmCalls(int syncs) {
        struct Sink final : w3d::WorldMeshSink {
            std::vector<std::vector<std::array<float, 18>>> calls;
            bool wantsSoldiers() const override { return true; }
            void prewarmSoldiers(const std::vector<std::array<float, 18>>& l) override { calls.push_back(l); }
            void setStatic(const w3d::MeshData&) override {}
            void setDynamic(const w3d::MeshData&) override {}
        } sink;
        for (int i = 0; i < syncs; ++i) game.syncDynamicMesh(sink);
        return sink.calls;
    }
    SoldierLook lookFor(const Enemy& e) const { return lookForEnemy(e); }
    static constexpr double kOtherFloorReach = Game::kOtherFloorReach;
    double viewFocal() const { w3d::View v; game.fillWorldCamera(v); return v.focal * v.rollZoom; }
    // C09a/C09e: the awareness marks and sniper glints the OGRE frame draws over its soldiers this frame.
    std::vector<Game::WorldActorMark> actorMarks() const {
        w3d::View view;
        game.fillWorldCamera(view);
        std::vector<Game::WorldActorMark> out;
        game.worldActorMarks(view, out);
        return out;
    }
    // The legacy GPU renderer's soldiers (850 units, no bodies) and the enemies it lists as drawn.
    size_t legacySoldiers(size_t& listed) {
        std::vector<w3d::SkinActor> actors;
        w3d::MeshData mesh;
        game.gpuSoldierActors.clear();
        game.appendSoldiers(actors, mesh, true);
        listed = game.gpuSoldierActors.size();
        return actors.size();
    }
    void addZone(const IRect& r, ZoneType z) {
        game.zones.push_back({r, z});
        game.buildZoneGrid();
    }
    void breakPane(int key) { game.brokenPanes.insert(key); }
    // Being hurt (GameInjury.cpp).
    double painCooldown() const { return game.painVoiceCooldown; }
    void hurt(double dmg, double bearing, bool directional) { game.playerHurt(dmg, bearing, directional); }
    const injury::LensDrops& lensDrops() const { return game.lensDrops; }
    double hurtPulse() const { return game.hurtPulse; }
    void injuryStep(double dt) { game.updateInjury(dt); }
    double flinchPitch() const { return game.flinch_.pitch; }
    double flinchYaw() const { return game.flinch_.yaw; }
    void setHitFlinch(double v) { settings::Settings s = game.settings(); s.hitFlinch = v; game.setSettings(s); }
    void setComfortMotion(double shake, double bob) {
        settings::Settings s = game.settings();
        s.cameraShake = shake;
        s.viewBob = bob;
        game.setSettings(s);
    }
    double shakeNow() const { return game.trauma; }
    void blastEffect(double x, double y, double size) { game.addBlastEffect(x, y, size); }
    double shownShake() const { return game.shownShake(); }
    camfeel::CameraOffset cameraFeelNow() const { return game.cameraFeelOffset(); }
    const camfeel::State& camFeelState() const { return game.camFeel_; }
    void confirmHitFeel(bool head, bool kill) { game.camFeel_.confirmHit(head, kill); }
    double& suppressionLevel() { return game.suppressionLevel; }
    double suppressionSpread() const { return suppression::spreadScale(game.suppressionLevel); }
    lens::Params lensParams() const { return game.lensParams(); }
    void stepInjury(double dt) { game.updateInjury(dt); }
    // The ammo check (GameAmmoCheck.cpp / GunModels magCheckMarks).
    double ammoPull() const { return game.ammoCheckPull(); }
    double ammoGlance() const { return game.ammoCheckGlance(); }
    // Navigation (GameNavigation.cpp).
    double compassRaise() const { return game.compassRaise; }
    double gpsRaise() const { return game.gpsRaise; }
    double needle() const { return game.needle; }
    void tagWindows(size_t wall) {
        game.wallTint[wall] |= kTintWindows;
        game.invalidateWindowRows();
    }
    windows::Row windowRow(int wall) const { return game.windowRow(wall); }
    void blastAt(double x, double y, double radius, double damage) { game.blast(x, y, radius, damage, "test"); }
    void setCurLevel(int level) { game.curLevel = level; }
    void setWallMat(size_t wall, WallMat m) {
        game.wallMat[wall] = m;
        game.invalidateWindowRows();
    }
    void toggleSeal(size_t door) { game.doors[door].sealed = !game.doors[door].sealed; }
    size_t doorCount() const { return game.doors.size(); }
    // Every ceiling texel lies over a room (or the level is indoors throughout).
    bool ceilingsInsideRooms() const {
        const Game& g = game;
        if (!outdoor(g.baseZone)) {
            return true;
        }
        const w3d::MeshData m = worldMesh();
        for (const w3d::Vert& v : m.v) {
            if (v.nz > -0.9f || std::fabs(v.z - static_cast<float>(cfg::WALL_WORLD_HEIGHT)) > 0.01f
                || (v.mat != w3d::kCeiling && v.mat != w3d::kCorrugated)) {
                continue;
            }
            bool inside = false;
            for (const Zone& z : g.zones) {
                inside = inside || (!outdoor(z.type) && v.x >= z.r.x - 0.01f && v.x <= z.r.x + z.r.width + 0.01f
                                    && v.y >= z.r.y - 0.01f && v.y <= z.r.y + z.r.height + 0.01f);
            }
            if (!inside) {
                return false;
            }
        }
        return true;
    }

    // Replace the level with a bordered empty map plus the given walls/doors.
    void setMap(const std::vector<IRect>& extraWalls, const std::vector<Door>& extraDoors = {},
                ZoneType base = ZoneType::Street, const std::vector<float>& heights = {}) {
        Game& g = game;
        g.spawnGraceT = 0;   // tests that stage a detection must not start inside the spawn grace
        g.compound = IRect{};   // a custom map has no walled compound (the generated one's would lie across it)
        g.roads.clear();        // nor the generated map's roads and traffic, which would drive through it
        g.cars.clear();
        g.mist.clear();         // nor its banks of mist
        g.decor.clear();        // nor its room dressing
        g.cams.clear();         // nor its security cameras
        g.mapW = cfg::MAP_W;
        g.mapH = cfg::MAP_H;
        g.walls = {{0, 0, cfg::MAP_W, 30}, {0, 0, 30, cfg::MAP_H}, {0, cfg::MAP_H - 30, cfg::MAP_W, 30},
                   {cfg::MAP_W - 30, 0, 30, cfg::MAP_H}};
        g.walls.insert(g.walls.end(), extraWalls.begin(), extraWalls.end());
        g.invalidateWindowRows();
        g.wallMat.assign(g.walls.size(), WallMat::Concrete);
        g.wallTint.assign(g.walls.size(), 0);
        g.wallHeight.assign(g.walls.size(), 1.0f);
        for (size_t i = 0; i < heights.size() && i < extraWalls.size(); i++) {   // one height per extra wall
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
        g.upperFacadeRows_.clear();
        g.levels.assign(1, Game::LevelData{});   // a custom map has just the one floor
        g.curLevel = 0;
        g.levelKind = 0;
        g.stairs.clear();
        g.transits.clear();
        g.stages.clear();
        g.stageDone.clear();
        g.stageStart.clear();
        g.enemyBullets.clear();
        g.nests.clear();
        g.onMapBuilt();   // first: the wall grid must hold this map's walls before anything asks isFree (#197)
        g.resetHeli();
        g.heliPads_.clear();  // hand-built scenarios use hover spots unless they explicitly build pads
    }

    // A soldier standing on another floor (not the one being played).
    Enemy& addEnemyOn(int level, double x, double y, double facing) {
        addEnemy(x, y, facing, bal::Personality::Cautious);
        Enemy e = game.enemies.back();
        game.enemies.pop_back();
        game.levels[static_cast<size_t>(level)].enemies.push_back(e);
        return game.levels[static_cast<size_t>(level)].enemies.back();
    }
    std::vector<Enemy>& enemiesOn(int level) { return game.levels[static_cast<size_t>(level)].enemies; }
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
    std::vector<Vec2> plannedPath(size_t i, Vec2 goal) {   // the route enemy i plans to goal this frame
        Enemy& e = game.enemies[i];
        game.setGoal(e, goal, 2);
        game.pathBudget = 10;
        game.longPathBudget = 1;
        e.longWait = 1e9;
        game.moveEnemy(e, 1.0 / 60);
        return e.path;
    }
    bool damageNow(size_t i, double dmg) { return game.damageEnemy(game.enemies[i], dmg, game.player.x, game.player.y); }
    void moveEnemyOnce(size_t i, double dt) { game.moveEnemy(game.enemies[i], dt); }
    void kill(Enemy& e) { game.killEnemy(e, false); }
    void moraleHit(Enemy& e, double base) { game.moraleHit(e, base); }
    void surrender(Enemy& e) { game.surrender(e); }
    void shout() { game.shoutKey(); }
    void shoutCooldown(double s) { game.shoutCd_ = s; }
    double shoutCooldown() const { return game.shoutCd_; }
    int arrestTarget() const { return game.arrestTarget(); }
    double arrestProgress() const { return game.arrestProgress(); }
    void radioAbout(Vec2 around) { game.radioCall({around.x, around.y}, around, -1, nullptr); }
    void deliverRadio() {
        for (auto& m : game.radioQueue) {
            m.delay = 0;
        }
        game.updateRadio(1.0 / 60);
    }
    bool radioQueued(int to) const {
        for (const Game::RadioMsg& m : game.radioQueue) {
            if (m.to == to) return true;
        }
        return false;
    }
    bool tactic(const Enemy& e, Tactic t) const { return e.tactic == t; }
    void destroyWallAt(int i) { game.destroyWall(i); }
    int wallCount() const { return static_cast<int>(game.walls.size()); }
    // A copy of the map being played (stashInto moves it out, so it is put straight back).
    Game::LevelData mapCopy() {
        Game::LevelData here;
        game.stashInto(here);
        Game::LevelData copy = here;
        game.restoreFrom(here);
        return copy;
    }
    void setLevelData(size_t level, const Game::LevelData& d) {
        if (game.levels.size() <= level) {
            game.levels.resize(level + 1);
        }
        game.levels[level] = d;
    }
    void playMap(const Game::LevelData& d) {
        Game::LevelData c = d;
        game.restoreFrom(c);
    }
    void stepBodyOn(size_t level, Enemy& e, double dt) { game.stepBody(e, dt, &game.levels[level]); }
    const InputState& heldInput() const { return game.input; }
    Player& player() { return game.player; }
    const std::vector<Game::MistBank>& mistBanks() const { return game.mist; }   // F02f
    void wearNvgOn() { game.profile_.nvg = 1; game.nvgOn = true; }                 // F05c
    void setLightning(double level) { game.flashLevel = level; }
    void setAngle(double a) { game.player.angle = a; }
    void setNoFloorHearing(bool v) { game.noFloorHearing = v; }
    void strikeOn(int level, size_t i, double dmg) { game.strikeOtherEnemy(level, i, dmg, false); }
    void clearAllSoldiers() {   // every floor's (and transits); also ends the spawn grace so they can see
        game.spawnGraceT = 0;
        game.enemies.clear();
        game.transits.clear();
        for (auto& l : game.levels) {
            l.enemies.clear();
        }
    }
    double eyeFrac() const { return game.eyeFrac(); }
    bool enemyFree(double x, double y, double m) const { return game.enemyFree(x, y, m); }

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

    void setEnv(int time, int weather) {
        game.envChoice = {time, weather};
        game.applyEnvironment();
    }
    void thunderMask(double seconds) { game.thunderMaskT = seconds; }
    double flashLevel() { return game.flashLevel; }
    void setFlashLevel(double v) { game.flashLevel = v; }
    double flashVisual() { return game.flashVisual(); }
    double ambientNow() { return game.ambientNow(); }
    Vec2 barrelWorld() { return game.barrelWorld(); }
    void sweep(Bullet& b, BulletPath& p) { game.sweepBullet(b, p); }
    void sweepFrom(Bullet& b, BulletPath& p, double h0) { game.sweepBullet(b, p, h0); }
    std::vector<Impact>& impacts() { return game.impacts; }
    void setTint(size_t wall, uint8_t tint) { game.wallTint[wall] = tint; game.invalidateWindowRows(); }
    uint32_t glassOnRay(double dx, double dy, double dz, double maxDist) { return game.glassOnRay(dx, dy, dz, maxDist); }
    std::vector<Transit>& transits() { return game.transits; }
    bool transitOnFlight(const Transit& tr, Enemy& out, double& rise) { return game.transitOnFlight(tr, out, rise); }
    Vec2 stairExitHere(const Stair& st) { return game.stairExitHere(st); }
    int paneKey(int wall, double x, double y) { return game.paneKey(wall, x, y); }
    bool paneBroken(int key) { return game.paneBroken(key); }
    Door& door(size_t i) { return game.doors[i]; }
    // The first wall added by setMap() becomes a brick wall with windows.
    void makeWindowWall() {
        game.wallMat[4] = WallMat::Brick;
        game.wallTint[4] |= kTintWindows;
        game.invalidateWindowRows();
    }
    // Destructible-prop helpers: wall `i` (4 = the first one setMap() added).
    void setProp(size_t i, WallMat m, uint8_t tint = 0) {
        game.wallMat[i] = m;
        game.wallTint[i] = tint;
        game.initWallHp();
        game.buildLights();   // a lamp may have appeared
    }
    const loadout::WeaponDef& wdef() { return game.wdef(); }
    // ---- floors ----
    int level() { return game.curLevel; }
    size_t levelCount() { return game.levels.size(); }
    const std::vector<Stair>& stairs() { return game.stairs; }
    size_t wallCount() { return game.walls.size(); }
    std::vector<Enemy>& activeEnemies() { return game.enemies; }
    size_t floorEnemies(size_t level) { return game.levels[level].enemies.size(); }
    std::vector<int> floorEnemyIds(size_t level) {
        std::vector<int> ids;
        for (const Enemy& e : game.levels[level].enemies) {
            ids.push_back(e.id);
        }
        return ids;
    }
    size_t transitCount() { return game.transits.size(); }
    void emit(double x, double y, double db) { game.emitSound(x, y, db, sound::Category::Gunfire, -1, 0.5); }
    bool onMainFloorArea(double x, double y) { return game.nav.componentAt(x, y) == game.nav.largestComponent(); }
    double stairRise() { return game.stairRise; }
    // Walks the whole flight from its entry end (holding forward) until the floor changes.
    void climb(const Stair& st) {
        const bool alongX = st.rect.width > st.rect.height;
        const double cx = st.rect.x + st.rect.width / 2.0, cy = st.rect.y + st.rect.height / 2.0;
        double x = cx, y = cy, ang = 0;
        if (alongX) {
            x = st.up ? st.rect.x + 6 : st.rect.x + st.rect.width - 6;
            ang = st.up ? 0 : cfg::kPi;
        } else {
            y = st.up ? st.rect.y + 6 : st.rect.y + st.rect.height - 6;
            ang = st.up ? cfg::kPi / 2 : -cfg::kPi / 2;
        }
        placePlayer(x, y, ang);
        const int from = game.curLevel;
        InputState in;
        in.forward = true;
        for (int i = 0; i < 600 && game.curLevel == from; i++) {
            run(1.0 / 60, in);
        }
    }
    void standOn(const Stair& st) { placePlayer(st.rect.x + st.rect.width / 2.0, st.rect.y + st.rect.height / 2.0, 0); }
    int levelKind() { return game.levelKind; }
    // ---- upper-floor windows ----
    IRect footprint() { return game.levelFootprint; }
    windows::Row upperFacadeAt(Vec2 glass, bool xFace) const {
        return game.upperWindowRowAt(glass.x, glass.y, xFace);
    }
    bool windowWall(int i) { return game.isWindowWall(i); }
    windows::Row windowRowOf(int i) { return game.windowRow(i); }
    std::vector<int> brokenHere() const { return std::vector<int>(game.brokenPanes.begin(), game.brokenPanes.end()); }
    void breakPaneHere(int key) { game.brokenPanes.insert(key); }
    bool levelHasWindows(int li) {
        if (li <= 0 || li >= static_cast<int>(game.levels.size()) || game.levels[static_cast<size_t>(li)].kind != 1) {
            return false;
        }
        const auto& l = game.levels[static_cast<size_t>(li)];
        for (size_t i = 0; i < l.walls.size(); i++) {
            if ((l.wallTint[i] & kTintWindows) && l.wallHeight[i] > 0.99f) {
                return true;
            }
        }
        return false;
    }
    bool paneIsBroken(int level, int key) {
        return level == game.curLevel ? game.paneBroken(key) : game.levels[static_cast<size_t>(level)].brokenPanes.count(key) > 0;
    }
    // A window of the floor being played on its building's outside wall: the middle of its glass, a point outside
    // it (`out` units out) and the pane key of its first pane.
    // clearStreet: only a window with open ground (no wall of the floor below) from just outside it out to `outward`.
    bool outerWindow(Vec2& glass, Vec2& outward, int& key, double out, bool clearStreet = false, bool needStandingRoom = false) {
        const IRect f = game.levelFootprint;
        for (size_t i = 0; i < game.walls.size(); i++) {
            if (!game.isWindowWall(static_cast<int>(i))) {
                continue;
            }
            const IRect& r = game.walls[i];
            const bool alongX = r.width >= r.height;
            const bool onEdge = alongX ? (r.y <= f.y + 2 || r.y + r.height >= f.y + f.height - 2)
                                       : (r.x <= f.x + 2 || r.x + r.width >= f.x + f.width - 2);
            if (!onEdge) {
                continue;
            }
            const windows::Row row = game.windowRow(static_cast<int>(i));
            for (int k = 0; k < row.count; k++) {
                if (!row.has(k)) {
                    continue;
                }
                const double a = row.windowStart(k) + windows::kWidth * 0.25;
                const double cx = alongX ? a : r.x + r.width / 2.0, cy = alongX ? r.y + r.height / 2.0 : a;
                const double sx = alongX ? 0 : (cx < f.x + f.width / 2.0 ? -1 : 1), sy = alongX ? (cy < f.y + f.height / 2.0 ? -1 : 1) : 0;
                if (clearStreet && game.groundWallHit(cx + sx * 40, cy + sy * 40, cx + sx * (out + 30), cy + sy * (out + 30), 0.0) >= 0) {
                    continue;
                }
                if (needStandingRoom) {
                    const double ix = cx - sx * 40, iy = cy - sy * 40;
                    if (!game.isFree(ix, iy, 22) || !game.floorFree(0, cx + sx * out, cy + sy * out, 22)) continue;
                    if (std::any_of(game.stairs.begin(), game.stairs.end(),
                                    [&](const Stair& st) { return st.rect.contains(ix, iy); })) continue;
                }
                glass = {cx, cy};
                outward = {cx + sx * out, cy + sy * out};
                key = game.paneKey(static_cast<int>(i), cx, cy);
                return key >= 0;
            }
        }
        return false;
    }
    std::vector<Enemy>& groundEnemies() { return game.levels[0].enemies; }
    std::vector<Grenade>& groundGrenades() { return game.levels[0].grenades; }
    std::vector<Car>& groundCars() { return game.levels[0].cars; }
    const Game::LevelData& groundLevel() const { return game.levels[0]; }
    double groundWallHit(double x0, double y0, double x1, double y1, double h) { return game.groundWallHit(x0, y0, x1, y1, h); }
    double otherFloorWallHit(int level, double x0, double y0, double x1, double y1, double h) {
        return game.otherFloorWallHit(level, x0, y0, x1, y1, h);
    }
    void setPitch(double p) { game.player.pitch = p; }
    std::vector<Bullet>& playerBullets() { return game.bullets; }
    w3d::MeshData meshWithGroundBelow() {
        game.buildBelowMesh();
        return worldMesh();
    }
    // clearOut > 0: only a window with that much open ground straight out in front of it.
    bool breakFirstUpperWindow(double& wx, double& wy, double& nx, double& ny, double clearOut = 0) {
        const IRect f = game.levelFootprint;
        for (size_t i = 0; i < game.walls.size(); i++) {
            const IRect& w = game.walls[i];
            if (!game.isWindowWall(static_cast<int>(i)) || !f.contains(w.x + w.width / 2.0, w.y + w.height / 2.0)) {
                continue;
            }
            const bool alongX = w.width >= w.height;
            // Only a facade (on the footprint's edge), facing out.
            double ox = 0, oy = 0;
            if (alongX && w.y <= f.y + 2) oy = -1;
            else if (alongX && w.y + w.height >= f.y + f.height - 2) oy = 1;
            else if (!alongX && w.x <= f.x + 2) ox = -1;
            else if (!alongX && w.x + w.width >= f.x + f.width - 2) ox = 1;
            else continue;
            const windows::Row row = game.windowRow(static_cast<int>(i));
            for (int pane = 0; pane < row.count * 2; pane++) {
                const double a = windows::paneCentre(row, pane);
                const double px = alongX ? a : w.x + w.width / 2.0, py = alongX ? w.y + w.height / 2.0 : a;
                if (!w.contains(px, py) || game.paneKey(static_cast<int>(i), px, py) != static_cast<int>(i) * 64 + pane) {
                    continue;
                }
                // Room to stand in front of it, inside.
                const double sx = px - ox * 70, sy = py - oy * 70;
                if (!game.isFree(sx, sy, 20)) {
                    continue;
                }
                if (clearOut > 0 && game.groundWallHit(sx, sy, px + ox * clearOut, py + oy * clearOut, 0.0) >= 0) {
                    continue;
                }
                game.brokenPanes.insert(static_cast<int>(i) * 64 + pane);
                wx = px;
                wy = py;
                nx = ox;
                ny = oy;
                return true;
            }
        }
        return false;
    }
    // ---- surfaces ----
    Surface surfaceAt(double x, double y) { return game.surfaceAt(x, y); }
    void setLevelKind(int k) { game.levelKind = k; }
    // ---- bullet impact sounds (#81) ----
    bool impactSound(double x, double y, ImpactMat m) { return game.impactSound(x, y, m); }
    int impactsInWindow() const { return game.impactsInWindow; }
    void stepEnemies(double dt) { game.updateEnemies(dt); }
    ImpactMat impactMatAt(int wall, double x, double y) const { return game.impactMatAt(wall, x, y); }
    // The first wall of the level made of `m`, or -1.
    int firstWallOf(WallMat m) const {
        for (size_t w = 0; w < game.wallMat.size(); w++) {
            if (game.wallMat[w] == m) return static_cast<int>(w);
        }
        return -1;
    }
    void setWet(bool w) { game.envLook.wet = w; }
    void paintAt(double x, double y, Paint p) {
        game.paint[static_cast<size_t>(static_cast<int>(y) / PAINT_CELL) * (cfg::MAP_W / PAINT_CELL) + static_cast<size_t>(static_cast<int>(x) / PAINT_CELL)] = p;
    }
    // ---- first-run tips (#94) ----
    void setHints(bool on) { game.options.hints = on; }
    int hintNow() const { return game.hintNow_; }
    size_t hintsQueued() const { return game.hintQueue_.size(); }
    uint32_t& hintsSeen() { return game.profile_.hintsSeen; }
    // ---- optional objectives ----
    const std::vector<Objective>& objectivesList() const { return game.objectives_; }
    std::vector<Objective>& objectivesMut() { return game.objectives_; }
    void setContract(objective::Contract c) { game.contract_ = static_cast<uint8_t>(c); }
    void setAliveTime(double s) { game.aliveTime = s; }
    int objectiveNear() const { return game.objectiveInReach(); }
    void placeAtObjective(size_t i) { game.player.x = game.objectives_[i].x; game.player.y = game.objectives_[i].y - 20; game.player.health = 100; }
    bool objectiveReachable(size_t i) const { return game.nav.componentAt(game.objectives_[i].x, game.objectives_[i].y) == game.nav.largestComponent(); }
    int objectiveMoney() const { return game.mission_.money[prog::MONEY_OBJECTIVE]; }
    int objectivesDoneCount() const { return game.mission_.objectives; }
    std::string objectiveLine() const { return game.objectiveText(); }
    void clearEnemies() { game.enemies.clear(); }
    // ---- section goals (#97) ----
    int stageGoal(size_t i) const { return game.stages[i].goal; }
    bool stageGoalMet(int s) const { return game.stageGoalMet(s); }
    int killBonus(size_t i) const { return game.stages[i].goal == 1 ? bal::STAGE_HVT_BONUS : 0; }   // killStage kills the officer too (#868)
    std::string stageLine(int s) const { return game.stageLine(s); }
    const Enemy* officer(int s) const { return game.stageOfficer(s); }
    int officerCount(int s) const {
        int n = 0;
        for (const Enemy& e : game.enemies) n += e.hvt && e.stage == s;
        for (const auto& l : game.levels) for (const Enemy& e : l.enemies) n += e.hvt && e.stage == s;
        return n;
    }
    void killOfficer(int s) {
        for (Enemy& e : game.enemies) if (e.hvt && e.stage == s && !e.dead) game.killEnemy(e, false);
    }
    // ---- stages ----
    size_t stageCount() { return game.stages.size(); }
    bool stageDone(size_t i) { return game.stageDone[i] != 0; }
    bool gateSealed(size_t i) { const int g = game.stages[i].gate; return g >= 0 && game.doors[static_cast<size_t>(g)].sealed; }
    bool gateLocked(size_t i) { const int g = game.stages[i].gate; return g >= 0 && game.doors[static_cast<size_t>(g)].locked; }
    int stageLeft(int s) { return game.stageEnemiesLeft(s); }
    std::vector<Game::LastMark> lastMarks(int s) { return game.lastEnemyMarks(s); }
    void killStage(int s) {
        for (Enemy& e : game.enemies) if (e.stage == s) e.dead = true;
        for (auto& l : game.levels) for (Enemy& e : l.enemies) if (e.stage == s) e.dead = true;
    }
    bool missionDone() { return game.missionDone; }
    Vec2 extraction() { return game.extraction; }
    int money() { return game.profile().money; }
    int stageOf(double x, double y) { return game.stageAt(x, y); }
    bool reachableNear(Vec2 c, double rMin, double rMax, Vec2& out, int stage) {
        return game.randomReachableNear(c, rMin, rMax, out, 24, stage);
    }
    double pathCostAt(double x, double y) const { return game.barricadeCost(game.nav.cellX(x), game.nav.cellY(y)); }
    auto lastMarks(int stage) const { return game.lastEnemyMarks(stage); }
    int levelKindOf(int li) const { return game.levels[static_cast<size_t>(li)].kind; }
    IRect levelFootprintOf(int li) const { return game.levels[static_cast<size_t>(li)].footprint; }
    size_t levelCount() const { return game.levels.size(); }
    IRect gateRect(size_t i) { return game.doors[static_cast<size_t>(game.stages[i].gate)].rect(); }
    bool gateClosed(size_t i) { return game.doors[static_cast<size_t>(game.stages[i].gate)].closed(); }
    void kick() { game.kickDoor(); }
    void completeStageNow(int s) { game.completeStage(s, false); }
    bool gateBoxSolid(size_t i) { return game.doorBoxes[static_cast<size_t>(game.stages[i].gate)].solid; }
    int floorNow() const { return game.curLevel; }
    void unsealGate(size_t i) { game.doors[static_cast<size_t>(game.stages[i].gate)].sealed = false; }
    int slotLaserSide(int slot) { return game.slotFit[slot].laserSide; }
    // #162: the muzzle flash of the gun in hand this frame (as just after a shot).
    muzzleflash::Shape flashShape() { return game.flashShape(); }
    void fitMuzzle(int id) { game.slotFit[game.player.weapon][attach::MUZZLE] = id; }
    void setSuppressed(bool on) { game.player.suppressors[game.player.weapon] = on; }
    std::vector<muzzleflash::Vert> flashTris(double ads) {
        game.ads01 = ads;
        game.muzzle = 0.045;
        std::vector<muzzleflash::Vert> out;
        const gunmodel::Result& gun = game.heldGun();
        game.muzzleFlashTris(gun, game.viewmodelPose(gun), out);
        return out;
    }
    m3::Camera viewCam() { return game.viewmodelSetup().cam; }
    double flashKeyLight() { return game.heldLight().key[0]; }
    void setMuzzle(double m) { game.muzzle = m; }
    void setTilt(bool on) { game.tiltCam = on; }
    void setGpuFailed(bool on) { game.gpuFailed = on; }
    double pitchMax() { return game.pitchMax(); }
    bool tiltPt(double x, double y, double& ox, double& oy, double& k) { return game.tiltPoint(x, y, ox, oy, &k); }
    double tiltDepthAt(double x, double y, double d) { return game.tiltDepth(x, y, d); }
    double camFocal() { return game.focal(); }
    double camHorizon() { return game.cameraHorizon(); }
    void setPitchRaw(double p) { game.player.pitch = p; }
    double eyeHeightUnits() { return game.eyeFrac() * cfg::WALL_WORLD_HEIGHT; }
    Projection projectAt(double d, double h) { return game.projectHeight(d, h); }
    void melee() { game.meleeKey(); }
    void equipMelee() { game.equipMeleeKey(); }
    bool meleeOut() const { return game.meleeEquipped; }
    void jumpKey() { game.jump(); }
    void jumpKey(const InputState& held) { game.setInput(held); game.jump(); }   // keys held as Space goes down
    void medkit() { game.useMedkit(); }
    int medkits() { return game.player.medkits; }
    double healT() { return game.player.healT; }
    void setHealth(double h) { game.player.health = h; }
    void damage(size_t i, double d) { game.damageEnemy(game.enemies[i], d, 1000, 1800); }
    int killCount() { return game.kills; }
    std::vector<ItemDrop>& itemDrops() { return game.itemDrops; }
    void interact() { game.interactKey(); }
    const std::vector<Game::MirrorTag>& mirrorTags() const { return game.mirrorTags; }
    double mirrorProgress() const { return game.mirrorProgress; }
    void resetRoundForTest() { game.resetRound(); }
    double breathLeft() const { return game.breathLeft; }
    void kill(size_t i) { game.killEnemy(game.enemies[i], false); }
    double spawnGrace() { return game.spawnGraceT; }
    void setClassicHud(bool on) { settings::Settings s = game.settings(); s.hud = on ? settings::HUD_CLASSIC : settings::HUD_REALISTIC; game.setSettings(s); }
    void setMag(int rounds, int mags) { game.player.mag[game.player.weapon] = rounds; game.player.magsHeld[game.player.weapon] = mags; game.player.reserve[game.player.weapon] = mags * wdef().magSize; }
    void setReserve(int r) { game.player.reserve[game.player.weapon] = r; }
    void setGore(bool on) { settings::Settings s = game.settings(); s.gore = on; game.setSettings(s); }
    void spill(double x, double y, bool big) {
        if (game.paint.empty()) game.paint.assign(static_cast<size_t>(game.mapW / PAINT_CELL) * (game.mapH / PAINT_CELL), kPaintNone);
        game.spillBlood(x, y, x - 200, y, 1.0, big);
    }
    int bloodCells() { int n = 0; for (uint8_t c : game.paint) n += c == kPaintBlood; return n; }
    int bloodCellsRightOf(double wx) {   // blood-painted floor cells whose left edge is at or past wx
        const int pw = game.mapW / PAINT_CELL;
        int n = 0;
        for (size_t k = 0; k < game.paint.size(); k++) {
            n += game.paint[k] == kPaintBlood && static_cast<int>(k % pw) * PAINT_CELL >= wx;
        }
        return n;
    }
    size_t bloodDroplets() { size_t n = 0; for (const Particle& p : game.particles) n += p.blood; return n; }
    heldgun::Light sceneLightAt(double x, double y, double flash) const { return game.sceneLight(x, y, flash, false); }
    heldgun::Light heldLightNow() const { return game.heldLight(); }
    gunmodel::GrenadeInWorld grenadeLightAt(double x, double y) const { return game.grenadeInWorld(x, y, 0.05, 100, false); }
    bool laserBeamShown() const { return game.laserBeamShown(); }
    void fitLaserKind(int kind) {   // 4 = flashlight (its own slot, apart from the laser)
        game.slotDef[game.player.weapon].light = kind == 4;
        game.slotDef[game.player.weapon].laser = kind == 4 ? 0 : kind;
        game.player.laserOn = true;
        game.player.flashOn = true;
    }
    uint32_t classicGroundPixel(double pitch) {
        game.player.pitch = pitch;
        game.renderGroundAndCeiling(cfg::HEIGHT / 2, 2000, 2000);
        return game.worldPx[(cfg::HEIGHT - 10) * cfg::WIDTH + cfg::WIDTH / 2];
    }
    bool flashlightOn() { return game.flashlightOn(); }
    static double cone(double a) { return Game::flashlightCone(a); }
    static double floorBeam(double forward, double lateral, double height, double pitch) {
        const double slope = -height / forward;
        return Game::floorBeam(forward, std::hypot(forward, lateral) / forward, slope,
                               std::cos(pitch) + slope * std::sin(pitch));
    }
    static double fall(double d) { return Game::flashlightFall(d); }
    double flashBoost(double rel, double dist) { return game.flashlightBoost(rel, dist); }
    double thrownGrenadeLit(double x, double y) { return game.thrownGrenadeLit(x, y); }
    double heldItemLit() { return game.heldItemLit(); }
    void toggleLaser() { game.toggleLaser(); }
    void toggleFlash() { game.toggleFlashlight(); }
    double throwDistance(double pitch) {   // how far a frag lands from the player over its fuse
        game.player.pitch = pitch;
        Grenade g = game.makeThrown(0);
        for (int i = 0; i < static_cast<int>(g.fuse * 60); i++) game.stepGrenadeBody(g);
        return std::hypot(g.x - game.player.x, g.y - game.player.y);
    }
    void setGrace(double s) { game.spawnGraceT = s; }
    size_t enemyCount() { return game.enemies.size(); }
    size_t holeCount() const { return game.bulletHoles.size(); }
    bool grenadeBlockedAt(double x, double y, double h) const { return game.grenadeBlocked(x, y, h); }
    double grenadeFloorAt(double x, double y, double h) const { return game.grenadeFloor(x, y, h); }
    void addHole(double x, double y, double h01, int wall) { game.addBulletHole(x, y, h01, wall); }
    const std::vector<Game::BulletHole>& holes() const { return game.bulletHoles; }
    std::vector<Game::BulletHole>& holesMut() { return game.bulletHoles; }
    size_t holesOn(int wall) const {
        size_t n = 0;
        for (const auto& h : game.bulletHoles) n += h.wall == wall;
        return n;
    }
    size_t carCount() const { return game.cars.size(); }
    size_t roadCount() const { return game.roads.size(); }
    const Car& car(size_t i) const { return game.cars[i]; }
    Car& carRef(size_t i) { return game.cars[i]; }
    // A road from a to b with one car on it, `along` from a, driving toward b (dir +1) or a (-1).
    size_t addCar(Vec2 a, Vec2 b, double along, int dir, double speed) {
        game.roads.push_back({a, b, 110});
        Car c;
        c.road = static_cast<int>(game.roads.size()) - 1;
        c.along = along;
        c.dir = dir;
        c.speed = speed;
        game.carPose(c);
        game.cars.push_back(c);
        return game.cars.size() - 1;
    }
    double carMask(double x, double y) const { return game.carMaskDb(x, y); }
    bool clipPath(const Bullet& b, BulletPath& p) const { return game.clipPathAtCar(b, p); }
    void setMapKeepCars(const std::vector<IRect>& extra) {   // setMap, but keep the roads and cars already placed
        auto roads = game.roads;
        auto cars = game.cars;
        setMap(extra);
        game.roads = roads;
        game.cars = cars;
    }
    bool carGlassOut(size_t i) const { return game.cars[i].glassOut; }
    BulletPath sweepRound(Bullet& bullet, double startHeight) const {
        BulletPath path;
        game.sweepBullet(bullet, path, startHeight);
        return path;
    }
    bool roundThroughCar(size_t i, double height01) {
        const Car& c = game.cars[i];
        Bullet b(c.x, c.y, 0.0);
        b.height01 = height01;
        b.damage = 10;
        BulletPath path;
        path.legs.push_back({c.x - 200, c.y - 200, c.x + 200, c.y + 200});
        return game.bulletHitsCar(b, path);
    }
    uint8_t wallTintOf(size_t i) const { return game.wallTint[i]; }
    // Depth the soldiers on another floor are hidden by: the ground counts there (see Game::depthFor).
    float floorDepthAt(bool otherFloor, size_t px, float wall, float ground) {
        game.pixDepth.assign(game.pixDepth.size(), 1e9f);
        game.groundDepth.assign(game.pixDepth.size(), 1e9f);
        game.pixDepth[px] = wall;
        game.groundDepth[px] = ground;
        game.floorDepthFresh = false;
        return game.depthFor(otherFloor)[px];
    }
    void hurtCar(size_t i, double d) { game.damageCar(i, d, game.cars[i].x, game.cars[i].y); }
    void hurtWall(int i, double d) { game.damageWall(i, d, 0, 0, true); }
    Player& me() { return game.player; }
    void aimToggle() { game.toggleAim(); }
    void inspectKey() { game.inspectGun(); }
    bool inspecting() const { return game.inspectT >= 0; }
    bool aimLatched() const { return game.aimLatched; }
    void laserKey() { game.toggleLaser(); }
    void magnifierKey() { game.toggleMagnifier(); }
    void reloadKey() { game.startReload(); }
    // Fake audio: give every gun class a distant recording, so a shot's environment tail can be queued (#78).
    void fakeGunTails() {
        for (auto& set : game.sfx.guns) set.far = {audio.loadSample("sounds/real/fake_far", 1)};
    }
    size_t pendingSounds() const { return game.pendingSounds_.size(); }
    double pendingTailDelay() const { return game.pendingSounds_.empty() ? -1 : game.pendingSounds_.front().t; }
    shotspace::Space shotSpace() const { return game.shotSpace(); }
    void gunSoundForTest() { game.gunSound(); }
    int reloadStage() const { return game.reloadStage; }      // staged reload sounds (#93): next event due
    int reloadEvents() const { return game.reloadEvents; }    // ... bits of the events played this reload
    void stepReload(double dt) { game.updateReload(dt); }
    // Fake audio: give the pistol reload a clip (the headless Audio has no assets folder, so the optional file is absent).
    // Volume channels (#98): the channel a loaded sample was tagged with.
    int voiceLineChannel() const { return game.sfx.voice.empty() || game.sfx.voice[0].empty() ? -1 : audio.sampleChannel(game.sfx.voice[0][0]); }
    int painChannel() const { return game.sfx.pain.empty() ? -1 : audio.sampleChannel(game.sfx.pain[0]); }
    int thunderChannel() const { return audio.sampleChannel(game.sfx.thunderFar); }
    int rifleChannel() const { return audio.sampleChannel(game.sfx.rifle); }
    void fakePistolReloadClip() { game.sfx.reloadPistol = audio.loadSample("sounds/real/reload_pistol", 2); }
    bool dryClicked() const { return game.dryClicked; }
    void setDryClicked(bool v) { game.dryClicked = v; }
    void readyGun() { game.lastShotAt = -1e18; game.swapT = 0; }   // the next round may fire now (and the gun is up)
    double& bloomRef() { return game.bloom; }
    double swapLeft() const { return game.swapT; }
    int pot() const { return game.missionPot(); }
    double ambienceDuck() const { return game.mixer.ambienceDuck; }
    void stepCrouch(size_t i, double dt) { game.updateEnemyCrouch(game.enemies[i], dt); }
    size_t wreckCount() const { return game.wrecks.size(); }
    static Game::HoleLook holeLook(WallMat m) { return Game::holeLook(m); }
    SoldierPose flinchPose(size_t i) const { SoldierPose p; game.applyHitFlinch(game.enemies[i], p); return p; }
    double gunTuckNow() const { return game.gunTuck; }
    void buildSearchFor(size_t i, Vec2 c) { game.buildSearch(game.enemies[i], c); }
    void wallDebris(double x, double y, double h, int wall, double back) { game.createWallDebris(x, y, h, wall, back); }
    double gunSwayYaw() const { return game.swayYaw; }
    double gunStrafeRoll() const { return game.strafeRoll; }   // earned this mission, not yet paid (#103)
    void settle(bool extracted) { game.settleMission(extracted); }
    bool sightClear(double x0, double y0, double x1, double y1) const { return game.sightLos(x0, y0, x1, y1); }
    void setRaid(bool on) { game.raid_ = on; }
    bool coverSpotFor(size_t i, Vec2 target, double minD, double maxD, Vec2& out) {
        return game.coverSpot(game.enemies[i], target, minD, maxD, out);
    }
    bool allyInLine(const Enemy& e, Vec2 target) { return game.allyInLine(e, target); }
    void holdGun() { game.lastShotAt = 1e18; }     // ... or not at all (frame-timed fire in tests)
    int shotsFired() const { return game.shotsFired; }
    double simTime() const { return game.timeNow; }
    uint64_t worldSig() const { return game.worldSignature(); }
    std::shared_ptr<const gunmodel::Result> viewmodelGun() const { return game.viewmodelSetup().gun; }
    env::Setting envNow() const { return game.envResolved; }
    size_t stashedLights(size_t level) const { return game.levels[level].lights.size(); }
    size_t stashedWalls(size_t level) const { return game.levels[level].walls.size(); }
    size_t stashedEnemies(size_t level) const { return game.levels[level].enemies.size(); }
    std::vector<uint8_t> stashedShade(size_t level) const { return game.levels[level].shadeGrid; }
    std::vector<uint8_t> shadeGrid() const { return game.shadeGrid; }
    void setLpvoStep(int s) { game.lpvoStep = s; }
    double viewFov() const { return game.viewFov(); }
    void setScopeStep(int s) { game.scopeStep = s; }
    int scopeStepNow() const { return game.scopeStep; }
    int lpvoStepNow() const { return game.lpvoStep; }
    size_t liveGrenades() const { return game.grenades.size(); }
    int shotsHit() const { return game.shotsHit; }
    double lastShotAt() const { return game.lastShotAt; }
    void clearHudMsg() { game.hudMsgT = 0; }
    double viewPump() { return game.viewmodelParams().pump; }
    double jumpH() { return game.player.jumpH; }
    double landDip() const { return game.landDip_.d; }
    double landStepVol() const { return game.landStepVol_; }
    void dropFrom(double h) { game.player.jumpH = h; game.player.jumpV = 0; }
    const std::string& noiseLabel() const { return game.meterLabel; }
    double viewmodelDrop() { return game.viewmodelDrop(); }
    size_t paneAgeCount() { return game.paneAge.size(); }
    double horizon() { return game.cameraHorizon(); }
    int floorRow(double dist) { return game.projectHeight(dist, 0).feetY; }
    int screenXOf(double x, double y) {
        int sx = -1;
        double d;
        return game.worldToScreen(x, y, sx, d) ? sx : -1;
    }
    Vec2 eyeNow() { return game.eye(); }
    double thrownSpeed() {
        const Grenade g = game.makeThrown(0);
        return std::hypot(g.vx, g.vy);
    }
    bool laserOn() { return game.player.laserOn; }
    static bool paneHasPiece(int pane, double u, double v, double age) { return Game::paneHasPiece(pane, u, v, age); }
    void holster() { game.toggleHolster(); }
    double ambient() { return game.ambientDb; }
    void setAmbient(double d) { game.ambientDb = d; }
    // ---- ambient masking events heard (#102) ----
    void forceAmbientEvent(int kind, double len, double db) {
        game.ambientEventKind = kind;
        game.ambientEventLen = len;
        game.ambientEventDb = db;
        game.ambientEventT = 0;
        game.nextAmbientEvent = 1e9;   // nothing else starts during the test
    }
    void stepAmbient(double dt) { game.updateAmbient(dt); }
    double ambientBed() const { return game.ambientBed; }
    static double ambientLevel(double u, double db, double muffle) { return Game::ambientBedLevel(u, db, muffle); }
    double ambientPan() const { return game.ambientPan; }
    int ambientKind() const { return game.ambientEventKind; }
    double threshold(size_t i) { return game.hearingThreshold(game.enemies[i]); }
    void setLean(double l) { game.player.lean = l; }
    Vec2 eyePos() { return game.eye(); }
    double leanReach() { return game.leanReach(); }
    double leanRollNow() const { return game.leanRoll(); }
    std::string hudMsg() { return game.hudMsgT > 0 ? game.hudMsg : std::string(); }
    Game::CompoundState compound() { return game.compoundState(); }
    void camera() { game.toggleCamera(); }
    void orbit(double dx, double dy) { game.addOrbit(dx, dy); }
    double orbitYaw() { return game.orbitYaw; }
    bool holstered() { return game.player.holstered; }
    double adsNow() { return game.ads01; }
    double moveSpeedNow() const { return std::hypot(game.velX, game.velY); }
    double velocityX() const { return game.velX; }
    void setMelee(int kind) { loadout::Loadout k; k.melee = kind; applyKit(k); }
    double swingT() { return game.player.meleeT; }
    // How far (radians) the held gun's barrel points from the line muzzle -> crosshair at the convergence distance.
    double barrelError() {
        const gunmodel::Result gun = gunmodel::build(game.viewmodelParams());
        const m3::Xform xf = game.viewmodelPose(gun);
        const m3::V3 m = xf.apply(gun.muzzle);
        const m3::V3 tip = xf.apply({gun.muzzle.x, gun.muzzle.y, gun.muzzle.z + 1.0});
        const m3::V3 dir = m3::normalized(tip - m);
        const m3::V3 want = m3::normalized({-m.x, -m.y, 700.0 / 43.0 - m.z});
        return std::acos(std::max(-1.0, std::min(1.0, m3::dot(dir, want))));
    }
    bool partlyVisible(Vec2 from, double x, double y) { return game.partlyVisible(from, x, y); }
    size_t lightCount() { return game.lights.size(); }
    Vec2 lightPos(size_t i) { return {game.lights[i].x, game.lights[i].y}; }
    bool lightBroken(size_t i) { return game.lights[i].broken; }
    bool lightStreet(size_t i) { return game.lights[i].street; }
    double dark(double x, double y) { return game.darkness(x, y); }
    void breakLight(size_t i) { game.breakLight(static_cast<int>(i)); }
    float hp(size_t i) { return game.wallHp[i]; }
    float wallH(size_t i) { return game.wallHeight[i]; }
    WallMat wallMatOf(size_t i) { return game.wallMat[i]; }
    uint8_t wallTintOf(size_t i) { return game.wallTint[i]; }
    int outdoorFace(size_t i) { return game.outdoorFace(i); }
    int wallAtForTest(int x, int y) { return game.wallAt(x, y, 0.99); }
    WallMat wallMatAt(int i) const { return game.wallMat[static_cast<size_t>(i)]; }
    ZoneType zoneAt(double x, double y) { return game.zoneAt(x, y); }
    bool navWalkable(double x, double y) { return game.nav.walkableAt(x, y); }
    // Every wall added by setMap() (all but the four border walls) gets this material.
    void setMaterial(WallMat m) {
        for (size_t i = 4; i < game.wallMat.size(); i++) {
            game.wallMat[i] = m;
        }
    }
    void look(double dx, double dy) { game.addMouseLook(dx, dy); }
    double thunderMaskNow() { return game.thunderMaskT; }
    const env::Setting& envResolved() { return game.envResolved; }
    std::array<float, ambient::BED_COUNT> ambientBeds() const { return game.ambientBedLevels(); }
    void setEnvironment(int time, int weather) { game.envResolved = {time, weather}; game.envLook = env::look(game.envResolved); }
    void setIndoorMix(double v) { game.rainIndoor = v; }
    env::Look& envLook() { return game.envLook; }
    void noise(double db) { game.playerNoise(db, sound::Category::Footstep, "TEST"); }
    void utilKey(int idx) { game.utilityKey(idx); }
    void release() { game.releaseTrigger(); }
    void selectKey(int slot) { game.selectKey(slot); }
    void medkitKey() { game.medkitKey(); }
    void flashKey() { game.toggleFlashlight(); }
    bool medEquipped() { return game.medEquipped; }
    void seedRand(uint64_t sd) { game.rand.seed(sd); }
    double slotSuppressedDb(int s) { return game.slotDef[s].suppressedDb; }
    bool equipped() { return game.utilEquipped; }
    size_t trajSize() { return game.traj.size(); }
    Vec2 trajLanding() { return game.trajLanding; }
    void click() { game.pressTrigger(); }
    void explodeAt(double x, double y, int) { game.explode(x, y); }
    const std::string& deathCause() { return game.deathCause; }
    double zoomK() { return game.zoomK(); }
    double projScale() { return game.projScale(); }
    void setAds(double v) { game.ads01 = v; }
    // C06a: the first-person pass's held item, with the flash, melee and third-person state set directly.
    bool heldItem(Game::HeldItem& out) const { return game.heldItem(out); }
    void setMuzzleFlash(double v) { game.muzzle = v; }
    void setMeleeOut(bool v) { game.meleeEquipped = v; }
    void setThirdPerson(bool v) { game.thirdPerson = v; }
    m3::Xform heldPoseNow() const { return game.viewmodelPose(game.heldGun()); }
    m3::V3 heldMuzzle() const { return game.heldGun().muzzle; }
    bool heldCovers(double x, double y) const { return game.heldItemCovers(x, y); }
    bool suppressed() { return game.suppressedNow(); }
    Profile& profile() { return game.profile(); }
    void applyKit(const loadout::Loadout& k) {
        game.setLoadout(k);
        game.applyLoadout();
    }
    void holdUtility(int kind) {   // in hand, ready: a click pulls the pin
        game.player.utilSel = kind;
        game.player.util[kind] = std::max(1, game.player.util[kind]);
        game.player.utilSlot[0] = kind;
        game.player.utilHeld = 0;
        game.throwT = 0;
        game.utilEquipped = true;
    }
    void throwKind(int kind) {
        game.player.utilSel = kind;
        game.player.util[kind] = std::max(1, game.player.util[kind]);
        game.player.utilSlot[0] = kind;   // in hand from the first belt slot
        game.player.utilHeld = 0;
        game.throwT = 0;
        game.throwUtility();
    }
    Grenade& addGrenade(int kind, double x, double y, double fuse) {
        Grenade g(x, y, 0, 0, fuse);
        g.kind = kind;
        g.h = 0.04;
        g.vh = 0;
        game.grenades.push_back(g);
        return game.grenades.back();
    }
    std::vector<Grenade>& grenades() { return game.grenades; }
    std::vector<Grenade>& grenadesOn(int li) { return game.levels[static_cast<size_t>(li)].grenades; }
    bool stepGrenade(Grenade& g) { return game.stepGrenadeBody(g).bounced; }   // true: it bounced this step
    // The throw preview's simulation: how many bounces, and where it ends up.
    size_t previewThrow(const Grenade& g, Vec2& end) {
        std::vector<Game::TrajPt> path, bounces;
        Game::TrajPt e{0, 0, 0};
        game.simulateThrow(g, path, bounces, e);
        end = {e.x, e.y};
        return bounces.size();
    }
    void flash(double x, double y) { game.flashbangAt(x, y); }
    void hitSoundFor(bool head, bool kill = false) { game.hitSound(head, kill); }
    bool hitMarkerHead() const { return game.hitMarkerHead; }
    double lastHitPitch() const { return game.lastHitPitch; }
    static double hitPitch(bool head, double j) { return Game::hitSoundPitch(head, j); }
    bool headshotY(int y, double d) { return game.headshotY(y, d); }
    void nvgToggle() { game.toggleNvg(); }
    bool nvgIsOn() { return game.nvgOn; }
    double nvgChargeNow() { return game.nvgCharge; }
    void setNvgCharge(double c) { game.nvgCharge = c; }
    std::vector<Bullet>& bullets() { return game.bullets; }
    static double reactionNotice(double r, double e, double s, double d) { return Game::reactionNotice(r, e, s, d); }
    static double aimWarmup(const Enemy& e) { return Game::aimWarmup(e); }
    std::vector<Bullet>& enemyBullets() { return game.enemyBullets; }
    void cycleMode() { game.cycleFireMode(); }
    int mode() { return game.fm(); }
    void select(int slot) { game.selectWeapon(slot); }
    std::vector<SoundEvent>& sounds() { return game.soundEvents; }
    double heardWarning() { return game.heardT; }
    void stepMoved(double moved, double dt) { game.updatePlayerMovement(moved, dt); }
    void damage(Enemy& e, double dmg, bool head = false) { game.damageEnemy(e, dmg, game.player.x, game.player.y, head); }
    void hit(double amount) {
        Bullet b = Bullet::enemyShot(game.player.x - 4, game.player.y, 0);
        b.damage = amount;
        game.enemyBullets.push_back(b);
    }
    double recoilPitch() { return game.recoilPitch; }
    bool boltOwed() { return game.boltOwed[game.player.weapon]; }
    void setBoltOwed(bool v) { game.boltOwed[game.player.weapon] = v; }
    gunmodel::Params viewParams() { return game.viewmodelParams(); }
    size_t heldGunPolys() { return game.heldGun().model.polys.size(); }
    size_t freshGunPolys() { return gunmodel::build(game.viewmodelParams()).model.polys.size(); }
    double ads() { return game.ads01; }
    // Smoke clouds and the soldiers' line of sight through them.
    std::vector<SmokeCloud>& smokes() { return game.smokes; }
    bool sightClear(double x1, double y1, double x2, double y2) { return game.sightLos(x1, y1, x2, y2); }
    // Aimed down the sights: how far (pixels) the view stays open above the aim point. Arcs above the aim point
    // (within 40 degrees of straight up, so the ears of a notch sight beside the post do not count) are tried at growing radii; the answer is the first radius where the held gun covers more
    // than a quarter of the arc (the rim of a ring sight or an optic's tube), or 80 when nothing does. An open
    // sight tops out at the aim point, so it reports 80; a plate with a pinhole reports the pinhole's radius; an
    // optic with a solid window reports almost nothing.
    double aimOpenRadius() {
        game.ads01 = 1.0;
        const Game::ViewmodelSetup vs = game.viewmodelSetup();
        m3::RasterOut out;
        m3::Light light = vs.light;
        light.perPixel = true;
        if (!m3::rasterize(vs.gun->model, vs.xf, vs.cam, light, cfg::WIDTH, cfg::HEIGHT, nullptr, 1.0, out, {})) {
            return 80.0;
        }
        for (int radius = 10; radius < 80; radius += 2) {   // (from 10: an optic's own red dot sits at the aim point)
            int covered = 0, total = 0;
            for (int deg = 50; deg <= 130; deg += 4) {
                const int x = static_cast<int>(cfg::WIDTH / 2.0 + std::cos(deg * 3.14159265 / 180.0) * radius) - out.x0;
                const int y = static_cast<int>(cfg::HEIGHT / 2.0 - std::sin(deg * 3.14159265 / 180.0) * radius) - out.y0;
                total++;
                if (x >= 0 && y >= 0 && x < out.w && y < out.h) {
                    covered += (out.rgba[static_cast<size_t>(y) * out.w + x] >> 24) > 200;
                }
            }
            if (covered * 4 > total) {
                return radius;
            }
        }
        return 80.0;
    }
    std::vector<Particle>& particles() { return game.particles; }
    void stepEffects(double dt) { game.updateEffects(dt); }
    void addFireball(double x, double y) { game.fireballs.push_back({x, y, 0, 1}); }
    w3d::View worldView() const {
        w3d::View v;
        game.fillWorldView(v);
        return v;
    }
    void setPreview(bool active) {
        game.traj.clear();
        game.trajBounces.clear();
        if (active) {
            game.traj = {{200, 30, 0.3}, {230, 45, 0.5}, {260, 50, 0.01}};
            game.trajBounces.push_back(game.traj[1]);
            game.trajLanding = {260, 50};
            game.trajLandingH = 0.01;
        }
    }
    std::vector<SpentStreak>& spentStreaks() { return game.spentStreaks; }
    brass::Pool& brass() { return game.brass_; }
    static double streakLength(const Bullet& b, bool& fromGun) { return Game::streakLength(b, b.x, b.y, fromGun); }
    void shoot() {
        game.lastShotAt = -1e18;
        game.swapT = 0;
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
    void thinkCombat(Enemy& e) { game.thinkCombat(e); }
    void radio(Enemy& reporter) { game.radioReport(reporter); }
    // ---- security cameras ----
    Game::SecurityCam& addCam(double x, double y, double mount) {
        Game::SecurityCam c;
        c.x = x;
        c.y = y;
        c.mount = c.aim = mount;
        c.fixed = true;
        game.cams.push_back(c);
        return game.cams.back();
    }
    std::vector<Game::SecurityCam>& cams() { return game.cams; }
    void camAlarm(size_t i) { game.camAlarm(game.cams[i]); }
    void deliverSounds() { game.processSoundEvents(1.0 / 60); }
    bool camSees(size_t i, double* rate = nullptr) { return game.camSees(game.cams[i], rate); }
    bool shootCams(double x0, double y0, double x1, double y1, double h) { return game.shootCamerasAlong(x0, y0, x1, y1, h); }
    void blastCams(double x, double y, double r) { game.breakCamerasNear(x, y, r); }
    void buildCams() { game.buildCameras(); }
    int detections() { return game.mission_.detections; }
    void raised(size_t i, AwareState from) { game.onEnemyStateRaised(game.enemies[i], from); }
    void passTime(double s) { game.timeNow += s; }
    bool freeAt(double x, double y, double m) { return game.isFree(x, y, m); }
    using Cam = Game::SecurityCam;
    void hearGunshotAt(size_t i, double x, double y, double margin) {
        SoundEvent ev;
        ev.x = x;
        ev.y = y;
        ev.db = bal::NOISE_RIFLE;
        ev.cat = sound::Category::Gunfire;
        ev.source = -1;
        game.enemyHears(game.enemies[i], ev, margin);
    }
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
    bool walkerFree(double x, double y, double m) const { return game.walkerFree(x, y, m); }
    void rebuildMap() { game.onMapBuilt(); }
    void runAt(double seconds, double fps, const InputState& in) {
        game.setInput(in);
        for (int i = 0; i < static_cast<int>(seconds * fps); i++) {
            game.updateGame(1.0 / fps);
        }
    }
    bool sniperSpot(Vec2 from, Vec2& out) { return game.sniperSpot(from, nullptr, out); }
    void goTo(Enemy& e, Vec2 p, int gait) { game.setGoal(e, p, gait); }
    double standZ(const Enemy& e) const { return game.standZ(e); }
    double hillSurfaceAt(double x, double y) const { return game.hillSurfaceAt(x, y); }
    bool los(double x1, double y1, double x2, double y2) { return game.los(x1, y1, x2, y2); }
    size_t enemyShots() { return game.enemyBullets.size(); }
    std::vector<Enemy>& enemies() { return game.enemies; }
    std::vector<Door>& doors() { return game.doors; }
    std::vector<IRect>& walls() { return game.walls; }
    bool isSlope(size_t i) const { return game.isSlope(i); }
    bool hillBase(size_t i) const { return game.hillBase(i); }
    std::vector<float> hillField(size_t i, int n) const { return game.hillField(i, n); }
    double slopeHeightAt(double x, double y) const { return game.slopeHeightAt(x, y); }
    const std::vector<Zone>& zones() const { return game.zones; }
    double meter() { return game.meterDb; }
    double verticalBob() const { return game.bobY; }
    double planarSpeed() { return std::hypot(game.velX, game.velY); }
    // After changing walls(): the per-wall arrays follow the wall list (a wall added without them is plain
    // full-height concrete), then the map's caches are rebuilt.
    void rebuild() {
        const size_t n = game.walls.size();
        game.wallMat.resize(n, WallMat::Concrete);
        game.wallTint.resize(n, 0);
        game.wallHeight.resize(n, 1.0f);
        game.onMapBuilt();
    }
    void addWall(IRect r, WallMat m = WallMat::Concrete, float height = 1.0f) {
        game.walls.push_back(r);
        game.wallMat.push_back(m);
        game.wallTint.push_back(0);
        game.wallHeight.push_back(height);
        rebuild();
    }
    void refreshDoors() { game.rebuildDoorCache(); }
    const std::string& mapName() { return game.mapName; }
    double heardT() { return game.heardT; }
    // Enemy types, posts and machine-gun nests.
    const std::vector<Game::Nest>& nests() { return game.nests; }
    Enemy& spawnType(EnemyType type, double x, double y) { return game.spawnEnemy(type, {x, y}, -1); }
    void fireAt(size_t i, double x, double y, double spread) { game.fireEnemyShot(game.enemies[i], {x, y}, spread); }
    std::vector<Bullet>& enemyRounds() { return game.enemyBullets; }
    static Game::TracerLook tracerLook(double depth) { return Game::tracerLook(depth); }
    bool losAt(double x1, double y1, double x2, double y2, double minH) { return game.los(x1, y1, x2, y2, minH); }
    std::vector<float>& wallHeights() { return game.wallHeight; }
    std::vector<WallMat>& wallMats() { return game.wallMat; }
    std::vector<uint8_t>& wallTints() { return game.wallTint; }
    double scopeMul() const { return game.scopeFovMul(); }
    int mapWidth() const { return game.mapW; }
    Vec2 playerSpot() const { return {game.player.x, game.player.y}; }
    int paintCount(uint8_t kind) const { return static_cast<int>(std::count(game.paint.begin(), game.paint.end(), kind)); }
    int mapHeight() const { return game.mapH; }
    std::vector<Stair>& stairList() { return game.stairs; }
    std::vector<IRect>& archList() { return game.arches; }
    Vec2 spawnPoint() { return game.levelSpawn; }
    IRect compoundRect() { return game.compound; }
    void addMist(double x, double y, double r) { game.mist.push_back({x, y, r}); }
    int floodLights() {
        int n = 0;
        for (const Game::LightFixture& l : game.lights) {
            n += l.flood && l.street && l.radius > 800 ? 1 : 0;
        }
        return n;
    }
    gunmodel::GrenadeInWorld grenadeInWorld(double x, double y, double h, double depth, bool depthTest) {
        game.pixDepth.assign(size_t(cfg::WIDTH) * cfg::HEIGHT, 1e9f);
        return game.grenadeInWorld(x, y, h, depth, depthTest);
    }
    w3d::MeshData atmosphere() {
        w3d::MeshData m;
        game.addAtmosphere(m);
        return m;
    }
    // One working ceiling lamp (and no others), `radius` its reach.
    void setCeilingLamp(double x, double y, double radius) { game.lights = {{x, y, radius, false, -1, false}}; }
    size_t veilVerts() {
        w3d::MeshData m;
        game.addAtmosphere(m);
        size_t n = 0;
        for (const w3d::Vert& v : m.v) {
            n += v.a < 255 ? 1 : 0;
        }
        return n;
    }
    const std::vector<Game::MistBank>& mist() { return game.mist; }
    double mistCover(double ax, double ay, double bx, double by) { return game.mistCover(ax, ay, bx, by); }
    double headHeight() { return game.playerHeadHeight(); }
    void setupPost(size_t i) { game.setupPost(game.enemies[i]); }
    static bool rackOpen(double along, double v01) { return Game::rackOpen(along, v01); }
    EnemyType rollType(int stage) { return game.rollEnemyType(stage); }
    // The reinforcement helicopter.
    Game::Heli& heli() { return game.heli_; }
    void calledOn(bool on) { game.options.calledExtraction = on; }
    void heliOn(bool on) { game.options.reinforcements = on; }
    const std::vector<int>& heliCalls() { return game.heliCalled_; }
    // The compound's alert bar.
    double alertBar() const { return game.alertLevel(); }
    void setAlertBar(double v) { game.alertBar_ = v; game.alertQuietT_ = 0; }
    void alertNoise(double x, double y, double amount, double radius) { game.alertNoise(x, y, amount, radius); }
    std::vector<Enemy>& soldiers() { return game.enemies; }
    double heliHit(double x0, double y0, double z0, double x1, double y1, double z1) {
        return game.heliHitAlong(x0, y0, z0, x1, y1, z1);
    }
    bool heliSpot(Vec2& out) { return game.heliHoverSpot(out); }
    void buildPads() { game.buildHeliPads(); }
    const std::vector<Vec2>& pads() { return game.heliPads(); }
    void roperAt(size_t i, Vec2& at, double& feetZ) { game.roperPlace(game.heli_.ropers[i], at, feetZ); }
    void appendRopers(w3d::MeshData& m) const { std::vector<w3d::SkinActor> a; game.appendRopers(a, m, false); }   // fallback
    void appendRopers(std::vector<w3d::SkinActor>& a, w3d::MeshData& m) const { game.appendRopers(a, m); }
    int roperHit(double x0, double y0, double z0, double x1, double y1, double z1) {
        double along = 0, z = 0;
        return game.roperHitAlong(x0, y0, z0, x1, y1, z1, along, z);
    }
    bool hurtRoper(size_t i, double dmg) { return game.damageRoper(i, dmg, false); }
    bool enemyFreeAt(double x, double y, double m) { return game.enemyFree(x, y, m); }
    void putNest(double x, double y, double facing) {   // a nest's record (no walls) for posting tests
        Game::Nest n;
        n.spot = {x, y};
        n.facing = facing;
        game.nests.push_back(n);
    }
};
