package com.fpsgame;

import com.fpsgame.core.GameBase;
import com.badlogic.gdx.ApplicationListener;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.Input.Buttons;
import com.badlogic.gdx.InputProcessor;
import com.badlogic.gdx.Input.Keys;
import com.badlogic.gdx.graphics.GL20;
import com.badlogic.gdx.graphics.Pixmap;
import com.badlogic.gdx.graphics.Pixmap.Format;
import com.badlogic.gdx.graphics.Texture;
import com.badlogic.gdx.graphics.g2d.SpriteBatch;
import com.badlogic.gdx.backends.lwjgl3.Lwjgl3Application;
import com.badlogic.gdx.backends.lwjgl3.Lwjgl3ApplicationConfiguration;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.event.KeyEvent;
import java.awt.image.BufferedImage;
import java.awt.image.DataBufferInt;

/**
 * libGDX replacement for the old Swing {@code JPanel} based shell.
 *
 * The game's software raycasting renderer is untouched: every frame it still
 * draws the world, enemies, gun, tracers and HUD into the offscreen
 * {@link GameBase#back} {@link BufferedImage} via Graphics2D. What libGDX
 * provides instead is the window, the game loop, input handling and the
 * final presentation of that back buffer as an OpenGL texture.
 */
public class GdxGame extends GameShell implements ApplicationListener, InputProcessor {

    @Override
    public void render() {
        double dt = Math.min(0.05, Gdx.graphics.getDeltaTime());

        pollContinuousInput();

        // Captured libGDX mouse input is reported as per-frame movement. The
        // cursor is kept captured, so there is no absolute position to
        // recenter or compare against.
        double dx = Gdx.input.getDeltaX();
        // Inverted Y: mouse up looks down, mouse down looks up.
        // To restore normal look, change this to -Gdx.input.getDeltaY().
        double dy = Gdx.input.getDeltaY();
        dx = Math.max(-GameBase.MOUSE_EVENT_MAX,
                Math.min(GameBase.MOUSE_EVENT_MAX, dx));
        dy = Math.max(-GameBase.MOUSE_EVENT_MAX,
                Math.min(GameBase.MOUSE_EVENT_MAX, dy));
        pendingLook += dx;
        pendingPitch += dy;

        // ---- game logic ----
        updateGame(dt);

        // ---- render one frame into the software back buffer ----
        Graphics2D g = back.createGraphics();
        g.setRenderingHint(
                RenderingHints.KEY_ANTIALIASING,
                RenderingHints.VALUE_ANTIALIAS_ON);
        g.setRenderingHint(
                RenderingHints.KEY_TEXT_ANTIALIASING,
                RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        g.setRenderingHint(
                RenderingHints.KEY_RENDERING,
                RenderingHints.VALUE_RENDER_SPEED);
        renderScene(g);
        applyVignette();
        drawHUD(g);
        g.dispose();

        // ---- present the back buffer as an OpenGL texture ----
        Gdx.gl.glClearColor(0, 0, 0, 1);
        Gdx.gl.glClear(GL20.GL_COLOR_BUFFER_BIT);

        int[] rgb = ((DataBufferInt) back.getRaster().getDataBuffer()).getData();
        for (int i = 0; i < rgb.length; i++) {
            // TYPE_INT_RGB is 0x00RRGGBB -> RGBA8888 is 0xRRGGBBAA.
            rgba[i] = (rgb[i] << 8) | 0xFF;
        }
        pixbuf.clear();
        pixbuf.asIntBuffer().put(rgba);
        pixbuf.flip();
        pixmap.setPixels(pixbuf);
        Texture tex = new Texture(pixmap, false);
        if (screenTex != null) {
            screenTex.dispose();
        }
        screenTex = tex;

        batch.begin();
        batch.draw(screenTex, 0, 0, GameBase.WIDTH, GameBase.HEIGHT);
        batch.end();
    }

    private void pollContinuousInput() {
        // Poll these states every frame. This is reliable with LWJGL's
        // captured cursor and avoids depending on the old Swing event model.
        keys[KeyEvent.VK_W] = Gdx.input.isKeyPressed(Keys.W);
        keys[KeyEvent.VK_A] = Gdx.input.isKeyPressed(Keys.A);
        keys[KeyEvent.VK_S] = Gdx.input.isKeyPressed(Keys.S);
        keys[KeyEvent.VK_D] = Gdx.input.isKeyPressed(Keys.D);
        keys[KeyEvent.VK_C] = Gdx.input.isKeyPressed(Keys.C);
        keys[KeyEvent.VK_SHIFT] = Gdx.input.isKeyPressed(Keys.SHIFT_LEFT)
                || Gdx.input.isKeyPressed(Keys.SHIFT_RIGHT);
        keys[KeyEvent.VK_Q] = Gdx.input.isKeyPressed(Keys.Q);
        keys[KeyEvent.VK_E] = Gdx.input.isKeyPressed(Keys.E);

        pollActionKey(Keys.ESCAPE, KeyEvent.VK_ESCAPE);
        pollActionKey(Keys.SPACE, KeyEvent.VK_SPACE);
        pollActionKey(Keys.R, KeyEvent.VK_R);
        pollActionKey(Keys.M, KeyEvent.VK_M);
        pollActionKey(Keys.N, KeyEvent.VK_N);
        pollActionKey(Keys.V, KeyEvent.VK_V);
        pollActionKey(Keys.NUM_1, KeyEvent.VK_1);
        pollActionKey(Keys.NUM_2, KeyEvent.VK_2);
        pollActionKey(Keys.NUM_3, KeyEvent.VK_3);
        pollActionKey(Keys.F, KeyEvent.VK_F);

        boolean leftMouse = Gdx.input.isButtonPressed(Buttons.LEFT);
        if (leftMouse && !shootingHeld) {
            triggerEdge = true;
            if (player.weapon == 0 && player.fireMode == 1) {
                player.burstLeft = 3;
            }
            shootOne();
            triggerEdge = player.weapon == 0 && player.fireMode == 1
                    && player.burstLeft > 0;
        }
        shootingHeld = leftMouse;
        aimingHeld = Gdx.input.isButtonPressed(Buttons.RIGHT);
    }

    private void pollActionKey(int keycode, int vk) {
        boolean pressed = Gdx.input.isKeyPressed(keycode);
        keys[vk] = pressed;
        if (pressed && !polledKeys[vk]) {
            polledKeys[vk] = true;
            handleKeyPress(vk);
        } else if (!pressed) {
            polledKeys[vk] = false;
        }
    }

    private void handleKeyPress(int vk) {
        switch (vk) {
            case KeyEvent.VK_ESCAPE:
                Gdx.app.exit();
                break;
            case KeyEvent.VK_SPACE:
                triggerEdge = true;
                player.burstLeft = 3;
                shootOne();
                triggerEdge = false;
                break;
            case KeyEvent.VK_R:
                startReload();
                break;
            case KeyEvent.VK_M:
                showBigMap = !showBigMap;
                break;
            case KeyEvent.VK_N:
                regenerateMap();
                break;
            case KeyEvent.VK_V:
                cycleFireMode();
                break;
            case KeyEvent.VK_3:
                thirdPerson = !thirdPerson;
                shootMsg(thirdPerson ? "THIRD-PERSON CAMERA" : "FIRST-PERSON CAMERA");
                break;
            case KeyEvent.VK_F:
                kickDoor();
                break;
            case KeyEvent.VK_1:
            case KeyEvent.VK_2:
                player.weapon = vk == KeyEvent.VK_1 ? 0 : 1;
                player.reloading = false;
                player.reloadT = 0;
                break;
            default:
                break;
        }
    }

    @Override
    public void dispose() {
        if (screenTex != null) {
            screenTex.dispose();
            screenTex = null;
        }
        if (pixmap != null) {
            pixmap.dispose();
            pixmap = null;
        }
        if (batch != null) {
            batch.dispose();
            batch = null;
        }
        if (audioManager != null) {
            audioManager.dispose();
        }
    }

    @Override
    public void pause() {
    }

    @Override
    public void resume() {
    }

    @Override
    public void resize(int width, int height) {
    }
    private SpriteBatch batch;
    private Pixmap pixmap;
    private Texture screenTex;
    private ByteBuffer pixbuf;
    private final int[] rgba = new int[GameBase.WIDTH * GameBase.HEIGHT];
    private final boolean[] polledKeys = new boolean[512];

    public static void main(String[] args) {
        // The game only uses AWT for offscreen drawing (BufferedImage /
        // Graphics2D), never for windows. Headless MUST be true: with false,
        // AWT boots its own AppKit toolkit on macOS, which fights GLFW for the
        // main thread / NSApplication and swallows all keyboard and mouse
        // events (window renders but nothing responds).
        System.setProperty("java.awt.headless", "true");

        Lwjgl3ApplicationConfiguration config = new Lwjgl3ApplicationConfiguration();
        config.setTitle("FPSGame - libGDX");
        config.setWindowedMode(GameBase.WIDTH, GameBase.HEIGHT);
        config.setResizable(false);
        config.useVsync(false);
        config.disableAudio(true);
        new Lwjgl3Application(new GdxGame(), config);
    }

    @Override
    public void create() {
        batch = new SpriteBatch();
        pixmap = new Pixmap(GameBase.WIDTH, GameBase.HEIGHT, Format.RGBA8888);
        pixbuf = ByteBuffer.allocateDirect(GameBase.WIDTH * GameBase.HEIGHT * 4);
        pixbuf.order(ByteOrder.BIG_ENDIAN);
        screenTex = null;

        // GameBase initializes the game state in its constructor. Wire input
        // after the GL context and window are ready.
        Gdx.input.setInputProcessor(this);
        Gdx.input.setCursorCatched(true);
    }

    // ============================================================
    // InputProcessor
    // ============================================================

    private static int toKeyEventKey(int keycode) {
        switch (keycode) {
            case Keys.W: return KeyEvent.VK_W;
            case Keys.A: return KeyEvent.VK_A;
            case Keys.S: return KeyEvent.VK_S;
            case Keys.D: return KeyEvent.VK_D;
            case Keys.SHIFT_LEFT:
            case Keys.SHIFT_RIGHT: return KeyEvent.VK_SHIFT;
            case Keys.CONTROL_LEFT:
            case Keys.CONTROL_RIGHT: return KeyEvent.VK_CONTROL;
            case Keys.C: return KeyEvent.VK_C;
            case Keys.SPACE: return KeyEvent.VK_SPACE;
            case Keys.Q: return KeyEvent.VK_Q;
            case Keys.E: return KeyEvent.VK_E;
            case Keys.ESCAPE: return KeyEvent.VK_ESCAPE;
            case Keys.R: return KeyEvent.VK_R;
            case Keys.M: return KeyEvent.VK_M;
            case Keys.N: return KeyEvent.VK_N;
            case Keys.V: return KeyEvent.VK_V;
            case Keys.F: return KeyEvent.VK_F;
            case Keys.NUM_1: return KeyEvent.VK_1;
            case Keys.NUM_2: return KeyEvent.VK_2;
            case Keys.NUM_3: return KeyEvent.VK_3;
            default: return -1;
        }
    }

    @Override
    public boolean keyDown(int keycode) {
        int vk = toKeyEventKey(keycode);
        if (vk >= 0 && vk < keys.length) {
            keys[vk] = true;
            if (vk < polledKeys.length && !polledKeys[vk]) {
                polledKeys[vk] = true;
                handleKeyPress(vk);
            }
        }
        return true;
    }

    @Override
    public boolean keyUp(int keycode) {
        int vk = toKeyEventKey(keycode);
        if (vk >= 0 && vk < keys.length) {
            keys[vk] = false;
        }
        if (vk >= 0 && vk < polledKeys.length) {
            polledKeys[vk] = false;
        }
        return true;
    }

    @Override
    public boolean keyTyped(char character) {
        return false;
    }

    @Override
    public boolean touchDown(int screenX, int screenY, int pointer, int button) {
        if (button == Buttons.LEFT) {
            shootingHeld = true;
            triggerEdge = true;
            if (player.weapon == 0 && player.fireMode == 1) {
                player.burstLeft = 3;
            }
            shootOne();
            triggerEdge = player.weapon == 0 && player.fireMode == 1
                    && player.burstLeft > 0;
        } else if (button == Buttons.RIGHT) {
            aimingHeld = true;
        }
        return true;
    }

    @Override
    public boolean touchUp(int screenX, int screenY, int pointer, int button) {
        if (button == Buttons.LEFT) {
            shootingHeld = false;
        } else if (button == Buttons.RIGHT) {
            aimingHeld = false;
        }
        return true;
    }

    @Override
    public boolean touchDragged(int screenX, int screenY, int pointer) {
        return false;
    }

    @Override
    public boolean touchCancelled(int screenX, int screenY, int pointer, int button) {
        // Treat a cancelled press like a release so the gun cannot get stuck
        // firing when the OS takes the button away.
        if (button == Buttons.LEFT) {
            shootingHeld = false;
            triggerEdge = false;
        } else if (button == Buttons.RIGHT) {
            aimingHeld = false;
        }
        return true;
    }

    @Override
    public boolean mouseMoved(int screenX, int screenY) {
        return false;
    }

    @Override
    public boolean scrolled(float amountX, float amountY) {
        return false;
    }
}