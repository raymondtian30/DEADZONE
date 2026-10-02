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

public abstract class GameBase extends JPanel implements ActionListener, KeyListener, MouseListener, MouseMotionListener {

    // ============================================================
    // GAME SETTINGS
    // ============================================================

    public static final int WIDTH = 1200;
    public static final int HEIGHT = 800;
    public static final int FPS = 60;

    public static final int MAP_W = 3200;
    public static final int MAP_H = 2600;

    // Cast at 1.5-pixel intervals instead of every pixel to reduce
    // raycasting and textured wall work without changing screen resolution.
    public static final int NUM_RAYS = 800;
    public static final double FOV = Math.PI / 2.4;

    public static final double MOUSE_SENS = 0.0065;
    public static final double MOUSE_Y_SENS = 0.0045;
    public static final double PITCH_MAX = 0.45;
    // Wall-height scale: world-units → pixels. Lower = shorter walls on
    // screen = less claustrophobic. Was 460 (walls looming over the
    // player); 360 opens the space up. MUST stay in sync everywhere
    // (walls, doors, enemies, projectiles) or sprites detach from walls.
    public static final double WALL_SCALE = 360.0;
    // Maximum cone spread around the camera's vanishing point.  Kept very
    // tight so rounds visibly go where the crosshair points; movement /
    // ADS modify it from this small base.
    public static final double BULLET_SPREAD = Math.toRadians(0.55);
    public static final double BULLET_VERTICAL_SPREAD = Math.toRadians(0.55);
    public static final double PLAYER_BULLET_SPEED = 3200;
    public static final double PLAYER_BULLET_LIFE = 1.5;
    public static final double SECONDARY_SPREAD = 0.0016;

    // Sideways camera shift (world units) when leaning with Q/E.
    // Moves the eye left/right so you can peek around corners,
    // instead of only rolling the view.
    public static final double LEAN_EYE_SHIFT = 150;

    // Screen-space lean slide (pixels at full lean). Pure horizontal
    // translation like a real head move - no camera roll.
    public static final int LEAN_SCREEN_SHIFT = 130;

    // Extra spread added while moving / sprinting / airborne-ish.
    public static final double MOVE_SPREAD_PENALTY = 0.0025;

    // Fire modes: 0 = AUTO, 1 = BURST (3-round), 2 = SEMI.
    public static final String[] FIRE_MODE_NAMES = {
            "AUTO",
            "BURST",
            "SEMI"
    };

    // Kickable doors (killhouse).
    public static final double KICK_RANGE = 200;
    public static final double KICK_DAMAGE = 35;
    public static final double KICK_STUN = 1.4;

    // Aim-down-sights (right mouse hold).
    public static final double ADS_FOV = Math.PI / 4.6;
    public static final double ADS_SENS_SCALE = 0.55;

    // Precomputed shading ramps (floor: horizon -> bottom, ceiling:
    // top -> horizon) so the render loop allocates no Color objects.
    public static final int[] FLOOR_LUT = new int[64];
    public static final int[] CEIL_LUT = new int[64];

    static {
        for (int i = 0; i < 64; i++) {
            double t = i / 63.0;
            int f = (int)(66 - 32 * t);
            FLOOR_LUT[i] = (f << 16) | (f << 8) | (f + 1);
            int c = (int)(46 - 20 * t);
            CEIL_LUT[i] = (c << 16) | (c << 8) | (c + 4);
        }
    }

    public static final Color SCOPE_BLACK =
            new Color(8, 8, 10);

    public static final Color DOOR =
            new Color(178, 132, 78);

    public static final Color DOOR_DARK =
            new Color(120, 86, 50);

    public static final Color DOOR_LIGHT =
            new Color(214, 170, 112);

    // Enemy gunfire ping on the minimap (seconds shown).
    public static final double PING_LIFE = 1.4;

    public static final int MOUSE_EVENT_MAX = 30;
    public static final int MOUSE_FRAME_MAX = 120;

    // ============================================================
    // COLORS
    // ============================================================

    // Muted wall colors so the screen is easier on the eyes.
    public static final Color WALL =
            new Color(125, 105, 82);

    public static final Color WALL_DARK =
            new Color(82, 70, 58);

    public static final Color WALL_LIGHT =
            new Color(155, 135, 108);

    public static final Color RED =
            new Color(255, 55, 55);

    public static final Color DARK_RED =
            new Color(150, 20, 20);

    public static final Color GREEN =
            new Color(0, 235, 100);

    public static final Color YELLOW =
            new Color(255, 225, 70);

    public static final Color BLUE =
            new Color(100, 149, 237);

    public static final Color CYAN =
            new Color(0, 255, 255);

    public static final Color SKIN =
            new Color(232, 190, 150);

    public static final Color SKIN_SHADOW =
            new Color(180, 135, 100);

    public static final Color SHIRT =
            new Color(55, 90, 60);

    public static final Color SHIRT_DARK =
            new Color(35, 60, 40);

    public static final Color PANTS =
            new Color(45, 50, 70);

    public static final Color BOOTS =
            new Color(30, 25, 22);

    public static final Color VEST =
            new Color(70, 75, 55);

    public static final Color HELMET =
            new Color(65, 70, 55);

    public static final Color HELMET_DARK =
            new Color(45, 48, 38);

    public static final Color GUNMETAL =
            new Color(35, 35, 40);

    public static final Color GUNMETAL_LIGHT =
            new Color(70, 70, 80);

    public static final Color WOOD =
            new Color(140, 85, 45);

    public static final Color WOOD_DARK =
            new Color(95, 55, 25);

    public static final Color TRACER_CORE =
            new Color(255, 240, 180);

    public static final Color TRACER_GLOW =
            new Color(255, 170, 30);

    // ============================================================
    // RANDOM / SOUND
    // ============================================================

    protected final Random rand = new Random();

    /**
     * Generates a short layered 16-bit sound.
     * This sounds considerably less like a single beep than the
     * original implementation.
     */

    // Game object types live in separate files next to this controller.
    // ============================================================
    // GAME STATE
    // ============================================================

    protected Player player;
    protected AudioManager audioManager;

    protected List<Rectangle> walls =
            new ArrayList<>();

    protected List<Door> doors =
            new ArrayList<>();

    protected List<Enemy> enemies =
            new ArrayList<>();

    protected List<Ping> pings =
            new ArrayList<>();

    // Small transient message under the crosshair ("FIRE: BURST",
    // "DOOR KICKED!", ...).
    protected String hudMsg = "";
    protected double hudMsgT = 0;

    // Set on a fresh trigger press (mouse click / SPACE keydown) and
    // consumed by the update loop. Drives SEMI and BURST fire modes.
    protected boolean triggerEdge = false;

    protected List<Bullet> bullets =
            new ArrayList<>();

    protected List<Bullet> enemyBullets =
            new ArrayList<>();

    protected List<Tracer> tracers =
            new ArrayList<>();

    protected List<Particle> particles =
            new ArrayList<>();

    protected List<Impact> impacts =
            new ArrayList<>();

    protected double[] zbuffer =
            new double[NUM_RAYS];

    protected double lastShot = -10;

    protected double muzzle = 0;
    protected double muzzleX = 0;
    protected double muzzleY = 0;
    protected double recoil = 0;
    protected double recoilPitch = 0;
    protected double bob = 0;
    protected double bobX = 0;
    protected double bobY = 0;
    protected double swayX = 0;
    protected double swayY = 0;
    protected double timeNow = 0;
    protected double slideKick = 0;
    protected double triggerPull = 0;
    protected double shellT = 99;
    protected double shellX = 0;
    protected double shellY = 0;
    protected double shellVX = 0;
    protected double shellVY = 0;

    // ADS state: 0 = hip, 1 = fully aimed. Eased in updateGame().
    protected double ads01 = 0;
    protected boolean aimingHeld = false;
    protected boolean showBigMap = false;
    // 3 toggles an over-the-shoulder camera. Gameplay still belongs to the
    // player position; only the rendering camera moves behind the operator.
    protected boolean thirdPerson = false;

    protected Color crossCol = Color.WHITE;

    protected double pendingLook = 0;
    protected double pendingPitch = 0;
    protected double filteredLook = 0;
    protected double filteredPitch = 0;

    protected boolean recentering = false;
    protected boolean shootingHeld = false;

    protected Point lockCenter = null;

    protected int lastMX =
            Integer.MIN_VALUE;

    protected int lastMY =
            Integer.MIN_VALUE;

    protected double velX = 0;
    protected double velY = 0;

    protected boolean[] keys =
            new boolean[512];

    protected Robot robot = null;

    protected Timer timer;
    protected JFrame frame;

    protected long startNanos =
            System.nanoTime();

    protected long lastNanos =
            System.nanoTime();

    protected BufferedImage back =
            new BufferedImage(
                    WIDTH,
                    HEIGHT,
                    BufferedImage.TYPE_INT_RGB
            );

    // ============================================================
    // CONSTRUCTOR
    // ============================================================

    // Offscreen world image (walls/floor/ceiling) with direct pixel access.
    protected BufferedImage worldImg = null;
    protected int[] worldPx = null;
    protected Graphics2D worldG = null;
    protected BufferedImage wallTexture = null;
    protected int[] wallTexturePx = null;
    protected int wallTextureW = 0;
    protected int wallTextureH = 0;
    protected BufferedImage floorTexture = null;
    protected int[] floorTexturePx = null;
    protected int floorTextureW = 0;
    protected int floorTextureH = 0;

    // Reused per-column view directions for the textured ground/ceiling pass.
    // Keeping this procedural means a new map never exposes a repeated bitmap.
    protected double[] viewDirX = new double[WIDTH];
    protected double[] viewDirY = new double[WIDTH];

    // ============================================================
    // WALL SPATIAL GRID
    // ============================================================

    // Walls never move, so they are bucketed into a uniform grid once.
    // Every point / ray-step / collision query then touches only the
    // 1-3 walls in its own cell instead of scanning the whole list.
    public static final int GRID_CELL = 64;

    protected int gridW = 1;
    protected int gridH = 1;
    protected int[][] wallGrid = new int[1][0];
    protected int[] wallX0 = new int[0];
    protected int[] wallY0 = new int[0];
    protected int[] wallX1 = new int[0];
    protected int[] wallY1 = new int[0];

    protected int[] rcDoorX0 = new int[0];
    protected int[] rcDoorY0 = new int[0];
    protected int[] rcDoorX1 = new int[0];
    protected int[] rcDoorY1 = new int[0];
    protected boolean[] rcDoorSolid = new boolean[0];

    // Soft darkened corners: focuses the eye on the centre and hides the
    // hard edge of the world. Precomputed once as a per-row span table so
    // only the edge pixels are touched each frame.
    protected int[] vigBack = null;
    protected int[][] vigAlpha = null;
    protected int[] vigLeft = null;
    protected int[] vigRight = null;

    public GameBase(JFrame frame) {
        initGame(frame);
    }

    // ============================================================
    // CONSTRUCTOR
    // ============================================================

    public void initGame(JFrame frame) {

        this.frame = frame;
        audioManager = new AudioManager("assets");
        loadVisualAssets();

        setPreferredSize(
                new Dimension(
                        WIDTH,
                        HEIGHT
                )
        );

        setFocusable(true);
        // We already render into our own back buffer; Swing's second
        // buffer just costs an extra full-screen copy every frame.
        setDoubleBuffered(false);
        setOpaque(true);

        addKeyListener(this);
        addMouseListener(this);
        addMouseMotionListener(this);

        try {

            BufferedImage blank =
                    new BufferedImage(
                            1,
                            1,
                            BufferedImage.TYPE_INT_ARGB
                    );

            setCursor(
                    getToolkit()
                            .createCustomCursor(
                                    blank,
                                    new Point(0, 0),
                                    "hidden"
                            )
            );

        } catch (Exception ignored) {
        }

        try {
            robot = new Robot();
        } catch (Exception ignored) {
            robot = null;
        }

        MapGenerator.generate(walls, doors, rand);
        buildWallGrid();

        // Spawn near the killhouse (if one was built) so doors are
        // visible immediately; otherwise map center as before.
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

            for (int i = 0; i < 300; i++) {

                double tx =
                        200 +
                        rand.nextDouble() *
                        (MAP_W - 400);

                double ty =
                        200 +
                        rand.nextDouble() *
                        (MAP_H - 400);

                if (free(tx, ty, 50)) {

                    px = tx;
                    py = ty;

                    break;
                }
            }
        }

        player =
                new Player(
                        px,
                        py
                );

        // Face the first door so the killhouse is on screen at spawn.
        // Also seed a couple of enemies inside the killhouse so there
        // is something to breach.
        if (!doors.isEmpty()) {
            Door d0 = doors.get(0);
            player.angle = Math.atan2(
                    d0.centerY() - py,
                    d0.centerX() - px
            );
        }

        for (int i = 0; i < NUM_RAYS; i++) {
            zbuffer[i] = 999999;
        }

        spawnEnemies(14);

        timer =
                new Timer(
                        1000 / FPS,
                        this
                );

        timer.start();
    }
    protected GameBase() {
    }
    public double nowSec() {

        return
                (
                        System.nanoTime() -
                        startNanos
                ) /
                1e9;
    }

    public int shadeRgb(Color c, int brightness) {
        int r = clamp((int)(c.getRed() * brightness / 255.0));
        int g = clamp((int)(c.getGreen() * brightness / 255.0));
        int b = clamp((int)(c.getBlue() * brightness / 255.0));
        return (r << 16) | (g << 8) | b;
    }
    protected static int mixRgb(int r, int g, int b, int tr, int tg, int tb, int a) {
        int rr = r + (tr - r) * a / 255;
        int gg = g + (tg - g) * a / 255;
        int bb = b + (tb - b) * a / 255;
        return (rr << 16) | (gg << 8) | bb;
    }
    protected static int mixPacked(int c, int tr, int tg, int tb, int a) {
        return mixRgb((c >> 16) & 255, (c >> 8) & 255, c & 255,
                tr, tg, tb, a);
    }
    // Stable, cheap material grain. This is deliberately deterministic: it
    // anchors scuffs and aggregate to the world instead of making them swim.
    protected static int materialNoise(int x, int y) {
        int n = x * 0x1f1f1f1f + y * 0x5f356495;
        n ^= n >>> 16;
        n *= 0x45d9f3b;
        n ^= n >>> 16;
        return n;
    }
    public int clamp(int value) {

        return Math.max(
                0,
                Math.min(
                        255,
                        value
                )
        );
    }
    // ============================================================
    // RENDERING HELPERS
    // ============================================================

    public Color shade(
            Color color,
            int brightness
    ) {

        return new Color(
                clamp(
                        (int)(
                                color.getRed() *
                                brightness /
                                255.0
                        )
                ),
                clamp(
                        (int)(
                                color.getGreen() *
                                brightness /
                                255.0
                        )
                ),
                clamp(
                        (int)(
                                color.getBlue() *
                                brightness /
                                255.0
                        )
                )
        );
    }
    public double normAng(
            double angle
    ) {

        while (angle > Math.PI) {
            angle -= Math.PI * 2;
        }

        while (angle < -Math.PI) {
            angle += Math.PI * 2;
        }

        return angle;
    }
    // k in 0..255 (255 = unchanged).
    protected static int darken(int c, int k) {
        int rb = (((c & 0xFF00FF) * k) >> 8) & 0xFF00FF;
        int gg = (((c & 0x00FF00) * k) >> 8) & 0x00FF00;
        return rb | gg;
    }
    public abstract void loadVisualAssets();
    public abstract void buildWallGrid();
    public abstract boolean free( double x, double y, double margin );
    public abstract boolean los( double x1, double y1, double x2, double y2 );
    public abstract void spawnEnemies(int count);
    public abstract void updateGame( double dt );
    public abstract void renderScene( Graphics2D g );
    public abstract void drawHUD( Graphics2D g );
    public abstract void applyVignette();
    public abstract void applyCinematicGrade();
    public abstract void shootMsg(String text);
    public abstract void regenerateMap();
    public abstract void shootOne();
    public abstract void startReload();
    public abstract void kickDoor();
    public abstract void cycleFireMode();
    public abstract void keepLocked();
    public abstract void drawEnemies( Graphics2D g );
    public abstract void drawTracers( Graphics2D g );
    public abstract double viewFov();
    public abstract double eyeX();
    public abstract double eyeY();
    public abstract void shoot();
    public abstract void mouseMoved( MouseEvent event );
}