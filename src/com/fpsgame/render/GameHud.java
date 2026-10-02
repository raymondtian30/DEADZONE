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

public abstract class GameHud extends GameGunRender {

    // ============================================================
    // HUD
    // ============================================================

    public void drawHUD(
            Graphics2D g
    ) {

        Font hudFont = new Font("SansSerif", Font.BOLD, 17);
        Font smallFont = new Font("SansSerif", Font.PLAIN, 13);
        Font bigFont = new Font("SansSerif", Font.BOLD, 44);

        g.setFont(hudFont);

        // ---------- top-center compass strip (less minimap reliance)
        String[] dirs = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        double heading = -player.angle;
        while (heading < 0) {
            heading += Math.PI * 2;
        }
        while (heading >= Math.PI * 2) {
            heading -= Math.PI * 2;
        }
        int compassW = 300;
        int compassX = WIDTH / 2 - compassW / 2;
        int compassY = 10;

        g.setColor(new Color(0, 0, 0, 120));
        g.fillRoundRect(compassX - 10, compassY, compassW + 20, 34, 12, 12);

        g.setColor(new Color(255, 255, 255, 90));
        g.drawRoundRect(compassX - 10, compassY, compassW + 20, 34, 12, 12);

        // Tick every 15 deg, label cardinals.
        for (int deg = 0; deg < 360; deg += 15) {
            double rad = Math.toRadians(deg);
            double rel = rad - heading;
            while (rel > Math.PI) {
                rel -= Math.PI * 2;
            }
            while (rel < -Math.PI) {
                rel += Math.PI * 2;
            }
            // Only show ~ +/- 60 deg window.
            if (Math.abs(rel) > Math.PI / 3) {
                continue;
            }

            int tx = WIDTH / 2 + (int)(rel / (Math.PI / 3) * (compassW / 2));
            boolean cardinal = deg % 90 == 0;

            g.setColor(cardinal ? Color.WHITE : new Color(255, 255, 255, 120));
            g.fillRect(tx, compassY + (cardinal ? 6 : 12), 2, cardinal ? 10 : 6);

            if (cardinal) {
                String label = dirs[deg / 45];
                int lw = g.getFontMetrics().stringWidth(label);
                g.drawString(label, tx - lw / 2, compassY + 28);
            }
        }

        // Center caret.
        g.setColor(YELLOW);
        g.fillPolygon(
                new int[]{WIDTH / 2 - 5, WIDTH / 2 + 5, WIDTH / 2},
                new int[]{compassY + 2, compassY + 2, compassY + 9},
                3
        );

        // ---------- crosshair (clean dot + ticks)
        int cx = WIDTH / 2;
        int cy = HEIGHT / 2;

        double gap = (8 + muzzle * 30 + recoil * 0.8) * (1 - ads01 * 0.6);
        int spread = (int)Math.min(26, gap);

        // Aiming: draw a scope ring instead of the hip crosshair.
        if (ads01 > 0.6) {
            int scopeR = (int)(Math.min(WIDTH, HEIGHT) * 0.42);

            g.setColor(SCOPE_BLACK);
            g.fillRect(0, 0, WIDTH, cy - scopeR);
            g.fillRect(0, cy + scopeR, WIDTH, HEIGHT - (cy + scopeR));
            g.fillRect(0, cy - scopeR, cx - scopeR, scopeR * 2);
            g.fillRect(cx + scopeR, cy - scopeR, WIDTH - (cx + scopeR), scopeR * 2);

            g.setColor(new Color(0, 0, 0, 220));
            g.setStroke(new BasicStroke(10));
            g.drawOval(cx - scopeR, cy - scopeR, scopeR * 2, scopeR * 2);

            g.setColor(new Color(20, 20, 24));
            g.setStroke(new BasicStroke(3));
            g.drawOval(cx - scopeR, cy - scopeR, scopeR * 2, scopeR * 2);

            g.setColor(new Color(230, 230, 230, 230));
            g.setStroke(new BasicStroke(2));
            g.drawLine(cx - scopeR, cy, cx + scopeR, cy);
            g.drawLine(cx, cy - scopeR, cx, cy + scopeR);
            g.fillOval(cx - 2, cy - 2, 4, 4);

            g.setColor(new Color(230, 230, 230, 120));
            g.drawOval(cx - scopeR / 2, cy - scopeR / 2, scopeR, scopeR);
            g.setStroke(new BasicStroke(1));
        } else {

        g.setColor(new Color(0, 0, 0, 140));
        g.setStroke(new BasicStroke(4, 1, 1));
        g.drawLine(cx - spread - 9, cy, cx - spread, cy);
        g.drawLine(cx + spread, cy, cx + spread + 9, cy);
        g.drawLine(cx, cy - spread - 9, cx, cy - spread);
        g.drawLine(cx, cy + spread, cx, cy + spread + 9);

        g.setColor(crossCol);
        g.setStroke(new BasicStroke(2, 1, 1));
        g.drawLine(cx - spread - 9, cy, cx - spread, cy);
        g.drawLine(cx + spread, cy, cx + spread + 9, cy);
        g.drawLine(cx, cy - spread - 9, cx, cy - spread);
        g.drawLine(cx, cy + spread, cx, cy + spread + 9);

        g.fillOval(cx - 2, cy - 2, 4, 4);
        g.setStroke(new BasicStroke(1));
        }

        if (!hudMsg.isEmpty()) {
            g.setFont(hudFont);
            int mw = g.getFontMetrics().stringWidth(hudMsg);
            g.setColor(new Color(0, 0, 0, 130));
            g.fillRoundRect(cx - mw / 2 - 10, cy + 26, mw + 20, 26, 13, 13);
            g.setColor(Color.WHITE);
            g.drawString(hudMsg, cx - mw / 2, cy + 44);
        }

        if (crossCol == YELLOW) {
            g.setColor(YELLOW);
            g.setStroke(new BasicStroke(3));
            int h = spread + 12;
            g.drawLine(cx - h, cy - h, cx - h + 7, cy - h + 7);
            g.drawLine(cx + h, cy - h, cx + h - 7, cy - h + 7);
            g.drawLine(cx - h, cy + h, cx - h + 7, cy + h - 7);
            g.drawLine(cx + h, cy + h, cx + h - 7, cy + h - 7);
            g.setStroke(new BasicStroke(1));
        }

        // Hide the hip-fire viewmodel while scoped: the gun is "at
        // your eye", so only the scope ring + crosshair remain.
        if (ads01 < 0.6 && !thirdPerson) {
            AffineTransform gunLeanTransform = g.getTransform();
            g.translate(leanShiftX() * 0.35, 0);
            drawGun(g);
            g.setTransform(gunLeanTransform);
        }

        drawStatusCard(g, hudFont, smallFont, bigFont);
        drawMinimap(g);

        // Death screen.
        if (player.health <= 0) {

            g.setColor(
                    new Color(
                            0,
                            0,
                            0,
                            120
                    )
            );

            g.fillRect(
                    0,
                    0,
                    WIDTH,
                    HEIGHT
            );

            g.setFont(
                    new Font(
                            "SansSerif",
                            Font.BOLD,
                            48
                    )
            );

            g.setColor(RED);

            String text =
                    "YOU DIED";

            int textWidth =
                    g.getFontMetrics()
                            .stringWidth(text);

            g.drawString(
                    text,
                    WIDTH / 2 -
                    textWidth / 2,
                    HEIGHT / 2
            );

            g.setFont(
                    new Font(
                            "SansSerif",
                            Font.PLAIN,
                            22
                    )
            );

            g.setColor(Color.WHITE);

            String hint =
                    "Press ESC to quit";

            int hintWidth =
                    g.getFontMetrics()
                            .stringWidth(hint);

            g.drawString(
                    hint,
                    WIDTH / 2 -
                    hintWidth / 2,
                    HEIGHT / 2 + 45
            );
        }

        // Damage vignette.
        if (player.health < 55 && player.health > 0) {
            float a = (float)Math.min(0.40, (55 - player.health) / 55.0 * 0.40);
            g.setColor(new Color(200, 20, 20, (int)(a * 255)));
            g.setStroke(new BasicStroke(46));
            g.drawRect(23, 23, WIDTH - 46, HEIGHT - 46);
            g.setStroke(new BasicStroke(1));
        }

        // Controls hint (single dim line).
        g.setFont(smallFont);
        g.setColor(new Color(255, 255, 255, 110));
        g.drawString(
                "1/2 Weapon   3 Camera   V Fire   F Kick   R Reload   Q/E Lean   M Map   N New Map",
                14,
                HEIGHT - 14
        );
    }
    public void drawStatusCard(
            Graphics2D g,
            Font hudFont,
            Font smallFont,
            Font bigFont
    ) {

        int magNow = player.weapon == 0 ? player.mag : player.secondaryMag;
        int magSizeNow = player.weapon == 0
                ? player.magSize
                : player.secondaryMagSize;
        int reserveNow = player.weapon == 0
                ? player.reserve
                : player.secondaryReserve;

        int cardX = 14;
        int cardW = 250;
        int cardH = player.reloading ? 134 : 120;
        int cardY = HEIGHT - cardH - 40;

        g.setColor(new Color(0, 0, 0, 120));
        g.fillRoundRect(cardX, cardY, cardW, cardH, 12, 12);
        g.setColor(new Color(255, 255, 255, 60));
        g.drawRoundRect(cardX, cardY, cardW, cardH, 12, 12);

        g.setFont(smallFont);
        g.setColor(new Color(255, 255, 255, 200));

        String weaponName = player.weapon == 0 ? "RIFLE" : "PISTOL";
        String modeName = player.weapon == 0
                ? FIRE_MODE_NAMES[player.fireMode]
                : "SEMI";

        g.drawString(weaponName + "  -  " + modeName, cardX + 14, cardY + 20);

        g.setFont(bigFont);
        g.setColor(Color.WHITE);
        g.drawString(magNow + " / " + reserveNow, cardX + 12, cardY + 62);

        int pips = Math.min(magSizeNow, 30);
        int pipW = Math.max(3, (cardW - 28) / Math.max(1, pips));

        for (int i = 0; i < pips; i++) {
            g.setColor(i < magNow ? YELLOW : new Color(255, 255, 255, 40));
            g.fillRect(cardX + 14 + i * pipW, cardY + 72, pipW - 2, 6);
        }

        // Health: label sits clearly above its own bar.
        int hpBarY = cardY + 102;
        g.setColor(new Color(255, 255, 255, 40));
        g.fillRoundRect(cardX + 14, hpBarY, cardW - 28, 9, 5, 5);

        Color hpCol = player.health >= 60 ? GREEN
                : player.health >= 30 ? YELLOW : RED;

        int hpW = (int)((cardW - 28) * Math.max(0, player.health) / 100.0);
        g.setColor(hpCol);
        g.fillRoundRect(cardX + 14, hpBarY, hpW, 9, 5, 5);

        g.setFont(smallFont);
        g.setColor(Color.WHITE);
        g.drawString("HP " + (int)player.health, cardX + 14, hpBarY - 5);

        if (player.reloading) {
            int barW = cardW - 28;
            int filled = (int)(barW * Math.min(
                    1, player.reloadT / Player.RELOAD_TIME));
            g.setColor(Color.DARK_GRAY);
            g.fillRect(cardX + 14, cardY + cardH - 12, barW, 5);
            g.setColor(YELLOW);
            g.fillRect(cardX + 14, cardY + cardH - 12, filled, 5);
        } else if (magNow == 0) {
            g.setFont(hudFont);
            g.setColor(YELLOW);
            g.drawString("PRESS R", cardX + 130, cardY + 22);
        }

        // Score chip bottom-right (quiet, out of the way).
        String scoreText = "SCORE " + player.score;
        int sw = smallFont.getSize() + g.getFontMetrics(smallFont)
                .stringWidth(scoreText);
        int chipX = WIDTH - sw - 34;
        int chipY = HEIGHT - 74;

        g.setColor(new Color(0, 0, 0, 120));
        g.fillRoundRect(chipX, chipY, sw + 20, 26, 13, 13);
        g.setFont(smallFont);
        g.setColor(Color.WHITE);
        g.drawString(scoreText, chipX + 10, chipY + 18);
    }
    // ============================================================
    // MINIMAP
    // ============================================================

    public void drawMinimap(
            Graphics2D g
    ) {

        int mapWidth = 148;
        int mapHeight = 118;

        int mapX = WIDTH - mapWidth - 16;
        int mapY = 54;

        double scaleX =
                mapWidth /
                (double)MAP_W;

        double scaleY =
                mapHeight /
                (double)MAP_H;

        if (showBigMap) {
            drawBigMap(g);
        }

        g.setColor(
                new Color(
                        10,
                        12,
                        14,
                        165
                )
        );

        g.fillRoundRect(
                mapX,
                mapY,
                mapWidth,
                mapHeight,
                12,
                12
        );

        g.setColor(
                new Color(255, 255, 255, 70)
        );

        g.drawRoundRect(
                mapX,
                mapY,
                mapWidth,
                mapHeight,
                12,
                12
        );

        g.setColor(
                new Color(
                        120,
                        120,
                        120,
                        200
                )
        );

        for (Rectangle wall : walls) {

            g.fillRect(
                    mapX +
                    (int)(
                            wall.x *
                            scaleX
                    ),

                    mapY +
                    (int)(
                            wall.y *
                            scaleY
                    ),

                    Math.max(
                            1,
                            (int)(
                                    wall.width *
                                    scaleX
                            )
                    ),

                    Math.max(
                            1,
                            (int)(
                                    wall.height *
                                    scaleY
                            )
                    )
            );
        }

        // Doors (brown ticks).
        g.setColor(DOOR_LIGHT);

        for (Door door : doors) {
            Rectangle r = door.rect();

            g.fillRect(
                    mapX + (int)(r.x * scaleX),
                    mapY + (int)(r.y * scaleY),
                    Math.max(2, (int)(r.width * scaleX)),
                    Math.max(2, (int)(r.height * scaleY))
            );
        }

        // Gunfire pings only (no constant enemy dots) + "M" hint.
        for (Ping ping : pings) {
            float a = (float)Math.max(0, 1 - ping.age / PING_LIFE);

            g.setColor(new Color(255, 80, 60, (int)(a * 230)));

            g.fillOval(
                    mapX + (int)(ping.x * scaleX) - 3,
                    mapY + (int)(ping.y * scaleY) - 3,
                    6,
                    6
            );
        }

        g.setColor(new Color(255, 255, 255, 120));
        g.setFont(new Font("SansSerif", Font.PLAIN, 11));
        g.drawString("M", mapX + mapWidth - 13, mapY + 14);

        // Player.
        int px =
                mapX +
                (int)(
                        player.x *
                        scaleX
                );

        int py =
                mapY +
                (int)(
                        player.y *
                        scaleY
                );

        g.setColor(GREEN);

        g.fillOval(
                px - 4,
                py - 4,
                8,
                8
        );

        g.setColor(BLUE);

        g.drawLine(
                px,
                py,
                px +
                (int)(
                        Math.cos(
                                player.angle
                        ) * 20
                ),
                py +
                (int)(
                        Math.sin(
                                player.angle
                        ) * 20
                )
        );
    }
    // Full map overlay (M toggles). Same dots as minimap, bigger.
    public void drawBigMap(
            Graphics2D g
    ) {

        int w = 460;
        int h = 370;
        int x = WIDTH / 2 - w / 2;
        int y = HEIGHT / 2 - h / 2;

        double sx = w / (double)MAP_W;
        double sy = h / (double)MAP_H;

        g.setColor(new Color(5, 6, 8, 200));
        g.fillRoundRect(x, y, w, h, 16, 16);
        g.setColor(new Color(255, 255, 255, 90));
        g.drawRoundRect(x, y, w, h, 16, 16);

        g.setColor(new Color(150, 150, 150, 220));

        for (Rectangle wall : walls) {
            g.fillRect(
                    x + (int)(wall.x * sx),
                    y + (int)(wall.y * sy),
                    Math.max(1, (int)(wall.width * sx)),
                    Math.max(1, (int)(wall.height * sy))
            );
        }

        g.setColor(DOOR_LIGHT);

        for (Door door : doors) {
            Rectangle r = door.rect();
            g.fillRect(
                    x + (int)(r.x * sx),
                    y + (int)(r.y * sy),
                    Math.max(2, (int)(r.width * sx)),
                    Math.max(2, (int)(r.height * sy))
            );
        }

        for (Ping ping : pings) {
            float a = (float)Math.max(0, 1 - ping.age / PING_LIFE);
            g.setColor(new Color(255, 80, 60, (int)(a * 230)));
            g.fillOval(
                    x + (int)(ping.x * sx) - 4,
                    y + (int)(ping.y * sy) - 4,
                    8,
                    8
            );
        }

        int px = x + (int)(player.x * sx);
        int py = y + (int)(player.y * sy);

        g.setColor(GREEN);
        g.fillOval(px - 5, py - 5, 10, 10);
        g.setColor(Color.WHITE);
        g.drawLine(
                px,
                py,
                px + (int)(Math.cos(player.angle) * 26),
                py + (int)(Math.sin(player.angle) * 26)
        );

        g.setFont(new Font("SansSerif", Font.PLAIN, 13));
        g.setColor(new Color(255, 255, 255, 160));
        g.drawString("M to close", x + 14, y + h - 12);
    }
    public GameHud() {
    }
}