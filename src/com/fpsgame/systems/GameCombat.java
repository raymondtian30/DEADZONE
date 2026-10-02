package com.fpsgame;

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

public abstract class GameCombat extends GameActors {

    // ============================================================
    // SHOOTING / RELOADING
    // ============================================================

    public void shootMsg(String text) {
        hudMsg = text;
        hudMsgT = 1.2;
    }
    public void cycleFireMode() {
        player.fireMode = (player.fireMode + 1) % 3;
        player.burstLeft = 0;
        shootMsg("FIRE: " + FIRE_MODE_NAMES[player.fireMode]);
        clickSound();
    }
    // F key: kick the door in front of you. Knocks closed doors open,
    // staggers + damages enemies standing right behind them.
    public void kickDoor() {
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
    public void shoot() {
        shootOne();
    }
    // One trigger pull. Strict modes: AUTO fires 1 round per call
    // (update loop calls it while held), BURST fires exactly 3 then
    // stops until the next trigger edge, SEMI fires 1 per edge only.
    public void shootOne() {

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

        // Converging fire: spawn at the barrel tip but aim at whatever is
        // under the crosshair, so rounds leave the (offset) muzzle and fly
        // toward the crosshair instead of parallel to the camera axis.
        // Spread is a small jitter on top of that converging bearing.
        double bx0 = barrelWorldX();
        double by0 = barrelWorldY();
        double[] aimHit = crosshairWorldHit();
        double baseAim = Math.atan2(aimHit[1] - by0, aimHit[0] - bx0);
        double angle =
                baseAim +
                (rand.nextDouble() * 2.0 - 1.0) * shotSpread;
        Bullet bullet =
                new Bullet(
                        bx0 +
                        Math.cos(angle) * 8,

                        by0 +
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

        // Barrel -> crosshair tracer: tail sits on the viewmodel muzzle tip
        // on screen, head lands on the crosshair (plus spread jitter), so
        // the visible beam leaves the barrel and flies to the crosshair.
        // Both tracers and gun are stored unshifted: drawTracers() runs
        // under renderScene()'s leanShiftX() transform while drawGun()
        // runs under GameHud's 0.35*lean transform, and barrelToScreen()
        // accounts for that difference.
        Tracer tracer = new Tracer(0, 0, 0, 0);
        int[] muzzleScreen = barrelToScreen();
        double crossX = WIDTH / 2.0 - leanShiftX();
        double crossY = HEIGHT / 2.0;
        double bulletOff = normAng(angle - baseAim) / (viewFov() * 0.5)
                * (WIDTH * 0.5);
        tracer.s1x = muzzleScreen[0];
        tracer.s1y = muzzleScreen[1];
        tracer.s2x = crossX + bulletOff;
        tracer.s2y = crossY - bullet.verticalSpread * 900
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
    public void startReload() {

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
    public void updateReload(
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
    public double reloadDip() {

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
    // World position of the barrel tip the bullet leaves from. Kept
    // in sync with the spawn point in shootOne() so the tracer tail
    // matches the round's actual origin.
    public double barrelWorldX() {
        double sideX = Math.cos(player.angle + Math.PI / 2);
        double gunSide = player.weapon == 0 ? 14 : 10;
        return player.x + Math.cos(player.angle) * 52
                + sideX * gunSide * (1 - ads01 * 0.8);
    }
    public double barrelWorldY() {
        double sideY = Math.sin(player.angle + Math.PI / 2);
        double gunSide = player.weapon == 0 ? 14 : 10;
        return player.y + Math.sin(player.angle) * 52
                + sideY * gunSide * (1 - ads01 * 0.8);
    }
    // World position the crosshair is aimed at: the wall/door point under
    // the center ray, or a far point if the ray hits nothing. Firing at
    // this point is what makes rounds converge on the crosshair.
    public double[] crosshairWorldHit() {
        RayHit hit = raycast(eyeX(), eyeY(), player.angle, 3000);
        if (hit.idx >= 0 || hit.door >= 0) {
            return new double[]{hit.hx, hit.hy};
        }
        return new double[]{
                eyeX() + Math.cos(player.angle) * hit.dist,
                eyeY() + Math.sin(player.angle) * hit.dist
        };
    }
    // Screen position of the barrel tip. Replicates the drawGun() anchor
    // math (grip position + barrel length + aim tilt + tip perspective
    // shift) so the tracer tail sits exactly on the rendered muzzle tip.
    public int[] barrelToScreen() {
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
            // Same inward aim as drawGun(): roll + perspective tip shift.
            // Matches the note in drawGun(): the gun is pre-translated by
            // leanShiftX()*0.35 in GameHud, crosshair stays at WIDTH/2.
            double gunShift = leanShiftX() * 0.35;
            double aimDX = (WIDTH / 2.0) - (cx + gunShift);
            double tipShift = Math.max(-70, Math.min(70, aimDX * 0.22))
                    * (1 - ads01 * 0.6);
            double tiltAng = Math.max(-0.30, Math.min(0.30, aimDX * 0.0009));
            // Receiver + barrel offsets in drawGun() (before rotation).
            double tipLX = cx + tipShift;
            double tipY = cy - 190 + slideKick * 8 - 110 - 16 + 9;
            // Rotate the tip around the grip like drawGun() does, then
            // convert to tracer space: the gun is drawn with a 0.35*lean
            // pre-translation while tracers are drawn under a full lean
            // shift, so s = gunScreen - lean.
            double dx = tipLX - cx;
            double dy = tipY - cy;
            double c = Math.cos(tiltAng);
            double s = Math.sin(tiltAng);
            double tipLocalX = cx + dx * c - dy * s;
            double tipLocalY = cy + dx * s + dy * c;
            int gx = (int)(tipLocalX + gunShift - leanShiftX());
            int gy = (int)(tipLocalY);
            return new int[]{gx, gy};
        }
        if (ads01 > 0.5) {
            int gx = WIDTH / 2 - leanShiftX();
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
        // Match drawSecondaryGun(): pistol tip leans toward the crosshair,
        // stored in unshifted tracer space (tracer adds full lean at draw).
        double gunShift = leanShiftX() * 0.35;
        double aimDX = (WIDTH / 2.0) - (cx + gunShift);
        double tipShift = Math.max(-50, Math.min(50, aimDX * 0.18))
                * (1 - ads01 * 0.6);
        double tiltAng = Math.max(-0.30, Math.min(0.30, aimDX * 0.0009));
        double gripX = cx;
        double topY = cy - 45;
        double tipLX = gripX + tipShift;
        double tipY = topY - 80 + 8;
        double dx = tipLX - gripX;
        double dy = tipY - (topY + 45);
        double c = Math.cos(tiltAng);
        double s = Math.sin(tiltAng);
        double tipLocalX = gripX + dx * c - dy * s;
        double tipLocalY = (topY + 45) + dx * s + dy * c;
        int gx = (int)(tipLocalX + gunShift - leanShiftX());
        int gy = (int)(tipLocalY + slideKick * 8);
        return new int[]{gx, gy};
    }
    public int weaponMuzzleScreenX() {
        // Forward viewmodels sit near center-bottom.
        return (int) (WIDTH - 185 + bobX + swayX) + leanShiftX();
    }
    public int weaponMuzzleScreenY() {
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
    // UPDATE
    // ============================================================

    public void updateGame(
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
    public void createHitParticles(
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
    public void createWallDebris(double x, double y, double height01) {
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
    public void createMuzzleSmoke(double x, double y) {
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
    protected GameCombat() {
    }
}