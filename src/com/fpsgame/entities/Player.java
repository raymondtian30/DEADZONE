package com.fpsgame.entities;
public class Player {
    public double x;
    public double y;
    public double angle = 0;
    public double pitch = 0;
    public double speed = 230;
    public double health = 100;
    public boolean crouched = false;
    public double crouchAmount = 0;
    public boolean sprinting = false;
    public double lean = 0;
    public double noiseDb = 0;
    public double noiseT = 0;
    public int magSize = 30;
    public int mag = 30;
    public int reserve = 240;
    public int weapon = 0;
    public int secondaryMagSize = 12;
    public int secondaryMag = 12;
    public int secondaryReserve = 72;
    public int fireMode = 0;
    public int burstLeft = 0;
    public int score = 0;
    public boolean reloading = false;
    public double reloadT = 0;
    public static final double RELOAD_TIME = 1.6;

    public Player(double x, double y) {
        this.x = x;
        this.y = y;
    }
}
