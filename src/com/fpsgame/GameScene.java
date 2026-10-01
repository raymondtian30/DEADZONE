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

public abstract class GameScene extends GameCombat {

    // ============================================================
    // SCENE
    // ============================================================

    public void renderScene(
            Graphics2D g
    ) {

        AffineTransform sceneTransform = g.getTransform();
        // Lean is a pure sideways head move (translate only, no roll).
        g.translate(leanShiftX(), 0);

        int horizon = (int)cameraHorizon();

        horizon =
                Math.max(
                        -HEIGHT,
                        Math.min(
                                HEIGHT * 2,
                                horizon
                        )
                );

        // Backdrop horizon: same as walls so floor/ceiling move with pitch.
        int horizonBack = horizon;

        // The whole world pass (floor, ceiling, walls, doors) is drawn into
        // an offscreen int[] image with direct pixel writes - thousands of
        // 1px-wide Graphics2D fills per frame were the main FPS cost. The
        // finished image is blitted once through the lean/roll transform.
        if (worldImg == null) {
            worldImg = new BufferedImage(
                    WIDTH, HEIGHT, BufferedImage.TYPE_INT_RGB);
            worldPx = ((java.awt.image.DataBufferInt)
                    worldImg.getRaster().getDataBuffer()).getData();
            worldG = worldImg.createGraphics();
        }

        Graphics2D screen = g;
        if (player.lean != 0) {
            // Clear the exposed edge when the view is shifted sideways.
            screen.setTransform(sceneTransform);
            screen.setColor(SCOPE_BLACK);
            screen.fillRect(0, 0, WIDTH, HEIGHT);
            screen.translate(leanShiftX(), 0);
        }
        g = worldG;
        final int[] px = worldPx;

        // Perspective-mapped procedural concrete and ceiling panels. The old
        // two flat colour fills made every room read like a cardboard set.
        renderGroundAndCeiling(px, horizonBack);

        // WALLS
        for (int i = 0;
             i < NUM_RAYS;
             i++) {

            int sx = i * WIDTH / NUM_RAYS;

            int stripWidth = Math.max(
                    1,
                    (i + 1) * WIDTH / NUM_RAYS - sx + 1
            );

            double rayAngle =
                    player.angle -
                    viewFov() / 2 +
                    (i / (double)NUM_RAYS) * viewFov();

            RayHit hit = raycast(eyeX(), eyeY(), rayAngle);

            double correctedDistance =
                    Math.max(
                            1,
                            hit.dist * Math.cos(rayAngle - player.angle)
                    );

            zbuffer[i] = correctedDistance;

            // Calibrated: walls fill ~100% of screen height at ~360 world
            // units (see WALL_SCALE). Doors/enemies use this same
            // projection (0.68 / 0.52 of wall height).
            int wallHeight =
                    (int)(HEIGHT * WALL_SCALE / (correctedDistance + 1));

            wallHeight = Math.min(HEIGHT * 2, wallHeight);

            int xa = sx;
            int xb = Math.min(WIDTH, sx + stripWidth);

            // Closed doors render as wooden wall strips so they are
            // visible from far away (the billboard pass draws detail
            // + kick hint up close).
            if (hit.door >= 0) {
                int doorH = (int)(wallHeight * 0.68);

                int dsy = horizon + wallHeight / 2 - doorH;

                int shadeV = Math.max(80, Math.min(200,
                        (int)(180 * (1 - correctedDistance / 3000.0)) + 40));

                int darkRgb = shadeRgb(DOOR_DARK, shadeV - 30);
                int mainRgb = shadeRgb(DOOR, shadeV);

                int mainTop = dsy + doorH / 8;
                int mainBot = mainTop + doorH * 6 / 8;

                int y0 = Math.max(0, dsy);
                int y1 = Math.min(HEIGHT, dsy + doorH);
                for (int y = y0; y < y1; y++) {
                    int c = (y >= mainTop && y < mainBot)
                            ? mainRgb : darkRgb;
                    int row = y * WIDTH;
                    for (int x = xa; x < xb; x++) {
                        px[row + x] = c;
                    }
                }

                continue;
            }

            if (hit.idx < 0) {
                continue;
            }

            int sy = horizon - wallHeight / 2;

            // Much softer lighting.
            int brightness = Math.max(70, Math.min(190,
                    (int)(170 * (1 - correctedDistance / 3000.0)) + 35));

            Rectangle wall = walls.get(hit.idx);

            double texturePosition =
                    wall.width > wall.height ? hit.hx : hit.hy;

            int pattern = ((int)texturePosition / 30) % 6;

            if (pattern < 0) {
                pattern += 6;
            }

            Color base =
                    pattern == 0 || pattern == 5
                            ? WALL_DARK
                            : pattern == 3
                                    ? WALL_LIGHT
                                    : WALL;

            // Soft fog with distance so far walls melt into the dark.
            double fog = Math.max(0, Math.min(1, correctedDistance / 3000.0));
            int fogA = (int)(fog * 110);

            // Side shading + fog blended into one body colour.
            double lit = brightness / 255.0;
            if (wall.width < wall.height) {
                lit *= 230.0 / 255.0;
            }
            double keep = 1.0 - fogA / 255.0;
            int cr = clamp((int)(base.getRed() * lit * keep + 10 * (1 - keep)));
            int cg = clamp((int)(base.getGreen() * lit * keep + 10 * (1 - keep)));
            int cb = clamp((int)(base.getBlue() * lit * keep + 14 * (1 - keep)));

            // Top highlight (ceiling light catching the wall top) and
            // bottom contact shadow ground the walls in the room.
            int hlH = Math.max(1, wallHeight / 14);
            int shH = Math.max(2, wallHeight / 8);
            int hlA = (int)(46 * (1 - fog));
            int shA = (int)(80 * (1 - fog * 0.5));

            // A little coarse aggregate and alternating panel variation make
            // the wall material survive close inspection without bitmap seams.
            int grit = ((materialNoise((int)(hit.hx * 0.35),
                    (int)(hit.hy * 0.35)) >>> 27) & 15) - 7;
            cr = clamp(cr + grit);
            cg = clamp(cg + grit);
            cb = clamp(cb + grit);
            int bodyC = (cr << 16) | (cg << 8) | cb;
            int hlC = mixRgb(cr, cg, cb, 255, 240, 200, hlA);
            int shC = mixRgb(cr, cg, cb, 0, 0, 0, shA);

            // Panel seams every ~90 world units sell the scale.
            boolean seam = ((int)(texturePosition / 90)) % 2 == 0;

            int hlEnd = sy + hlH;
            int shStart = sy + wallHeight - shH;

            int y0 = Math.max(0, sy);
            int y1 = Math.min(HEIGHT, sy + wallHeight);

            int m1 = Math.max(y0, Math.min(y1, hlEnd));
            int m2 = Math.max(m1, Math.min(y1, shStart));
            int texU = wallTexturePx == null ? 0
                    : Math.floorMod((int)(texturePosition * 1.35), wallTextureW);

            for (int x = xa; x < xb; x++) {
                boolean seamCol = seam && x == sx;
                int cH = seamCol ? mixPacked(hlC, 0, 0, 0, 35) : hlC;
                int cB = seamCol ? mixPacked(bodyC, 0, 0, 0, 35) : bodyC;
                int cS = seamCol ? mixPacked(shC, 0, 0, 0, 35) : shC;
                int idx = y0 * WIDTH + x;
                for (int y = y0; y < m1; y++, idx += WIDTH) {
                    if (wallTexturePx == null) {
                        px[idx] = cH;
                    } else {
                        int texV = Math.floorMod((y - sy) * wallTextureH
                                / Math.max(1, wallHeight), wallTextureH);
                        int c = texturedWallRgb(texU, texV, lit, fog, true, false);
                        px[idx] = seamCol ? mixPacked(c, 0, 0, 0, 35) : c;
                    }
                }
                for (int y = m1; y < m2; y++, idx += WIDTH) {
                    if (wallTexturePx == null) {
                        px[idx] = cB;
                    } else {
                        int texV = Math.floorMod((y - sy) * wallTextureH
                                / Math.max(1, wallHeight), wallTextureH);
                        int c = texturedWallRgb(texU, texV, lit, fog, false, false);
                        px[idx] = seamCol ? mixPacked(c, 0, 0, 0, 35) : c;
                    }
                }
                for (int y = m2; y < y1; y++, idx += WIDTH) {
                    if (wallTexturePx == null) {
                        px[idx] = cS;
                    } else {
                        int texV = Math.floorMod((y - sy) * wallTextureH
                                / Math.max(1, wallHeight), wallTextureH);
                        int c = texturedWallRgb(texU, texV, lit, fog, false, true);
                        px[idx] = seamCol ? mixPacked(c, 0, 0, 0, 35) : c;
                    }
                }
            }
        }

        // Hand the finished world image to the screen (through the lean
        // transform), then switch to the real Graphics for sprites.
        screen.setRenderingHint(
                RenderingHints.KEY_INTERPOLATION,
                player.lean != 0
                        ? RenderingHints.VALUE_INTERPOLATION_BILINEAR
                        : RenderingHints.VALUE_INTERPOLATION_NEAREST_NEIGHBOR
        );
        screen.drawImage(worldImg, 0, 0, null);
        g = screen;

        // Fine blue haze at the vanishing point hides the transition between
        // distant panels and geometry and gives the space volume.
        int hazeTop = Math.max(0, horizon - 46);
        int hazeBottom = Math.min(HEIGHT, horizon + 78);
        g.setPaint(new GradientPaint(0, hazeTop, new Color(28, 48, 68, 0),
                0, hazeBottom, new Color(80, 112, 132, 34)));
        g.fillRect(0, hazeTop, WIDTH, Math.max(1, hazeBottom - hazeTop));

        drawThirdPersonPlayer(g);
        drawEnemies(g);
        drawDoors(g);
        drawTracers(g);
        drawParticles(g);

        g.setTransform(sceneTransform);
    }
    public void drawParticles(
            Graphics2D g
    ) {
        double[] distanceOut = new double[1];
        for (Particle p : particles) {
            double d = Math.hypot(p.x - eyeX(), p.y - eyeY());
            if (d < 20) {
                continue;
            }
            int[] s = worldToScreen(p.x, p.y, distanceOut);
            if (s == null || occluded(s[0], distanceOut[0])) {
                continue;
            }
            int[] pr = projectHeight(Math.max(1.0, distanceOut[0]),
                    p.height01);
            int y = pr[3];
            double f = 1.0 - p.age / Math.max(0.01, p.life);
            f = Math.max(0, Math.min(1, f));
            double scale = Math.max(0.4, Math.min(1.8, 420.0 / (d + 150)));
            int sz = Math.max(1, (int)(p.size * scale * (0.5 + f * 0.5)));
            int alpha = (int)(200 * f) + 20;
            Color c = p.color;
            g.setColor(new Color(c.getRed(), c.getGreen(), c.getBlue(),
                    Math.min(255, alpha)));
            g.fillOval(s[0] - sz / 2, y - sz / 2, sz, sz);
        }
    }
    // Simple but properly projected operator model for the shoulder camera.
    // It uses the same wall-height projection and z-buffer as enemies, so it
    // stands on the floor and disappears behind cover instead of being HUD art.
    public void drawThirdPersonPlayer(Graphics2D g) {
        if (!thirdPerson) {
            return;
        }
        double dx = player.x - eyeX();
        double dy = player.y - eyeY();
        double distance = Math.hypot(dx, dy);
        double[] dOut = new double[1];
        int[] screen = worldToScreen(player.x, player.y, dOut);
        if (screen == null || distance < 30 || occluded(screen[0], dOut[0])) {
            return;
        }

        double wallH = Math.min(HEIGHT * 2.0,
                HEIGHT * WALL_SCALE / Math.max(1.0, dOut[0]));
        int bodyH = Math.max(110, Math.min(380, (int)(wallH * 0.52)));
        int bodyW = Math.max(42, bodyH / 2);
        int feetY = (int)cameraHorizon() + (int)(wallH / 2.0);
        int top = feetY - bodyH;
        int x = screen[0];
        int stride = (int)(Math.sin(bob * 1.8) * bodyW * 0.12);
        // Lean the visible body with Q/E so third-person also reads
        // as a lean (mirrors the camera-side swap).
        int leanPx = (int)(player.lean * -bodyW * 0.35);
        x += leanPx;

        g.setColor(new Color(0, 0, 0, 75));
        g.fillOval(x - bodyW / 2, feetY - 12, bodyW, 16);
        g.setColor(new Color(38, 43, 50));
        g.fillRoundRect(x - bodyW / 3 - stride / 2, top + bodyH * 3 / 5,
                bodyW / 3, bodyH * 2 / 5, 8, 8);
        g.fillRoundRect(x + stride / 2, top + bodyH * 3 / 5,
                bodyW / 3, bodyH * 2 / 5, 8, 8);
        g.setColor(new Color(21, 24, 28));
        g.fillRoundRect(x - bodyW / 2, top + bodyH * 2 / 5,
                bodyW, bodyH * 2 / 5, 12, 12);
        g.setColor(new Color(63, 76, 62));
        g.fillRoundRect(x - bodyW / 3, top + bodyH * 2 / 5 + 8,
                bodyW * 2 / 3, bodyH / 5, 8, 8);
        g.setColor(new Color(28, 31, 33));
        g.fillRoundRect(x - bodyW / 3, top + bodyH / 5,
                bodyW * 2 / 3, bodyH / 5, 14, 14);
        g.setColor(new Color(168, 126, 94));
        g.fillOval(x - bodyW / 5, top + bodyH / 4, bodyW * 2 / 5, bodyH / 7);
        // Carbine held across the chest; muzzle flashes stay handled by the
        // first-person ballistic/tracer pass.
        g.setStroke(new BasicStroke(Math.max(4, bodyW / 10),
                BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        g.setColor(new Color(18, 20, 23));
        g.drawLine(x - bodyW / 2, top + bodyH / 2,
                x + bodyW / 2 + bodyW / 3, top + bodyH / 2 - bodyH / 12);
        g.setStroke(new BasicStroke(1));
    }
    public void drawDoors(
            Graphics2D g
    ) {

        // Doors sit on top of walls: wood panel + frame + kick hint.
        // Skipped past ~700 units - the wall-strip pass above already
        // draws them at range, so this detail pass is close-up only.
        for (Door door : doors) {

            double dx =
                    door.centerX() -
                    eyeX();

            double dy =
                    door.centerY() -
                    eyeY();

            double distance =
                    Math.hypot(
                            dx,
                            dy
                    );

            if (distance < 30 || distance > 700) {
                continue;
            }

            double[] distOut = new double[1];

            int[] s = worldToScreen(
                    door.centerX(),
                    door.centerY(),
                    distOut
            );

            if (s == null) {
                continue;
            }

            int screenX = s[0];
            // Same distance law as walls (HEIGHT*460/dist) so doors and
            // walls agree on size; doors are narrower (a doorway, not a
            // whole wall segment) and shorter (68% of wall height).
            int doorW = Math.max(10, (int)(HEIGHT * 132.0 / distance));

            if (occluded(screenX, distOut[0])) {
                continue;
            }

            int horizon = (int)cameraHorizon();
            int wallHRef = Math.min(
                    HEIGHT * 2,
                    (int)(HEIGHT * WALL_SCALE / Math.max(60.0, distance)));
            int doorH = Math.max(14, (int)(wallHRef * 0.68));

            int top = horizon + wallHRef / 2 - doorH
                    + (int)(player.crouchAmount * 30);
            double open = door.open01;

            // Sliding panel (slides aside as it opens, no shrink glitch).
            int px = screenX - doorW / 2 + (int)(door.slideX != 0
                    ? open * doorW * 0.9
                    : 0);
            int py = top + (int)(door.slideY != 0 ? open * doorH * 0.9 : 0);
            int pw = Math.max(6, doorW);
            int ph = Math.max(8, doorH);

            g.setColor(DOOR_DARK);
            g.fillRect(px - 4, py - 4, pw + 8, ph + 8);

            g.setColor(DOOR);
            g.fillRect(px, py, pw, ph);

            g.setColor(DOOR_LIGHT);
            g.fillRect(px, py, pw, Math.max(2, ph / 8));

            // Planks.
            g.setColor(DOOR_DARK);

            for (int p = 1; p < 4; p++) {
                int lx = px + pw * p / 4;
                g.drawLine(lx, py, lx, py + ph);
            }

            // Handle.
            g.setColor(Color.BLACK);
            g.fillOval(
                    px + pw - Math.max(6, pw / 8),
                    py + ph / 2 - 3,
                    6,
                    6
            );

            // "F KICK" hint when close + closed + roughly centered.
            if (!door.opening && door.closed() && distance < KICK_RANGE
                    && Math.abs(screenX - WIDTH / 2) < 190) {
                g.setFont(new Font("SansSerif", Font.BOLD, 15));
                String hint = "F  KICK";
                int hw = g.getFontMetrics().stringWidth(hint);

                g.setColor(new Color(0, 0, 0, 130));
                g.fillRoundRect(
                        screenX - hw / 2 - 10,
                        py + ph + 8,
                        hw + 20,
                        26,
                        13,
                        13
                );

                g.setColor(Color.WHITE);
                g.drawString(
                        hint,
                        screenX - hw / 2,
                        py + ph + 27
                );
            }
        }
    }
    protected GameScene() {
    }
}