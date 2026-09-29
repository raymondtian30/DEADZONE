package com.fpsgame.world;
public class RayHit {
    public double dist;
    public int idx;
    public int door;
    public double hx, hy;

    public RayHit(double dist, int idx, double hx, double hy) {
        this(dist, idx, -1, hx, hy);
    }

    public RayHit(double dist, int idx, int door, double hx, double hy) {
        this.dist = dist;
        this.idx = idx;
        this.door = door;
        this.hx = hx;
        this.hy = hy;
    }
}
