package com.fpsgame.entities;
import java.util.Random;

public class Enemy {
    public double x, y;
    public double vx = 0, vy = 0;
    public double prevX = 0, prevY = 0;
    public double health = 60;
    public double maxHealth = 60;
    public double speed;
    public double radius = 18;
    public double walk = 0;
    public double flash = 0;
    public double shootCd = 1.0 + Math.random() * 1.5;
    public double muzzleT = 0;
    public double raise = 0;
    public int aiState = 3;
    public double aiT = 0;
    public double wx = 0, wy = 0;
    public double strafeDir = 1;
    public int variant;
    public boolean noticed = false;
    public double lastSeenX, lastSeenY;
    public boolean dead = false;
    public double deathT = 0;
    public double ragdollVX = 0, ragdollVY = 0, ragdollAngle = 0;

    public Enemy(double x, double y, Random random) {
        this.x = x;
        this.y = y;
        lastSeenX = x;
        lastSeenY = y;
        speed = 85 + random.nextDouble() * 40 - 15;
        walk = random.nextDouble() * Math.PI * 2;
        variant = random.nextInt(3);
        shootCd = 1.0 + random.nextDouble() * 2.0;
        aiT = random.nextDouble() * 2.0;
        strafeDir = random.nextBoolean() ? 1 : -1;
        wx = x;
        wy = y;
    }
}
