#include "core/Injury.h"

#include <algorithm>
#include <cmath>

namespace injury {

namespace {

double smooth(double e0, double e1, double x) {
    double t = (x - e0) / (e1 - e0);
    t = std::max(0.0, std::min(1.0, t));
    return t * t * (3 - 2 * t);
}

} // namespace

float Drop::alpha() const {
    if (maxLife <= 0) {
        return 0;
    }
    const float k = life / maxLife;   // 1 fresh .. 0 gone
    return std::max(0.0f, std::min(1.0f, k / 0.35f));
}

double LensDrops::unit() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return (rng_ >> 8) * (1.0 / 16777216.0);
}

void LensDrops::edgePoint(double relBearing, double& x, double& y) {
    // Round the screen: ahead is up, to the right is right.
    double dx = std::sin(relBearing), dy = -std::cos(relBearing);
    const double m = std::max(std::fabs(dx), std::fabs(dy));
    x = dx / m;
    y = dy / m;
    if (y > 0.55) {
        // The bottom edge is under the slot bar and the gun: behind lands in the lower corners instead.
        y = 0.55;
        x = (dx >= 0 ? 1.0 : -1.0) * std::max(0.85, std::fabs(x));
    }
}

void LensDrops::add(const Drop& d) {
    if (static_cast<int>(drops_.size()) >= kMax) {
        // The most dried-out one makes room.
        auto it = std::min_element(drops_.begin(), drops_.end(),
                                   [](const Drop& a, const Drop& b) { return a.life < b.life; });
        *it = d;
        return;
    }
    drops_.push_back(d);
}

void LensDrops::splash(double relBearing, double severity, int kind) {
    severity = std::max(0.2, std::min(2.0, severity));
    double ex, ey;
    edgePoint(relBearing, ex, ey);
    // Straight from behind: both lower corners.
    const bool both = std::fabs(std::sin(relBearing)) < 0.25 && std::cos(relBearing) < 0;
    // Along the edge (tangent) and inward (toward the middle), worked out per drop below.
    // A smear, not beads (#852): many small flecks packed along the edge so they run together.
    const int count = 6 + static_cast<int>(std::lround(severity * 6));
    for (int i = 0; i < count; i++) {
        Drop d;
        if (both) {
            ex = (i & 1) ? -std::fabs(ex) : std::fabs(ex);
        }
        const double len = std::hypot(ex, ey);
        const double inX = -ex / len, inY = -ey / len;
        const double tX = -inY, tY = inX;
        const double along = (unit() * 2 - 1) * (0.25 + 0.2 * severity);
        // Most land right at the edge, a few a little further in: the middle of the view stays clear.
        const double in = std::pow(unit(), 2.2) * (0.10 + 0.06 * severity);
        d.x = static_cast<float>(std::max(-1.0, std::min(1.0, ex + tX * along + inX * in)));
        d.y = static_cast<float>(std::max(-1.0, std::min(1.0, ey + tY * along + inY * in)));
        const double big = unit();
        d.r = static_cast<float>(0.008 + std::pow(big, 1.6) * (0.018 + 0.008 * severity));
        d.vy = 0;
        d.kind = kind;
        d.maxLife = static_cast<float>(2.5 + unit() * 2.0);
        d.life = d.maxLife;
        add(d);
    }
    // A fine mist of tiny droplets thrown wider (they never run).
    const int mist = 4 + static_cast<int>(std::lround(severity * 6));
    for (int i = 0; i < mist; i++) {
        Drop d;
        const double len = std::hypot(ex, ey);
        const double inX = -ex / len, inY = -ey / len;
        const double along = (unit() * 2 - 1) * (0.45 + 0.25 * severity);
        const double in = unit() * (0.18 + 0.08 * severity);
        d.x = static_cast<float>(std::max(-1.0, std::min(1.0, ex - inY * along + inX * in)));
        d.y = static_cast<float>(std::max(-1.0, std::min(1.0, ey + inX * along + inY * in)));
        d.r = static_cast<float>(0.0025 + unit() * 0.004);
        d.kind = kind;
        d.maxLife = static_cast<float>(2.5 + unit() * 2.0);
        d.life = d.maxLife;
        add(d);
    }
}

void LensDrops::sweatBead() {
    Drop d;
    d.kind = SWEAT;
    d.x = static_cast<float>((unit() * 2 - 1) * 0.85);
    d.y = static_cast<float>(-1.0 + unit() * 0.12);
    d.r = static_cast<float>(0.010 + unit() * 0.014);
    d.maxLife = static_cast<float>(3.5 + unit() * 3.0);
    d.life = d.maxLife;
    add(d);
}

void LensDrops::rainDrop() {
    if (static_cast<int>(drops_.size()) >= kMax - 6) {
        return;
    }
    Drop d;
    d.kind = SWEAT;   // clear water
    // Fewer in the middle of the view (the eye looks through there; a big drop there is wiped).
    for (int tries = 0; tries < 3; tries++) {
        d.x = static_cast<float>(unit() * 2 - 1);
        d.y = static_cast<float>(unit() * 2 - 1);
        if (d.x * d.x + d.y * d.y > 0.2 || unit() < 0.3) {
            break;
        }
    }
    const double big = unit();
    d.r = static_cast<float>(0.004 + big * big * big * 0.03);
    d.maxLife = static_cast<float>(1.8 + unit() * 3.0);
    d.life = d.maxLife;
    drops_.push_back(d);
}

void LensDrops::update(double dt) {
    for (Drop& d : drops_) {
        d.life -= static_cast<float>(dt);
        // Only drops heavy enough run; they stick and go on in fits (a rough, wet surface), slowing as they thin.
        // (Not below 0.6: they would run off under the slot bar and be gone before they were seen.)
        const double heavy = smooth(0.016, 0.034, d.r);
        // Only water runs: blood and grime stay as they struck (running, they read as red lollipops, #852).
        if (d.kind == SWEAT && heavy > 0 && d.alpha() > 0.2f && d.y < 0.6f) {
            const double target = heavy * (0.05 + 0.25 * d.r / 0.05);
            const bool stuck = unit() < 1 - std::pow(0.96, dt * 60);   // the same per second at any frame rate
            d.vy = static_cast<float>(stuck ? 0.0 : d.vy + (target - d.vy) * std::min(1.0, dt * 3));
            const float step = d.vy * static_cast<float>(dt);
            d.y += step;
            d.trail = std::min(0.5f, d.trail + step);
            d.r = std::max(0.006f, d.r - step * 0.04f);   // it leaves some of itself behind on the streak
        }
    }
    drops_.erase(std::remove_if(drops_.begin(), drops_.end(),
                                [](const Drop& d) { return d.life <= 0 || d.y - d.trail > 1.05f; }),
                 drops_.end());
}

Look look(double health, double hurtPulse, double beat) {
    health = std::max(0.0, std::min(100.0, health));
    hurtPulse = std::max(0.0, std::min(1.0, hurtPulse));
    beat = std::max(0.0, std::min(1.0, beat));
    Look l;
    const double low = smooth(92, 15, health);      // 0 above 92, 1 at 15 and below
    const double crit = smooth(35, 5, health);      // the last third
    l.desat = static_cast<float>(std::min(1.0, low * 0.75 + crit * 0.2 + hurtPulse * 0.25));
    l.blur = static_cast<float>(std::min(1.0, smooth(55, 10, health) * 0.65 + hurtPulse * 0.55));
    l.tunnel = static_cast<float>(std::min(1.0, crit * (0.35 + 0.3 * beat) + hurtPulse * 0.15));
    l.dim = static_cast<float>(hurtPulse * 0.22);
    return l;
}

double heartRate(double health, double strain) {
    const double hurt = smooth(80, 10, health);
    return 70 + 75 * std::max(hurt, std::min(1.0, strain) * 0.6);
}

double breathing(double health, double strain, double exertion) {
    const double hurt = smooth(75, 10, health);
    return std::min(1.0, std::max({hurt, std::min(1.0, strain) * 0.8, std::min(1.0, exertion)}));
}

double beatEnvelope(double seconds) {
    const double lub = std::exp(-std::pow((seconds - 0.025) / 0.035, 2));
    const double dub = 0.6 * std::exp(-std::pow((seconds - 0.195) / 0.035, 2));
    return std::min(1.0, lub + dub);
}

const char* woundWord(double health) {
    return health >= 95 ? "UNHURT" : health >= 70 ? "LIGHT WOUNDS" : health >= 40 ? "WOUNDED"
                                                   : health >= 15 ? "BADLY WOUNDED" : "CRITICAL";
}

} // namespace injury
