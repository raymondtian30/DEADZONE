package com.fpsgame.effects;
import java.awt.Color;

public class Particle {
    public double x, y, vx, vy;
    public double vz = 0;
    public double height01 = 0.3;
    public double life;
    public double age = 0;
    public Color color;
    public int size;

    public Particle(double x, double y, double vx, double vy,
             double life, Color color, int size) {
        this.x = x;
        this.y = y;
        this.vx = vx;
        this.vy = vy;
        this.life = life;
        this.color = color;
        this.size = size;
    }
}
