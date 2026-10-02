package com.fpsgame.systems;

import com.fpsgame.core.GameWorld;
import com.fpsgame.effects.AudioManager;
import com.fpsgame.effects.Impact;
import com.fpsgame.effects.Particle;
import com.fpsgame.effects.Ping;
import com.fpsgame.effects.Tracer;
import com.fpsgame.entities.Bullet;
import com.fpsgame.entities.Enemy;
import com.fpsgame.entities.Player;
import com.fpsgame.world.Door;
import com.fpsgame.world.MapGenerator;
import com.fpsgame.world.RayHit;
import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Dimension;
import java.awt.Font;
import java.awt.GradientPaint;
import java.awt.Graphics;
import java.awt.Graphics2D;
import java.awt.MouseInfo;
import java.awt.Point;
import java.awt.Rectangle;
import java.awt.RenderingHints;
import java.awt.Robot;
import java.awt.Toolkit;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.awt.event.KeyEvent;
import java.awt.event.KeyListener;
import java.awt.event.MouseEvent;
import java.awt.event.MouseListener;
import java.awt.event.MouseMotionListener;
import java.awt.geom.AffineTransform;
import java.awt.image.BufferedImage;
import java.io.File;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.Random;
import javax.imageio.ImageIO;
import javax.sound.sampled.AudioFormat;
import javax.sound.sampled.AudioSystem;
import javax.sound.sampled.Clip;
import javax.sound.sampled.DataLine;
import javax.sound.sampled.SourceDataLine;
import javax.swing.JFrame;
import javax.swing.JPanel;
import javax.swing.SwingUtilities;
import javax.swing.Timer;

public abstract class GameActors extends GameWorld {

    public void emitNoise(double decibels, double duration) {
        if (decibels >= player.noiseDb || player.noiseT <= 0) {
            player.noiseDb = decibels;
        }
        player.noiseT = Math.max(player.noiseT, duration);
    }
    public double noiseRadius(double decibels) {
        // Every 20 dB is roughly ten times the audible distance here.
        return Math.min(1800, 140 * Math.pow(10, (decibels - 55) / 20.0));
    }
    // ============================================================
    // AI
    // ============================================================

    public double[] chooseReachableWaypoint(
            Enemy enemy,
            double tx,
            double ty
    ) {

        if (free(
                tx,
                ty,
                enemy.radius + 2
        )) {

            return new double[]{
                    tx,
                    ty
            };
        }

        double[] best = {
                enemy.x,
                enemy.y
        };

        double bestDist =
                Double.MAX_VALUE;

        for (int i = 0; i < 16; i++) {

            double angle =
                    i *
                    Math.PI *
                    2 /
                    16.0;

            for (int r = 60;
                 r <= 300;
                 r += 60) {

                double px =
                        tx +
                        Math.cos(angle) *
                        r;

                double py =
                        ty +
                        Math.sin(angle) *
                        r;

                if (!free(
                        px,
                        py,
                        enemy.radius + 2
                )) {
                    continue;
                }

                double d =
                        Math.hypot(
                                px - tx,
                                py - ty
                        );

                if (d < bestDist) {

                    bestDist = d;

                    best[0] = px;
                    best[1] = py;
                }
            }
        }

        return best;
    }
    public void updateEnemies(
            double dt
    ) {

        for (Enemy enemy : enemies) {

            if (enemy.dead) {
                continue;
            }

            enemy.flash =
                    Math.max(
                            0,
                            enemy.flash - dt
                    );

            enemy.muzzleT =
                    Math.max(
                            0,
                            enemy.muzzleT - dt
                    );

            enemy.shootCd -= dt;
            enemy.aiT -= dt;

            double dx =
                    player.x - enemy.x;

            double dy =
                    player.y - enemy.y;

            double distance =
                    Math.hypot(dx, dy);

            boolean canSee =
                    los(
                            enemy.x,
                            enemy.y,
                            player.x,
                            player.y
                    );

            boolean heard = player.noiseT > 0
                    && distance <= noiseRadius(player.noiseDb);

            // Enemies do not track or pursue the player until they have
            // actually seen them at close range.
            if (!enemy.noticed
                    && ((canSee && distance < 650) || heard)) {
                enemy.noticed = true;
                enemy.aiT = 0;
            }

            if (canSee || heard) {
                enemy.lastSeenX = player.x;
                enemy.lastSeenY = player.y;
            }

            if (enemy.aiT <= 0) {

                enemy.aiT =
                        0.8 +
                        rand.nextDouble() *
                        1.5;

                if (!enemy.noticed) {
                    enemy.aiState = 3;

                } else if (canSee &&
                           distance < 800) {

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

                tx = canSee ? player.x : enemy.lastSeenX;
                ty = canSee ? player.y : enemy.lastSeenY;

            } else if (enemy.aiState == 1) {

                double targetX = canSee ? player.x : enemy.lastSeenX;
                double targetY = canSee ? player.y : enemy.lastSeenY;
                double targetDX = targetX - enemy.x;
                double targetDY = targetY - enemy.y;
                double targetDistance = Math.hypot(targetDX, targetDY);

                double angle =
                        Math.atan2(
                                targetDY,
                                targetDX
                        );

                double side =
                        angle +
                        Math.PI / 2 *
                        enemy.strafeDir;

                double desired =
                        Math.max(
                                        260,
                                        Math.min(
                                                500,
                                                targetDistance
                                )
                        );

                tx =
                        targetX -
                        Math.cos(angle) *
                        desired +
                        Math.cos(side) *
                        170;

                ty =
                        targetY -
                        Math.sin(angle) *
                        desired +
                        Math.sin(side) *
                        170;

            } else if (enemy.aiState == 2) {

                double angle =
                        Math.atan2(
                                dy,
                                dx
                        );

                tx =
                        enemy.x -
                        Math.cos(angle) *
                        120;

                ty =
                        enemy.y -
                        Math.sin(angle) *
                        120;
            }

            double[] waypoint =
                    chooseReachableWaypoint(
                            enemy,
                            tx,
                            ty
                    );

            enemy.wx = waypoint[0];
            enemy.wy = waypoint[1];

            double wx =
                    enemy.wx - enemy.x;

            double wy =
                    enemy.wy - enemy.y;

            double wl =
                    Math.hypot(wx, wy);

            boolean moved = false;

            if (wl > 10) {

                wx /= wl;
                wy /= wl;

                double step =
                        enemy.speed * dt;

                double ex =
                        enemy.x +
                        wx * step;

                double ey =
                        enemy.y +
                        wy * step;

                if (free(
                        ex,
                        ey,
                        enemy.radius + 2
                )) {

                    enemy.x = ex;
                    enemy.y = ey;

                    moved = true;

                } else if (free(
                        ex,
                        enemy.y,
                        enemy.radius + 2
                )) {

                    enemy.x = ex;

                    moved = true;

                } else if (free(
                        enemy.x,
                        ey,
                        enemy.radius + 2
                )) {

                    enemy.y = ey;

                    moved = true;
                }
            }

            if (!moved) {

                enemy.aiT = 0;

                enemy.wx = enemy.x;
                enemy.wy = enemy.y;
            }

            // Smooth velocity tracking: walk phase advances by real speed
            // so leg swings match movement instead of ticking constantly.
            enemy.prevX = enemy.x - wx * (moved ? enemy.speed * dt : 0);
            enemy.prevY = enemy.y - wy * (moved ? enemy.speed * dt : 0);
            double vx = moved ? wx * enemy.speed : 0;
            double vy = moved ? wy * enemy.speed : 0;
            enemy.vx += (vx - enemy.vx) * Math.min(1, dt * 8);
            enemy.vy += (vy - enemy.vy) * Math.min(1, dt * 8);
            double spd = Math.hypot(enemy.vx, enemy.vy);
            enemy.walk += dt * (2 + spd * 0.09);

            enemy.raise =
                    Math.max(
                            0,
                            Math.min(
                                    1,
                    enemy.noticed &&
                    canSee &&
                                    distance < 750
                                            ? 1
                                            : 0
                            )
                    );

            if (enemy.noticed &&
                canSee &&
                distance < 1000 &&
                enemy.shootCd <= 0) {

                double enemyAngle =
                        Math.atan2(
                                dy,
                                dx
                        );

                double spread =
                        (rand.nextDouble() - 0.5) * 0.08;

                double angle =
                        enemyAngle +
                        spread;

                double sx =
                        enemy.x +
                        Math.cos(angle) *
                        25;

                double sy =
                        enemy.y +
                        Math.sin(angle) *
                        25;

                enemyBullets.add(
                        new Bullet(sx, sy, angle, true)
                );

                enemyShotSound();

                // Brief gunfire ping so the minimap is a hint, not a
                // wallhack. No constant enemy dots anymore.
                pings.add(new Ping(enemy.x, enemy.y));

                enemy.muzzleT = 0.08;

                enemy.shootCd =
                        0.75 +
                        rand.nextDouble() *
                        1.5;
            }
        }
    }
    public void killEnemy(Enemy enemy) {
        if (enemy.dead) {
            return;
        }

        enemy.dead = true;
        enemy.health = 0;
        enemy.deathT = 0;
        enemy.aiState = 2;
        enemy.ragdollVX = (rand.nextDouble() - 0.5) * 150;
        enemy.ragdollVY = (rand.nextDouble() - 0.5) * 150;
        enemy.ragdollAngle = (rand.nextBoolean() ? 1 : -1)
                * (0.15 + rand.nextDouble() * 0.25);
    }
    public GameActors() {
    }
}