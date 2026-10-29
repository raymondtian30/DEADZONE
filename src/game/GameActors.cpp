#include <cmath>
#include <limits>

#include "game/Game.h"

using namespace cfg;

void Game::emitNoise(double decibels, double duration) {
    if (decibels >= player.noiseDb || player.noiseT <= 0) {
        player.noiseDb = decibels;
    }
    player.noiseT = std::max(player.noiseT, duration);
}

// Every 20 dB is roughly ten times the audible distance here.
double Game::noiseRadius(double decibels) const {
    return std::min(1800.0, 140 * std::pow(10, (decibels - 55) / 20.0));
}

// ============================================================
// AI
// ============================================================

Vec2 Game::chooseReachableWaypoint(const Enemy& enemy, double tx, double ty) const {
    if (isFree(tx, ty, enemy.radius + 2)) {
        return {tx, ty};
    }
    Vec2 best{enemy.x, enemy.y};
    double bestDist = std::numeric_limits<double>::max();
    for (int i = 0; i < 16; i++) {
        double angle = i * kPi * 2 / 16.0;
        for (int r = 60; r <= 300; r += 60) {
            double px = tx + std::cos(angle) * r;
            double py = ty + std::sin(angle) * r;
            if (!isFree(px, py, enemy.radius + 2)) {
                continue;
            }
            double d = std::hypot(px - tx, py - ty);
            if (d < bestDist) {
                bestDist = d;
                best = {px, py};
            }
        }
    }
    return best;
}

void Game::updateEnemies(double dt) {
    for (Enemy& enemy : enemies) {
        if (enemy.dead) {
            continue;
        }

        enemy.flash = std::max(0.0, enemy.flash - dt);
        enemy.muzzleT = std::max(0.0, enemy.muzzleT - dt);
        enemy.shootCd -= dt;
        enemy.aiT -= dt;

        double dx = player.x - enemy.x;
        double dy = player.y - enemy.y;
        double distance = std::hypot(dx, dy);
        bool canSee = los(enemy.x, enemy.y, player.x, player.y);
        bool heard = player.noiseT > 0 && distance <= noiseRadius(player.noiseDb);

        // Enemies do not track or pursue the player until they have
        // actually seen them at close range (or heard them).
        if (!enemy.noticed && ((canSee && distance < 650) || heard)) {
            enemy.noticed = true;
            enemy.aiT = 0;
        }

        if (canSee || heard) {
            enemy.lastSeenX = player.x;
            enemy.lastSeenY = player.y;
        }

        if (enemy.aiT <= 0) {
            enemy.aiT = 0.8 + rand.nextDouble() * 1.5;
            if (!enemy.noticed) {
                enemy.aiState = 3;
            } else if (canSee && distance < 800) {
                enemy.aiState = 1;
            } else if (distance > 900) {
                enemy.aiState = 0;
            } else {
                enemy.aiState = 2;
            }
            if (rand.nextDouble() < 0.2) {
                enemy.strafeDir *= -1;
            }
        }

        double tx = enemy.x;
        double ty = enemy.y;

        if (enemy.aiState == 0) {
            // Chase.
            tx = canSee ? player.x : enemy.lastSeenX;
            ty = canSee ? player.y : enemy.lastSeenY;
        } else if (enemy.aiState == 1) {
            // Hold a fighting distance and strafe.
            double targetX = canSee ? player.x : enemy.lastSeenX;
            double targetY = canSee ? player.y : enemy.lastSeenY;
            double targetDX = targetX - enemy.x;
            double targetDY = targetY - enemy.y;
            double targetDistance = std::hypot(targetDX, targetDY);
            double angle = std::atan2(targetDY, targetDX);
            double side = angle + kPi / 2 * enemy.strafeDir;
            double desired = std::max(260.0, std::min(500.0, targetDistance));
            tx = targetX - std::cos(angle) * desired + std::cos(side) * 170;
            ty = targetY - std::sin(angle) * desired + std::sin(side) * 170;
        } else if (enemy.aiState == 2) {
            // Back off.
            double angle = std::atan2(dy, dx);
            tx = enemy.x - std::cos(angle) * 120;
            ty = enemy.y - std::sin(angle) * 120;
        }

        Vec2 waypoint = chooseReachableWaypoint(enemy, tx, ty);
        enemy.wx = waypoint.x;
        enemy.wy = waypoint.y;

        double wx = enemy.wx - enemy.x;
        double wy = enemy.wy - enemy.y;
        double wl = std::hypot(wx, wy);
        bool moved = false;

        if (wl > 10) {
            wx /= wl;
            wy /= wl;
            double step = enemy.speed * dt;
            double ex = enemy.x + wx * step;
            double ey = enemy.y + wy * step;
            if (isFree(ex, ey, enemy.radius + 2)) {
                enemy.x = ex;
                enemy.y = ey;
                moved = true;
            } else if (isFree(ex, enemy.y, enemy.radius + 2)) {
                enemy.x = ex;
                moved = true;
            } else if (isFree(enemy.x, ey, enemy.radius + 2)) {
                enemy.y = ey;
                moved = true;
            }
        }

        if (!moved) {
            enemy.aiT = 0;
            enemy.wx = enemy.x;
            enemy.wy = enemy.y;
        }

        // Smooth velocity tracking: walk phase advances by real speed so leg
        // swings match movement instead of ticking constantly.
        double vx = moved ? wx * enemy.speed : 0;
        double vy = moved ? wy * enemy.speed : 0;
        enemy.vx += (vx - enemy.vx) * std::min(1.0, dt * 8);
        enemy.vy += (vy - enemy.vy) * std::min(1.0, dt * 8);
        double spd = std::hypot(enemy.vx, enemy.vy);
        enemy.walk += dt * (2 + spd * 0.09);

        enemy.raise = enemy.noticed && canSee && distance < 750 ? 1 : 0;

        if (enemy.noticed && canSee && distance < 1000 && enemy.shootCd <= 0) {
            double enemyAngle = std::atan2(dy, dx);
            double spread = (rand.nextDouble() - 0.5) * 0.08;
            double angle = enemyAngle + spread;
            double sx = enemy.x + std::cos(angle) * 25;
            double sy = enemy.y + std::sin(angle) * 25;
            enemyBullets.push_back(Bullet::enemyShot(sx, sy, angle));
            enemyShotSound();
            // Brief gunfire ping so the minimap is a hint, not a wallhack.
            pings.emplace_back(enemy.x, enemy.y);
            enemy.muzzleT = 0.08;
            enemy.shootCd = 0.75 + rand.nextDouble() * 1.5;
        }
    }
}

void Game::killEnemy(Enemy& enemy) {
    if (enemy.dead) {
        return;
    }
    enemy.dead = true;
    enemy.health = 0;
    enemy.deathT = 0;
    enemy.aiState = 2;
    enemy.ragdollVX = (rand.nextDouble() - 0.5) * 150;
    enemy.ragdollVY = (rand.nextDouble() - 0.5) * 150;
    enemy.ragdollAngle = (rand.nextBoolean() ? 1 : -1) * (0.15 + rand.nextDouble() * 0.25);
}
