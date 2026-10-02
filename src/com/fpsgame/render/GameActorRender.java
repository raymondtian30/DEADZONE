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

public abstract class GameActorRender extends GameScene {

    // ============================================================
    // ENEMIES
    // ============================================================

    public void drawEnemies(
            Graphics2D g
    ) {

        List<Object[]> list =
                new ArrayList<>();

        for (Enemy enemy : enemies) {

            double dx =
                    enemy.x -
                    eyeX();

            double dy =
                    enemy.y -
                    eyeY();

            double distance =
                    Math.hypot(
                            dx,
                            dy
                    );

            // Never draw an enemy whose body is behind a wall.
            if (!los(eyeX(), eyeY(), enemy.x, enemy.y)) {
                continue;
            }

            if (distance <= 5) {
                continue;
            }

            double angle =
                    normAng(
                            Math.atan2(
                                    dy,
                                    dx
                            ) -
                            player.angle
                    );

            if (Math.abs(angle) <
                    viewFov() / 2 + 0.2) {

                int sx =
                        WIDTH / 2 +
                        (int)(
                                angle /
                                (viewFov() / 2) *
                                (WIDTH / 2)
                        ) + leanShiftX();

                double correctedDistance =
                        distance *
                        Math.cos(angle);

                int eh =
                        Math.max(
                                25,
                                (int)(
                                        HEIGHT *
                                        120.0 /
                                        (
                                                correctedDistance +
                                                1
                                        )
                                )
                        );

                list.add(
                        new Object[]{
                                correctedDistance,
                                sx,
                                eh,
                                enemy
                        }
                );
            }
        }

        // Far enemies first.
        list.sort(
                (a, b) ->
                        Double.compare(
                                (double)b[0],
                                (double)a[0]
                        )
        );

        for (Object[] item : list) {

            drawOneEnemy(
                    g,
                    (double)item[0],
                    (int)item[1],
                    (int)item[2],
                    (Enemy)item[3]
            );
        }
    }
    public void drawOneEnemy(
            Graphics2D g,
            double distance,
            int screenX,
            int ignoredHeight,
            Enemy enemy
    ) {

        int brightness =
                Math.max(
                        65,
                        (int)(
                                230 *
                                (
                                        1 -
                                        distance /
                                        2600
                                )
                        )
                );

        if (enemy.flash > 0) {
            brightness = 255;
        }

        Color shirt = SHIRT;
        Color shirtDark = SHIRT_DARK;
        Color pants = PANTS;

        if (enemy.variant == 1) {

            shirt =
                    new Color(
                            90,
                            70,
                            55
                    );

            shirtDark =
                    new Color(
                            60,
                            45,
                            35
                    );

            pants =
                    new Color(
                            50,
                            55,
                            45
                    );
        }

        if (enemy.variant == 2) {

            shirt =
                    new Color(
                            70,
                            75,
                            95
                    );

            shirtDark =
                    new Color(
                            48,
                            52,
                            68
                    );

            pants =
                    new Color(
                            35,
                            38,
                            50
                    );
        }

        Color cSkin =
                shade(
                        enemy.flash <= 0
                                ? SKIN
                                : Color.WHITE,
                        brightness
                );

        Color cSkinShadow =
                shade(
                        SKIN_SHADOW,
                        brightness
                );

        Color cShirt =
                shade(
                        shirt,
                        brightness
                );

        Color cShirtDark =
                shade(
                        shirtDark,
                        brightness
                );

        Color cPants =
                shade(
                        pants,
                        brightness
                );

        Color cBoots =
                shade(
                        BOOTS,
                        brightness
                );

        Color cVest =
                shade(
                        VEST,
                        brightness
                );

        Color cHelmet =
                shade(
                        HELMET,
                        brightness
                );

        Color cHelmetDark =
                shade(
                        HELMET_DARK,
                        brightness
                );

        Color cWebbing = shade(new Color(38, 43, 34), brightness);
        Color cPlate = shade(new Color(49, 55, 43), brightness);
        Color cGearDark = shade(new Color(22, 25, 23), brightness);

        // ========================================================
        // PROJECTION
        // ========================================================

        /*
         * Important fix:
         *
         * The original code used the wall projection to determine
         * the enemy's feet. That caused the enemies to appear to
         * float.
         *
         * Here the feet are consistently placed on the floor plane.
         */

        int horizon = (int)cameraHorizon();

        // Same calibrated projection as walls: enemies stand on the floor
        // (feet at wall bottom) and are ~52% of wall height - roughly a
        // 6ft person vs. a 10-11ft wall. Doors use 0.68 of wall height,
        // so people read smaller than doorways like in real life.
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
                horizon +
                (int)(
                        wallH / 2.0
                );

        AffineTransform enemyTransform = g.getTransform();
        if (enemy.dead) {
            double fall = Math.min(1, enemy.deathT * 2.2);
            g.rotate(
                    enemy.ragdollAngle * fall,
                    screenX,
                    feetY
            );
        }

        int bodyH =
                Math.max(
                        24,
                        (int)(
                                projectedHeight
                        )
                );

        int bodyW =
                Math.max(
                        16,
                        bodyH / 2
                );

        int legH =
                (int)(
                        bodyH * 0.45
                );

        int torsoH =
                bodyH - legH;

        int bodyY =
                feetY -
                bodyH;

        int hipY =
                bodyY +
                torsoH;

        double speed01 = Math.max(0, Math.min(1,
                Math.hypot(enemy.vx, enemy.vy) / 120.0));
        // Idle breathing when still, bigger leg swings when moving.
        double breathe = Math.sin(timeNow * 2.2) * bodyH * 0.008;
        double walk =
                Math.sin(
                        enemy.walk
                ) *
                (
                        bodyH *
                        (0.008 + 0.035 * speed01)
                );

        int stepL =
                (int)(
                        walk *
                        0.9
                );

        int stepR =
                (int)(
                        -walk *
                        0.9
                );
        // Vertical bob: rises on each step, settles when idle.
        int enemyBobY = (int)(Math.abs(Math.cos(enemy.walk)) * bodyH * 0.02
                * speed01 + breathe);
        bodyY -= enemyBobY;
        hipY -= enemyBobY;
        feetY -= enemyBobY / 2;

        int slices =
                Math.max(
                        8,
                        bodyW / 3
                );

        int stripW =
                Math.max(
                        2,
                        bodyW / slices + 1
                );

        int legW =
                Math.max(
                        3,
                        stripW * 2
                );

        int legLX =
                screenX -
                bodyW / 4;

        int legRX =
                screenX +
                bodyW / 4;

        // ========================================================
        // LEGS
        // ========================================================

        if (!occluded(
                legLX,
                distance
        )) {

            g.setColor(cPants);

            g.setStroke(
                    new BasicStroke(
                            legW,
                            BasicStroke.CAP_BUTT,
                            BasicStroke.JOIN_BEVEL
                    )
            );

            g.drawLine(
                    legLX,
                    hipY,
                    legLX +
                    stepL / 2,
                    feetY - 6
            );
        }

        if (!occluded(
                legRX,
                distance
        )) {

            g.setColor(cPants);

            g.setStroke(
                    new BasicStroke(
                            legW,
                            BasicStroke.CAP_BUTT,
                            BasicStroke.JOIN_BEVEL
                    )
            );

            g.drawLine(
                    legRX,
                    hipY,
                    legRX +
                    stepR / 2,
                    feetY - 6
            );
        }

        // Boots.
        if (!occluded(
                legLX,
                distance
        )) {

            g.setColor(cBoots);

            g.fillRect(
                    legLX -
                    bodyW / 6 +
                    stepL / 2,
                    feetY - 8,
                    bodyW / 3,
                    7
            );
        }

        if (!occluded(
                legRX,
                distance
        )) {

            g.setColor(cBoots);

            g.fillRect(
                    legRX -
                    bodyW / 6 +
                    stepR / 2,
                    feetY - 8,
                    bodyW / 3,
                    7
            );
        }

        // Knee pads and boot toe caps break up the pipe-cleaner leg silhouette.
        g.setColor(shade(new Color(31, 34, 35), brightness));
        int kneeY = hipY + (feetY - hipY) * 2 / 3;
        if (!occluded(legLX, distance)) {
            g.fillOval(legLX - legW / 2, kneeY - legW / 2,
                    legW + 2, legW + 2);
            g.setColor(cBoots);
            g.fillRoundRect(legLX - bodyW / 6 + stepL / 2, feetY - 8,
                    bodyW / 3 + 3, 8, 3, 3);
        }
        if (!occluded(legRX, distance)) {
            g.setColor(shade(new Color(31, 34, 35), brightness));
            g.fillOval(legRX - legW / 2, kneeY - legW / 2,
                    legW + 2, legW + 2);
            g.setColor(cBoots);
            g.fillRoundRect(legRX - bodyW / 6 + stepR / 2, feetY - 8,
                    bodyW / 3 + 3, 8, 3, 3);
        }

        // Ground shadow.
        if (!enemy.dead && !occluded(
                screenX,
                distance
        )) {

            g.setColor(
                    new Color(
                            0,
                            0,
                            0,
                            70
                    )
            );

            int shadowW =
                    (int)(
                            bodyW *
                            1.1
                    );

            g.fillOval(
                    screenX -
                    shadowW / 2,
                    feetY - 7,
                    shadowW,
                    9
            );
        }

        // ========================================================
        // TORSO
        // ========================================================

        g.setStroke(
                new BasicStroke(
                        stripW,
                        BasicStroke.CAP_BUTT,
                        BasicStroke.JOIN_BEVEL
                )
        );

        for (int s = 0;
             s < slices;
             s++) {

            int sx =
                    (int)(
                            screenX -
                            bodyW / 2.0 +
                            (
                                    s +
                                    0.5
                            ) *
                            bodyW /
                            slices
                    );

            if (sx < 0 ||
                sx >= WIDTH ||
                occluded(
                        sx,
                        distance
                )) {
                continue;
            }

            g.setColor(cShirt);

            g.drawLine(
                    sx,
                    bodyY + 6,
                    sx,
                    hipY
            );
        }

        g.setStroke(
                new BasicStroke(1)
        );

        // Vest.
        int vestW =
                (int)(
                        bodyW *
                        0.55
                );

        if (!occluded(
                screenX,
                distance
        )) {

            g.setColor(cVest);

            g.fillRect(
                    screenX -
                    vestW / 2,
                    bodyY + 10,
                    vestW,
                    (int)(
                            torsoH *
                            0.55
                    )
            );

            // Plate carrier: webbing rows, magazine pouches and a small radio
            // make the torso read as tactical kit rather than a flat shirt.
            int vestY = bodyY + 10;
            int vestH = (int)(torsoH * 0.55);
            g.setColor(cPlate);
            g.fillRoundRect(screenX - vestW / 2 + 2, vestY + 4,
                    vestW - 4, Math.max(8, vestH - 8), 5, 5);
            g.setColor(cWebbing);
            for (int row = 0; row < 3; row++) {
                int wy = vestY + 8 + row * Math.max(4, vestH / 5);
                g.fillRect(screenX - vestW / 2 + 4, wy, vestW - 8,
                        Math.max(2, bodyH / 45));
            }
            int pouchW = Math.max(4, vestW / 4);
            int pouchH = Math.max(6, vestH / 3);
            g.setColor(cGearDark);
            for (int pouch = -1; pouch <= 1; pouch++) {
                int px = screenX + pouch * (pouchW + 2) - pouchW / 2;
                g.fillRoundRect(px, vestY + vestH / 2, pouchW, pouchH, 3, 3);
                g.setColor(cWebbing);
                g.fillRect(px + 1, vestY + vestH / 2 + 2, pouchW - 2,
                        Math.max(1, bodyH / 55));
                g.setColor(cGearDark);
            }
            // Radio sits on the shoulder with an antenna that moves as one
            // piece of the body, avoiding the old "floating accessory" look.
            g.fillRoundRect(screenX + vestW / 2 - 4, vestY + 4,
                    Math.max(4, bodyW / 8), Math.max(8, bodyH / 9), 3, 3);
            g.setStroke(new BasicStroke(Math.max(1, bodyW / 32)));
            g.drawLine(screenX + vestW / 2, vestY + 4,
                    screenX + vestW / 2 + bodyW / 10, vestY - bodyH / 12);
            g.setStroke(new BasicStroke(1));
        }

        // ========================================================
        // ARMS / GUN
        // ========================================================

        int armY =
                bodyY + 18;

        double raise =
                Math.max(
                        0,
                        Math.min(
                                1,
                                enemy.raise
                        )
                );

        int gunBackX =
                screenX + 2;

        int gunBackY =
                (int)(
                        armY +
                        12 -
                        raise * 13
                );

        int gunLen =
                Math.max(
                        26,
                        (int)(
                                bodyW *
                                1.15
                        )
                );

        int gunTipX =
                gunBackX +
                gunLen;

        int gunTipY =
                gunBackY - 3;

        int gunW =
                Math.max(
                        4,
                        bodyW / 5
                );

        Color cGun =
                shade(
                        GUNMETAL,
                        brightness
                );

        Color cGunLight =
                shade(
                        GUNMETAL_LIGHT,
                        brightness
                );

        Color cWood =
                shade(
                        WOOD,
                        brightness
                );

        g.setStroke(
                new BasicStroke(
                        Math.max(
                                3,
                                gunW - 1
                        )
                )
        );

        g.setColor(
                shade(
                        WOOD_DARK,
                        brightness
                )
        );

        segLine(
                g,
                gunBackX - bodyW / 3,
                gunBackY + 3,
                gunBackX + 2,
                gunBackY + 1,
                distance
        );

        g.setStroke(
                new BasicStroke(
                        gunW + 1
                )
        );

        g.setColor(cGun);

        segLine(
                g,
                gunBackX,
                gunBackY,
                gunBackX +
                (int)(
                        gunLen * 0.55
                ),
                gunBackY - 2,
                distance
        );

        g.setStroke(
                new BasicStroke(
                        Math.max(
                                2,
                                gunW / 2
                        )
                )
        );

        g.setColor(cGunLight);

        segLine(
                g,
                gunBackX,
                gunBackY -
                gunW / 2 -
                1,
                gunBackX +
                (int)(
                        gunLen * 0.55
                ),
                gunBackY -
                2 -
                gunW / 2 -
                1,
                distance
        );

        g.setStroke(
                new BasicStroke(
                        gunW
                )
        );

        g.setColor(cWood);

        segLine(
                g,
                gunBackX +
                (int)(
                        gunLen * 0.55
                ),
                gunBackY - 2,
                gunBackX +
                (int)(
                        gunLen * 0.8
                ),
                gunBackY - 3,
                distance
        );

        g.setStroke(
                new BasicStroke(
                        Math.max(
                                2,
                                gunW - 1
                        )
                )
        );

        g.setColor(cGun);

        segLine(
                g,
                gunBackX +
                (int)(
                        gunLen * 0.8
                ),
                gunBackY - 3,
                gunTipX,
                gunTipY,
                distance
        );

        // Arms.
        g.setStroke(
                new BasicStroke(
                        Math.max(
                                3,
                                bodyW / 6
                        )
                )
        );

        g.setColor(cShirtDark);

        segLine(
                g,
                screenX -
                bodyW / 2,
                armY +
                (int)(
                        (1 - raise) * 8
                ),
                gunBackX +
                (int)(
                        gunLen * 0.3
                ),
                gunBackY + 2,
                distance
        );

        segLine(
                g,
                screenX +
                bodyW / 2,
                armY +
                (int)(
                        (1 - raise) * 6
                ),
                gunBackX +
                (int)(
                        gunLen * 0.55
                ),
                gunBackY + 1,
                distance
        );

        // Hands.
        g.setColor(cSkin);

        if (!occluded(
                gunBackX +
                (int)(
                        gunLen * 0.3
                ),
                distance
        )) {

            g.fillOval(
                    gunBackX +
                    (int)(
                            gunLen * 0.3
                    ) - 3,
                    gunBackY - 2,
                    7,
                    7
            );
        }

        if (!occluded(
                gunBackX +
                (int)(
                        gunLen * 0.55
                ),
                distance
        )) {

            g.fillOval(
                    gunBackX +
                    (int)(
                            gunLen * 0.55
                    ) - 3,
                    gunBackY - 3,
                    7,
                    7
            );
        }

        // ========================================================
        // MUZZLE FLASH
        // ========================================================

        if (enemy.muzzleT > 0 &&
            gunTipX >= 0 &&
            gunTipX < WIDTH &&
            !occluded(
                    gunTipX,
                    distance
            )) {

            int flashSize =
                    Math.max(
                            5,
                            gunW + 5
                    );

            g.setColor(
                    TRACER_GLOW
            );

            g.fillOval(
                    gunTipX - 2,
                    gunTipY -
                    flashSize / 2,
                    flashSize + 6,
                    flashSize
            );

            g.setColor(
                    TRACER_CORE
            );

            g.fillOval(
                    gunTipX + 1,
                    gunTipY -
                    flashSize / 4,
                    flashSize,
                    flashSize / 2 + 2
            );
        }

        // ========================================================
        // HEAD
        // ========================================================

        g.setStroke(
                new BasicStroke(1)
        );

        int headR =
                Math.max(
                        9,
                        bodyH / 7
                );

        int headY =
                bodyY -
                headR +
                4;

        for (int hx =
                     screenX - headR;
             hx <= screenX + headR;
             hx += 2) {

            if (hx < 0 ||
                hx >= WIDTH ||
                occluded(
                        hx,
                        distance
                )) {
                continue;
            }

            double hd =
                    Math.abs(
                            hx - screenX
                    ) /
                    (double)Math.max(
                            1,
                            headR
                    );

            if (hd > 1) {
                continue;
            }

            int half =
                    (int)(
                            headR *
                            Math.sqrt(
                                    1 -
                                    hd * hd
                            )
                    );

            g.setColor(cSkin);

            g.drawLine(
                    hx,
                    headY - half,
                    hx,
                    headY + half
            );

            g.setColor(cHelmet);

            g.drawLine(
                    hx,
                    headY - headR - 1,
                    hx,
                    headY - 2
            );
        }

        if (!occluded(
                screenX,
                distance
        )) {

            // Neck.
            g.setColor(cSkinShadow);

            g.fillRect(
                    screenX -
                    headR / 3,
                    headY +
                    headR - 4,
                    headR * 2 / 3,
                    6
            );

            // Helmet brim and mounting plate.
            g.setColor(cHelmetDark);

            g.drawLine(
                    screenX - headR,
                    headY - 2,
                    screenX + headR,
                    headY - 2
            );

            g.fillRoundRect(screenX - headR / 5, headY - headR - 2,
                    Math.max(3, headR * 2 / 5), Math.max(3, headR / 3), 3, 3);

            // Dark ballistic goggles and a lower face wrap avoid the cartoon
            // white eyes while giving the character a readable focal point.
            int goggleW = Math.max(8, headR * 2 - 2);
            int goggleH = Math.max(4, headR / 2);
            g.setColor(shade(new Color(12, 20, 23), brightness));
            g.fillRoundRect(screenX - goggleW / 2, headY - goggleH / 2,
                    goggleW, goggleH, goggleH / 2, goggleH / 2);
            g.setColor(shade(new Color(82, 124, 130), brightness));
            g.fillRoundRect(screenX - goggleW / 2 + 2, headY - goggleH / 2 + 1,
                    Math.max(3, goggleW - 4), Math.max(2, goggleH / 2), 3, 3);
            g.setColor(cHelmetDark);
            g.fillRoundRect(screenX - headR, headY + headR / 3,
                    headR * 2, Math.max(4, headR / 2), 3, 3);
            // Ear protection cups at the edge of the helmet.
            g.fillOval(screenX - headR - 3, headY - 2, Math.max(4, headR / 2),
                    Math.max(6, headR));
            g.fillOval(screenX + headR - 1, headY - 2, Math.max(4, headR / 2),
                    Math.max(6, headR));
        }

        g.setTransform(enemyTransform);
    }
    // ============================================================
    // SEGMENTED LINE FOR OCCLUSION
    // ============================================================

    public void segLine(
            Graphics2D g,
            int x0,
            int y0,
            int x1,
            int y1,
            double distance
    ) {

        int steps =
                Math.max(
                        1,
                        Math.abs(
                                x1 - x0
                        ) / 4
                );

        int px = x0;
        int py = y0;

        for (int i = 1;
             i <= steps;
             i++) {

            int nx =
                    x0 +
                    (
                            x1 - x0
                    ) *
                    i /
                    steps;

            int ny =
                    y0 +
                    (
                            y1 - y0
                    ) *
                    i /
                    steps;

            int mid =
                    (px + nx) / 2;

            if (mid >= 0 &&
                mid < WIDTH &&
                !occluded(
                        mid,
                        distance
                )) {

                g.drawLine(
                        px,
                        py,
                        nx,
                        ny
                );
            }

            px = nx;
            py = ny;
        }
    }
    public GameActorRender() {
    }
}