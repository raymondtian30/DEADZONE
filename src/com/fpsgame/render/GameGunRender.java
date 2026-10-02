package com.fpsgame.render;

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

public abstract class GameGunRender extends GameActorRender {

    // ============================================================
    // TRACERS / IMPACTS
    // ============================================================

    public void drawTracers(
            Graphics2D g
    ) {

        double[] distanceOut =
                new double[1];

        // Impacts at their true 3D height with a shockwave ring.
        for (Impact impact : impacts) {
            double impactDist = Math.hypot(impact.x - eyeX(),
                    impact.y - eyeY());
            int[] screen =
                    worldToScreen(
                            impact.x,
                            impact.y,
                            distanceOut
                    );

            if (screen == null ||
                occluded(
                        screen[0],
                        distanceOut[0]
                )) {
                continue;
            }

            int radius =
                    Math.max(
                            2,
                            (int)(
                                    16 -
                                    impact.age *
                                    90
                            )
                    );
            double sizeScale = Math.max(0.3,
                    Math.min(2.0, 500.0 / (impactDist + 200)));
            radius = Math.max(2, (int)(radius * sizeScale));

            int[] ip = projectHeight(Math.max(1.0, distanceOut[0]),
                    impact.height01);
            int centerY = ip[3] - (int)(impact.vSpread * 300);

            double f = 1.0 - impact.age / 0.25;
            f = Math.max(0, Math.min(1, f));
            int glowA = (int)(220 * f) + 35;

            g.setColor(
                    new Color(255, 170, 30, Math.min(255, glowA))
            );

            g.fillOval(
                    screen[0] - radius,
                    centerY - radius,
                    radius * 2,
                    radius * 2
            );

            g.setColor(
                    new Color(255, 240, 180, Math.min(255, glowA + 20))
            );

            g.fillOval(
                    screen[0] -
                    radius / 2,
                    centerY -
                    radius / 2,
                    radius,
                    radius
            );

            // Expanding shockwave ring.
            g.setColor(new Color(255, 220, 140, (int)(140 * f)));
            g.setStroke(new BasicStroke(2));
            int ring = radius + (int)((1 - f) * 26 * sizeScale);
            g.drawOval(screen[0] - ring, centerY - ring, ring * 2, ring * 2);
            g.setStroke(new BasicStroke(1));
        }

        // Tracers spawned at fire time carry real screen-space endpoints
        // (muzzle -> crosshair), so draw them directly with a fast fade.
        for (Tracer tracer : tracers) {
            if (tracer.hasScreen) {
                double f = 1.0 - tracer.age / Math.max(0.01, tracer.life);
                f = Math.max(0, Math.min(1, f));
                int alpha = (int)(230 * f);
                if (alpha <= 0) {
                    continue;
                }
                g.setStroke(
                        new BasicStroke(6, BasicStroke.CAP_ROUND,
                                BasicStroke.JOIN_ROUND)
                );
                g.setColor(new Color(255, 170, 30, alpha / 2));
                g.drawLine((int)tracer.s1x, (int)tracer.s1y,
                        (int)tracer.s2x, (int)tracer.s2y);
                g.setStroke(
                        new BasicStroke(2, BasicStroke.CAP_ROUND,
                                BasicStroke.JOIN_ROUND)
                );
                g.setColor(new Color(255, 240, 180, alpha));
                g.drawLine((int)tracer.s1x, (int)tracer.s1y,
                        (int)tracer.s2x, (int)tracer.s2y);
                g.setStroke(new BasicStroke(1));
                continue;
            }
            int[] s1 =
                    worldToScreen(
                            tracer.x1,
                            tracer.y1,
                            distanceOut
                    );

            int[] s2 =
                    worldToScreen(
                            tracer.x2,
                            tracer.y2,
                            distanceOut
                    );

            if (s1 == null || s2 == null) {
                continue;
            }

            int centerY = (int)cameraHorizon();

            g.setStroke(
                    new BasicStroke(5)
            );

            g.setColor(
                    TRACER_GLOW
            );

            g.drawLine(
                    s1[0],
                    centerY,
                    s2[0],
                    centerY
            );

            g.setStroke(
                    new BasicStroke(2)
            );

            g.setColor(
                    TRACER_CORE
            );

            g.drawLine(
                    s1[0],
                    centerY,
                    s2[0],
                    centerY
            );

            g.setStroke(
                    new BasicStroke(1)
            );
        }

        // Actual enemy projectiles: bright cores with a short glowing trail.
        for (Bullet bullet : enemyBullets) {
            int[] head = worldToScreen(bullet.x, bullet.y, distanceOut);
            int[] tail = worldToScreen(bullet.px, bullet.py, distanceOut);

            if (head == null || tail == null
                    || occluded(head[0], distanceOut[0])) {
                continue;
            }

            int cy = (int)cameraHorizon();
            g.setStroke(new BasicStroke(5, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
            g.setColor(new Color(255, 70, 35, 150));
            g.drawLine(tail[0], cy, head[0], cy);
            g.setStroke(new BasicStroke(2, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
            g.setColor(Color.WHITE);
            g.drawLine(tail[0], cy, head[0], cy);
            g.fillOval(head[0] - 4, cy - 4, 8, 8);
            g.setStroke(new BasicStroke(1));
        }

        // Player rounds in flight are NOT drawn: the screen-space tracer
        // spawned at fire time is the ONE bullet trail. (The old
        // world-projected dots drew a second parallel trail for every shot.)
        // Hit logic in updateBullets() still uses `bullets`, only the
        // extra visual pass was removed.
    }
    // ============================================================
    // PLAYER GUN
    // ============================================================

    public void drawGun(
            Graphics2D g
    ) {

        if (player.weapon == 1) {
            drawSecondaryGun(g);
            return;
        }

        // Forward-facing viewmodel: centered low, straight bore line.
        // Rigid CSGO-style rifle: stock/receiver/barrel all level.
        double swayAmp = (1 - ads01 * 0.85);
        double gunSwayX = (bobX + swayX) * swayAmp;
        double gunSwayY = (bobY + swayY) * swayAmp;

        double kick =
                recoil * 1.4;

        double reload = reloadDip();

        double dip = reload * 120 + player.crouchAmount * 35;

        // Low-right; ADS eases toward screen center.
        double cxBase = WIDTH - 185 + gunSwayX;
        double cyBase = HEIGHT - 35 + gunSwayY + kick + dip;
        if (ads01 > 0) {
            cxBase += (WIDTH / 2.0 - cxBase) * ads01 * 0.55;
            cyBase += (HEIGHT / 2.0 + 60 - cyBase) * ads01 * 0.55;
        }
        int bx = (int) cxBase;

        int by = (int) cyBase;

        AffineTransform old =
                g.getTransform();

        double reloadTurn =
                reload * Math.sin(player.reloadT * 10) * 2.0;

        // CSGO aim: gun stays rigid/level; only the whole body slides so
        // the bore line tracks the crosshair height. Reload adds a small
        // dip/turn, recoil adds a tiny pitch — never a sideways bend.
        double tipShift = 0;
        double recoilPitch = -recoil * 0.4;
        g.rotate(
                Math.toRadians(reloadTurn + recoilPitch),
                bx,
                by
        );
        int slide = (int)(slideKick * 8);

        // ---- CSGO side profile: one straight horizontal gun ----
        // Bore line is level; everything is drawn relative to it.
        int boreY = by - 120 + slide / 2;

        // Grip angled down-back + trigger, all below the bore line.
        g.setColor(new Color(25, 26, 30));
        g.fillPolygon(
                new int[]{bx - 52, bx - 22, bx - 34, bx - 64},
                new int[]{boreY + 22, boreY + 22, boreY + 92, boreY + 92},
                4
        );
        // Trigger blade + rear hand on grip.
        g.setColor(new Color(10, 11, 13));
        g.fillRect(bx - 6 + (int)(triggerPull * 4), boreY + 26, 6, 18);
        g.setColor(new Color(205, 165, 125));
        g.fillOval(bx - 66, boreY + 34, 52, 40);

        // Stock: straight rear extension, level with bore.
        g.setColor(new Color(20, 23, 26));
        g.fillRect(bx - 130, boreY - 14, 72, 48);
        g.setColor(new Color(51, 56, 61));
        g.fillRect(bx - 122, boreY - 8, 60, 36);
        g.setColor(new Color(12, 13, 15));
        g.fillRect(bx - 140, boreY - 16, 12, 54);

        // RECEIVER: straight horizontal box on the bore line.
        int recvBackX = bx - 60;
        int recvFrontX = bx + 40;
        int recvTop = boreY - 22;
        int recvBot = boreY + 22;
        g.setColor(new Color(32, 33, 38));
        g.fillRect(recvBackX, recvTop, recvFrontX - recvBackX, 44);
        g.setColor(new Color(72, 73, 82));
        g.fillRect(recvBackX, recvTop, recvFrontX - recvBackX, 5);

        // Rail + rear sight + red-dot, all level on top.
        g.setColor(new Color(90, 93, 96));
        for (int rx = recvBackX + 10; rx < recvBackX + 90; rx += 8) {
            g.fillRect(rx, recvTop - 8, 4, 8);
        }
        g.setColor(new Color(18, 19, 22));
        g.fillRect(bx - 40, recvTop - 26, 6, 18);
        g.fillRect(bx - 16, recvTop - 26, 6, 18);
        g.setColor(new Color(160, 255, 160));
        g.fillOval(bx - 28, recvTop - 22, 5, 5);
        g.setColor(new Color(12, 14, 16));
        g.fillRoundRect(bx - 30, recvTop - 48, 44, 24, 6, 6);
        g.setColor(new Color(8, 10, 12));
        g.fillRoundRect(bx + 9, recvTop + 25, 8, 26, 3, 3);
        g.setColor(new Color(150, 154, 155));
        g.fillOval(bx - 19, recvTop + 32, 7, 7);

        // MAG: straight box under receiver, fill shows rounds left.
        int magY = recvBot + 4;
        g.setColor(new Color(20, 21, 24));
        g.fillPolygon(
                new int[]{bx - 16, bx + 16, bx + 12, bx - 12},
                new int[]{magY, magY, magY + 70, magY + 70},
                4
        );

        int magFill =
                (int)(
                        62 *
                        player.mag /
                        (double)Math.max(
                                1,
                                player.magSize
                        )
                );

        g.setColor(new Color(48, 52, 57));
        g.fillRect(bx - 29, magY + 66 - magFill, 28, magFill);
        g.setColor(new Color(15, 17, 19));
        for (int slot = 0; slot < 5; slot++) {
            int sy = magY + 12 + slot * 10;
            g.fillRect(bx - 26, sy, 22, 3);
        }

        // Handguard: level box, same height as receiver.
        int guardFrontX = bx + 130;
        g.setColor(new Color(25, 26, 30));
        g.fillRect(recvFrontX, recvTop + 2, guardFrontX - recvFrontX, 40);
        g.setColor(new Color(70, 71, 78));
        g.fillRect(recvFrontX, recvTop + 2, guardFrontX - recvFrontX, 4);
        g.setColor(new Color(10, 11, 13));
        for (int vx = recvFrontX + 10; vx < guardFrontX - 8; vx += 14) {
            g.fillRoundRect(vx, recvTop + 14, 8, 16, 3, 3);
        }

        // Front hand under handguard + barrel on the bore axis.
        g.setColor(new Color(205, 165, 125));
        g.fillOval(bx + 52, recvBot - 6, 54, 36);
        int barrelTop = boreY - 7;
        g.setColor(new Color(25, 26, 30));
        g.fillRect(guardFrontX, barrelTop, 12, 14);
        g.setColor(new Color(70, 71, 78));
        g.fillRect(guardFrontX, barrelTop, 12, 3);
        if (muzzle > 0.02) {
            g.setColor(new Color(255, 120, 30, (int)(45 * muzzle / 0.045)));
            g.fillRect(guardFrontX - 4, barrelTop - 26, 12, 26);
        }

        // Front sight + muzzle on the bore axis (no skew).
        g.setColor(new Color(12, 13, 16));
        g.fillRect(guardFrontX - 6, barrelTop - 26, 12, 22);
        g.setColor(new Color(190, 255, 190));
        g.fillRect(guardFrontX - 2, barrelTop - 26, 4, 12);
        int muzzleBackX = bx + 130;
        int muzzleFrontX = bx + 165;
        int muzzleTop = boreY - 11;
        g.setColor(new Color(12, 13, 16));
        g.fillRect(muzzleBackX, muzzleTop, muzzleFrontX - muzzleBackX, 22);
        g.setColor(new Color(70, 71, 78));
        g.fillRect(muzzleBackX, muzzleTop, muzzleFrontX - muzzleBackX, 4);
        g.setColor(Color.BLACK);
        g.fillRect(muzzleBackX + 6, muzzleTop + 6, 8, 10);
        g.fillRect(muzzleBackX + 18, muzzleTop + 6, 8, 10);
        int muzzleX = muzzleFrontX - 4;
        int muzzleY2 = boreY - 5;
        g.fillOval(muzzleX, muzzleY2, 10, 10);

        // MUZZLE FLASH: starburst on the bore axis.
        if (muzzle > 0) {
            int mx = muzzleFrontX + 4 + (int)(muzzleY * 8);
            int my = boreY;
            int r = 26;
            g.setColor(new Color(255, 170, 40, 150));
            g.fillOval(mx - r / 2, my - r / 2, r, r);
            g.setColor(new Color(255, 240, 190));
            g.fillOval(mx - 5, my - 5, 10, 10);
        }

        drawShell(g);
        drawGunVignette(g);

        g.setTransform(old);
    }
    public void drawShell(Graphics2D g) {
        if (shellT > 0.8) {
            return;
        }
        double f = 1.0 - shellT / 0.8;
        int a = (int)(255 * f);
        g.setColor(new Color(220, 170, 60, Math.min(255, a)));
        int sz = 8;
        g.fillOval((int)shellX - sz / 2, (int)shellY - sz / 2, sz, sz);
        g.setColor(new Color(255, 230, 150, Math.min(255, a)));
        g.fillOval((int)shellX - sz / 4, (int)shellY - sz / 4, sz / 2, sz / 2);
    }
    public void drawGunVignette(Graphics2D g) {
        // Soft shadow under the gun grounds it on screen.
        g.setColor(new Color(0, 0, 0, 50));
        g.fillOval(WIDTH - 560, HEIGHT - 60, 420, 40);
    }
    public void drawSecondaryGun(Graphics2D g) {
        double swayAmp = (1 - ads01 * 0.85);
        double swayX = (bobX * 0.7 + this.swayX) * swayAmp;
        double swayY = (bobY * 0.7 + this.swayY) * swayAmp;
        double kick = recoil * 1.2;
        double dip = reloadDip() * 90 + player.crouchAmount * 25;

        // Low-right forward pistol; ADS eases toward screen center.
        double cxBase = WIDTH - 185 + swayX;
        double cyBase = HEIGHT - 150 + swayY + kick + dip;
        if (ads01 > 0) {
            cxBase += (WIDTH / 2.0 - cxBase) * ads01 * 0.55;
            cyBase += (HEIGHT / 2.0 + 60 - cyBase) * ads01 * 0.55;
        }
        int gripX = (int) cxBase;
        int topY = (int) cyBase - 45;

        AffineTransform old = g.getTransform();
        // CSGO pistol: rigid, level slide. No roll, no tip skew.
        g.rotate(0, gripX, topY + 45);
        int slideBack = (int) (slideKick * 8);
        int trigPull = (int) (triggerPull * 4);

        // Grip + hand centered.
        g.setColor(new Color(35, 36, 42));
        g.fillPolygon(
                new int[]{gripX - 18, gripX + 18, gripX + 12, gripX - 24},
                new int[]{topY + 30, topY + 30, topY + 120, topY + 110},
                4
        );
        g.setColor(new Color(205, 165, 125));
        g.fillOval(gripX - 24, topY + 12, 50, 34);

        // Straight level slide (no skew): rear wide, front same height.
        g.setColor(new Color(30, 31, 36));
        g.fillRect(gripX - 26, topY + 30 + slideBack, 52, 110);
        g.setColor(new Color(82, 84, 92));
        g.fillRect(gripX - 26, topY + 30 + slideBack, 52, 5);
        g.setColor(new Color(180, 255, 170));
        g.fillRect(gripX - 3, topY - 86, 6, 6);

        g.setColor(Color.BLACK);
        g.fillOval(gripX - 5, topY - 84, 10, 8);
        if (muzzle > 0) {
            double flick = 0.85 + (gripX % 7) * 0.02;
            int fx = gripX - 4 + slideBack / 2;
            g.setColor(new Color(255, 190, 80, 140));
            g.fillOval(fx, topY - 92, (int) (8 * flick), (int) (8 * flick));
            g.setColor(TRACER_CORE);
            g.fillOval(fx + 2, topY - 90, 4, 4);
        }

        if (shellT < 0.8) {
            double f = 1.0 - shellT / 0.8;
            g.setColor(new Color(220, 170, 60, (int)(255 * f)));
            g.fillOval((int)shellX, (int)shellY, 7, 7);
        }

        g.setTransform(old);
    }
    public GameGunRender() {
    }
}