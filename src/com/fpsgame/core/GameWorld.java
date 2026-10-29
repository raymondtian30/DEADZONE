package com.fpsgame.core;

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

public abstract class GameWorld extends GameFx {

    // ============================================================
    // COLLISION
    // ============================================================

    public boolean free(
            double x,
            double y,
            double margin
    ) {

        Rectangle r =
                new Rectangle(
                        (int)(x - margin),
                        (int)(y - margin),
                        (int)(margin * 2),
                        (int)(margin * 2)
                );

        if (wallsIntersect(r)) {
            return false;
        }

        for (Door door : doors) {
            if (door.closed() && door.rect().intersects(r)) {
                return false;
            }
        }

        return
                x > 0 &&
                x < MAP_W &&
                y > 0 &&
                y < MAP_H;
    }
    // ============================================================
    // MAP GENERATION
    // ============================================================

    // SPAWNING
    // ============================================================

    // N key: throw away the level and build a fresh random one.
    // Clears walls/doors/actors, re-runs the generator, repositions
    // the player near a door (or center), and respawns enemies.
    public void regenerateMap() {
        MapGenerator.generate(walls, doors, rand);
        buildWallGrid();
        bullets.clear();
        enemyBullets.clear();
        tracers.clear();
        particles.clear();
        impacts.clear();
        pings.clear();
        double px = MAP_W / 2.0;
        double py = MAP_H / 2.0;
        if (!doors.isEmpty()) {
            Door d0 = doors.get(0);
            for (int i = 0; i < 120; i++) {
                double ang = rand.nextDouble() * Math.PI * 2;
                double dist = 260 + rand.nextDouble() * 200;
                double tx = d0.centerX() + Math.cos(ang) * dist;
                double ty = d0.centerY() + Math.sin(ang) * dist;
                if (free(tx, ty, 60)
                        && los(tx, ty, d0.centerX(), d0.centerY())) {
                    px = tx;
                    py = ty;
                    break;
                }
            }
        }
        if (!free(px, py, 50)) {
            double[] s = freeSpot(50);
            px = s[0];
            py = s[1];
        }
        player.x = px;
        player.y = py;
        player.health = 100;
        if (!doors.isEmpty()) {
            Door d0 = doors.get(0);
            player.angle = Math.atan2(d0.centerY() - py, d0.centerX() - px);
        }
        spawnEnemies(14);
        shootMsg("NEW MAP: " + MapGenerator.lastName);
    }
    public double[] freeSpot(
            double margin
    ) {

        for (int i = 0; i < 200; i++) {

            double x =
                    100 +
                    rand.nextDouble() *
                    (MAP_W - 200);

            double y =
                    100 +
                    rand.nextDouble() *
                    (MAP_H - 200);

            if (free(x, y, margin)) {

                return new double[]{
                        x,
                        y
                };
            }
        }

        return new double[]{
                MAP_W / 2.0 + 300,
                MAP_H / 2.0
        };
    }
    public void spawnEnemies(int count) {

        enemies.clear();

        for (int i = 0; i < count; i++) {

            double x = 0;
            double y = 0;

            for (int k = 0; k < 60; k++) {

                double[] s =
                        freeSpot(60);

                x = s[0];
                y = s[1];

                if (Math.hypot(
                        x - player.x,
                        y - player.y
                ) > 500) {
                    break;
                }
            }

            enemies.add(
                    new Enemy(
                            x,
                            y,
                            rand
                    )
            );
        }
    }

    public int cellX(double v) {
        int c = (int)Math.floor(v / GRID_CELL);
        return c < 0 ? 0 : (c >= gridW ? gridW - 1 : c);
    }
    public int cellY(double v) {
        int c = (int)Math.floor(v / GRID_CELL);
        return c < 0 ? 0 : (c >= gridH ? gridH - 1 : c);
    }
    public void buildWallGrid() {

        gridW = MAP_W / GRID_CELL + 1;
        gridH = MAP_H / GRID_CELL + 1;

        int n = walls.size();
        wallX0 = new int[n];
        wallY0 = new int[n];
        wallX1 = new int[n];
        wallY1 = new int[n];

        java.util.List<java.util.List<Integer>> tmp =
                new ArrayList<>();
        for (int i = 0; i < gridW * gridH; i++) {
            tmp.add(null);
        }

        for (int i = 0; i < n; i++) {
            Rectangle w = walls.get(i);
            wallX0[i] = w.x;
            wallY0[i] = w.y;
            wallX1[i] = w.x + w.width;
            wallY1[i] = w.y + w.height;

            int cx0 = cellX(w.x);
            int cx1 = cellX(w.x + w.width);
            int cy0 = cellY(w.y);
            int cy1 = cellY(w.y + w.height);

            for (int cy = cy0; cy <= cy1; cy++) {
                for (int cx = cx0; cx <= cx1; cx++) {
                    int k = cy * gridW + cx;
                    if (tmp.get(k) == null) {
                        tmp.set(k, new ArrayList<>());
                    }
                    tmp.get(k).add(i);
                }
            }
        }

        wallGrid = new int[gridW * gridH][];
        for (int k = 0; k < wallGrid.length; k++) {
            java.util.List<Integer> l = tmp.get(k);
            if (l == null) {
                wallGrid[k] = new int[0];
            } else {
                wallGrid[k] = new int[l.size()];
                for (int j = 0; j < l.size(); j++) {
                    wallGrid[k][j] = l.get(j);
                }
            }
        }
    }
    // Index of the lowest-numbered wall containing the point, or -1.
    public int wallAt(double px, double py) {

        int[] cell = wallGrid[cellY(py) * gridW + cellX(px)];

        for (int k = 0; k < cell.length; k++) {
            int i = cell[k];
            if (px >= wallX0[i] && px < wallX1[i]
                    && py >= wallY0[i] && py < wallY1[i]) {
                return i;
            }
        }

        return -1;
    }
    public boolean wallsIntersect(Rectangle r) {

        if (r.width <= 0 || r.height <= 0) {
            return false;
        }

        int rx1 = r.x + r.width;
        int ry1 = r.y + r.height;

        for (int cy = cellY(r.y); cy <= cellY(ry1); cy++) {
            for (int cx = cellX(r.x); cx <= cellX(rx1); cx++) {
                int[] cell = wallGrid[cy * gridW + cx];
                for (int k = 0; k < cell.length; k++) {
                    int i = cell[k];
                    if (r.x < wallX1[i] && rx1 > wallX0[i]
                            && r.y < wallY1[i] && ry1 > wallY0[i]) {
                        return true;
                    }
                }
            }
        }

        return false;
    }
    // ============================================================
    // RAYCASTING
    // ============================================================

    // Open (kicked / slid-away) doors don't block sight or shots at all.
    // Using the full closed footprint here made "open" doors keep eating
    // rays along their slide path - a classic "door looks open but still
    // blocks bullets" glitch. Only the closed rect blocks.
    public RayHit raycast(
            double x,
            double y,
            double angle,
            double maxDist
    ) {

        double ca = Math.cos(angle);
        double sa = Math.sin(angle);

        // Closed-door footprints, gathered into reusable arrays (no
        // per-ray allocation) so open doors never block.
        int doorCount = doors.size();
        if (rcDoorX0.length < doorCount) {
            rcDoorX0 = new int[doorCount];
            rcDoorY0 = new int[doorCount];
            rcDoorX1 = new int[doorCount];
            rcDoorY1 = new int[doorCount];
            rcDoorSolid = new boolean[doorCount];
        }

        for (int i = 0; i < doorCount; i++) {
            Door door = doors.get(i);
            rcDoorSolid[i] = door.closed();
            if (!rcDoorSolid[i]) {
                continue;
            }
            Rectangle r = door.rect();
            rcDoorX0[i] = r.x;
            rcDoorY0[i] = r.y;
            rcDoorX1[i] = r.x + r.width;
            rcDoorY1[i] = r.y + r.height;
        }

        for (int d = 4; d < maxDist; d += 4) {

            double cx = x + ca * d;
            double cy = y + sa * d;

            int wi = wallAt(cx, cy);
            if (wi >= 0) {
                return new RayHit(d, wi, -1, cx, cy);
            }

            for (int i = 0; i < doorCount; i++) {

                if (!rcDoorSolid[i]) {
                    continue;
                }

                if (cx >= rcDoorX0[i] && cx < rcDoorX1[i]
                        && cy >= rcDoorY0[i] && cy < rcDoorY1[i]) {
                    return new RayHit(d, -1, i, cx, cy);
                }
            }
        }

        return new RayHit(
                maxDist,
                -1,
                -1,
                x + ca * maxDist,
                y + sa * maxDist
        );
    }
    public RayHit raycast(
            double x,
            double y,
            double angle
    ) {

        return raycast(
                x,
                y,
                angle,
                3000
        );
    }
    public boolean los(
            double x1,
            double y1,
            double x2,
            double y2
    ) {

        double dx = x2 - x1;
        double dy = y2 - y1;

        double distance =
                Math.hypot(dx, dy);

        if (distance < 1) {
            return true;
        }

        int steps =
                (int)(
                        distance / 12
                ) + 1;

        for (int i = 1;
             i < steps;
             i++) {

            double t =
                    i /
                    (double)steps;

            double px =
                    x1 + dx * t;

            double py =
                    y1 + dy * t;

            if (wallAt(px, py) >= 0) {
                return false;
            }

            // Closed doors block sight like walls.
            for (Door door : doors) {
                if (door.closed() && door.rect().contains(px, py)) {
                    return false;
                }
            }
        }

        return true;
    }
    public boolean lineHits(
            Bullet bullet,
            Enemy enemy
    ) {

        double ax = bullet.px;
        double ay = bullet.py;

        double dx =
                bullet.x - ax;

        double dy =
                bullet.y - ay;

        double l2 =
                dx * dx +
                dy * dy;

        double distance;

        if (l2 == 0) {

            distance =
                    Math.hypot(
                            enemy.x - ax,
                            enemy.y - ay
                    );

        } else {

            double t =
                    (
                            (
                                    enemy.x - ax
                            ) * dx +
                            (
                                    enemy.y - ay
                            ) * dy
                    ) /
                    l2;

            t =
                    Math.max(
                            0,
                            Math.min(
                                    1,
                                    t
                            )
                    );

            distance =
                    Math.hypot(
                            enemy.x -
                            (
                                    ax +
                                    t * dx
                            ),
                            enemy.y -
                            (
                                    ay +
                                    t * dy
                            )
                    );
        }

        return distance <
                enemy.radius + 8;
    }
    // Vertical (Y) hit check in crosshair-relative screen space.
    // bulletScreenY is HEIGHT/2 - vSpread*900 (0 spread = dead-center
    // on the crosshair). Uses the SAME calibrated projection as walls
    // (HEIGHT*460/dist) and enemies (0.52 of wall height) so a round
    // aimed at the crosshair hits what the crosshair is on.
    public boolean bulletHitsEnemyY(
            int bulletScreenY,
            double distance
    ) {

        double horizon = cameraHorizon();

        double wallH =
                HEIGHT *
                WALL_SCALE /
                Math.max(
                        1.0,
                        distance
                );

        wallH =
                Math.max(
                        24,
                        Math.min(
                                HEIGHT * 2.0,
                                wallH
                        )
                );

        double projectedHeight = wallH * 0.52;

        int feetY =
                (int)horizon +
                (int)(
                        wallH / 2.0
                );

        int bodyH =
                Math.max(
                        24,
                        (int)(
                                projectedHeight
                        )
                );

        int headR =
                Math.max(
                        9,
                        bodyH / 7
                );

        int bodyY = feetY - bodyH;

        int headY = bodyY - headR + 4;

        // Top of helmet -> bottom of feet, with a little forgiveness.
        int top = headY - headR - 6 - 20;
        int bottom = feetY + 12;

        return bulletScreenY >= top &&
                bulletScreenY <= bottom;
    }
    public boolean hitsWall(
            Bullet bullet
    ) {

        if (wallAt(bullet.x, bullet.y) >= 0) {
            return true;
        }

        for (Door door : doors) {
            if (door.closed() && door.rect().contains(bullet.x, bullet.y)) {
                return true;
            }
        }

        return false;
    }
    public boolean lineHitsPlayer(Bullet bullet) {
        double dx = bullet.x - bullet.px;
        double dy = bullet.y - bullet.py;
        double l2 = dx * dx + dy * dy;

        if (l2 == 0) {
            return Math.hypot(player.x - bullet.x, player.y - bullet.y) < 24;
        }

        double t = ((player.x - bullet.px) * dx
                + (player.y - bullet.py) * dy) / l2;
        t = Math.max(0, Math.min(1, t));
        double closestX = bullet.px + t * dx;
        double closestY = bullet.py + t * dy;
        return Math.hypot(player.x - closestX, player.y - closestY) < 24;
    }
    public double cameraHorizon() {
        return HEIGHT / 2.0
                + player.pitch * 900
                - player.crouchAmount * 90;
    }
    // Horizon used for the floor / ceiling backdrop. Now moves with camera
    // pitch so the floor and roof stay properly aligned with the world
    // (walls/doors/enemies all use cameraHorizon(); now the backdrop does too).
    public double backdropHorizon() {
        return cameraHorizon();
    }
    // Sideways eye offset (world units) from leaning. Q leans left so
    // the eye moves left, E leans right so the eye moves right. Used
    // for rendering (walls, enemies, tracers) so leaning peeks around
    // corners with a horizontal perspective shift (no camera roll).
    public double leanEyeX() {
        return Math.cos(
                player.angle +
                Math.PI / 2
        ) * player.lean * LEAN_EYE_SHIFT;
    }
    public double leanEyeY() {
        return Math.sin(
                player.angle +
                Math.PI / 2
        ) * player.lean * LEAN_EYE_SHIFT;
    }
    public double eyeX() {
        double back = thirdPerson ? 380 : 0;
        // Shoulder side: default right; leaning swaps it (Q = left
        // shoulder, E = right shoulder) to see around either side.
        double shoulder = thirdPersonShoulder();
        double ex = player.x - Math.cos(player.angle) * back
                + Math.cos(player.angle + Math.PI / 2) * shoulder
                + leanEyeX();
        double ey = player.y - Math.sin(player.angle) * back
                + Math.sin(player.angle + Math.PI / 2) * shoulder
                + leanEyeY();
        // Clamp the shift so the eye never ends up inside a wall.
        if (free(ex, ey, 22)) {
            return ex;
        }
        return player.x;
    }
    public double eyeY() {
        double back = thirdPerson ? 380 : 0;
        double shoulder = thirdPersonShoulder();
        double ex = player.x - Math.cos(player.angle) * back
                + Math.cos(player.angle + Math.PI / 2) * shoulder
                + leanEyeX();
        double ey = player.y - Math.sin(player.angle) * back
                + Math.sin(player.angle + Math.PI / 2) * shoulder
                + leanEyeY();
        if (free(ex, ey, 22)) {
            return ey;
        }
        return player.y;
    }
    // Over-the-shoulder side. Neutral/lean-right (E) keeps the camera on
    // the default right side; leaning left (Q) swings it to the left side
    // so third-person Q/E both leans AND swaps shoulders.
    public double thirdPersonShoulder() {
        if (!thirdPerson) {
            return 0;
        }
        return player.lean < -0.25 ? 46 : -46;
    }
    // Effective field of view: narrows while aiming (zoom feel).
    public double viewFov() {
        return FOV + (ADS_FOV - FOV) * ads01;
    }
    // The view no longer slides sideways on screen when leaning (that moved
    // the whole window). Kept as 0 so existing callers stay valid; leaning is
    // now a real eye offset (leanEyeX/Y) plus a camera roll (leanRoll()).
    public int leanShiftX() {
        return 0;
    }
    // Camera roll in radians. Leaning left (lean < 0) tilts the head left,
    // which makes the world rotate clockwise on screen (positive angle).
    public double leanRoll() {
        if (Math.abs(player.lean) < 0.004) {
            return 0;
        }
        return -player.lean * LEAN_ROLL_MAX;
    }
    // Zoom needed so the rotated frame still covers the screen corners.
    public double leanZoom() {
        double r = Math.abs(leanRoll());
        return Math.cos(r) + 1.4 * Math.sin(r);
    }
    // Apply the lean roll about the screen centre (the crosshair stays put).
    public void applyLeanRoll(Graphics2D g) {
        double r = leanRoll();
        if (r == 0) {
            return;
        }
        double z = leanZoom();
        g.translate(WIDTH / 2.0, HEIGHT / 2.0);
        g.rotate(r);
        g.scale(z, z);
        g.translate(-WIDTH / 2.0, -HEIGHT / 2.0);
    }
    // Inverse of applyLeanRoll: the scene-space point that ends up at the
    // given true screen position. Screen-space effects drawn inside
    // renderScene() (tracers) use this so they land where intended.
    public double[] sceneFromScreen(double x, double y) {
        double r = leanRoll();
        if (r == 0) {
            return new double[]{x, y};
        }
        double z = leanZoom();
        double dx = x - WIDTH / 2.0;
        double dy = y - HEIGHT / 2.0;
        double c = Math.cos(r);
        double s = Math.sin(r);
        return new double[]{
                WIDTH / 2.0 + (dx * c + dy * s) / z,
                HEIGHT / 2.0 + (-dx * s + dy * c) / z
        };
    }
    // 3D projection of a point at a fractional wall height (0 = floor,
    // 1 = ceiling). Used for bullets, impacts and tracers so they sit at
    // the right height on screen with distance-correct scaling.
    public int[] projectHeight(double dist, double height01) {
        int horizon = (int)cameraHorizon();
        double wallH = HEIGHT * WALL_SCALE / Math.max(1.0, dist);
        wallH = Math.max(24, Math.min(HEIGHT * 2.0, wallH));
        int feetY = horizon + (int)(wallH / 2.0);
        int y = feetY - (int)(wallH * height01);
        return new int[]{horizon, feetY, (int)wallH, y};
    }
    public int[] worldToScreen(
            double x,
            double y,
            double[] distanceOut
    ) {

        double dx =
                x - eyeX();

        double dy =
                y - eyeY();

        double distance =
                Math.hypot(
                        dx,
                        dy
                );

        if (distance < 1) {

            distanceOut[0] = 0;

            return null;
        }

        double angle =
                normAng(
                        Math.atan2(
                                dy,
                                dx
                        ) -
                        player.angle
                );

        if (Math.abs(angle) >=
                viewFov() / 2 + 0.15) {

            distanceOut[0] = distance;

            return null;
        }

        int sx =
                WIDTH / 2 +
                (int)(
                        angle /
                        (viewFov() / 2) *
                        (WIDTH / 2)
                ) + leanShiftX();

        distanceOut[0] =
                distance *
                Math.cos(angle);

        int sy =
                (int)(
                        player.pitch * 900
                );

        return new int[]{
                sx,
                sy
        };
    }
    public boolean occluded(
            int screenX,
            double distance
    ) {

        int index =
                (int)(
                        screenX *
                        NUM_RAYS /
                        (double)WIDTH
                );

        index =
                Math.max(
                        0,
                        Math.min(
                                NUM_RAYS - 1,
                                index
                        )
                );

        return
                zbuffer[index] <
                distance - 25;
    }
    public GameWorld() {
    }
}