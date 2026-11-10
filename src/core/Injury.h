#pragma once

#include <cstdint>
#include <vector>

// How being hurt shows without a health bar (realistic UI system 2): blood and sweat on the lens, the picture
// losing its colour and going soft at the edges, tunnel vision on the heartbeat, and the breathing and heartbeat
// you hear. Platform independent and tested; the lens shader (gfx/LensPass.cpp) draws it, GameSound plays it.
namespace injury {

// A drop on the outside of the lens. Screen units: x and y in -1..1 (y down), sizes in units of half the screen
// height (so a drop is round on screen whatever the aspect).
enum Kind { BLOOD = 0, SWEAT, GRIME };   // GRIME: the hit splash with gore off (dark, not red)

struct Drop {
    float x = 0, y = 0;   // where the head of the drop is now
    float r = 0;          // radius
    float trail = 0;      // length of the thin wet streak left above it as it ran down
    float vy = 0;         // speed down the lens (units per second)
    float life = 0, maxLife = 1;
    int kind = 0;         // Kind
    float alpha() const;  // 0..1: full most of its life, fading as it dries
};

class LensDrops {
public:
    static constexpr int kMax = 64;   // the shader takes this many (lens::Params::kMaxDrops)

    // A hit from a bearing relative to the view (radians, 0 = ahead, + = to the right, as the old red arcs):
    // blood spatters onto the lens edge on that side (top = ahead, right = right, bottom = behind).
    // severity ~ damage / 30 (about one rifle round = 1).
    void splash(double relBearing, double severity, int kind = BLOOD);
    // One bead of sweat near the top edge (long sprints, hard breathing).
    void sweatBead();
    // A raindrop landing on the visor (clear water, anywhere; the big ones run). Rain never pushes out blood: with
    // the lens nearly full it is dropped.
    void rainDrop();
    void update(double dt);
    void clear() { drops_.clear(); }
    const std::vector<Drop>& drops() const { return drops_; }
    void seed(uint32_t s) { rng_ = s ? s : 1u; }

    // Where on the screen edge a hit from relBearing lands (x, y in -1..1). Hits from behind land in the lower
    // corners at y 0.55, clear of the slot bar and the gun. Exposed for the tests.
    static void edgePoint(double relBearing, double& x, double& y);

private:
    double unit();
    void add(const Drop& d);
    std::vector<Drop> drops_;
    uint32_t rng_ = 0xB10D5EEDu;
};

// What the hurt does to the picture this frame.
struct Look {
    float desat = 0;    // 0..1 colour lost
    float blur = 0;     // 0..1 softness toward the edges (and briefly everywhere right after a hit)
    float tunnel = 0;   // 0..1 extra darkening closing in from the edges, beating with the heart
    float dim = 0;      // 0..1 brief exposure dip right after a hit
};

// health 0..100; hurtPulse 1 right after a hit decaying to 0 (Game keeps it); beat 0..1 the heartbeat
// envelope (1 on the beat). Full health and no recent hit: everything 0. Colour starts to go from 92 health,
// so even light wounds leave a trace.
Look look(double health, double hurtPulse, double beat);

// How fast the heart beats (beats per minute) and how hard you breathe (0 calm .. 1 gasping) for this health
// and how recently and hard you were hurt (strain 0..1, decaying). Calm at full health: 0 breathing,
// heart not heard.
double heartRate(double health, double strain);
double breathing(double health, double strain, double exertion);
// The heartbeat envelope, `seconds` after the beat began: a sharp "lub" and a smaller "dub" 0.17 s later
// (the same spacing as heartbeat.wav, so what you see and hear stay together at any heart rate).
double beatEnvelope(double seconds);
// How you would describe yourself checking your wounds (shown while a medkit is in hand).
const char* woundWord(double health);

} // namespace injury
