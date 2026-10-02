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

public abstract class GameFx extends GameBase {

    protected static void playTone(
            double frequency,
            int durationMs,
            double volume
    ) {
        new Thread(() -> {
            try {
                float sampleRate = 44100f;

                AudioFormat format =
                        new AudioFormat(
                                sampleRate,
                                16,
                                1,
                                true,
                                false
                        );

                SourceDataLine line =
                        AudioSystem.getSourceDataLine(format);

                line.open(format);
                line.start();

                int samples =
                        (int)(
                                durationMs *
                                sampleRate /
                                1000.0
                        );

                byte[] data =
                        new byte[samples * 2];

                Random r = new Random();

                for (int i = 0; i < samples; i++) {

                    double t =
                            i / sampleRate;

                    double progress =
                            i /
                            (double)Math.max(
                                    1,
                                    samples - 1
                            );

                    double envelope =
                            Math.exp(
                                    -progress * 7.0
                            );

                    double wave =
                            Math.sin(
                                    2 *
                                    Math.PI *
                                    frequency *
                                    t
                            );

                    // Lower harmonic.
                    wave +=
                            0.45 *
                            Math.sin(
                                    2 *
                                    Math.PI *
                                    frequency *
                                    0.47 *
                                    t
                            );

                    // High-frequency crack.
                    wave +=
                            0.20 *
                            Math.sin(
                                    2 *
                                    Math.PI *
                                    frequency *
                                    2.8 *
                                    t
                            );

                    // Small amount of noise at the beginning.
                    wave +=
                            (r.nextDouble() * 2.0 - 1.0)
                            *
                            0.18
                            *
                            Math.exp(
                                    -progress * 18.0
                            );

                    wave *=
                            envelope *
                            volume;

                    wave =
                            Math.max(
                                    -1.0,
                                    Math.min(
                                            1.0,
                                            wave
                                    )
                            );

                    short sample =
                            (short)(
                                    wave * 32767
                            );

                    data[i * 2] =
                            (byte)(
                                    sample & 0xff
                            );

                    data[i * 2 + 1] =
                            (byte)(
                                    (sample >> 8) &
                                    0xff
                            );
                }

                line.write(
                        data,
                        0,
                        data.length
                );

                line.drain();
                line.stop();
                line.close();

            } catch (Exception ignored) {
            }
        }, "game-sound").start();
    }
    protected void gunSound() {

        if (audioManager != null && audioManager.hasSound("gunshot")) {
            audioManager.playGunshot();
        } else {
            // Fallback to synthesized tone if audio files not available
            playTone(
                    52 + rand.nextDouble() * 12,
                    155,
                    1.0
            );

            new Thread(() -> {

                try {
                    Thread.sleep(8);
                } catch (InterruptedException ignored) {
                }

                playTone(
                        1800 + rand.nextDouble() * 500,
                        30,
                        0.58
                );

                playTone(320 + rand.nextDouble() * 80, 95, 0.22);

            }, "gun-crack").start();
        }
    }
    protected void secondarySound() {
        playTone(125 + rand.nextDouble() * 18, 85, 0.72);

        new Thread(() -> {
            try {
                Thread.sleep(5);
            } catch (InterruptedException ignored) {
            }

            playTone(2200 + rand.nextDouble() * 400, 24, 0.35);
        }, "secondary-crack").start();
    }
    protected void hitSound() {

        playTone(
                430,
                45,
                0.22
        );
    }
    protected void enemyShotSound() {

        playTone(
                105 + rand.nextDouble() * 20,
                95,
                0.25
        );
    }
    protected void clickSound() {

        playTone(
                1200,
                25,
                0.18
        );
    }
    protected void kickSound() {

        playTone(
                70 + rand.nextDouble() * 15,
                160,
                0.9
        );

        new Thread(() -> {

            try {
                Thread.sleep(30);
            } catch (InterruptedException ignored) {
            }

            playTone(300 + rand.nextDouble() * 60, 90, 0.35);

        }, "kick-thud").start();
    }
    protected void reloadSound() {
        if (audioManager != null && audioManager.hasSound("reload")) {
            audioManager.playReload();
            return;
        }

        playTone(620, 55, 0.22);
        new Thread(() -> {
            try {
                Thread.sleep(180);
            } catch (InterruptedException ignored) {
                Thread.currentThread().interrupt();
            }
            playTone(920, 75, 0.25);
            try {
                Thread.sleep(220);
            } catch (InterruptedException ignored) {
                Thread.currentThread().interrupt();
            }
            playTone(420, 110, 0.3);
        }, "reload-sound").start();
    }

    public void applyVignette() {

        if (vigAlpha == null) {
            vigBack = ((java.awt.image.DataBufferInt)
                    back.getRaster().getDataBuffer()).getData();
            vigAlpha = new int[HEIGHT][WIDTH];
            vigLeft = new int[HEIGHT];
            vigRight = new int[HEIGHT];

            for (int y = 0; y < HEIGHT; y++) {
                int left = 0;
                int right = WIDTH;
                for (int x = 0; x < WIDTH; x++) {
                    double nx = (x - WIDTH / 2.0) / (WIDTH / 2.0);
                    double ny = (y - HEIGHT / 2.0) / (HEIGHT / 2.0);
                    double r = Math.sqrt(nx * nx + ny * ny);
                    double t = (r - 0.62) / (1.38 - 0.62);
                    t = t < 0 ? 0 : (t > 1 ? 1 : t);
                    t = t * t * (3 - 2 * t);
                    int a = (int)(t * 120);
                    vigAlpha[y][x] = 255 - a;
                    if (a == 0) {
                        if (left == x) {
                            left = x + 1;
                        }
                    } else if (x > left && right == WIDTH) {
                        right = x;
                    }
                }
                vigLeft[y] = left;
                vigRight[y] = right;
            }
        }

        final int[] px = vigBack;

        for (int y = 0; y < HEIGHT; y++) {
            int row = y * WIDTH;
            int[] al = vigAlpha[y];
            int l = vigLeft[y];
            int r = vigRight[y];
            for (int x = 0; x < l; x++) {
                px[row + x] = darken(px[row + x], al[x]);
            }
            for (int x = Math.max(l, r); x < WIDTH; x++) {
                px[row + x] = darken(px[row + x], al[x]);
            }
        }
    }
    // Very restrained film response: cooler shadows, gently compressed
    // highlights and microscopic sensor grain. It runs before the HUD so UI
    // stays razor-sharp rather than looking like it was printed on the lens.
    public void applyCinematicGrade() {
        final int[] px = ((java.awt.image.DataBufferInt)
                back.getRaster().getDataBuffer()).getData();
        int frameSalt = (int)(timeNow * 60.0);
        for (int y = 0; y < HEIGHT; y++) {
            int row = y * WIDTH;
            boolean scanline = (y & 3) == 0;
            for (int x = 0; x < WIDTH; x++) {
                int c = px[row + x];
                int r = (c >> 16) & 255;
                int g = (c >> 8) & 255;
                int b = c & 255;
                int luma = (r * 54 + g * 183 + b * 19) >> 8;
                // Teal in shadows, warm lights. Keep the effect subtle.
                if (luma < 92) {
                    b = Math.min(255, b + (92 - luma) / 7 + 2);
                    g = Math.min(255, g + (92 - luma) / 12);
                    r = Math.max(0, r - (92 - luma) / 18);
                } else if (luma > 160) {
                    r = Math.min(255, r + (luma - 160) / 10 + 2);
                    g = Math.min(255, g + (luma - 160) / 22);
                }
                int grain = ((materialNoise(x + frameSalt * 17,
                        y - frameSalt * 11) >>> 29) & 7) - 3;
                if (scanline) grain--;
                r = clamp(r + grain);
                g = clamp(g + grain);
                b = clamp(b + grain);
                px[row + x] = (r << 16) | (g << 8) | b;
            }
        }
    }
    public void loadVisualAssets() {
        try {
            wallTexture = ImageIO.read(new File("assets/concrete-wall-photoreal.png"));
            wallTextureW = wallTexture.getWidth();
            wallTextureH = wallTexture.getHeight();
            wallTexturePx = wallTexture.getRGB(0, 0, wallTextureW, wallTextureH,
                    null, 0, wallTextureW);
            floorTexture = ImageIO.read(new File("assets/concrete-floor-photoreal.png"));
            floorTextureW = floorTexture.getWidth();
            floorTextureH = floorTexture.getHeight();
            floorTexturePx = floorTexture.getRGB(0, 0, floorTextureW, floorTextureH,
                    null, 0, floorTextureW);
        } catch (Exception ignored) {
            // The procedural material remains a reliable no-asset fallback.
            wallTexture = null;
            wallTexturePx = null;
            floorTexture = null;
            floorTexturePx = null;
        }
    }
    public int texturedWallRgb(int texU, int texV, double lit, double fog,
                         boolean highlight, boolean shadow) {
        int src = wallTexturePx[texV * wallTextureW + texU];
        double keep = 1.0 - fog * 0.58;
        int r = (int)(((src >> 16) & 255) * lit * keep + 12 * (1 - keep));
        int g = (int)(((src >> 8) & 255) * lit * keep + 17 * (1 - keep));
        int b = (int)((src & 255) * lit * keep + 22 * (1 - keep));
        if (highlight) { r += 18; g += 17; b += 12; }
        if (shadow) { r = r * 62 / 100; g = g * 62 / 100; b = b * 62 / 100; }
        return (clamp(r) << 16) | (clamp(g) << 8) | clamp(b);
    }
    public void renderGroundAndCeiling(int[] px, int horizon) {
        final double left = player.angle - viewFov() * 0.5;
        final double step = viewFov() / WIDTH;
        for (int x = 0; x < WIDTH; x++) {
            double a = left + (x + 0.5) * step;
            viewDirX[x] = Math.cos(a);
            viewDirY[x] = Math.sin(a);
        }

        // Projection is calibrated to the same wall scale as the raycaster.
        // At the bottom we see close concrete; toward the horizon it fades
        // into smoke. Ceiling gets panel seams and sparse cold light panels.
        final double projection = HEIGHT * WALL_SCALE * 0.48;
        final double ex = eyeX();
        final double ey = eyeY();
        for (int y = 0; y < HEIGHT; y++) {
            int dy = y - horizon;
            boolean floor = dy >= 0;
            double distance = projection / Math.max(1.0, Math.abs(dy));
            distance = Math.min(9000.0, distance);
            int fog = (int)Math.min(170, distance * 0.038);
            int row = y * WIDTH;
            for (int x = 0; x < WIDTH; x++) {
                int wx = (int)(ex + viewDirX[x] * distance);
                int wy = (int)(ey + viewDirY[x] * distance);
                int grain = ((materialNoise(wx >> 4, wy >> 4) >>> 27) & 15) - 7;
                // 256-unit panels allow shifts/masks instead of costly div/mod
                // in this full-screen pass (and work correctly for negatives).
                int tileX = wx >> 8;
                int tileY = wy >> 8;
                int localX = wx & 255;
                int localY = wy & 255;
                boolean seam = localX < 3 || localY < 3;
                int r, g, b;
                if (floor) {
                    if (floorTexturePx != null) {
                        // World-anchored photo material: 1 texture pixel maps
                        // to half a world unit, eliminating scrolling noise.
                        int tu = Math.floorMod(wx * 2, floorTextureW);
                        int tv = Math.floorMod(wy * 2, floorTextureH);
                        int src = floorTexturePx[tv * floorTextureW + tu];
                        r = ((src >> 16) & 255) + grain / 3;
                        g = ((src >> 8) & 255) + grain / 3;
                        b = (src & 255) + grain / 3;
                    } else {
                        // Reliable fallback when assets are unavailable.
                        int stain = ((materialNoise(tileX, tileY) >>> 24) & 15) - 7;
                        r = 48 + grain + stain;
                        g = 52 + grain + stain;
                        b = 50 + grain;
                    }
                    if (seam) { r -= 12; g -= 12; b -= 11; }
                } else {
                    int panel = ((tileX + tileY) & 1) == 0 ? 2 : -2;
                    r = 30 + grain / 2 + panel;
                    g = 35 + grain / 2 + panel;
                    b = 42 + grain / 2 + panel;
                    if (seam) { r -= 9; g -= 9; b -= 7; }
                    // Recessed fluorescent fixtures, spaced far apart.
                    if (localX > 88 && localX < 152 && localY > 100 && localY < 122) {
                        r += 30; g += 38; b += 42;
                    }
                }
                // Fog heads toward a desaturated midnight blue, creating real depth.
                r = (r * (255 - fog) + 13 * fog) >> 8;
                g = (g * (255 - fog) + 17 * fog) >> 8;
                b = (b * (255 - fog) + 22 * fog) >> 8;
                px[row + x] = (clamp(r) << 16) | (clamp(g) << 8) | clamp(b);
            }
        }
    }
    // Alpha-blended 1px line straight into the pixel buffer (Graphics2D
    // alpha lines were ~1.5ms per frame for the ceiling seams alone).
    static void blendLine(int[] px, int x0, int y0, int x1, int y1,
                          int tr, int tg, int tb, int a) {
        int dx = x1 - x0;
        int dy = y1 - y0;
        int steps = Math.max(Math.abs(dx), Math.abs(dy));
        if (steps == 0) {
            return;
        }
        double sx = dx / (double)steps;
        double sy = dy / (double)steps;
        double fx = x0;
        double fy = y0;
        for (int i = 0; i <= steps; i++, fx += sx, fy += sy) {
            int x = (int)Math.round(fx);
            int y = (int)Math.round(fy);
            if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) {
                continue;
            }
            int idx = y * WIDTH + x;
            px[idx] = mixPacked(px[idx], tr, tg, tb, a);
        }
    }
    public GameFx() {
    }
}