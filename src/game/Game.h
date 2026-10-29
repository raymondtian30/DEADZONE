#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Config.h"
#include "core/MathUtil.h"
#include "core/Random.h"
#include "effects/Effects.h"
#include "entities/Entities.h"
#include "gfx/PixelImage.h"
#include "world/Door.h"
#include "world/Geometry.h"

class Audio;
class Canvas;

// Held-state input for one frame, filled by the platform layer.
struct InputState {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool crouch = false;
    bool sprint = false;
    bool leanLeft = false;
    bool leanRight = false;
    bool fireHeld = false;
    bool aimHeld = false;
    bool spaceHeld = false;
};

struct RayHit {
    double dist;
    int idx;   // wall index, or -1
    int door;  // door index, or -1
    double hx, hy;
};

// 3D projection of a point at a fractional wall height.
struct Projection {
    int horizon;
    int feetY;
    int wallH;
    int y;
};

// The whole game: world, simulation and the raycasting renderer. The
// implementation is split by concern across Game*.cpp, mirroring the old
// Java class chain (GameBase -> GameFx -> GameWorld -> GameActors ->
// GameCombat -> GameScene -> GameActorRender -> GameGunRender -> GameHud).
class Game {
public:
    Game(Audio& audio, const std::string& assetsDir);

    // ---- per-frame driver ----
    void setInput(const InputState& in);
    void addMouseLook(double dx, double dy);
    void updateGame(double dt);
    void render(Canvas& g);

    // ---- discrete actions (key / button presses) ----
    void pressTrigger();       // left mouse button went down
    void pressSpaceTrigger();  // SPACE went down
    void startReload();
    void toggleBigMap();
    void regenerateMap();
    void cycleFireMode();
    void toggleCamera();
    void kickDoor();
    void selectWeapon(int weapon);

private:
    // ---- GameInit.cpp ----
    void onMapBuilt();
    void placePlayerAtSpawn();
    double nowSec() const;

    // ---- GameFx.cpp ----
    void loadVisualAssets();
    void gunSound();
    void secondarySound();
    void hitSound();
    void enemyShotSound();
    void clickSound();
    void kickSound();
    void reloadSound();
    void applyVignette(Canvas& g) const;
    int texturedWallRgb(int texU, int texV, double lit, double fog, bool highlight, bool shadow) const;
    void renderGroundAndCeiling(int horizon, double ex, double ey);

    // ---- GameWorld.cpp ----
    bool isFree(double x, double y, double margin) const;
    Vec2 freeSpot(double margin);
    void spawnEnemies(int count);
    int cellX(double v) const;
    int cellY(double v) const;
    void buildWallGrid();
    void rebuildDoorCache();
    int wallAt(double px, double py) const;
    bool wallsIntersect(const IRect& r) const;
    RayHit raycast(double x, double y, double angle, double maxDist = 3000) const;
    bool los(double x1, double y1, double x2, double y2) const;
    bool lineHits(const Bullet& bullet, const Enemy& enemy) const;
    bool bulletHitsEnemyY(int bulletScreenY, double distance) const;
    bool hitsWall(const Bullet& bullet) const;
    bool lineHitsPlayer(const Bullet& bullet) const;
    double cameraHorizon() const;
    double leanEyeX() const;
    double leanEyeY() const;
    Vec2 eye() const;
    double thirdPersonShoulder() const;
    double viewFov() const;
    double leanRoll() const;
    double leanZoom() const;
    void applyLeanRoll(Canvas& g) const;
    Vec2 sceneFromScreen(double x, double y) const;
    Projection projectHeight(double dist, double height01) const;
    bool worldToScreen(double x, double y, int& screenX, double& distance) const;
    bool occluded(int screenX, double distance) const;

    // ---- GameActors.cpp ----
    void emitNoise(double decibels, double duration);
    double noiseRadius(double decibels) const;
    Vec2 chooseReachableWaypoint(const Enemy& enemy, double tx, double ty) const;
    void updateEnemies(double dt);
    void killEnemy(Enemy& enemy);

    // ---- GameCombat.cpp ----
    void shootMsg(const std::string& text);
    void shootOne();
    void updateReload(double dt);
    double reloadDip() const;
    double barrelWorldX() const;
    double barrelWorldY() const;
    Vec2 crosshairWorldHit() const;
    Vec2 barrelToScreen() const;
    void updateProjectiles(double dt);
    void updateEffects(double dt);
    void updateViewmodel(double dt);
    void createHitParticles(double x, double y);
    void createWallDebris(double x, double y, double height01);
    void createMuzzleSmoke(double x, double y);

    // ---- GameScene.cpp ----
    void renderScene(Canvas& g);
    void renderWorldPixels(int horizon);
    void drawWallColumn(int ray, int horizon, double ex, double ey, double fov);
    void drawParticles(Canvas& g) const;
    void drawThirdPersonPlayer(Canvas& g) const;
    void drawDoorHints(Canvas& g) const;

    // ---- GameActorRender.cpp ----
    void drawEnemies(Canvas& g) const;
    void drawOneEnemy(Canvas& g, double distance, int screenX, const Enemy& enemy) const;
    void segLine(Canvas& g, int x0, int y0, int x1, int y1, double distance) const;

    // ---- GameGunRender.cpp ----
    void drawTracers(Canvas& g) const;
    Vec2 gunRearPivot() const;
    void gunMuzzleDir(double& dx, double& dy) const;
    void drawGun(Canvas& g) const;
    void drawSecondaryGun(Canvas& g) const;
    void drawShell(Canvas& g) const;
    void drawGunVignette(Canvas& g) const;

    // ---- GameHud.cpp ----
    void drawHUD(Canvas& g);
    void drawStatusCard(Canvas& g);
    void drawMinimap(Canvas& g) const;
    void drawBigMap(Canvas& g) const;

    // ============================================================
    // GAME STATE
    // ============================================================

    Audio& audio;
    std::string assetsDir;
    Rng rand;
    std::chrono::steady_clock::time_point startTime;

    Player player;
    std::vector<IRect> walls;
    std::vector<Door> doors;
    std::vector<Enemy> enemies;
    std::vector<Ping> pings;
    std::vector<Bullet> bullets;
    std::vector<Bullet> enemyBullets;
    std::vector<Tracer> tracers;
    std::vector<Particle> particles;
    std::vector<Impact> impacts;
    std::string mapName;

    InputState input;

    // Small transient message under the crosshair ("FIRE: BURST", ...).
    std::string hudMsg;
    double hudMsgT = 0;

    // Set on a fresh trigger press and consumed by the update loop. Drives
    // SEMI and BURST fire modes.
    bool triggerEdge = false;

    double lastShot = -10;
    double muzzle = 0;
    double recoil = 0;
    double recoilPitch = 0;
    double bob = 0;
    double bobX = 0;
    double bobY = 0;
    double swayX = 0;
    double swayY = 0;
    double timeNow = 0;
    double slideKick = 0;
    double shellT = 99;
    double shellX = 0;
    double shellY = 0;
    double shellVX = 0;
    double shellVY = 0;

    // ADS state: 0 = hip, 1 = fully aimed. Eased in updateGame().
    double ads01 = 0;
    bool showBigMap = false;
    // Over-the-shoulder camera. Gameplay still belongs to the player
    // position; only the rendering camera moves behind the operator.
    bool thirdPerson = false;

    // Seconds left on the yellow "shot fired" crosshair flash.
    double crossFlashT = 0;

    double pendingLook = 0;
    double pendingPitch = 0;
    double filteredLook = 0;
    double filteredPitch = 0;

    double velX = 0;
    double velY = 0;

    // ---- software renderer buffers ----
    std::vector<double> zbuffer;
    std::vector<uint32_t> worldPx;    // 0x00RRGGBB, written by the raycaster
    std::vector<uint32_t> worldRgba;  // RGBA8 copy uploaded to the GPU
    std::vector<double> viewDirX;
    std::vector<double> viewDirY;
    PixelImage wallTexture;
    PixelImage floorTexture;

    // ---- wall spatial grid (CSR layout) ----
    // Every point / ray-step / collision query touches only the 1-3 walls
    // in its own cell instead of scanning the whole list.
    int gridW = 1;
    int gridH = 1;
    std::vector<int> gridStart;  // gridW * gridH + 1 offsets into gridItems
    std::vector<int> gridItems;
    std::vector<int> wallX0, wallY0, wallX1, wallY1;

    // Door footprints refreshed whenever doors move, so raycasts (which run
    // on worker threads) read immutable data.
    struct DoorBox {
        IRect r;
        bool solid;
    };
    std::vector<DoorBox> doorBoxes;
};
