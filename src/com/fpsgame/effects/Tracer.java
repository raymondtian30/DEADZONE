package com.fpsgame.effects;
public class Tracer {
    public double x1, y1, x2, y2;
    public double h1 = 0.52, h2 = 0.52;
    public double s1x, s1y, s2x, s2y;
    public boolean hasScreen = false;
    public double age = 0;
    public double life = 0.09;

    public Tracer(double x1, double y1, double x2, double y2) {
        this.x1 = x1;
        this.y1 = y1;
        this.x2 = x2;
        this.y2 = y2;
    }
}
