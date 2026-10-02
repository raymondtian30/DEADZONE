package com.fpsgame.entities;

import com.fpsgame.core.GameBase;

public class Bullet {
    public double x, y, px, py;
    public double angle;
    public double verticalSpread = 0;
    public double height01 = 0.52;
    public double vVel = 0.0;
    public double age = 0;
    public double speed = 1800;
    public double life = 0.45;
    public boolean enemy;
    public double damage = 25;
    public double sx = 0, sy = 0;

    public Bullet(double x, double y, double angle) {
        this.x = x;
        this.y = y;
        this.px = x;
        this.py = y;
        this.angle = angle;
        this.enemy = false;
        this.speed = GameBase.PLAYER_BULLET_SPEED;
        this.life = GameBase.PLAYER_BULLET_LIFE;
    }

    public Bullet(double x, double y, double angle, boolean enemy) {
        this(x, y, angle);
        this.enemy = enemy;
        this.speed = enemy ? 950 : 1800;
        this.life = enemy ? 1.8 : 0.45;
        this.damage = enemy ? 0 : 25;
    }

    public boolean update(double dt) {
        age += dt;
        px = x;
        py = y;
        x += Math.cos(angle) * speed * dt;
        y += Math.sin(angle) * speed * dt;
        return age < life;
    }
}
