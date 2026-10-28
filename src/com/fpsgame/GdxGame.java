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

        // ---- mouse look: delta from screen center, then recenter ----
        int mx = Gdx.input.getX();                      // left origin
        int myScreen = GameBase.HEIGHT - Gdx.input.getY(); // getY is bottom-up
        double dx = mx - GameBase.WIDTH / 2.0;
        double dy = myScreen - GameBase.HEIGHT / 2.0;
        dx = Math.max(-GameBase.MOUSE_EVENT_MAX,
                Math.min(GameBase.MOUSE_EVENT_MAX, dx));
        dy = Math.max(-GameBase.MOUSE_EVENT_MAX,
                Math.min(GameBase.MOUSE_EVENT_MAX, dy));
        pendingLook += dx;
        pendingPitch += dy;
        Gdx.input.setCursorPosition(GameBase.WIDTH / 2, GameBase.HEIGHT / 2);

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

    public static void main(String[] args) {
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
        Gdx.input.setInputProcessor(this);
        // Start with the cursor at the center so the first look delta is sane.
        Gdx.input.setCursorPosition(GameBase.WIDTH / 2, GameBase.HEIGHT / 2);

        batch = new SpriteBatch();
        pixmap = new Pixmap(GameBase.WIDTH, GameBase.HEIGHT, Format.RGBA8888);
        pixbuf = ByteBuffer.allocateDirect(GameBase.WIDTH * GameBase.HEIGHT * 4);
        pixbuf.order(ByteOrder.nativeOrder());
        screenTex = null;

        // Initialise the game state (map, player, audio). Previously this ran
        // inside the Swing constructor; now it runs once the GL context exists.
        init();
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
        }
        switch (vk) {
            case KeyEvent.VK_ESCAPE:
                Gdx.app.exit();
                return true;
            case KeyEvent.VK_SPACE:
                triggerEdge = true;
                player.burstLeft = 3;
                shootOne();
                triggerEdge = false;
                return true;
            case KeyEvent.VK_R:
                startReload();
                return true;
            case KeyEvent.VK_M:
                showBigMap = !showBigMap;
                return true;
            case KeyEvent.VK_N:
                regenerateMap();
                return true;
            case KeyEvent.VK_V:
                cycleFireMode();
                return true;
            case KeyEvent.VK_3:
                thirdPerson = !thirdPerson;
                shootMsg(thirdPerson ? "THIRD-PERSON CAMERA" : "FIRST-PERSON CAMERA");
                return true;
            case KeyEvent.VK_F:
                kickDoor();
                return true;
            case KeyEvent.VK_1:
            case KeyEvent.VK_2:
                player.weapon = (vk == KeyEvent.VK_1) ? 0 : 1;
                player.reloading = false;
                player.reloadT = 0;
                return true;
        }
        return false;
    }

    @Override
    public boolean keyUp(int keycode) {
        int vk = toKeyEventKey(keycode);
        if (vk >= 0 && vk < keys.length) {
            keys[vk] = false;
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
        return false;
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
