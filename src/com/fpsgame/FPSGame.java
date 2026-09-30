package com.fpsgame;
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
import java.awt.*;
import java.awt.event.*;
import java.awt.geom.AffineTransform;
import java.awt.image.BufferedImage;
import java.io.File;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.Random;
import javax.sound.sampled.*;
import javax.swing.*;
import javax.imageio.ImageIO;
import com.fpsgame.effects.AudioManager;

public class FPSGame extends JPanel
        implements ActionListener, KeyListener,
                   MouseListener, MouseMotionListener {

    // ============================================================
    // GAME SETTINGS
    // ============================================================

    static final int WIDTH = 1200;
    static final int HEIGHT = 800;
    static final int FPS = 60;

    public static final int MAP_W = 3200;
    public static final int MAP_H = 2600;

    static final int NUM_RAYS = 1200;
    static final double FOV = Math.PI / 2.4;

    static final double MOUSE_SENS = 0.0065;
    static final double MOUSE_Y_SENS = 0.0045;
    static final double PITCH_MAX = 0.45;
    // Wall-height scale: world-units → pixels. Lower = shorter walls on
    // screen = less claustrophobic. Was 460 (walls looming over the
    // player); 360 opens the space up. MUST stay in sync everywhere
    // (walls, doors, enemies, projectiles) or sprites detach from walls.
    static final double WALL_SCALE = 360.0;
    // Maximum cone spread around the camera's vanishing point.  Kept very
    // tight so rounds visibly go where the crosshair points; movement /
    // ADS modify it from this small base.
    static final double BULLET_SPREAD = Math.toRadians(0.55);
    static final double BULLET_VERTICAL_SPREAD = Math.toRadians(0.55);
    public static final double PLAYER_BULLET_SPEED = 3200;
    public static final double PLAYER_BULLET_LIFE = 1.5;
    static final double SECONDARY_SPREAD = 0.0016;

    // Sideways camera shift (world units) when leaning with Q/E.
    // Moves the eye left/right so you can peek around corners,
    // instead of only rolling the view.
    static final double LEAN_EYE_SHIFT = 42;

    // Extra spread added while moving / sprinting / airborne-ish.
    static final double MOVE_SPREAD_PENALTY = 0.0025;

    // Fire modes: 0 = AUTO, 1 = BURST (3-round), 2 = SEMI.
    static final String[] FIRE_MODE_NAMES = {
            "AUTO",
            "BURST",
            "SEMI"
    };

    // Kickable doors (killhouse).
    static final double KICK_RANGE = 200;
    static final double KICK_DAMAGE = 35;
    static final double KICK_STUN = 1.4;

    // Aim-down-sights (right mouse hold).
    static final double ADS_FOV = Math.PI / 4.6;
    static final double ADS_SENS_SCALE = 0.55;

    // Precomputed shading ramps (floor: horizon -> bottom, ceiling:
    // top -> horizon) so the render loop allocates no Color objects.
    static final int[] FLOOR_LUT = new int[64];
    static final int[] CEIL_LUT = new int[64];

    static {
        for (int i = 0; i < 64; i++) {
            double t = i / 63.0;
            int f = (int)(66 - 32 * t);
            FLOOR_LUT[i] = (f << 16) | (f << 8) | (f + 1);
            int c = (int)(46 - 20 * t);
            CEIL_LUT[i] = (c << 16) | (c << 8) | (c + 4);
        }
    }

    static final Color SCOPE_BLACK =
            new Color(8, 8, 10);

    static final Color DOOR =
            new Color(178, 132, 78);

    static final Color DOOR_DARK =
            new Color(120, 86, 50);

    static final Color DOOR_LIGHT =
            new Color(214, 170, 112);

    // Enemy gunfire ping on the minimap (seconds shown).
    static final double PING_LIFE = 1.4;

    static final int MOUSE_EVENT_MAX = 30;
    static final int MOUSE_FRAME_MAX = 120;

    // ============================================================
    // COLORS
    // ============================================================

    // Muted wall colors so the screen is easier on the eyes.
    static final Color WALL =
            new Color(125, 105, 82);

    static final Color WALL_DARK =
            new Color(82, 70, 58);

    static final Color WALL_LIGHT =
            new Color(155, 135, 108);

    static final Color RED =
            new Color(255, 55, 55);

    static final Color DARK_RED =
            new Color(150, 20, 20);

    static final Color GREEN =
            new Color(0, 235, 100);

    static final Color YELLOW =
            new Color(255, 225, 70);

    static final Color BLUE =
            new Color(100, 149, 237);

    static final Color CYAN =
            new Color(0, 255, 255);

    static final Color SKIN =
            new Color(232, 190, 150);

    static final Color SKIN_SHADOW =
            new Color(180, 135, 100);

    static final Color SHIRT =
            new Color(55, 90, 60);

    static final Color SHIRT_DARK =
            new Color(35, 60, 40);

    static final Color PANTS =
            new Color(45, 50, 70);

    static final Color BOOTS =
            new Color(30, 25, 22);

    static final Color VEST =
            new Color(70, 75, 55);

    static final Color HELMET =
            new Color(65, 70, 55);

    static final Color HELMET_DARK =
            new Color(45, 48, 38);

    static final Color GUNMETAL =
            new Color(35, 35, 40);

    static final Color GUNMETAL_LIGHT =
            new Color(70, 70, 80);

    static final Color WOOD =
            new Color(140, 85, 45);

    static final Color WOOD_DARK =
            new Color(95, 55, 25);

    static final Color TRACER_CORE =
            new Color(255, 240, 180);

    static final Color TRACER_GLOW =
            new Color(255, 170, 30);

    // ============================================================
    // RANDOM / SOUND
    // ============================================================

    final Random rand = new Random();

    /**
     * Generates a short layered 16-bit sound.
     * This sounds considerably less like a single beep than the
     * original implementation.
     */
    private static void playTone(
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

    private void gunSound() {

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

    private void secondarySound() {
        playTone(125 + rand.nextDouble() * 18, 85, 0.72);

        new Thread(() -> {
            try {
                Thread.sleep(5);
            } catch (InterruptedException ignored) {
            }

            playTone(2200 + rand.nextDouble() * 400, 24, 0.35);
        }, "secondary-crack").start();
    }

    private void hitSound() {

        playTone(
                430,
                45,
                0.22
        );
    }

    private void enemyShotSound() {

        playTone(
                105 + rand.nextDouble() * 20,
                95,
                0.25
        );
    }

    private void clickSound() {

        playTone(
                1200,
                25,
                0.18
        );
    }

    private void kickSound() {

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

    private void reloadSound() {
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

    // Game object types live in separate files next to this controller.
    // ============================================================
    // GAME STATE
    // ============================================================

    Player player;
    AudioManager audioManager;

    final List<Rectangle> walls =
            new ArrayList<>();

    final List<Door> doors =
            new ArrayList<>();

    final List<Enemy> enemies =
            new ArrayList<>();

    final List<Ping> pings =
            new ArrayList<>();

    // Small transient message under the crosshair ("FIRE: BURST",
    // "DOOR KICKED!", ...).
    String hudMsg = "";
    double hudMsgT = 0;

    // Set on a fresh trigger press (mouse click / SPACE keydown) and
    // consumed by the update loop. Drives SEMI and BURST fire modes.
    boolean triggerEdge = false;

    final List<Bullet> bullets =
            new ArrayList<>();

    final List<Bullet> enemyBullets =
            new ArrayList<>();

    final List<Tracer> tracers =
            new ArrayList<>();

    final List<Particle> particles =
            new ArrayList<>();

    final List<Impact> impacts =
            new ArrayList<>();

    final double[] zbuffer =
            new double[NUM_RAYS];

    double lastShot = -10;

    double muzzle = 0;
    double muzzleX = 0;
    double muzzleY = 0;
    double recoil = 0;
    double recoilPitch = 0;
    double bob = 0;
    double bobX = 0;
    double bobY = 0;
    double swayX = 0;
    double swayY = 0;
    double timeNow = 0;
    double slideKick = 0;
    double triggerPull = 0;
    double shellT = 99;
    double shellX = 0;
    double shellY = 0;
    double shellVX = 0;
    double shellVY = 0;

    // ADS state: 0 = hip, 1 = fully aimed. Eased in updateGame().
    double ads01 = 0;
    boolean aimingHeld = false;
    boolean showBigMap = false;
    // 3 toggles an over-the-shoulder camera. Gameplay still belongs to the
    // player position; only the rendering camera moves behind the operator.
    boolean thirdPerson = false;

    Color crossCol = Color.WHITE;

    double pendingLook = 0;
    double pendingPitch = 0;
    double filteredLook = 0;
    double filteredPitch = 0;

    boolean recentering = false;
    boolean shootingHeld = false;

    Point lockCenter = null;

    int lastMX =
            Integer.MIN_VALUE;

    int lastMY =
            Integer.MIN_VALUE;

    double velX = 0;
    double velY = 0;

    final boolean[] keys =
            new boolean[512];

    Robot robot = null;

    final Timer timer;
    final JFrame frame;

    long startNanos =
            System.nanoTime();

    long lastNanos =
            System.nanoTime();

    BufferedImage back =
            new BufferedImage(
                    WIDTH,
                    HEIGHT,
                    BufferedImage.TYPE_INT_RGB
            );

    // ============================================================
    // CONSTRUCTOR
    // ============================================================

    public FPSGame(JFrame frame) {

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

    double nowSec() {

        return
                (
                        System.nanoTime() -
                        startNanos
                ) /
                1e9;
    }

    // ============================================================
    // COLLISION
    // ============================================================

    boolean free(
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
    void regenerateMap() {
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

    double[] freeSpot(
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

    void spawnEnemies(int count) {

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

    // Offscreen world image (walls/floor/ceiling) with direct pixel access.
    BufferedImage worldImg = null;
    private int[] worldPx = null;
    Graphics2D worldG = null;
    BufferedImage wallTexture = null;
    int[] wallTexturePx = null;
    int wallTextureW = 0;
    int wallTextureH = 0;
    BufferedImage floorTexture = null;
    int[] floorTexturePx = null;
    int floorTextureW = 0;
    int floorTextureH = 0;

    // Reused per-column view directions for the textured ground/ceiling pass.
    // Keeping this procedural means a new map never exposes a repeated bitmap.
    final double[] viewDirX = new double[WIDTH];
    final double[] viewDirY = new double[WIDTH];

    int shadeRgb(Color c, int brightness) {
        int r = clamp((int)(c.getRed() * brightness / 255.0));
        int g = clamp((int)(c.getGreen() * brightness / 255.0));
        int b = clamp((int)(c.getBlue() * brightness / 255.0));
        return (r << 16) | (g << 8) | b;
    }

    static int mixRgb(int r, int g, int b, int tr, int tg, int tb, int a) {
        int rr = r + (tr - r) * a / 255;
        int gg = g + (tg - g) * a / 255;
        int bb = b + (tb - b) * a / 255;
        return (rr << 16) | (gg << 8) | bb;
    }

    static int mixPacked(int c, int tr, int tg, int tb, int a) {
        return mixRgb((c >> 16) & 255, (c >> 8) & 255, c & 255,
                tr, tg, tb, a);
    }

    // Stable, cheap material grain. This is deliberately deterministic: it
    // anchors scuffs and aggregate to the world instead of making them swim.
    static int materialNoise(int x, int y) {
        int n = x * 0x1f1f1f1f + y * 0x5f356495;
        n ^= n >>> 16;
        n *= 0x45d9f3b;
        n ^= n >>> 16;
        return n;
    }

    void loadVisualAssets() {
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

    int texturedWallRgb(int texU, int texV, double lit, double fog,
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

    void renderGroundAndCeiling(int[] px, int horizon) {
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

    // ============================================================
    // WALL SPATIAL GRID
    // ============================================================

    // Walls never move, so they are bucketed into a uniform grid once.
    // Every point / ray-step / collision query then touches only the
    // 1-3 walls in its own cell instead of scanning the whole list.
    static final int GRID_CELL = 64;

    int gridW = 1;
    int gridH = 1;
    private int[][] wallGrid = new int[1][0];
    private int[] wallX0 = new int[0];
    private int[] wallY0 = new int[0];
    private int[] wallX1 = new int[0];
    private int[] wallY1 = new int[0];

    private int[] rcDoorX0 = new int[0];
    private int[] rcDoorY0 = new int[0];
    private int[] rcDoorX1 = new int[0];
    private int[] rcDoorY1 = new int[0];
    private boolean[] rcDoorSolid = new boolean[0];

    int cellX(double v) {
        int c = (int)Math.floor(v / GRID_CELL);
        return c < 0 ? 0 : (c >= gridW ? gridW - 1 : c);
    }

    int cellY(double v) {
        int c = (int)Math.floor(v / GRID_CELL);
        return c < 0 ? 0 : (c >= gridH ? gridH - 1 : c);
    }

    void buildWallGrid() {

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
    int wallAt(double px, double py) {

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

    boolean wallsIntersect(Rectangle r) {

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
    RayHit raycast(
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

    RayHit raycast(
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

    boolean los(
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

    boolean lineHits(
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
    boolean bulletHitsEnemyY(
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

    boolean hitsWall(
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

    boolean lineHitsPlayer(Bullet bullet) {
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

    // ============================================================
    // SHOOTING / RELOADING
    // ============================================================

    void shootMsg(String text) {
        hudMsg = text;
        hudMsgT = 1.2;
    }

    void cycleFireMode() {
        player.fireMode = (player.fireMode + 1) % 3;
        player.burstLeft = 0;
        shootMsg("FIRE: " + FIRE_MODE_NAMES[player.fireMode]);
        clickSound();
    }

    // F key: kick the door in front of you. Knocks closed doors open,
    // staggers + damages enemies standing right behind them.
    void kickDoor() {
        if (player.health <= 0) {
            return;
        }

        double fx = Math.cos(player.angle);
        double fy = Math.sin(player.angle);

        Door best = null;
        double bestD = KICK_RANGE;

        for (Door door : doors) {
            if (!door.closed() || door.opening) {
                continue;
            }

            double dx = door.centerX() - player.x;
            double dy = door.centerY() - player.y;
            double d = Math.hypot(dx, dy);

            if (d > KICK_RANGE) {
                continue;
            }

            // Must be roughly in front of the player.
            if (d > 1 && (dx * fx + dy * fy) / d < 0.6) {
                continue;
            }

            // Reach check: cast toward the door center; whatever the
            // ray hits first must be this door (not a wall / another
            // door). los() can't be used - it treats the door itself
            // as blocking.
            double toDoor = Math.atan2(dy, dx);
            RayHit reach = raycast(player.x, player.y, toDoor, d + 40);

            if (reach.door < 0 || doors.get(reach.door) != door) {
                continue;
            }

            if (best == null || d < bestD) {
                best = door;
                bestD = d;
            }
        }

        if (best == null) {
            return;
        }

        best.opening = true;
        emitNoise(95, 0.35);
        muzzle = 0.05;
        recoil = Math.min(14, recoil + 2);
        player.score += 5;

        // Blast cone behind the door: stagger + damage campers.
        double bx = best.centerX() + fx * 60;
        double by = best.centerY() + fy * 60;

        for (Enemy enemy : enemies) {
            if (enemy.dead) {
                continue;
            }

            double ed = Math.hypot(enemy.x - bx, enemy.y - by);

            if (ed > 190) {
                continue;
            }

            if (!los(bx, by, enemy.x, enemy.y)) {
                continue;
            }

            enemy.health -= KICK_DAMAGE;
            enemy.flash = 0.12;
            enemy.shootCd = Math.max(enemy.shootCd, KICK_STUN);
            enemy.aiT = Math.min(enemy.aiT, 0.1);
            enemy.aiState = 1;

            impacts.add(new Impact(enemy.x, enemy.y));

            if (enemy.health <= 0) {
                killEnemy(enemy);
                player.score += 100;
            }
        }

        shootMsg("DOOR KICKED!");
        kickSound();
    }

    void shoot() {
        shootOne();
    }

    // One trigger pull. Strict modes: AUTO fires 1 round per call
    // (update loop calls it while held), BURST fires exactly 3 then
    // stops until the next trigger edge, SEMI fires 1 per edge only.
    void shootOne() {

        if (player.health <= 0) {
            return;
        }

        double now = nowSec();

        double fireDelay = player.weapon == 0 ? 0.11 : 0.22;

        if (now - lastShot < fireDelay) {
            return;
        }

        if (player.reloading) {
            return;
        }

        if (player.weapon == 1) {
            // Pistol stays simple: 1 shot per click, no burst/auto.
            if (!triggerEdge) {
                return;
            }
        } else if (player.fireMode == 2) {
            // Rifle SEMI: only on a fresh trigger edge.
            if (!triggerEdge) {
                return;
            }
        } else if (player.fireMode == 1) {
            // Rifle BURST: exactly 3 per edge, then stop.
            if (player.burstLeft <= 0) {
                return;
            }
        }

        triggerEdge = false;

        int currentMag = player.weapon == 0
                ? player.mag
                : player.secondaryMag;

        if (currentMag <= 0) {

            startReload();

            return;
        }

        if (player.weapon == 0) {
            player.mag--;
        } else {
            player.secondaryMag--;
        }

        lastShot = now;

        if (player.weapon == 0 && player.fireMode == 1) {
            player.burstLeft--;
        }

        if (player.weapon == 0) {
            gunSound();
        } else {
            secondarySound();
        }

        emitNoise(player.weapon == 0 ? 108 : 102, 0.45);

        // Tight base spread on BOTH axes (X = angle jitter, Y =
        // verticalSpread below). Extra spread while moving / sprinting
        // so standing still feels accurate but run-and-gun sprays.
        double movePenalty =
                Math.min(
                        1.0,
                        Math.hypot(velX, velY) / 300.0
                ) * MOVE_SPREAD_PENALTY +
                (player.sprinting ? MOVE_SPREAD_PENALTY * 0.5 : 0);

        double baseSpread = player.weapon == 0
                ? BULLET_SPREAD
                : SECONDARY_SPREAD;

        double adsTighten = 1.0 - ads01 * 0.65;

        double shotSpread = (baseSpread + movePenalty) * adsTighten;

        // The gun always fires along the camera/player forward axis.  Using
        // the angle from an off-centre muzzle to the impact point made every
        // round yaw sideways (especially at close walls), which read as a
        // diagonal shot even with the crosshair perfectly centered.
        double angle =
                player.angle +
                (rand.nextDouble() * 2.0 - 1.0) * shotSpread;
        Bullet bullet =
                new Bullet(
                        barrelWorldX() +
                        Math.cos(angle) * 8,

                        barrelWorldY() +
                        Math.sin(angle) * 8,

                        angle
                );

        bullets.add(bullet);

        bullet.damage = player.weapon == 0 ? 25 : 35;
        createMuzzleSmoke(bullet.x, bullet.y);
        // Vertical (Y) spread, centered on the crosshair. Positive
        // values fly above the crosshair, negative below - same sign
        // convention as the tracer renderer so shots visually
        // converge on HEIGHT/2 with jitter on BOTH axes.
        double baseVert = BULLET_VERTICAL_SPREAD
                * (player.weapon == 0 ? 1.0 : 0.75);

        // Vertical aim: the round starts slightly below eye level (muzzle
        // height) and climbs toward the crosshair line over its flight.
        double muzzleH = player.crouched ? 0.44 : 0.47;
        bullet.height01 = muzzleH;
        // World-space vertical speed so the bullet converges on the
        // crosshair height (~0.52) at ~700 units, then keeps drifting up.
        double convergeDist = 700.0;
        bullet.vVel = (0.52 - muzzleH) * bullet.speed / convergeDist;
        bullet.verticalSpread =
                (rand.nextDouble() * 2.0 - 1.0)
                * (baseVert + movePenalty * 0.8)
                * adsTighten;

        // Center-routed tracer: a tail tied to the low-right viewmodel muzzle
        // made a straight bullet look diagonal on a flat screen. This follows
        // the real round's forward screen bearing instead.
        Tracer tracer = new Tracer(0, 0, 0, 0);
        // Keep the tracer head on the same bearing as the real bullet.
        double tracerOffset = normAng(angle - player.angle) / (viewFov() * 0.5)
                * (WIDTH * 0.5);
        tracer.s1x = WIDTH / 2.0 + tracerOffset;
        tracer.s1y = HEIGHT / 2.0 + 92;
        tracer.s2x = WIDTH / 2.0 + tracerOffset;
        tracer.s2y = HEIGHT / 2.0 - bullet.verticalSpread * 900
                + (rand.nextDouble() * 2.0 - 1.0) * 6;
        tracer.hasScreen = true;
        tracer.life = 0.12;
        tracers.add(tracer);

        crossCol = YELLOW;

        muzzle = 0.045;
        muzzleX = 0.6;
        muzzleY = (rand.nextDouble() * 2.0 - 1.0) * 0.35;

        recoil =
                Math.min(
                        14,
                        recoil + (player.weapon == 0 ? 6 : 8)
                );
        recoilPitch =
                Math.min(
                        0.05,
                        recoilPitch + (player.weapon == 0 ? 0.010 : 0.014)
                );
        slideKick = 1.0;
        triggerPull = 1.0;
        shellT = 0;
        shellX = player.weapon == 0 ? WIDTH - 300 : 700;
        shellY = player.weapon == 0 ? HEIGHT - 120 : HEIGHT - 110;
        shellVX = 260 + rand.nextDouble() * 160;
        shellVY = -320 - rand.nextDouble() * 140;

        if ((player.weapon == 0 && player.mag == 0)
                || (player.weapon == 1 && player.secondaryMag == 0)) {
            startReload();
        }
    }

    void startReload() {

        if (player.reloading) {
            return;
        }

        int currentMag = player.weapon == 0
                ? player.mag
                : player.secondaryMag;
        int currentMagSize = player.weapon == 0
                ? player.magSize
                : player.secondaryMagSize;
        int currentReserve = player.weapon == 0
                ? player.reserve
                : player.secondaryReserve;

        if (currentMag >= currentMagSize) {
            return;
        }

        if (currentReserve <= 0) {
            return;
        }

        reloadSound();

        player.reloading = true;
        player.reloadT = 0;
    }

    void updateReload(
            double dt
    ) {

        if (!player.reloading) {
            return;
        }

        player.reloadT += dt;

        if (player.reloadT >=
                Player.RELOAD_TIME) {

            int currentMag = player.weapon == 0
                    ? player.mag
                    : player.secondaryMag;
            int currentMagSize = player.weapon == 0
                    ? player.magSize
                    : player.secondaryMagSize;
            int currentReserve = player.weapon == 0
                    ? player.reserve
                    : player.secondaryReserve;
            int take = Math.min(
                    currentMagSize - currentMag,
                    currentReserve
            );

            if (player.weapon == 0) {
                player.mag += take;
                player.reserve -= take;
            } else {
                player.secondaryMag += take;
                player.secondaryReserve -= take;
            }

            player.reloading = false;
            player.reloadT = 0;
        }
    }

    double reloadDip() {

        if (!player.reloading) {
            return 0;
        }

        double t =
                player.reloadT /
                Player.RELOAD_TIME;

        if (t < 0.25) {
            return t / 0.25;
        }

        if (t > 0.75) {
            return (1 - t) / 0.25;
        }

        return 1;
    }

    double cameraHorizon() {
        return HEIGHT / 2.0
                + player.pitch * 900
                - player.crouchAmount * 90;
    }

    // Horizon used for the floor / ceiling backdrop. Now moves with camera
    // pitch so the floor and roof stay properly aligned with the world
    // (walls/doors/enemies all use cameraHorizon(); now the backdrop does too).
    double backdropHorizon() {
        return cameraHorizon();
    }

    // Sideways eye offset (world units) from leaning. Q leans left so
    // the eye moves left, E leans right so the eye moves right. Used
    // for rendering (walls, enemies, tracers) so leaning peeks around
    // corners instead of only rolling the camera.
    double leanEyeX() {
        return Math.cos(
                player.angle +
                Math.PI / 2
        ) * player.lean * LEAN_EYE_SHIFT;
    }

    double leanEyeY() {
        return Math.sin(
                player.angle +
                Math.PI / 2
        ) * player.lean * LEAN_EYE_SHIFT;
    }

    double eyeX() {
        double back = thirdPerson ? 380 : 0;
        // A slight shoulder offset keeps the avatar out of the exact centre.
        double shoulder = thirdPerson ? -46 : 0;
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

    double eyeY() {
        double back = thirdPerson ? 380 : 0;
        double shoulder = thirdPerson ? -46 : 0;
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

    // Effective field of view: narrows while aiming (zoom feel).
    double viewFov() {
        return FOV + (ADS_FOV - FOV) * ads01;
    }

    // Screen-space shift of the whole 3D view while leaning, so the
    // world visibly slides sideways as the eye moves. Positive lean
    // (Q = left) pushes the picture right, like a real head move.
    int leanShiftX() {
        return (int)(player.lean * 70);
    }

    void emitNoise(double decibels, double duration) {
        if (decibels >= player.noiseDb || player.noiseT <= 0) {
            player.noiseDb = decibels;
        }
        player.noiseT = Math.max(player.noiseT, duration);
    }

    double noiseRadius(double decibels) {
        // Every 20 dB is roughly ten times the audible distance here.
        return Math.min(1800, 140 * Math.pow(10, (decibels - 55) / 20.0));
    }

    // World position of the barrel tip the bullet leaves from. Kept
    // in sync with the spawn point in shootOne() so the tracer tail
    // matches the round's actual origin.
    double barrelWorldX() {
        double sideX = Math.cos(player.angle + Math.PI / 2);
        double gunSide = player.weapon == 0 ? 14 : 10;
        return player.x + Math.cos(player.angle) * 52
                + sideX * gunSide * (1 - ads01 * 0.8);
    }

    double barrelWorldY() {
        double sideY = Math.sin(player.angle + Math.PI / 2);
        double gunSide = player.weapon == 0 ? 14 : 10;
        return player.y + Math.sin(player.angle) * 52
                + sideY * gunSide * (1 - ads01 * 0.8);
    }

    // World position the crosshair is aimed at: the wall/door point under
    // the center ray, or a far point if the ray hits nothing. Firing at
    // this point is what makes rounds converge on the crosshair.
    double[] crosshairWorldHit() {
        RayHit hit = raycast(eyeX(), eyeY(), player.angle, 3000);
        if (hit.idx >= 0 || hit.door >= 0) {
            return new double[]{hit.hx, hit.hy};
        }
        return new double[]{
                eyeX() + Math.cos(player.angle) * hit.dist,
                eyeY() + Math.sin(player.angle) * hit.dist
        };
    }

    // 3D projection of a point at a fractional wall height (0 = floor,
    // 1 = ceiling). Used for bullets, impacts and tracers so they sit at
    // the right height on screen with distance-correct scaling.
    int[] projectHeight(double dist, double height01) {
        int horizon = (int)cameraHorizon();
        double wallH = HEIGHT * WALL_SCALE / Math.max(1.0, dist);
        wallH = Math.max(24, Math.min(HEIGHT * 2.0, wallH));
        int feetY = horizon + (int)(wallH / 2.0);
        int y = feetY - (int)(wallH * height01);
        return new int[]{horizon, feetY, (int)wallH, y};
    }

    // Screen position of the barrel tip. When aiming the gun centers
    // on the crosshair (vanishing point); at the hip it sits low-right
    // like the viewmodel. Falls back to the muzzle anchor if the
    // projection is off-screen.
    int[] barrelToScreen() {
        // Forward viewmodel: tip sits low-right in hip fire and moves toward
        // the center while aiming.
        if (player.weapon == 0) {
            double swayAmp = (1 - ads01 * 0.85);
            double gunSwayX = (bobX + swayX) * swayAmp;
            double gunSwayY = (bobY + swayY) * swayAmp;
            double kick = recoil * 1.4;
            double reload = reloadDip();
            double dip = reload * 120 + player.crouchAmount * 35;
            double cx = WIDTH - 185 + gunSwayX;
            double cy = HEIGHT - 35 + gunSwayY + kick + dip;
            if (ads01 > 0) {
                cx += (WIDTH / 2.0 - cx) * ads01 * 0.55;
                cy += (HEIGHT / 2.0 + 60 - cy) * ads01 * 0.55;
            }
            int gx = (int) cx + leanShiftX();
            int gy = (int) cy - 300 + (int) (slideKick * 8);
            return new int[]{gx, gy};
        }
        if (ads01 > 0.5) {
            int gx = WIDTH / 2 + leanShiftX();
            int gy = HEIGHT / 2;
            return new int[]{gx, gy};
        }
        double swayAmp = (1 - ads01 * 0.85);
        double sx = (bobX * 0.7 + this.swayX) * swayAmp;
        double sy = (bobY * 0.7 + this.swayY) * swayAmp;
        double kick = recoil * 1.2;
        double dip = reloadDip() * 90 + player.crouchAmount * 25;
        double cx = WIDTH / 2.0 + 40 + sx;
        double cy = HEIGHT - 150 + sy + kick + dip;
        if (ads01 > 0) {
            cx += (WIDTH / 2.0 - cx) * ads01 * 0.55;
            cy += (HEIGHT / 2.0 + 60 - cy) * ads01 * 0.55;
        }
        int gx = (int) cx + leanShiftX();
        int gy = (int) cy - 125 + (int) (slideKick * 8);
        return new int[]{gx, gy};
    }

    int weaponMuzzleScreenX() {
        // Forward viewmodels sit near center-bottom.
        return (int) (WIDTH - 185 + bobX + swayX) + leanShiftX();
    }

    int weaponMuzzleScreenY() {
        return player.weapon == 0
                ? (int)(
                        HEIGHT - 335 +
                        bobY +
                        recoil * 1.4 +
                        reloadDip() * 120 +
                        player.crouchAmount * 35
                )
                : (int)(
                        HEIGHT - 279 +
                        bobY * 0.7 +
                        recoil * 1.2 +
                        reloadDip() * 90 +
                        player.crouchAmount * 25
                );
    }

    // ============================================================
    // AI
    // ============================================================

    double[] chooseReachableWaypoint(
            Enemy enemy,
            double tx,
            double ty
    ) {

        if (free(
                tx,
                ty,
                enemy.radius + 2
        )) {

            return new double[]{
                    tx,
                    ty
            };
        }

        double[] best = {
                enemy.x,
                enemy.y
        };

        double bestDist =
                Double.MAX_VALUE;

        for (int i = 0; i < 16; i++) {

            double angle =
                    i *
                    Math.PI *
                    2 /
                    16.0;

            for (int r = 60;
                 r <= 300;
                 r += 60) {

                double px =
                        tx +
                        Math.cos(angle) *
                        r;

                double py =
                        ty +
                        Math.sin(angle) *
                        r;

                if (!free(
                        px,
                        py,
                        enemy.radius + 2
                )) {
                    continue;
                }

                double d =
                        Math.hypot(
                                px - tx,
                                py - ty
                        );

                if (d < bestDist) {

                    bestDist = d;

                    best[0] = px;
                    best[1] = py;
                }
            }
        }

        return best;
    }

    void updateEnemies(
            double dt
    ) {

        for (Enemy enemy : enemies) {

            if (enemy.dead) {
                continue;
            }

            enemy.flash =
                    Math.max(
                            0,
                            enemy.flash - dt
                    );

            enemy.muzzleT =
                    Math.max(
                            0,
                            enemy.muzzleT - dt
                    );

            enemy.shootCd -= dt;
            enemy.aiT -= dt;

            double dx =
                    player.x - enemy.x;

            double dy =
                    player.y - enemy.y;

            double distance =
                    Math.hypot(dx, dy);

            boolean canSee =
                    los(
                            enemy.x,
                            enemy.y,
                            player.x,
                            player.y
                    );

            boolean heard = player.noiseT > 0
                    && distance <= noiseRadius(player.noiseDb);

            // Enemies do not track or pursue the player until they have
            // actually seen them at close range.
            if (!enemy.noticed
                    && ((canSee && distance < 650) || heard)) {
                enemy.noticed = true;
                enemy.aiT = 0;
            }

            if (canSee || heard) {
                enemy.lastSeenX = player.x;
                enemy.lastSeenY = player.y;
            }

            if (enemy.aiT <= 0) {

                enemy.aiT =
                        0.8 +
                        rand.nextDouble() *
                        1.5;

                if (!enemy.noticed) {
                    enemy.aiState = 3;

                } else if (canSee &&
                           distance < 800) {

                    enemy.aiState = 1;

                } else if (distance > 900) {

                    enemy.aiState = 0;

                } else {

                    enemy.aiState = 2;
                }

                if (rand.nextDouble() < 0.2) {
                    enemy.strafeDir *= -1;
                }
            }

            double tx = enemy.x;
            double ty = enemy.y;

            if (enemy.aiState == 0) {

                tx = canSee ? player.x : enemy.lastSeenX;
                ty = canSee ? player.y : enemy.lastSeenY;

            } else if (enemy.aiState == 1) {

                double targetX = canSee ? player.x : enemy.lastSeenX;
                double targetY = canSee ? player.y : enemy.lastSeenY;
                double targetDX = targetX - enemy.x;
                double targetDY = targetY - enemy.y;
                double targetDistance = Math.hypot(targetDX, targetDY);

                double angle =
                        Math.atan2(
                                targetDY,
                                targetDX
                        );

                double side =
                        angle +
                        Math.PI / 2 *
                        enemy.strafeDir;

                double desired =
                        Math.max(
                                        260,
                                        Math.min(
                                                500,
                                                targetDistance
                                )
                        );

                tx =
                        targetX -
                        Math.cos(angle) *
                        desired +
                        Math.cos(side) *
                        170;

                ty =
                        targetY -
                        Math.sin(angle) *
                        desired +
                        Math.sin(side) *
                        170;

            } else if (enemy.aiState == 2) {

                double angle =
                        Math.atan2(
                                dy,
                                dx
                        );

                tx =
                        enemy.x -
                        Math.cos(angle) *
                        120;

                ty =
                        enemy.y -
                        Math.sin(angle) *
                        120;
            }

            double[] waypoint =
                    chooseReachableWaypoint(
                            enemy,
                            tx,
                            ty
                    );

            enemy.wx = waypoint[0];
            enemy.wy = waypoint[1];

            double wx =
                    enemy.wx - enemy.x;

            double wy =
                    enemy.wy - enemy.y;

            double wl =
                    Math.hypot(wx, wy);

            boolean moved = false;

            if (wl > 10) {

                wx /= wl;
                wy /= wl;

                double step =
                        enemy.speed * dt;

                double ex =
                        enemy.x +
                        wx * step;

                double ey =
                        enemy.y +
                        wy * step;

                if (free(
                        ex,
                        ey,
                        enemy.radius + 2
                )) {

                    enemy.x = ex;
                    enemy.y = ey;

                    moved = true;

                } else if (free(
                        ex,
                        enemy.y,
                        enemy.radius + 2
                )) {

                    enemy.x = ex;

                    moved = true;

                } else if (free(
                        enemy.x,
                        ey,
                        enemy.radius + 2
                )) {

                    enemy.y = ey;

                    moved = true;
                }
            }

            if (!moved) {

                enemy.aiT = 0;

                enemy.wx = enemy.x;
                enemy.wy = enemy.y;
            }

            // Smooth velocity tracking: walk phase advances by real speed
            // so leg swings match movement instead of ticking constantly.
            enemy.prevX = enemy.x - wx * (moved ? enemy.speed * dt : 0);
            enemy.prevY = enemy.y - wy * (moved ? enemy.speed * dt : 0);
            double vx = moved ? wx * enemy.speed : 0;
            double vy = moved ? wy * enemy.speed : 0;
            enemy.vx += (vx - enemy.vx) * Math.min(1, dt * 8);
            enemy.vy += (vy - enemy.vy) * Math.min(1, dt * 8);
            double spd = Math.hypot(enemy.vx, enemy.vy);
            enemy.walk += dt * (2 + spd * 0.09);

            enemy.raise =
                    Math.max(
                            0,
                            Math.min(
                                    1,
                    enemy.noticed &&
                    canSee &&
                                    distance < 750
                                            ? 1
                                            : 0
                            )
                    );

            if (enemy.noticed &&
                canSee &&
                distance < 1000 &&
                enemy.shootCd <= 0) {

                double enemyAngle =
                        Math.atan2(
                                dy,
                                dx
                        );

                double spread =
                        (rand.nextDouble() - 0.5) * 0.08;

                double angle =
                        enemyAngle +
                        spread;

                double sx =
                        enemy.x +
                        Math.cos(angle) *
                        25;

                double sy =
                        enemy.y +
                        Math.sin(angle) *
                        25;

                enemyBullets.add(
                        new Bullet(sx, sy, angle, true)
                );

                enemyShotSound();

                // Brief gunfire ping so the minimap is a hint, not a
                // wallhack. No constant enemy dots anymore.
                pings.add(new Ping(enemy.x, enemy.y));

                enemy.muzzleT = 0.08;

                enemy.shootCd =
                        0.75 +
                        rand.nextDouble() *
                        1.5;
            }
        }
    }

    void killEnemy(Enemy enemy) {
        if (enemy.dead) {
            return;
        }

        enemy.dead = true;
        enemy.health = 0;
        enemy.deathT = 0;
        enemy.aiState = 2;
        enemy.ragdollVX = (rand.nextDouble() - 0.5) * 150;
        enemy.ragdollVY = (rand.nextDouble() - 0.5) * 150;
        enemy.ragdollAngle = (rand.nextBoolean() ? 1 : -1)
                * (0.15 + rand.nextDouble() * 0.25);
    }

    // ============================================================
    // UPDATE
    // ============================================================

    void updateGame(
            double dt
    ) {

        timeNow += dt;

        if (player.health <= 0) {

            shootingHeld = false;

            return;
        }

        double rawLook =
                Math.max(
                        -MOUSE_FRAME_MAX,
                        Math.min(
                                MOUSE_FRAME_MAX,
                                pendingLook
                        )
                );

        double rawPitch =
                Math.max(
                        -MOUSE_FRAME_MAX,
                        Math.min(
                                MOUSE_FRAME_MAX,
                                pendingPitch
                        )
                );

        pendingLook -= rawLook;
        pendingPitch -= rawPitch;

        // Mouse events arrive in uneven batches on Swing. Exponential
        // filtering turns those bursts into a continuous camera motion while
        // retaining a fast 38 Hz response (no floaty controller feel).
        double aimSmooth = 1.0 - Math.exp(-dt * 38.0);
        filteredLook += (rawLook - filteredLook) * aimSmooth;
        filteredPitch += (rawPitch - filteredPitch) * aimSmooth;
        double look = filteredLook;
        double pitchMove = filteredPitch;

        player.angle +=
                look * MOUSE_SENS * (1.0 - ads01 * (1.0 - ADS_SENS_SCALE));

        player.pitch +=
                -pitchMove * MOUSE_Y_SENS * (1.0 - ads01 * (1.0 - ADS_SENS_SCALE));

        player.pitch =
                Math.max(
                        -PITCH_MAX,
                        Math.min(
                                PITCH_MAX,
                                player.pitch
                        )
                );

        // Mouse flick adds a touch of gun sway (decays in update loop).
        swayX = Math.max(-14, Math.min(14, swayX + look * 0.05));
        swayY = Math.max(-10, Math.min(10, swayY + pitchMove * 0.03));

        player.crouched = keys[KeyEvent.VK_C];

        player.sprinting = keys[KeyEvent.VK_SHIFT]
                && !player.crouched
                && (keys[KeyEvent.VK_W]
                    || keys[KeyEvent.VK_A]
                    || keys[KeyEvent.VK_S]
                    || keys[KeyEvent.VK_D]);

        double leanTarget = 0;
        if (keys[KeyEvent.VK_Q]) {
            leanTarget += 1;
        }
        if (keys[KeyEvent.VK_E]) {
            leanTarget -= 1;
        }
        player.lean += (leanTarget - player.lean) * Math.min(1, dt * 12);

        player.noiseT = Math.max(0, player.noiseT - dt);
        if (player.sprinting) {
            emitNoise(78, 0.18);
        }

        double crouchTarget = player.crouched ? 1 : 0;
        player.crouchAmount +=
                (crouchTarget - player.crouchAmount) *
                Math.min(1, dt * 12);

        double moveX = 0;
        double moveY = 0;

        if (keys[KeyEvent.VK_W]) {

            moveX +=
                    Math.cos(
                            player.angle
                    );

            moveY +=
                    Math.sin(
                            player.angle
                    );
        }

        if (keys[KeyEvent.VK_S]) {

            moveX -=
                    Math.cos(
                            player.angle
                    );

            moveY -=
                    Math.sin(
                            player.angle
                    );
        }

        if (keys[KeyEvent.VK_A]) {

            moveX +=
                    Math.cos(
                            player.angle -
                            Math.PI / 2
                    );

            moveY +=
                    Math.sin(
                            player.angle -
                            Math.PI / 2
                    );
        }

        if (keys[KeyEvent.VK_D]) {

            moveX +=
                    Math.cos(
                            player.angle +
                            Math.PI / 2
                    );

            moveY +=
                    Math.sin(
                            player.angle +
                            Math.PI / 2
                    );
        }

        double len =
                Math.hypot(
                        moveX,
                        moveY
                );

        if (len > 0) {

            moveX /= len;
            moveY /= len;
        }

        double targetSpeed = player.crouched
                ? 135
                : player.sprinting ? 390 : player.speed;

        // Aiming slows movement a touch.
        targetSpeed *= (1.0 - ads01 * 0.35);

        double targetVX =
                moveX *
                targetSpeed;

        double targetVY =
                moveY *
                player.speed;

        double accel =
                Math.min(
                        1,
                        dt * 14
                );

        velX +=
                (
                        targetVX -
                        velX
                ) *
                accel;

        velY +=
                (
                        targetVY -
                        velY
                ) *
                accel;

        double nextX =
                player.x +
                velX * dt;

        double nextY =
                player.y +
                velY * dt;

        if (free(
                nextX,
                nextY,
                22
        )) {

            player.x = nextX;
            player.y = nextY;

        } else {

            if (free(
                    nextX,
                    player.y,
                    22
            )) {

                player.x = nextX;

            } else {

                velX = 0;
            }

            if (free(
                    player.x,
                    nextY,
                    22
            )) {

                player.y = nextY;

            } else {

                velY = 0;
            }
        }

        updateReload(dt);

        updateEnemies(dt);

        // --------------------------------------------------------
        // BULLETS
        // --------------------------------------------------------

        Iterator<Bullet> bi =
                bullets.iterator();

        while (bi.hasNext()) {

            Bullet bullet =
                    bi.next();

            if (!bullet.update(dt)) {

                bi.remove();

                continue;
            }

            // Bullet climbs toward the crosshair line as it flies (matches
            // the vVel set at spawn). Spread only decides the final height.
            bullet.height01 += bullet.vVel * dt;
            bullet.height01 = Math.max(0.05, Math.min(1.2, bullet.height01));

            if (hitsWall(bullet)) {

                Impact wallImpact = new Impact(
                        bullet.x,
                        bullet.y,
                        bullet.verticalSpread
                );
                wallImpact.height01 = bullet.height01;
                impacts.add(wallImpact);
                createWallDebris(bullet.x, bullet.y, bullet.height01);

                bi.remove();

                continue;
            }

            boolean hit = false;

            // Screen-space Y of this bullet from its real 3D height, so
            // hits line up with the rendered tracer and crosshair.
            double bDist = Math.hypot(bullet.x - eyeX(), bullet.y - eyeY());
            int[] bProj = projectHeight(bDist, bullet.height01);
            int bulletScreenY = bProj[3] - (int)(bullet.verticalSpread * 300);

            for (Enemy enemy : enemies) {

                if (enemy.dead) {
                    continue;
                }

                double enemyDistance =
                        Math.hypot(
                                enemy.x - player.x,
                                enemy.y - player.y
                        );

                if (Math.abs(bullet.verticalSpread) < 0.09
                        && Math.abs(bullet.height01 - 0.52) < 0.30
                        && lineHits(bullet, enemy)
                        && bulletHitsEnemyY(
                                bulletScreenY,
                                enemyDistance)) {

                    enemy.health -= bullet.damage;
                    enemy.flash = 0.12;

                    hitSound();

                    Impact fleshImpact = new Impact(
                            enemy.x,
                            enemy.y,
                            bullet.verticalSpread
                    );
                    fleshImpact.height01 = bullet.height01;
                    impacts.add(fleshImpact);

                    createHitParticles(
                            enemy.x,
                            enemy.y
                    );

                    if (enemy.health <= 0) {
                        killEnemy(enemy);
                        player.score += 100;
                    }

                    hit = true;

                    break;
                }
            }

            if (hit) {
                bi.remove();
            }
        }

        Iterator<Bullet> ei = enemyBullets.iterator();
        while (ei.hasNext()) {
            Bullet bullet = ei.next();

            if (!bullet.update(dt)) {
                ei.remove();
                continue;
            }

            if (hitsWall(bullet)) {
                impacts.add(new Impact(bullet.x, bullet.y));
                ei.remove();
                continue;
            }

            if (lineHitsPlayer(bullet)) {
                player.health = Math.max(0, player.health - 2 - rand.nextInt(3));
                impacts.add(new Impact(player.x, player.y));
                ei.remove();
            }
        }

        Iterator<Enemy> deadEnemies = enemies.iterator();
        while (deadEnemies.hasNext()) {
            Enemy enemy = deadEnemies.next();

            if (!enemy.dead) {
                continue;
            }

            enemy.deathT += dt;
            enemy.x += enemy.ragdollVX * dt;
            enemy.y += enemy.ragdollVY * dt;
            enemy.ragdollVX *= Math.max(0, 1 - dt * 3.5);
            enemy.ragdollVY *= Math.max(0, 1 - dt * 3.5);
            enemy.ragdollAngle += dt * (enemy.ragdollAngle >= 0 ? 1.5 : -1.5);

            if (enemy.deathT > 1.8) {
                deadEnemies.remove();
            }
        }

        // --------------------------------------------------------
        // TRACERS
        // --------------------------------------------------------

        Iterator<Tracer> ti =
                tracers.iterator();

        while (ti.hasNext()) {

            Tracer tracer =
                    ti.next();

            tracer.age += dt;

            if (tracer.age >=
                    tracer.life) {

                ti.remove();
            }
        }

        // --------------------------------------------------------
        // IMPACTS
        // --------------------------------------------------------

        Iterator<Impact> ii =
                impacts.iterator();

        while (ii.hasNext()) {

            Impact impact =
                    ii.next();

            impact.age += dt;

            if (impact.age > 0.25) {
                ii.remove();
            }
        }

        // --------------------------------------------------------
        // PARTICLES
        // --------------------------------------------------------

        Iterator<Particle> pi =
                particles.iterator();

        while (pi.hasNext()) {

            Particle particle =
                    pi.next();

            particle.age += dt;

            particle.x +=
                    particle.vx * dt;

            particle.y +=
                    particle.vy * dt;
            particle.height01 += particle.vz * dt;

            if (particle.age >=
                    particle.life) {

                pi.remove();
            }
        }

        timeNow += dt;

        muzzle =
                Math.max(
                        0,
                        muzzle - dt * 6.0
                );
        muzzleX = Math.max(0, muzzleX - dt * 6);
        muzzleY *= Math.max(0, 1 - dt * 8);

        recoil =
                Math.max(
                        0,
                        recoil - dt * 34
                );
        recoilPitch *= Math.max(0, 1 - dt * 7);
        // Recoil kicks the view up briefly, then settles.
        player.pitch += recoilPitch * dt * 2.0;
        player.pitch = Math.max(-PITCH_MAX,
                Math.min(PITCH_MAX, player.pitch));
        slideKick = Math.max(0, slideKick - dt * 5);
        triggerPull = Math.max(0, triggerPull - dt * 6);
        if (shellT < 2) {
            shellT += dt;
            shellX += shellVX * dt;
            shellY += shellVY * dt;
            shellVY += 1500 * dt;
            shellVX *= Math.max(0, 1 - dt * 1.5);
        }

        double currentSpeed =
                Math.hypot(
                        velX,
                        velY
                );

        if (currentSpeed > 20) {

            bob +=
                    dt *
                    (
                            5 +
                            9 *
                            currentSpeed /
                            Math.max(1, player.speed)
                    );

        } else {

            bob *=
                    Math.max(
                            0,
                            1 - 6 * dt
                    );
        }

        // Two-axis procedural gun motion: side-to-side sway, vertical bob,
        // eased toward targets so it never snaps.
        double targetBobX = Math.sin(bob) * 7 * Math.min(1,
                currentSpeed / 230.0 + 0.25);
        double targetBobY = Math.abs(Math.cos(bob)) * 5 * Math.min(1,
                currentSpeed / 230.0 + 0.25);
        bobX += (targetBobX - bobX) * Math.min(1, dt * 10);
        bobY += (targetBobY - bobY) * Math.min(1, dt * 10);
        swayX *= Math.max(0, 1 - dt * 6);
        swayY *= Math.max(0, 1 - dt * 6);

        if (shootingHeld ||
            keys[KeyEvent.VK_SPACE]) {

            if (player.weapon == 0 && player.fireMode == 0) {
                // AUTO: spray while held.
                triggerEdge = true;
                shootOne();
            } else if (player.weapon == 0 && player.fireMode == 1) {
                // BURST: exactly 3 shots per CLICK, paced by fireDelay.
                // The update loop keeps firing until burstLeft hits 0,
                // then stops even if the button is still held.
                shootOne();
            } else {
                // SEMI / pistol: one shot per fresh edge only.
                triggerEdge = false;
            }
        } else {
            triggerEdge = false;

            if (player.weapon == 0 && player.fireMode == 1) {
                player.burstLeft = 0;
            }
        }

        // Ease ADS in/out. Aiming slows you a touch (stable shooter).
        double adsTarget = aimingHeld && player.health > 0 ? 1 : 0;
        ads01 += (adsTarget - ads01) * Math.min(1, dt * 10);

        if (Math.abs(adsTarget - ads01) < 0.002) {
            ads01 = adsTarget;
        }

        if (hudMsgT > 0) {
            hudMsgT -= dt;

            if (hudMsgT <= 0) {
                hudMsg = "";
            }
        }

        // Animate opening doors + age minimap pings.
        for (Door door : doors) {
            if (door.opening && door.open01 < 1) {
                door.open01 = Math.min(1, door.open01 + dt * 3.2);
            }
        }

        Iterator<Ping> pingIt = pings.iterator();

        while (pingIt.hasNext()) {
            Ping ping = pingIt.next();
            ping.age += dt;

            if (ping.age > PING_LIFE) {
                pingIt.remove();
            }
        }

        if (crossCol == YELLOW) {
            crossCol = Color.WHITE;
        }
    }

    void createHitParticles(
            double x,
            double y
    ) {

        for (int i = 0; i < 8; i++) {

            double angle =
                    rand.nextDouble() *
                    Math.PI *
                    2;

            double speed =
                    40 +
                    rand.nextDouble() *
                    130;

            Particle p = new Particle(
                    x,
                    y,
                    Math.cos(angle) * speed,
                    Math.sin(angle) * speed,
                    0.3 + rand.nextDouble() * 0.2,
                    new Color(
                            200 + rand.nextInt(55),
                            40 + rand.nextInt(40),
                            30
                    ),
                    2 + rand.nextInt(3)
            );
            p.vz = 0.6 + rand.nextDouble() * 1.2;
            p.height01 = 0.5;
            particles.add(p);
        }

        // A few bright sparks that fly farther.
        for (int i = 0; i < 3; i++) {
            double angle = rand.nextDouble() * Math.PI * 2;
            double speed = 180 + rand.nextDouble() * 160;
            Particle p = new Particle(
                    x, y,
                    Math.cos(angle) * speed,
                    Math.sin(angle) * speed,
                    0.22,
                    new Color(255, 210, 120),
                    2
            );
            p.vz = 1.0 + rand.nextDouble();
            p.height01 = 0.52;
            particles.add(p);
        }
    }

    void createWallDebris(double x, double y, double height01) {
        for (int i = 0; i < 6; i++) {
            double angle = rand.nextDouble() * Math.PI * 2;
            double speed = 50 + rand.nextDouble() * 120;
            Particle p = new Particle(
                    x, y,
                    Math.cos(angle) * speed,
                    Math.sin(angle) * speed,
                    0.3 + rand.nextDouble() * 0.25,
                    new Color(160 + rand.nextInt(40),
                            150 + rand.nextInt(30), 130),
                    2 + rand.nextInt(2)
            );
            p.vz = 0.4 + rand.nextDouble() * 0.9;
            p.height01 = height01;
            particles.add(p);
        }
    }

    void createMuzzleSmoke(double x, double y) {
        for (int i = 0; i < 1; i++) {
            double angle = rand.nextDouble() * Math.PI * 2;
            double speed = 10 + rand.nextDouble() * 18;
            Particle p = new Particle(
                    x, y,
                    Math.cos(angle) * speed,
                    Math.sin(angle) * speed,
                    0.3 + rand.nextDouble() * 0.2,
                    new Color(150, 150, 155, 70),
                    2 + rand.nextInt(2)
            );
            p.vz = 0.5 + rand.nextDouble() * 0.5;
            p.height01 = 0.5;
            particles.add(p);
        }
    }

    // ============================================================
    // RENDERING HELPERS
    // ============================================================

    Color shade(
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

    int clamp(int value) {

        return Math.max(
                0,
                Math.min(
                        255,
                        value
                )
        );
    }

    double normAng(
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

    int[] worldToScreen(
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

    boolean occluded(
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

    // ============================================================
    // SCENE
    // ============================================================

    void renderScene(
            Graphics2D g
    ) {

        AffineTransform sceneTransform = g.getTransform();
        // Roll the camera a little AND shift it sideways so leaning
        // moves your viewpoint left/right like a real head lean.
        g.translate(leanShiftX(), 0);
        g.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);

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
            // Roll exposes the image corners; keep them clean.
            screen.setTransform(sceneTransform);
            screen.setColor(SCOPE_BLACK);
            screen.fillRect(0, 0, WIDTH, HEIGHT);
            screen.translate(leanShiftX(), 0);
            screen.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);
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

    void drawParticles(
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
    void drawThirdPersonPlayer(Graphics2D g) {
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

    void drawDoors(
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

    // ============================================================
    // ENEMIES
    // ============================================================

    void drawEnemies(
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

    void drawOneEnemy(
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

    void segLine(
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

    // ============================================================
    // TRACERS / IMPACTS
    // ============================================================

    void drawTracers(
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

    void drawGun(
            Graphics2D g
    ) {

        if (player.weapon == 1) {
            drawSecondaryGun(g);
            return;
        }

        // Forward-facing viewmodel: centered low, foreshortened toward
        // the crosshair (wide at stock, narrow at muzzle). Only a tiny
        // aim tilt — no big sideways rotation — so the barrel points
        // forward instead of up.
        double swayAmp = (1 - ads01 * 0.85);
        double gunSwayX = (bobX + swayX) * swayAmp;
        double gunSwayY = (bobY + swayY) * swayAmp;

        double kick =
                recoil * 1.4;

        double reload = reloadDip();

        double dip = reload * 120 + player.crouchAmount * 35;

        // Low-right; ADS eases toward screen center.
        double cxBase = WIDTH - 185 + gunSwayX;
        double cyBase = HEIGHT - 35 + gunSwayY + kick + dip;
        if (ads01 > 0) {
            cxBase += (WIDTH / 2.0 - cxBase) * ads01 * 0.55;
            cyBase += (HEIGHT / 2.0 + 60 - cyBase) * ads01 * 0.55;
        }
        int bx = (int) cxBase;

        int by = (int) cyBase;

        AffineTransform old =
                g.getTransform();

        double reloadTurn =
                reload * Math.sin(player.reloadT * 10) * 8;

        // Tiny tilt only (a few degrees) so barrel stays forward.
        double aimDX = (WIDTH / 2.0 + leanShiftX()) - bx;
        double tiltAng = Math.max(-0.06, Math.min(0.06, aimDX * 0.00012));
        g.rotate(
                tiltAng + player.lean * 0.02 + Math.toRadians(reloadTurn),
                bx,
                by
        );

        // Stock + grip at bottom center.
        g.setColor(new Color(25, 26, 30));
        g.fillRoundRect(bx - 26, by - 30, 52, 70, 10, 10);
        g.setColor(new Color(82, 48, 25));
        g.fillRoundRect(bx - 30, by + 30, 60, 44, 8, 8);

        // Hands.
        g.setColor(
                new Color(
                        205,
                        165,
                        125
                )
        );
        g.fillOval(bx - 30, by - 52, 60, 40);
        g.fillOval(bx - 26, by - 130, 52, 34);

        g.setColor(
                new Color(
                        170,
                        130,
                        95
                )
        );
        g.fillRoundRect(bx - 14, by - 46 + (int) (triggerPull * 4), 10, 22, 5, 5);

        // ========================================================
        // STOCK
        // ========================================================

        g.setColor(new Color(20, 23, 26));

        g.fillPolygon(
                new int[]{
                        bx - 25,
                        bx + 92,
                        bx + 112,
                        bx + 35,
                        bx - 25
                },
                new int[]{
                        by - 25,
                        by - 45,
                        by + 10,
                        by + 35,
                        by + 28
                },
                5
        );

        g.setColor(new Color(51, 56, 61));

        g.fillPolygon(
                new int[]{
                        bx - 10,
                        bx + 85,
                        bx + 96,
                        bx + 20,
                        bx - 10
                },
                new int[]{
                        by - 18,
                        by - 33,
                        by + 1,
                        by + 25,
                        by + 22
                },
                5
        );

        // RECEIVER: foreshortened quad (wide at stock, narrow forward).
        int receiverY = by - 190 + (int) (slideKick * 8);
        int receiverB = by - 40;
        g.setColor(
                new Color(
                        32,
                        33,
                        38
                )
        );
        g.fillPolygon(
                new int[]{bx - 34, bx + 34, bx + 20, bx - 20},
                new int[]{receiverB, receiverB, receiverY, receiverY},
                4
        );

        // Top detail + center sight (forward).
        g.setColor(
                new Color(
                        72,
                        73,
                        82
                )
        );
        g.fillRect(bx - 14, receiverY + 6, 28, 8);
        g.setColor(new Color(18, 19, 22));
        g.fillRect(bx - 8, receiverY - 14, 16, 20);
        g.setColor(new Color(160, 255, 160));
        g.fillOval(bx - 2, receiverY - 12, 5, 5);

        // Raised optic body, Picatinny rail teeth, ejection port and selector:
        // small details make the receiver read as a manufactured firearm.
        g.setColor(new Color(12, 14, 16));
        g.fillRoundRect(bx - 19, receiverY - 42, 38, 27, 5, 5);
        g.setColor(new Color(72, 88, 92));
        g.fillRoundRect(bx - 13, receiverY - 36, 26, 13, 4, 4);
        g.setColor(new Color(16, 17, 19));
        g.fillOval(bx - 8, receiverY - 34, 16, 10);
        g.setColor(new Color(90, 93, 96));
        for (int rail = -16; rail <= 16; rail += 6) {
            g.fillRect(bx + rail, receiverY - 5, 3, 8);
        }
        g.setColor(new Color(8, 10, 12));
        g.fillRoundRect(bx + 9, receiverY + 25, 8, 26, 3, 3);
        g.setColor(new Color(150, 154, 155));
        g.fillOval(bx - 19, receiverY + 32, 7, 7);

        // MAG: centered under receiver, fill shows rounds left.
        int magY = receiverB + 8;
        g.setColor(new Color(20, 21, 24));
        g.fillPolygon(
                new int[]{bx - 16, bx + 16, bx + 12, bx - 12},
                new int[]{magY, magY, magY + 70, magY + 70},
                4
        );

        int magFill =
                (int)(
                        70 *
                        player.mag /
                        (double)Math.max(
                                1,
                                player.magSize
                        )
                );

        g.setColor(new Color(48, 52, 57));
        g.fillRect(bx - 10, magY + 5, 20, 60);
        g.setColor(new Color(15, 17, 19));
        for (int slot = 0; slot < 5; slot++) {
            int sy = magY + 13 + slot * 10;
            g.fillRoundRect(bx - 7, sy, 5, 5, 2, 2);
            g.fillRoundRect(bx + 2, sy, 5, 5, 2, 2);
        }

        // BARREL: narrow forward quad from receiver to muzzle tip.
        int barrelY = receiverY - 110;
        g.setColor(
                new Color(
                        25,
                        26,
                        30
                )
        );
        g.fillPolygon(
                new int[]{bx - 20, bx + 20, bx + 12, bx - 12},
                new int[]{receiverY, receiverY, barrelY, barrelY},
                4
        );
        g.setColor(new Color(70, 71, 78));
        g.fillRect(bx - 12, barrelY, 24, 4);
        if (muzzle > 0.02) {
            g.setColor(new Color(255, 120, 30, (int) (45 * muzzle / 0.045)));
            g.fillRect(bx - 8, barrelY + 30, 16, 60);
        }

        // MUZZLE tip centered above receiver.
        int muzzleX = bx - 11;
        int muzzleY2 = barrelY - 16;
        g.setColor(
                new Color(
                        12,
                        13,
                        16
                )
        );
        g.fillRect(muzzleX, muzzleY2, 22, 18);
        g.setColor(Color.BLACK);
        g.fillOval(muzzleX + 5, muzzleY2 + 3, 12, 10);

        // Front hand on the forward grip.
        g.setColor(
                new Color(
                        205,
                        165,
                        125
                )
        );
        g.fillOval(bx - 26, receiverY + 46, 52, 34);

        // MUZZLE FLASH: tiny pop at the forward tip.
        if (muzzle > 0) {
            double flick = 0.85 + muzzleX * 0.008;
            int mx = muzzleX + 11 + (int) (muzzleY * 8);
            int my = muzzleY2 + 8;
            g.setColor(new Color(255, 190, 80, 140));
            int r = (int) (9 * flick);
            g.fillOval(mx - r / 2, my - r - 4, r, r);
            g.setColor(new Color(255, 245, 200));
            g.fillOval(mx - 2, my - 8, 5, 5);
        }

        drawShell(g);
        drawGunVignette(g);

        g.setTransform(old);
    }

    void drawShell(Graphics2D g) {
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

    void drawGunVignette(Graphics2D g) {
        // Soft shadow under the gun grounds it on screen.
        g.setColor(new Color(0, 0, 0, 50));
        g.fillOval(WIDTH - 560, HEIGHT - 60, 420, 40);
    }

    void drawSecondaryGun(Graphics2D g) {
        double swayAmp = (1 - ads01 * 0.85);
        double swayX = (bobX * 0.7 + this.swayX) * swayAmp;
        double swayY = (bobY * 0.7 + this.swayY) * swayAmp;
        double kick = recoil * 1.2;
        double dip = reloadDip() * 90 + player.crouchAmount * 25;

        // Low-right forward pistol; ADS eases toward screen center.
        double cxBase = WIDTH - 185 + swayX;
        double cyBase = HEIGHT - 150 + swayY + kick + dip;
        if (ads01 > 0) {
            cxBase += (WIDTH / 2.0 - cxBase) * ads01 * 0.55;
            cyBase += (HEIGHT / 2.0 + 60 - cyBase) * ads01 * 0.55;
        }
        int gripX = (int) cxBase;
        int topY = (int) cyBase - 45;

        AffineTransform old = g.getTransform();
        // Tiny tilt only so slide stays forward.
        double pAimDX = (WIDTH / 2.0 + leanShiftX()) - gripX;
        double pTilt = Math.max(-0.06, Math.min(0.06, pAimDX * 0.00012));
        g.rotate(pTilt, gripX, topY + 45);
        int slideBack = (int) (slideKick * 8);
        int trigPull = (int) (triggerPull * 4);

        // Grip + hand centered.
        g.setColor(new Color(35, 36, 42));
        g.fillPolygon(
                new int[]{gripX - 18, gripX + 18, gripX + 12, gripX - 24},
                new int[]{topY + 30, topY + 30, topY + 120, topY + 110},
                4
        );
        g.setColor(new Color(205, 165, 125));
        g.fillOval(gripX - 24, topY + 12, 50, 34);

        // Foreshortened slide narrowing toward crosshair.
        g.setColor(new Color(30, 31, 36));
        g.fillPolygon(
                new int[]{gripX - 26, gripX + 26, gripX + 14, gripX - 14},
                new int[]{topY + 30 + slideBack, topY + 30 + slideBack,
                        topY - 80, topY - 80},
                4
        );
        g.setColor(new Color(82, 84, 92));
        g.fillRect(gripX - 12, topY - 78, 24, 5);
        g.setColor(new Color(180, 255, 170));
        g.fillRect(gripX - 3, topY - 86, 6, 6);

        g.setColor(Color.BLACK);
        g.fillOval(gripX - 5, topY - 84, 10, 8);
        if (muzzle > 0) {
            double flick = 0.85 + (gripX % 7) * 0.02;
            int fx = gripX - 4 + slideBack / 2;
            g.setColor(new Color(255, 190, 80, 140));
            g.fillOval(fx, topY - 92, (int) (8 * flick), (int) (8 * flick));
            g.setColor(TRACER_CORE);
            g.fillOval(fx + 2, topY - 90, 4, 4);
        }

        if (shellT < 0.8) {
            double f = 1.0 - shellT / 0.8;
            g.setColor(new Color(220, 170, 60, (int)(255 * f)));
            g.fillOval((int)shellX, (int)shellY, 7, 7);
        }

        g.setTransform(old);
    }

    // ============================================================
    // HUD
    // ============================================================

    void drawHUD(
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
            g.rotate(player.lean * 0.12, WIDTH / 2.0, HEIGHT / 2.0);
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

    void drawStatusCard(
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

    void drawMinimap(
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
    void drawBigMap(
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

    // ============================================================
    // GAME LOOP
    // ============================================================

    @Override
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

    @Override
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

    // Soft darkened corners: focuses the eye on the centre and hides the
    // hard edge of the world. Precomputed once as a per-row span table so
    // only the edge pixels are touched each frame.
    private int[] vigBack = null;
    private int[][] vigAlpha = null;
    private int[] vigLeft = null;
    private int[] vigRight = null;

    void applyVignette() {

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

    // k in 0..255 (255 = unchanged).
    static int darken(int c, int k) {
        int rb = (((c & 0xFF00FF) * k) >> 8) & 0xFF00FF;
        int gg = (((c & 0x00FF00) * k) >> 8) & 0x00FF00;
        return rb | gg;
    }

    // Very restrained film response: cooler shadows, gently compressed
    // highlights and microscopic sensor grain. It runs before the HUD so UI
    // stays razor-sharp rather than looking like it was printed on the lens.
    void applyCinematicGrade() {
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

    // ============================================================
    // KEYBOARD
    // ============================================================

    @Override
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

    @Override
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

    @Override
    public void keyTyped(
            KeyEvent event
    ) {
    }

    // ============================================================
    // MOUSE
    // ============================================================

    @Override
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

    @Override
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

    @Override
    public void mouseClicked(
            MouseEvent event
    ) {
    }

    @Override
    public void mouseEntered(
            MouseEvent event
    ) {
    }

    @Override
    public void mouseExited(
            MouseEvent event
    ) {
    }

    @Override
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

    @Override
    public void mouseDragged(
            MouseEvent event
    ) {

        mouseMoved(event);
    }

    void keepLocked() {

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
}
