package com.fpsgame.render;

import com.fpsgame.effects.Impact;
import com.fpsgame.effects.Tracer;
import com.fpsgame.entities.Bullet;
import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.geom.AffineTransform;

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

    // ============================================================
    // PLAYER GUN - CSGO style
    // ============================================================
    public double[] gunRearPivot() {
        double amp = (1 - ads01 * 0.85);
        double sx = (bobX + swayX) * amp;
        double sy = (bobY + swayY) * amp;
        double rx = WIDTH - 200 + sx;
        double ry = HEIGHT - 75 + sy + recoil * 1.4 + reloadDip() * 120 + player.crouchAmount * 35;
        if (ads01 > 0) { rx += (WIDTH / 2.0 - rx) * ads01 * 0.55; ry += (HEIGHT / 2.0 + 60 - ry) * ads01 * 0.55; }
        return new double[]{rx, ry};
    }
    public double[] gunMuzzleTip() {
        double[] r = gunRearPivot();
        double dx = WIDTH / 2.0 - r[0];
        double dy = HEIGHT / 2.0 - r[1];
        double L = Math.max(1.0, Math.hypot(dx, dy));
        dx /= L; dy /= L;
        double reach = 300 - ads01 * 90 + slideKick * 10;
        double mx = r[0] + dx * reach;
        double my = r[1] + dy * reach;
        if (dx > 0 && mx > WIDTH / 2.0 - 24) mx = WIDTH / 2.0 - 24;
        if (dy < 0 && my < HEIGHT / 2.0 + 18) my = HEIGHT / 2.0 + 18;
        return new double[]{mx, my, dx, dy};
    }
    public void gunQuad(Graphics2D g, double px, double py, double dx, double dy, double nx, double ny, double s0, double w0, double s1, double w1, Color c) {
        g.setColor(c);
        g.fillPolygon(new int[]{(int)(px+dx*s0+nx*w0),(int)(px+dx*s0-nx*w0),(int)(px+dx*s1-nx*w1),(int)(px+dx*s1+nx*w1)},
                new int[]{(int)(py+dy*s0+ny*w0),(int)(py+dy*s0-ny*w0),(int)(py+dy*s1-ny*w1),(int)(py+dy*s1+ny*w1)}, 4);
    }
    // Forearm: tapered sleeve from a hand out toward the screen edge, with a
    // lighter cuff next to the hand.
    public void sleeve(Graphics2D g, double x, double y, double vx, double vy,
            double len, double w0, double w1) {
        double l = Math.max(1e-6, Math.hypot(vx, vy));
        vx /= l; vy /= l;
        double ox = -vy, oy = vx;
        g.setColor(new Color(34, 40, 36));
        g.fillPolygon(
                new int[]{(int)(x+ox*w0),(int)(x-ox*w0),(int)(x+vx*len-ox*w1),(int)(x+vx*len+ox*w1)},
                new int[]{(int)(y+oy*w0),(int)(y-oy*w0),(int)(y+vy*len-oy*w1),(int)(y+vy*len+oy*w1)}, 4);
        g.setColor(new Color(52, 60, 54));
        g.fillPolygon(
                new int[]{(int)(x+ox*w0),(int)(x-ox*w0),(int)(x+vx*40-ox*(w0+3)),(int)(x+vx*40+ox*(w0+3))},
                new int[]{(int)(y+oy*w0),(int)(y-oy*w0),(int)(y+vy*40-oy*(w0+3)),(int)(y+vy*40+oy*(w0+3))}, 4);
    }
    public void drawGun(Graphics2D g) {
        if (player.weapon == 1) { drawSecondaryGun(g); return; }
        double[] rear = gunRearPivot();
        double[] tip = gunMuzzleTip();
        double px = rear[0], py = rear[1], dx = tip[2], dy = tip[3], nx = dy, ny = -dx;
        AffineTransform old = g.getTransform();
        double wob = reloadDip() * Math.sin(player.reloadT * 10) * 6.0;
        g.translate(wob * nx, Math.abs(wob) * 0.5);
        // Scale about the rear pivot so the drawn muzzle sits exactly at
        // gunMuzzleTip() (where tracers spawn); the model is authored 226 long.
        double gunK = (300 - ads01 * 90) / 226.0;
        g.translate(px, py);
        g.scale(gunK, gunK);
        g.translate(-px, -py);
        double slide = slideKick * 10;
        gunQuad(g, px, py, dx, dy, nx, ny, -118, 34, -52, 30, new Color(20,23,26));
        gunQuad(g, px, py, dx, dy, nx, ny, -110, 24, -58, 21, new Color(52,57,62));
        gunQuad(g, px, py, dx, dy, nx, ny, -128, 36, -112, 36, new Color(12,13,15));
        gunQuad(g, px, py, dx, dy, nx, ny, -58, 30, 62, 22, new Color(33,34,39));
        g.setColor(new Color(74,75,84));
        g.drawLine((int)(px+dx*-58+nx*-30), (int)(py+dy*-58+ny*-30), (int)(px+dx*62+nx*-30), (int)(py+dy*62+ny*-30));
        g.setColor(new Color(92,95,98));
        for (int s = -48; s < 52; s += 10) {
            g.drawLine((int)(px+dx*s+nx*-30), (int)(py+dy*s+ny*-30), (int)(px+dx*(s+5)+nx*-30), (int)(py+dy*(s+5)+ny*-30));
        }
        g.setColor(new Color(16,17,20)); g.fillOval((int)(px+dx*-30+nx*-30)-5, (int)(py+dy*-30+ny*-30)-12, 10, 12);
        g.setColor(new Color(170,255,170)); g.fillOval((int)(px+dx*-30+nx*-30)-2, (int)(py+dy*-30+ny*-30)-8, 4, 4);
        g.setColor(new Color(12,14,16)); g.fillOval((int)(px+dx*-2+nx*-34)-13, (int)(py+dy*-2+ny*-34)-11, 26, 18);
        g.setColor(new Color(255,60,60)); g.fillOval((int)(px+dx*-2+nx*-34)-2, (int)(py+dy*-2+ny*-34)-4, 4, 4);
        double gripBx = px + dx * -40, gripBy = py + dy * -40;
        g.setColor(new Color(26,27,31));
        g.fillPolygon(new int[]{(int)(gripBx+nx*18),(int)(gripBx-nx*6),(int)(gripBx+dx*26-nx*16),(int)(gripBx+dx*26+nx*8)},
                new int[]{(int)(gripBy+ny*18),(int)(gripBy-ny*6),(int)(gripBy+dy*26-ny*16),(int)(gripBy+dy*26+ny*8)}, 4);
        sleeve(g, gripBx + 2, gripBy + 20, 0.38, 0.93, 300, 24, 38);
        g.setColor(new Color(205,165,125)); g.fillOval((int)gripBx-20, (int)gripBy+2, 42, 32);
        double magBx = px + dx * 8 + nx * 24, magBy = py + dy * 8 + ny * 24;
        double magDx = dx * 0.35 + nx * 0.94, magDy = dy * 0.35 + ny * 0.94;
        gunQuad(g, magBx, magBy, magDx, magDy, -magDy, magDx, 0, 15, 62, 12, new Color(21,22,25));
        int magFill = (int)(54 * player.mag / (double)Math.max(1, player.magSize));
        gunQuad(g, magBx, magBy, magDx, magDy, -magDy, magDx, 62 - magFill, 9, 58, 9, new Color(52,56,61));
        gunQuad(g, px, py, dx, dy, nx, ny, 62, 22, 168, 15, new Color(26,27,31));
        g.setColor(new Color(70,71,78));
        g.drawLine((int)(px+dx*62+nx*-22), (int)(py+dy*62+ny*-22), (int)(px+dx*168+nx*-22), (int)(py+dy*168+ny*-22));
        g.setColor(new Color(10,11,13));
        for (int s = 76; s < 160; s += 14) g.fillOval((int)(px+dx*s)-4, (int)(py+dy*s)-2, 8, 10);
        sleeve(g, px+dx*104+nx*20, py+dy*104+ny*20, 0.22, 0.975, 300, 22, 36);
        g.setColor(new Color(205,165,125));
        g.fillOval((int)(px+dx*104+nx*20)-22, (int)(py+dy*104+ny*20)-14, 46, 30);
        gunQuad(g, px, py, dx, dy, nx, ny, 168, 8, 196 - slide, 7, new Color(24,25,29));
        g.setColor(new Color(12,13,16)); g.fillOval((int)(px+dx*176+nx*-8)-5, (int)(py+dy*176+ny*-8)-13, 10, 14);
        g.setColor(new Color(190,255,190)); g.fillOval((int)(px+dx*176+nx*-8)-2, (int)(py+dy*176+ny*-8)-11, 4, 8);
        gunQuad(g, px, py, dx, dy, nx, ny, 196 - slide, 11, 226 - slide, 9, new Color(13,14,17));
        g.setColor(Color.BLACK); g.fillOval((int)(px+dx*(196-slide))-5, (int)(py+dy*(196-slide))-5, 10, 10);
        double tipX = px + dx * (226 - slide), tipY = py + dy * (226 - slide);
        // bore axis converges on the crosshair by construction (tip lies on rear->crosshair line).
        if (muzzle > 0) {
            g.setColor(new Color(255,170,40,150)); g.fillOval((int)tipX-15, (int)tipY-15, 30, 30);
            g.setColor(new Color(255,240,190)); g.fillOval((int)tipX-6, (int)tipY-6, 12, 12);
        }
        g.setTransform(old);
        drawShell(g); drawGunVignette(g);
    }
    public void drawSecondaryGun(Graphics2D g) {
        double amp = (1 - ads01 * 0.85);
        double sx = (bobX * 0.7 + swayX) * amp, sy = (bobY * 0.7 + swayY) * amp;
        double rx = WIDTH - 200 + sx, ry = HEIGHT - 120 + sy + recoil * 1.2 + reloadDip() * 90 + player.crouchAmount * 25;
        if (ads01 > 0) { rx += (WIDTH / 2.0 - rx) * ads01 * 0.55; ry += (HEIGHT / 2.0 + 60 - ry) * ads01 * 0.55; }
        double dx = WIDTH / 2.0 - rx, dy = HEIGHT / 2.0 - ry;
        double L = Math.max(1.0, Math.hypot(dx, dy));
        dx /= L; dy /= L;
        // +n points to the BOTTOM of the gun on screen (grip / trigger guard).
        double nx = dy, ny = -dx;
        AffineTransform old = g.getTransform();
        g.translate(rx, ry);
        g.scale(1.25, 1.25);
        g.translate(-rx, -ry);
        double sk = slideKick * 10;

        // Forearm + hand wrapped round the grip (drawn first, under the gun).
        double gdx = -0.22 * dx + 0.975 * nx, gdy = -0.22 * dy + 0.975 * ny;
        double gl = Math.hypot(gdx, gdy); gdx /= gl; gdy /= gl;
        double gnx = gdy, gny = -gdx;
        double gripX = rx + dx * 8 + nx * 22, gripY = ry + dy * 8 + ny * 22;
        sleeve(g, gripX + gdx * 70, gripY + gdy * 70, 0.3, 0.95, 260, 24, 36);

        // Grip (angled back) and frame under the slide.
        gunQuad(g, gripX, gripY, gdx, gdy, gnx, gny, 0, 17, 92, 14, new Color(24, 25, 29));
        g.setColor(new Color(40, 41, 47));
        g.drawLine((int)(gripX + gnx * 16), (int)(gripY + gny * 16),
                (int)(gripX + gdx * 92 + gnx * 13), (int)(gripY + gdy * 92 + gny * 13));
        gunQuad(g, rx + nx * 21, ry + ny * 21, dx, dy, nx, ny, -10, 9, 125, 8, new Color(26, 27, 32));
        // Trigger guard + trigger.
        g.setColor(new Color(16, 17, 20));
        g.drawLine((int)(rx + dx * 70 + nx * 28), (int)(ry + dy * 70 + ny * 28),
                (int)(rx + dx * 105 + nx * 28), (int)(ry + dy * 105 + ny * 28));
        g.drawLine((int)(rx + dx * 105 + nx * 28), (int)(ry + dy * 105 + ny * 28),
                (int)(rx + dx * 118 + nx * 20), (int)(ry + dy * 118 + ny * 20));
        g.setColor(new Color(60, 62, 70));
        g.fillOval((int)(rx + dx * 88 + nx * 22) - 2, (int)(ry + dy * 88 + ny * 22) - 2, 5, 5);

        // Barrel stub, then slide (kicks back on recoil).
        gunQuad(g, rx, ry, dx, dy, nx, ny, 150, 8, 190, 7, new Color(14, 15, 18));
        gunQuad(g, rx, ry, dx, dy, nx, ny, -30 - sk, 20, 168 - sk, 15, new Color(34, 35, 41));
        g.setColor(new Color(88, 90, 99));
        g.drawLine((int)(rx + dx * (-30 - sk) + nx * -20), (int)(ry + dy * (-30 - sk) + ny * -20),
                (int)(rx + dx * (168 - sk) + nx * -15), (int)(ry + dy * (168 - sk) + ny * -15));
        // Rear serrations.
        g.setColor(new Color(16, 17, 20));
        for (int s = -22; s < 4; s += 6) {
            double sxp = s - sk;
            g.drawLine((int)(rx + dx * sxp + nx * -17), (int)(ry + dy * sxp + ny * -17),
                    (int)(rx + dx * sxp + nx * 17), (int)(ry + dy * sxp + ny * 17));
        }
        // Ejection port.
        g.setColor(new Color(12, 13, 16));
        g.fillPolygon(
                new int[]{(int)(rx + dx * (50 - sk) + nx * -14), (int)(rx + dx * (50 - sk) + nx * -4),
                        (int)(rx + dx * (86 - sk) + nx * -4), (int)(rx + dx * (86 - sk) + nx * -14)},
                new int[]{(int)(ry + dy * (50 - sk) + ny * -14), (int)(ry + dy * (50 - sk) + ny * -4),
                        (int)(ry + dy * (86 - sk) + ny * -4), (int)(ry + dy * (86 - sk) + ny * -14)}, 4);
        // Sights (rear notch + front post with green dot).
        g.setColor(new Color(12, 13, 16));
        g.fillOval((int)(rx + dx * (-24 - sk) + nx * -22) - 4, (int)(ry + dy * (-24 - sk) + ny * -22) - 4, 8, 8);
        g.fillOval((int)(rx + dx * (160 - sk) + nx * -19) - 3, (int)(ry + dy * (160 - sk) + ny * -19) - 3, 6, 6);
        g.setColor(new Color(180, 255, 170));
        g.fillOval((int)(rx + dx * (160 - sk) + nx * -19) - 1, (int)(ry + dy * (160 - sk) + ny * -19) - 1, 3, 3);

        // Hand over the grip.
        g.setColor(new Color(205, 165, 125));
        g.fillOval((int)(gripX + gdx * 30 + gnx * -4) - 22, (int)(gripY + gdy * 30 + gny * -4) - 16, 44, 34);
        g.setColor(new Color(178, 140, 104));
        g.fillOval((int)(gripX + gdx * 18 + gnx * -14) - 10, (int)(gripY + gdy * 18 + gny * -14) - 8, 20, 14);

        double mx = rx + dx * 190, my = ry + dy * 190;
        g.setColor(Color.BLACK); g.fillOval((int)mx - 4, (int)my - 4, 8, 8);
        if (muzzle > 0) {
            g.setColor(new Color(255, 190, 80, 150)); g.fillOval((int)mx - 11, (int)my - 11, 22, 22);
            g.setColor(TRACER_CORE); g.fillOval((int)mx - 4, (int)my - 4, 8, 8);
        }
        g.setTransform(old);
        if (shellT < 0.8) {
            double f = 1.0 - shellT / 0.8;
            g.setColor(new Color(220, 170, 60, (int)(255 * f)));
            g.fillOval((int)shellX, (int)shellY, 7, 7);
        }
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
    public GameGunRender() {
    }
}