#pragma once

#include <algorithm>
#include <cmath>

// Aim punch: a round that hits the player knocks the view off (up, and sideways away from the hit) and it springs
// back in a quarter of a second. The offset is real (the game applies each change to the player's aim, so a scoped
// aim is pushed off target) but nets out to zero. Separate from weapon recoil. Platform independent and tested.
namespace flinch {

struct Delta {
    double pitch = 0, yaw = 0;   // radians; +pitch looks up, +yaw turns right
};

struct Punch {
    double pitch = 0, yaw = 0;     // offset applied to the view right now
    double vPitch = 0, vYaw = 0;   // its speed (an impulse leaves this alone: the kick lands at once)

    // Size of a kick (radians) for `dmg` health points at `scale` (the comfort setting, 0..1).
    static double magnitude(double dmg, double scale, double perDmg, double cap) {
        return std::min(cap, std::max(0.0, dmg) * perDmg) * std::max(0.0, std::min(1.0, scale));
    }

    // A hit from `rel` radians off the view direction (0 ahead, + to the right). Returns the instant change to apply.
    Delta hit(double mag, double rel, double yawShare, double maxOffset) {
        Delta d;
        d.pitch = mag;
        d.yaw = -std::sin(rel) * mag * yawShare;   // away from the side it came from
        const double p = std::min(maxOffset, pitch + d.pitch);
        const double y = std::max(-maxOffset, std::min(maxOffset, yaw + d.yaw));
        d.pitch = p - pitch;
        d.yaw = y - yaw;
        pitch = p;
        yaw = y;
        return d;
    }

    // Critically damped spring back to zero, exact for any dt (frame-rate independent). Returns the change to apply.
    Delta step(double dt, double rate) {
        Delta d;
        if (dt <= 0) {
            return d;
        }
        const double e = std::exp(-rate * dt);
        auto one = [&](double& x, double& v, double& dx) {
            const double b = v + rate * x;
            const double nx = (x + b * dt) * e;
            v = (v - rate * b * dt) * e;
            dx = nx - x;
            x = nx;
        };
        one(pitch, vPitch, d.pitch);
        one(yaw, vYaw, d.yaw);
        if (std::fabs(pitch) < 1e-4 && std::fabs(yaw) < 1e-4) {   // settled: the last sliver goes too
            d.pitch -= pitch;
            d.yaw -= yaw;
            pitch = yaw = vPitch = vYaw = 0;
        }
        return d;
    }

    bool active() const { return pitch != 0 || yaw != 0; }
};

} // namespace flinch
