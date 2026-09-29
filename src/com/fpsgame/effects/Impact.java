package com.fpsgame.effects;
public class Impact {
    public double x, y;
    public double age = 0;
    public double vSpread = 0;
    public double height01 = 0.52;
    public boolean fromPlayer = false;

    public Impact(double x, double y) {
        this.x = x;
        this.y = y;
    }

    public Impact(double x, double y, double vSpread) {
        this.x = x;
        this.y = y;
        this.vSpread = vSpread;
        this.fromPlayer = true;
    }
}
