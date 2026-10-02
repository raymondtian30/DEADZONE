package com.fpsgame;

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

        // Forward-facing viewmodel: centered low, foreshortened toward
        // the crosshair (wide at stock, narrow at muzzle). The whole gun
        // rolls inward + the barrel tip shifts toward screen center so the
        // barrel visibly points at the crosshair; ADS centers the gun and
        // straightens it.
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
                reload * Math.sin(player.reloadT * 10) * 8;

        // Aim the whole viewmodel at the crosshair: rotate the stock around
        // the grip so the barrel swings inward toward the screen center.
        // Hip fire shows a visible inward lean; ADS auto-straightens as the
        // gun body slides under the crosshair (aimDX -> 0).
        // Note: GameHud pre-translates the gun by leanShiftX()*0.35, so the
        // global grip is bx+shift while the crosshair stays at WIDTH/2.
        double gunShift = leanShiftX() * 0.35;
        double aimDX = (WIDTH / 2.0) - (bx + gunShift);
        double tiltAng = Math.max(-0.30, Math.min(0.30, aimDX * 0.0009));
        // Extra perspective shift of the muzzle tip toward the crosshair so
        // the barrel quad itself converges (not just the whole-gun roll).
        double tipShift = Math.max(-70, Math.min(70, aimDX * 0.22))
                * (1 - ads01 * 0.6);
        g.rotate(
                tiltAng + Math.toRadians(reloadTurn),
                bx,
                by
        );

        // Stock + grip at bottom center.
        g.setColor(new Color(25, 26, 30));
        g.fillRoundRect(bx - 26, by - 30, 52, 70, 10, 10);
        g.setColor(new Color(82, 48, 25));
        g.fillRoundRect(bx - 30, by + 30, 60, 44, 8, 8);

        // Hands.
        g.setColor(
                new Color(
                        205,
                        165,
                        125
                )
        );
        g.fillOval(bx - 30, by - 52, 60, 40);
        g.fillOval(bx - 26, by - 130, 52, 34);

        g.setColor(
                new Color(
                        170,
                        130,
                        95
                )
        );
        g.fillRoundRect(bx - 14, by - 46 + (int) (triggerPull * 4), 10, 22, 5, 5);

        // ========================================================
        // STOCK
        // ========================================================

        g.setColor(new Color(20, 23, 26));

        g.fillPolygon(
                new int[]{
                        bx - 25,
                        bx + 92,
                        bx + 112,
                        bx + 35,
                        bx - 25
                },
                new int[]{
                        by - 25,
                        by - 45,
                        by + 10,
                        by + 35,
                        by + 28
                },
                5
        );

        g.setColor(new Color(51, 56, 61));

        g.fillPolygon(
                new int[]{
                        bx - 10,
                        bx + 85,
                        bx + 96,
                        bx + 20,
                        bx - 10
                },
                new int[]{
                        by - 18,
                        by - 33,
                        by + 1,
                        by + 25,
                        by + 22
                },
                5
        );

        // RECEIVER: foreshortened quad (wide at stock, narrow forward).
        int receiverY = by - 190 + (int) (slideKick * 8);
        int receiverB = by - 40;
        g.setColor(
                new Color(
                        32,
                        33,
                        38
                )
        );
        g.fillPolygon(
                new int[]{bx - 34, bx + 34, bx + 20, bx - 20},
                new int[]{receiverB, receiverB, receiverY, receiverY},
                4
        );

        // Top detail + center sight (forward).
        g.setColor(
                new Color(
                        72,
                        73,
                        82
                )
        );
        g.fillRect(bx - 14, receiverY + 6, 28, 8);
        g.setColor(new Color(18, 19, 22));
        g.fillRect(bx - 8, receiverY - 14, 16, 20);
        g.setColor(new Color(160, 255, 160));
        g.fillOval(bx - 2, receiverY - 12, 5, 5);

        // Raised optic body, Picatinny rail teeth, ejection port and selector:
        // small details make the receiver read as a manufactured firearm.
        g.setColor(new Color(12, 14, 16));
        g.fillRoundRect(bx - 19, receiverY - 42, 38, 27, 5, 5);
        g.setColor(new Color(72, 88, 92));
        g.fillRoundRect(bx - 13, receiverY - 36, 26, 13, 4, 4);
        g.setColor(new Color(16, 17, 19));
        g.fillOval(bx - 8, receiverY - 34, 16, 10);
        g.setColor(new Color(90, 93, 96));
        for (int rail = -16; rail <= 16; rail += 6) {
            g.fillRect(bx + rail, receiverY - 5, 3, 8);
        }
        g.setColor(new Color(8, 10, 12));
        g.fillRoundRect(bx + 9, receiverY + 25, 8, 26, 3, 3);
        g.setColor(new Color(150, 154, 155));
        g.fillOval(bx - 19, receiverY + 32, 7, 7);

        // MAG: centered under receiver, fill shows rounds left.
        int magY = receiverB + 8;
        g.setColor(new Color(20, 21, 24));
        g.fillPolygon(
                new int[]{bx - 16, bx + 16, bx + 12, bx - 12},
                new int[]{magY, magY, magY + 70, magY + 70},
                4
        );

        int magFill =
                (int)(
                        70 *
                        player.mag /
                        (double)Math.max(
                                1,
                                player.magSize
                        )
                );

        g.setColor(new Color(48, 52, 57));
        g.fillRect(bx - 10, magY + 5, 20, 60);
        g.setColor(new Color(15, 17, 19));
        for (int slot = 0; slot < 5; slot++) {
            int sy = magY + 13 + slot * 10;
            g.fillRoundRect(bx - 7, sy, 5, 5, 2, 2);
            g.fillRoundRect(bx + 2, sy, 5, 5, 2, 2);
        }

        // BARREL: narrow forward quad from receiver to a muzzle tip that
        // converges toward the crosshair (perspective aim, not straight up).
        int barrelY = receiverY - 110;
        int tipLX = (int)(bx - 20 + tipShift);
        int tipRX = (int)(bx + 20 + tipShift);
        g.setColor(
                new Color(
                        25,
                        26,
                        30
                )
        );
        g.fillPolygon(
                new int[]{bx - 20, bx + 20, tipRX, tipLX},
                new int[]{receiverY, receiverY, barrelY, barrelY},
                4
        );
        g.setColor(new Color(70, 71, 78));
        g.fillPolygon(
                new int[]{tipLX, tipRX, tipRX, tipLX},
                new int[]{barrelY, barrelY, barrelY + 4, barrelY + 4},
                4
        );
        if (muzzle > 0.02) {
            g.setColor(new Color(255, 120, 30, (int) (45 * muzzle / 0.045)));
            g.fillPolygon(
                    new int[]{tipLX + 4, tipRX - 4, bx + 8, bx - 8},
                    new int[]{barrelY + 30, barrelY + 30, barrelY + 90, barrelY + 90},
                    4
            );
        }

        // MUZZLE tip centered on the converging barrel end.
        int muzzleX = (int)(bx - 11 + tipShift);
        int muzzleY2 = barrelY - 16;
        g.setColor(
                new Color(
                        12,
                        13,
                        16
                )
        );
        g.fillRect(muzzleX, muzzleY2, 22, 18);
        g.setColor(Color.BLACK);
        g.fillOval(muzzleX + 5, muzzleY2 + 3, 12, 10);

        // Front hand on the forward grip.
        g.setColor(
                new Color(
                        205,
                        165,
                        125
                )
        );
        g.fillOval(bx - 26, receiverY + 46, 52, 34);

        // MUZZLE FLASH: tiny pop at the forward tip.
        if (muzzle > 0) {
            double flick = 0.85 + muzzleX * 0.008;
            int mx = muzzleX + 11 + (int) (muzzleY * 8);
            int my = muzzleY2 + 8;
            g.setColor(new Color(255, 190, 80, 140));
            int r = (int) (9 * flick);
            g.fillOval(mx - r / 2, my - r - 4, r, r);
            g.setColor(new Color(255, 245, 200));
            g.fillOval(mx - 2, my - 8, 5, 5);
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
        // Same visible inward lean as the primary: the slide swings toward
        // the crosshair in hip fire, straightens as ADS centers the gun.
        // (Gun space is pre-shifted by 0.35*lean; crosshair at WIDTH/2.)
        double gunShift = leanShiftX() * 0.35;
        double pAimDX = (WIDTH / 2.0) - (gripX + gunShift);
        double pTilt = Math.max(-0.30, Math.min(0.30, pAimDX * 0.0009));
        double pTipShift = Math.max(-50, Math.min(50, pAimDX * 0.18))
                * (1 - ads01 * 0.6);
        g.rotate(pTilt, gripX, topY + 45);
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

        // Foreshortened slide narrowing toward the converging tip.
        g.setColor(new Color(30, 31, 36));
        g.fillPolygon(
                new int[]{(int)(gripX - 26), (int)(gripX + 26),
                        (int)(gripX + 14 + pTipShift), (int)(gripX - 14 + pTipShift)},
                new int[]{topY + 30 + slideBack, topY + 30 + slideBack,
                        topY - 80, topY - 80},
                4
        );
        g.setColor(new Color(82, 84, 92));
        g.fillPolygon(
                new int[]{(int)(gripX - 12 + pTipShift), (int)(gripX + 12 + pTipShift),
                        (int)(gripX + 12 + pTipShift), (int)(gripX - 12 + pTipShift)},
                new int[]{topY - 78, topY - 78, topY - 73, topY - 73},
                4
        );
        g.setColor(new Color(180, 255, 170));
        g.fillRect((int)(gripX - 3 + pTipShift), topY - 86, 6, 6);

        g.setColor(Color.BLACK);
        g.fillOval((int)(gripX - 5 + pTipShift), topY - 84, 10, 8);
        if (muzzle > 0) {
            double flick = 0.85 + (gripX % 7) * 0.02;
            int fx = (int)(gripX - 4 + pTipShift) + slideBack / 2;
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
    protected GameGunRender() {
    }
}