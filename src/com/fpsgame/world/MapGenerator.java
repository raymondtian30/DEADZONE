package com.fpsgame.world;

import java.awt.Rectangle;
import java.util.List;
import java.util.Random;

import com.fpsgame.FPSGame;

/** Random map archetypes. Every call builds a different layout. */
public final class MapGenerator {
    private static List<Rectangle> walls;
    private static List<Door> doors;
    private static Random rand;

    /** Which random archetype was built last (0..3). */
    public static int lastArchetype = 0;

    /** Human label for the HUD seed line. */
    public static String lastName = "ROOMS";

public static void generate(List<Rectangle> targetWalls, List<Door> targetDoors, Random random) {
    walls = targetWalls;
    doors = targetDoors;
    rand = random;

    walls.clear();
    doors.clear();

    // Outer border.
    walls.add(
            new Rectangle(
                    0,
                    0,
                    FPSGame.MAP_W,
                    30
            )
    );

    walls.add(
            new Rectangle(
                    0,
                    0,
                    30,
                    FPSGame.MAP_H
            )
    );

    walls.add(
            new Rectangle(
                    0,
                    FPSGame.MAP_H - 30,
                    FPSGame.MAP_W,
                    30
            )
    );

    walls.add(
            new Rectangle(
                    FPSGame.MAP_W - 30,
                    0,
                    30,
                    FPSGame.MAP_H
            )
    );

    int cols = 2 + rand.nextInt(2);

    int rows = 2 + rand.nextInt(2);

    // Random archetype per map: ROOMS / MAZE / ARENA / OFFICE.
    // Columns/rows/hall widths below are re-rolled per archetype so
    // two consecutive maps rarely share a layout.
    lastArchetype = rand.nextInt(4);
    lastName = lastArchetype == 0 ? "ROOMS"
            : lastArchetype == 1 ? "MAZE"
            : lastArchetype == 2 ? "ARENA" : "OFFICE";
    if (lastArchetype == 1) {
        cols = 3 + rand.nextInt(2);
        rows = 3 + rand.nextInt(2);
    } else if (lastArchetype == 2) {
        cols = 2;
        rows = 2;
    } else if (lastArchetype == 3) {
        cols = 2 + rand.nextInt(3);
        rows = 2 + rand.nextInt(2);
    }

    // Wider corridors.
    int hallW = lastArchetype == 2 ? 520 : 300 + rand.nextInt(160);

    int mx0 = 140;
    int my0 = 140;

    int mx1 =
            FPSGame.MAP_W - 140;

    int my1 =
            FPSGame.MAP_H - 140;

    int[] hallX =
            new int[
                    Math.max(
                            0,
                            cols - 1
                    )
            ];

    for (int i = 0;
         i < hallX.length;
         i++) {

        hallX[i] =
                mx0 +
                (
                        mx1 - mx0
                ) *
                (i + 1) /
                cols;
    }

    int[] hallY =
            new int[
                    Math.max(
                            0,
                            rows - 1
                    )
            ];

    for (int i = 0;
         i < hallY.length;
         i++) {

        hallY[i] =
                my0 +
                (
                        my1 - my0
                ) *
                (i + 1) /
                rows;
    }

    int[] xs =
            new int[cols + 1];

    int[] ys =
            new int[rows + 1];

    xs[0] = mx0;
    xs[cols] = mx1;

    for (int i = 1; i < cols; i++) {
        xs[i] = hallX[i - 1];
    }

    ys[0] = my0;
    ys[rows] = my1;

    for (int i = 1; i < rows; i++) {
        ys[i] = hallY[i - 1];
    }

    int wallThickness = 26;

    for (int cx = 0;
         cx < cols;
         cx++) {

        for (int cy = 0;
             cy < rows;
             cy++) {

            int rx0 = xs[cx];
            int rx1 = xs[cx + 1];

            int ry0 = ys[cy];
            int ry1 = ys[cy + 1];

            int insetX =
                    cx > 0
                            ? hallW / 2
                            : 0;

            int insetX1 =
                    cx < cols - 1
                            ? hallW / 2
                            : 0;

            int insetY =
                    cy > 0
                            ? hallW / 2
                            : 0;

            int insetY1 =
                    cy < rows - 1
                            ? hallW / 2
                            : 0;

            int bx0 =
                    rx0 + insetX;

            int bx1 =
                    rx1 - insetX1;

            int by0 =
                    ry0 + insetY;

            int by1 =
                    ry1 - insetY1;

            if (bx1 - bx0 < 320 ||
                by1 - by0 < 260) {
                continue;
            }

            // Max 2 doorways per room (pick at most 2 sides, 1 cut each).
            // The old code cut up to 2 doors per side x 4 sides (plus shared
            // walls between neighbours), which is why rooms ended up with 6+
            // doors. Now each room gets 0-2 single doors on random sides.
            int doorSide = rand.nextInt(4);
            int doorSide2 = rand.nextInt(4);
            boolean needX = (doorSide == 0 || doorSide == 1
                    || doorSide2 == 0 || doorSide2 == 1);
            boolean needY = (doorSide == 2 || doorSide == 3
                    || doorSide2 == 2 || doorSide2 == 3);
            if (doorSide2 == doorSide) {
                needX = (doorSide == 0 || doorSide == 1);
                needY = (doorSide == 2 || doorSide == 3);
            }
            int topCut = -1, botCut = -1, leftCut = -1, rightCut = -1;
            if (needX) {
                int[] cuts = singleCut(bx0, bx1);
                if (doorSide == 0 || doorSide2 == 0) {
                    topCut = cuts.length > 0 ? cuts[0] : -1;
                }
                if (doorSide == 1 || doorSide2 == 1) {
                    if (topCut >= 0) {
                        botCut = topCut;
                    } else {
                        botCut = cuts.length > 0 ? cuts[0] : -1;
                    }
                }
                if (topCut < 0 && botCut < 0 && cuts.length > 0) {
                    if (rand.nextBoolean()) {
                        topCut = cuts[0];
                    } else {
                        botCut = cuts[0];
                    }
                }
            }
            if (needY) {
                int[] cuts = singleCut(by0, by1);
                if (doorSide == 2 || doorSide2 == 2) {
                    leftCut = cuts.length > 0 ? cuts[0] : -1;
                }
                if (doorSide == 3 || doorSide2 == 3) {
                    if (leftCut >= 0) {
                        rightCut = leftCut;
                    } else {
                        rightCut = cuts.length > 0 ? cuts[0] : -1;
                    }
                }
                if (leftCut < 0 && rightCut < 0 && cuts.length > 0) {
                    if (rand.nextBoolean()) {
                        leftCut = cuts[0];
                    } else {
                        rightCut = cuts[0];
                    }
                }
            }

            // Only cut the wall where a door will actually be placed.
            // (Cutting first and skipping the door when doorNear() hits
            // leaves an open hole with no door - one of the "glitched
            // door" bugs.)
            boolean willTop = topCut >= 0
                    && !doorNear(topCut, by0, true);
            boolean willBot = botCut >= 0
                    && !doorNear(botCut, by1 - wallThickness, true);
            boolean willLeft = leftCut >= 0
                    && !doorNear(bx0, leftCut, false);
            boolean willRight = rightCut >= 0
                    && !doorNear(bx1 - wallThickness, rightCut, false);

            wallRunX(
                    bx0,
                    bx1,
                    by0,
                    wallThickness,
                    willTop ? new int[]{ topCut } : null
            );
            if (willTop) {
                addDoorX(topCut, by0, wallThickness);
            }

            wallRunX(
                    bx0,
                    bx1,
                    by1 - wallThickness,
                    wallThickness,
                    willBot ? new int[]{ botCut } : null
            );
            if (willBot) {
                addDoorX(botCut, by1 - wallThickness, wallThickness);
            }

            wallRunY(
                    by0,
                    by1,
                    bx0,
                    wallThickness,
                    willLeft ? new int[]{ leftCut } : null
            );
            if (willLeft) {
                addDoorY(bx0, leftCut, wallThickness);
            }

            wallRunY(
                    by0,
                    by1,
                    bx1 - wallThickness,
                    wallThickness,
                    willRight ? new int[]{ rightCut } : null
            );
            if (willRight) {
                addDoorY(bx1 - wallThickness, rightCut, wallThickness);
            }

            // Interior divider: shape depends on archetype. MAZE gets
            // extra dividers + pillars, ARENA gets center cover blocks,
            // OFFICE gets a cross divider, ROOMS keeps the single wall.
            int dividers = 1;
            if (lastArchetype == 1) {
                dividers = 2;
            }
            boolean arenaCover = lastArchetype == 2;
            double divChance = lastArchetype == 2 ? 0.0 : 0.6;
            for (int div = 0; div < dividers; div++) {
            if (rand.nextDouble() < divChance &&
                bx1 - bx0 > 600 &&
                by1 - by0 > 500) {

                if (rand.nextBoolean()) {

                    int dx =
                            bx0 +
                            150 +
                            rand.nextInt(
                                    Math.max(
                                            1,
                                            (
                                                    bx1 -
                                                    bx0
                                            ) -
                                            300
                                    )
                            );

                    int gapY =
                            by0 +
                            100 +
                            rand.nextInt(
                                    Math.max(
                                            1,
                                            (
                                                    by1 -
                                                    by0
                                            ) -
                                            280
                                    )
                            );

                    wallRunY(
                            by0 + 40,
                            gapY - 90,
                            dx,
                            wallThickness,
                            null
                    );

                    wallRunY(
                            gapY + 90,
                            by1 - 40,
                            dx,
                            wallThickness,
                            null
                    );

                } else {

                    int dyy =
                            by0 +
                            120 +
                            rand.nextInt(
                                    Math.max(
                                            1,
                                            (
                                                    by1 -
                                                    by0
                                            ) -
                                            240
                                    )
                            );

                    int gapX =
                            bx0 +
                            100 +
                            rand.nextInt(
                                    Math.max(
                                            1,
                                            (
                                                    bx1 -
                                                    bx0
                                            ) -
                                            300
                                    )
                            );

                    wallRunX(
                            bx0 + 40,
                            gapX - 90,
                            dyy,
                            wallThickness,
                            null
                    );

                    wallRunX(
                            gapX + 90,
                            bx1 - 40,
                            dyy,
                            wallThickness,
                            null
                    );
                }
            }
            }
            // ARENA: chunky center cover. OFFICE: extra cross wall.
            // MAZE: random pillar so lanes never feel empty.
            if (arenaCover && bx1 - bx0 > 500 && by1 - by0 > 400) {
                int cw = 140 + rand.nextInt(120);
                int ch = 100 + rand.nextInt(100);
                int cxp = (bx0 + bx1) / 2 + rand.nextInt(160) - 80;
                int cyp = (by0 + by1) / 2 + rand.nextInt(120) - 60;
                walls.add(new Rectangle(cxp - cw / 2, cyp - ch / 2, cw, ch));
            } else if (lastArchetype == 3 && bx1 - bx0 > 700 && by1 - by0 > 500) {
                int dyy = (by0 + by1) / 2 + rand.nextInt(120) - 60;
                int gapX = (bx0 + bx1) / 2 + rand.nextInt(200) - 100;
                wallRunX(bx0 + 40, gapX - 80, dyy, wallThickness, null);
                wallRunX(gapX + 80, bx1 - 40, dyy, wallThickness, null);
            } else if (lastArchetype == 1 && bx1 - bx0 > 420 && by1 - by0 > 380) {
                int pw = 60 + rand.nextInt(60);
                int px = bx0 + 80 + rand.nextInt(Math.max(1, bx1 - bx0 - 160 - pw));
                int py = by0 + 80 + rand.nextInt(Math.max(1, by1 - by0 - 160 - pw));
                walls.add(new Rectangle(px, py, pw, pw));
            }
        }
    }

    // Killhouse block: a few small rooms with kickable doors, so
    // breaching matters even on a random map.
    // Count and footprint jitter per map so repeats feel different.
    int killhouses = lastArchetype == 2 ? 0 : 1 + rand.nextInt(2);
    for (int k = 0; k < killhouses; k++) {
        buildKillhouse();
    }
}

// Adds 1-2 kickable doors at random gaps in the given wall run.
// Returns the gap centers that got doors (so wall runs can skip
// building solid wall there).
static int[] doorGaps(int a, int b, int gapCount) {
    int span = b - a;

    if (span < 260) {
        return new int[0];
    }

    int n = Math.min(gapCount, 1 + rand.nextInt(2));
    int[] cuts = new int[n];

    for (int i = 0; i < n; i++) {
        int lo = a + 90;
        int hi = b - 90;

        if (hi <= lo) {
            cuts[i] = (a + b) / 2;
        } else {
            cuts[i] = lo + rand.nextInt(hi - lo);
        }
    }

    return cuts;
}

static Door addDoorX(int cx, int y, int thickness) {
    // Door in a horizontal wall run (wall spans X). 110 wide so it
    // reads as a doorway; slides sideways when kicked.
    Door door = new Door(
            cx - 55,
            y - 6,
            110,
            thickness + 12,
            120,
            0
    );
    doors.add(door);
    return door;
}

static Door addDoorY(int x, int cy, int thickness) {
    // Door in a vertical wall run (wall spans Y).
    Door door = new Door(
            x - 6,
            cy - 55,
            thickness + 12,
            110,
            0,
            120
    );
    doors.add(door);
    return door;
}

// Small killhouse-style room cluster with exactly 2 kickable doors.
static void buildKillhouse() {
    for (int attempt = 0; attempt < 40; attempt++) {
        int kw = 520 + rand.nextInt(260);
        int kh = 420 + rand.nextInt(220);

        int kx = 200 + rand.nextInt(Math.max(1, FPSGame.MAP_W - 400 - kw));
        int ky = 200 + rand.nextInt(Math.max(1, FPSGame.MAP_H - 400 - kh));

        Rectangle footprint = new Rectangle(
                kx - 60, ky - 60, kw + 120, kh + 120);

        boolean overlaps = false;

        for (Rectangle wall : walls) {
            if (wall.intersects(footprint)) {
                overlaps = true;
                break;
            }
        }

        if (overlaps) {
            continue;
        }

        int t = 26;
        int midX = kx + kw / 2;
        int midY = ky + kh / 2;

        // Outer shell: only 2 doors total (one picked randomly on the
        // top/bottom pair, one on the left/right pair). Walls are only
        // split where a door actually goes - solid otherwise.
        boolean doorTop = rand.nextBoolean();
        boolean doorLeft = rand.nextBoolean();
        if (doorTop) {
            wallRunXDoor(kx, midX - 55, ky, t, true);
            wallRunXDoor(midX + 55, kx + kw, ky, t, false);
            walls.add(new Rectangle(kx, ky + kh - t, kw, t));
            addDoorX(midX, ky, t);
        } else {
            walls.add(new Rectangle(kx, ky, kw, t));
            wallRunXDoor(kx, midX - 55, ky + kh - t, t, true);
            wallRunXDoor(midX + 55, kx + kw, ky + kh - t, t, false);
            addDoorX(midX, ky + kh - t, t);
        }

        if (doorLeft) {
            wallRunYDoor(ky, midY - 55, kx, t, true);
            wallRunYDoor(midY + 55, ky + kh, kx, t, false);
            walls.add(new Rectangle(kx + kw - t, ky, t, kh));
            addDoorY(kx, midY, t);
        } else {
            walls.add(new Rectangle(kx, ky, t, kh));
            wallRunYDoor(ky, midY - 55, kx + kw - t, t, true);
            wallRunYDoor(midY + 55, ky + kh, kx + kw - t, t, false);
            addDoorY(kx + kw - t, midY, t);
        }

        return;
    }
}

static void wallRunXDoor(int x0, int x1, int y, int t, boolean unused) {
    if (x1 - x0 < 20) {
        return;
    }

    walls.add(new Rectangle(x0, y, x1 - x0, t));
}

static void wallRunYDoor(int y0, int y1, int x, int t, boolean unused) {
    if (y1 - y0 < 20) {
        return;
    }

    walls.add(new Rectangle(x, y0, t, y1 - y0));
}

// One centered random cut (or none if the span is too short). Used so a
// room gets at most one door per chosen side instead of 1-2 per side.
static int[] singleCut(int a, int b) {
    int span = b - a;
    if (span < 340) {
        return new int[0];
    }
    int lo = a + 110;
    int hi = b - 110;
    if (hi <= lo) {
        return new int[]{ (a + b) / 2 };
    }
    return new int[]{ lo + rand.nextInt(hi - lo) };
}

// Skip a door if an identical one is already nearby (shared walls between
// neighbour rooms would otherwise stack 2 doors in the same spot).
static boolean doorNear(int x, int y, boolean horizontal) {
    for (Door d : doors) {
        double cx = horizontal ? d.centerX() : d.x;
        double cy = horizontal ? d.y : d.centerY();
        double px = horizontal ? x : x + 13;
        double py = horizontal ? y + 13 : y;
        if (Math.hypot(cx - px, cy - py) < 120) {
            return true;
        }
    }
    return false;
}

static int[] doorCuts(
        int a,
        int b,
        int gap
) {

    int span = b - a;

    if (span < 300) {
        return new int[0];
    }

    int n =
            1 +
            rand.nextInt(2);

    int[] cuts =
            new int[n];

    for (int i = 0; i < n; i++) {

        int lo =
                a + 100;

        int hi =
                b -
                100 -
                gap;

        int candidate = hi <= lo
                ? (a + b) / 2
                : lo + rand.nextInt(Math.max(1, hi - lo)) + gap / 2;

        // Two nearby cuts merge into one large, unsupported opening
        // and are a common source of broken-looking rooms. Keep the
        // openings separated by at least one door width.
        if (i > 0 && Math.abs(candidate - cuts[i - 1]) < gap + 20) {
            candidate = Math.min(hi + gap / 2, cuts[i - 1] + gap + 20);
            if (candidate > b - gap / 2) {
                candidate = cuts[i - 1] - gap - 20;
            }
        }
        cuts[i] = Math.max(a + gap / 2, Math.min(b - gap / 2, candidate));
    }

    return cuts;
}

static void wallRunX(
        int x0,
        int x1,
        int y,
        int thickness,
        int[] gaps
) {

    int[] g =
            gaps == null
                    ? new int[0]
                    : gaps.clone();

    java.util.Arrays.sort(g);

    int cur = x0;

    for (int c : g) {

        int gs = c - 55;
        int ge = c + 55;

        if (ge > cur + 20 &&
            gs < x1 - 20) {

            if (gs > cur) {

                walls.add(
                        new Rectangle(
                                cur,
                                y,
                                Math.max(
                                        10,
                                        Math.min(
                                                gs,
                                                x1
                                        ) -
                                        cur
                                ),
                                thickness
                        )
                );
            }

            cur =
                    Math.min(
                            x1,
                            Math.max(
                                    cur,
                                    ge
                            )
                    );
        }
    }

    if (x1 - cur > 20) {

        walls.add(
                new Rectangle(
                        cur,
                        y,
                        x1 - cur,
                        thickness
                )
        );
    }
}

static void wallRunY(
        int y0,
        int y1,
        int x,
        int thickness,
        int[] gaps
) {

    int[] g =
            gaps == null
                    ? new int[0]
                    : gaps.clone();

    java.util.Arrays.sort(g);

    int cur = y0;

    for (int c : g) {

        int gs = c - 55;
        int ge = c + 55;

        if (ge > cur + 20 &&
            gs < y1 - 20) {

            if (gs > cur) {

                walls.add(
                        new Rectangle(
                                x,
                                cur,
                                thickness,
                                Math.max(
                                        10,
                                        Math.min(
                                                gs,
                                                y1
                                        ) -
                                        cur
                                )
                        )
                );
            }

            cur =
                    Math.min(
                            y1,
                            Math.max(
                                    cur,
                                    ge
                            )
                    );
        }
    }

    if (y1 - cur > 20) {

        walls.add(
                new Rectangle(
                        x,
                        cur,
                        thickness,
                        y1 - cur
                )
        );
    }
}

// ============================================================

}
