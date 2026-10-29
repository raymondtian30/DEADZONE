#pragma once

#include <cmath>

#include "core/Config.h"
#include "core/Random.h"

struct Player {
    double x = 0;
    double y = 0;
    double angle = 0;
    double pitch = 0;
    double speed = 230;
    double health = 100;
    bool crouched = false;
    double crouchAmount = 0;
    bool sprinting = false;
    double lean = 0;
    double noiseDb = 0;
    double noiseT = 0;
    int magSize = 30;
    int mag = 30;
    int reserve = 240;
    int weapon = 0;
    int secondaryMagSize = 12;
    int secondaryMag = 12;
    int secondaryReserve = 72;
    int fireMode = 0;
    int burstLeft = 0;
    int score = 0;
    bool reloading = false;
    double reloadT = 0;
};

struct Enemy {
    double x, y;
    double vx = 0, vy = 0;
    double health = 60;
    double maxHealth = 60;
    double speed;
    double radius = 18;
    double walk;
    double flash = 0;
    double shootCd;
    double muzzleT = 0;
    double raise = 0;
    int aiState = 3;
    double aiT;
    double wx, wy;
    double strafeDir;
    int variant;
    bool noticed = false;
    double lastSeenX, lastSeenY;
    bool dead = false;
    double deathT = 0;
    double ragdollVX = 0, ragdollVY = 0, ragdollAngle = 0;

    Enemy(double x_, double y_, Rng& random)
        : x(x_), y(y_), lastSeenX(x_), lastSeenY(y_) {
        speed = 85 + random.nextDouble() * 40 - 15;
        walk = random.nextDouble() * cfg::kPi * 2;
        variant = random.nextInt(3);
        shootCd = 1.0 + random.nextDouble() * 2.0;
        aiT = random.nextDouble() * 2.0;
        strafeDir = random.nextBoolean() ? 1 : -1;
        wx = x_;
        wy = y_;
    }
};

struct Bullet {
    double x, y, px, py;
    double angle;
    double verticalSpread = 0;
    double height01 = 0.52;
    double vVel = 0.0;
    double age = 0;
    double speed = cfg::PLAYER_BULLET_SPEED;
    double life = cfg::PLAYER_BULLET_LIFE;
    bool enemy = false;
    double damage = 25;

    // Player round.
    Bullet(double x_, double y_, double angle_)
        : x(x_), y(y_), px(x_), py(y_), angle(angle_) {}

    static Bullet enemyShot(double x, double y, double angle) {
        Bullet b(x, y, angle);
        b.enemy = true;
        b.speed = 950;
        b.life = 1.8;
        b.damage = 0;
        return b;
    }

    bool update(double dt) {
        age += dt;
        px = x;
        py = y;
        x += std::cos(angle) * speed * dt;
        y += std::sin(angle) * speed * dt;
        return age < life;
    }
};
