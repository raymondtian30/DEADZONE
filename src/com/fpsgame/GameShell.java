package com.fpsgame;

import com.fpsgame.render.GameHud;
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

public class GameShell extends GameHud {

    public void actionPerformed(
            ActionEvent event
    ) {

        long now =
                System.nanoTime();

        double dt =
                Math.min(
                        0.05,
                        (
                                now -
                                lastNanos
                        ) /
                        1e9
                );

        lastNanos = now;

        updateGame(dt);

        // Keep the capture point centered even when the mouse is idle.
        keepLocked();

        repaint();
    }
    protected void paintComponent(
            Graphics graphics
    ) {

        // The back buffer covers the whole panel, so the background
        // clear is only needed if the window is ever stretched larger.
        if (getWidth() > WIDTH || getHeight() > HEIGHT) {
            super.paintComponent(graphics);
        }

        Graphics2D g =
                back.createGraphics();

        g.setRenderingHint(
                RenderingHints.KEY_ANTIALIASING,
                RenderingHints.VALUE_ANTIALIAS_ON
        );
        g.setRenderingHint(
                RenderingHints.KEY_TEXT_ANTIALIASING,
                RenderingHints.VALUE_TEXT_ANTIALIAS_ON
        );
        g.setRenderingHint(
                RenderingHints.KEY_RENDERING,
                RenderingHints.VALUE_RENDER_SPEED
        );

        renderScene(g);

        applyVignette();
        applyCinematicGrade();

        drawHUD(g);

        g.dispose();

        graphics.drawImage(
                back,
                0,
                0,
                null
        );

        Toolkit.getDefaultToolkit().sync();
    }
    public void keyPressed(
            KeyEvent event
    ) {

        int key =
                event.getKeyCode();

        if (key >= 0 &&
            key < keys.length) {

            keys[key] = true;
        }

        if (key == KeyEvent.VK_ESCAPE) {

            timer.stop();
            audioManager.dispose();

            frame.dispose();

            System.exit(0);
        }

        if (key == KeyEvent.VK_SPACE) {
            triggerEdge = true;
            player.burstLeft = 3;
            shootOne();
            triggerEdge = false;
        }

        if (key == KeyEvent.VK_R) {
            startReload();
        }

        if (key == KeyEvent.VK_M) {
            showBigMap = !showBigMap;
        }

        if (key == KeyEvent.VK_N) {
            regenerateMap();
        }

        if (key == KeyEvent.VK_V) {
            cycleFireMode();
        }

        if (key == KeyEvent.VK_3) {
            thirdPerson = !thirdPerson;
            shootMsg(thirdPerson ? "THIRD-PERSON CAMERA" : "FIRST-PERSON CAMERA");
        }

        if (key == KeyEvent.VK_F) {
            kickDoor();
        }

        if (key == KeyEvent.VK_1 || key == KeyEvent.VK_2) {
            player.weapon = key == KeyEvent.VK_1 ? 0 : 1;
            player.reloading = false;
            player.reloadT = 0;
        }
    }
    public void keyReleased(
            KeyEvent event
    ) {

        int key =
                event.getKeyCode();

        if (key >= 0 &&
            key < keys.length) {

            keys[key] = false;
        }
    }
    public void keyTyped(
            KeyEvent event
    ) {
    }
    public void mousePressed(
            MouseEvent event
    ) {

        if (event.getButton() ==
                MouseEvent.BUTTON1) {

            shootingHeld = true;
            triggerEdge = true;

            if (player.weapon == 0 && player.fireMode == 1) {
                player.burstLeft = 3;
            }

            shootOne();

            // BURST keeps firing its 3 via the update loop; every
            // other mode consumes the edge immediately.
            triggerEdge = player.weapon == 0 && player.fireMode == 1
                    && player.burstLeft > 0;
        }

        if (event.getButton() ==
                MouseEvent.BUTTON3) {

            aimingHeld = true;
        }

        requestFocusInWindow();
    }
    public void mouseReleased(
            MouseEvent event
    ) {

        if (event.getButton() ==
                MouseEvent.BUTTON1) {

            shootingHeld = false;
        }

        if (event.getButton() ==
                MouseEvent.BUTTON3) {

            aimingHeld = false;
        }
    }
    public void mouseClicked(
            MouseEvent event
    ) {
    }
    public void mouseEntered(
            MouseEvent event
    ) {
    }
    public void mouseExited(
            MouseEvent event
    ) {
    }
    public void mouseMoved(
            MouseEvent event
    ) {

        if (recentering) {
            return;
        }

        int mx =
                event.getXOnScreen();

        int my =
                event.getYOnScreen();

        if (lastMX ==
                Integer.MIN_VALUE) {

            lastMX = mx;
            lastMY = my;

            keepLocked();

            return;
        }

        int dx =
                mx - lastMX;

        int dy =
                my - lastMY;

        if (lockCenter != null &&
            Math.abs(
                    mx - lockCenter.x
            ) < 3 &&
            Math.abs(
                    my - lockCenter.y
            ) < 3) {

            lastMX = mx;
            lastMY = my;

            return;
        }

        lastMX = mx;
        lastMY = my;

        if (dx < -1 ||
            dx > 1) {

            dx =
                    Math.max(
                            -MOUSE_EVENT_MAX,
                            Math.min(
                                    MOUSE_EVENT_MAX,
                                    dx
                            )
                    );

            pendingLook += dx;
        }

        if (dy < -1 ||
            dy > 1) {

            dy =
                    Math.max(
                            -MOUSE_EVENT_MAX,
                            Math.min(
                                    MOUSE_EVENT_MAX,
                                    dy
                            )
                    );

            pendingPitch += dy;
        }

        keepLocked();
    }
    public void mouseDragged(
            MouseEvent event
    ) {

        mouseMoved(event);
    }
    public void keepLocked() {

        if (robot == null) {
            return;
        }

        try {

            Point location =
                    getLocationOnScreen();

            int centerX =
                    location.x +
                    WIDTH / 2;

            int centerY =
                    location.y +
                    HEIGHT / 2;

            lockCenter =
                    new Point(
                            centerX,
                            centerY
                    );

            Point mouse =
                    MouseInfo
                            .getPointerInfo()
                            .getLocation();

            if (mouse.x != centerX || mouse.y != centerY) {

                recentering = true;

                robot.mouseMove(
                        centerX,
                        centerY
                );

                lastMX = centerX;
                lastMY = centerY;

                SwingUtilities.invokeLater(
                        () ->
                                recentering =
                                        false
                );
            }

        } catch (Exception ignored) {
        }
    }
    // ============================================================
    // MAIN
    // ============================================================

    public static void main(
            String[] args
    ) {

        SwingUtilities.invokeLater(
                () -> {

                    JFrame frame =
                            new JFrame(
                                    "FPSGame - Java FPS"
                            );

                    frame.setDefaultCloseOperation(
                            JFrame.EXIT_ON_CLOSE
                    );

                    FPSGame game =
                            new FPSGame(frame);

                    frame.add(game);

                    frame.pack();

                    frame.setLocationRelativeTo(
                            null
                    );

                    frame.setResizable(false);

                    frame.setVisible(true);

                    game.requestFocusInWindow();

                    // Put mouse at the center after
                    // the window has become visible.
                    SwingUtilities.invokeLater(
                            game::keepLocked
                    );
                }
        );
    }
    public GameShell(JFrame frame) {
        initGame(frame);
    }
    protected GameShell() {
    }
}