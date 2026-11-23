#pragma once

// V08: tools/lensview's lens and injury options for `fpsgame-ogre --lensview`, which renders the real game frame on
// OGRE and runs it through the Metal lens with these parameters (tools/lensview builds the same parameters for its
// CPU copy of the shader). Defaults and meanings as tools/lensview.cpp.

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/Cosmetics.h"
#include "core/Injury.h"
#include "core/Lens.h"

namespace lenspreview {

struct Options {
    int lens = 2;                 // --lens M: 0 off, 1 subtle, 2 full
    double health = 100;          // --health H
    std::vector<double> hits;     // --hit DEG (radians here): a hit from this bearing (0 ahead, 90 right)
    double dmg = 25;              // --dmg D: damage of each hit
    double pulse = -1;            // --pulse P: hurt pulse 0..1 (default: 1 right after a hit with --age 0, else 0)
    double age = 0.6;             // --age S: seconds the drops have had to run and dry
    int sweat = 0;                // --sweat N: beads of sweat
    double ads = 0;               // --ads A: aim 0..1
    int nvg = 0;                  // --nvg N: 1 green, 2 white phosphor
    double scale = 1;             // --scale S: output scale (1: 1200 x 800)
};

// Reads the lens option at argv[i] (advancing i past its value); false when argv[i] is not one.
inline bool parse(int argc, char** argv, int& i, Options& o) {
    const std::string a = argv[i];
    auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : "0"; };
    if (a == "--lens") o.lens = std::atoi(value());
    else if (a == "--health") o.health = std::atof(value());
    else if (a == "--hit") o.hits.push_back(std::atof(value()) * 3.14159265358979 / 180.0);
    else if (a == "--dmg") o.dmg = std::atof(value());
    else if (a == "--pulse") o.pulse = std::atof(value());
    else if (a == "--age") o.age = std::atof(value());
    else if (a == "--sweat") o.sweat = std::atoi(value());
    else if (a == "--ads") o.ads = std::atof(value());
    else if (a == "--nvg") o.nvg = std::atoi(value());
    else if (a == "--scale") o.scale = std::atof(value());
    else return false;
    return true;
}

inline injury::LensDrops drops(const Options& o) {
    injury::LensDrops d;
    for (double h : o.hits) d.splash(h, o.dmg / 30.0);
    for (int s = 0; s < o.sweat; s++) d.sweatBead();
    for (double t = 0; t < o.age; t += 1.0 / 60) d.update(1.0 / 60);
    return d;
}

// The lens parameters, as Game::lensParams builds them from the game's state (aspect: width / height).
inline lens::Params params(const Options& o, float aspect) {
    lens::Params p = lens::params(o.lens, o.ads, false, 0);
    if (!p.on) p.vigMax = 0;
    if (o.nvg > 0 && o.nvg < cosmetics::kNvgCount) {
        const cosmetics::NvgDef& nd = cosmetics::nvg(o.nvg);
        p.nvg = true;
        p.nvgGain = static_cast<float>(nd.gain);
        p.nvgTint[0] = nd.tint.r / 255.0f;
        p.nvgTint[1] = nd.tint.g / 255.0f;
        p.nvgTint[2] = nd.tint.b / 255.0f;
        p.vigMax = 0;
        p.grain = 0;
        p.glare = 0;
    }
    const double pulse = o.pulse < 0 ? (o.hits.empty() ? 0 : std::max(0.0, 1 - o.age * 1.8)) : o.pulse;
    const injury::Look look = injury::look(o.health, pulse, 0);
    p.desat = p.nvg ? 0.0f : look.desat;
    p.blur = look.blur;
    p.tunnel = look.tunnel;
    p.dim = look.dim;
    const injury::LensDrops all = drops(o);   // (kept alive: the loop reads its vector)
    for (const injury::Drop& d : all.drops()) {
        if (p.drops >= lens::Params::kMaxDrops) break;
        float* a = &p.dropA[p.drops * 4];
        float* b = &p.dropB[p.drops * 4];
        a[0] = static_cast<float>(d.x * aspect);
        a[1] = -d.y;   // the shader's y runs up
        if (p.nvg) lens::intoTube(d.x, -d.y, aspect, a[0], a[1]);
        a[2] = d.r;
        a[3] = d.alpha();
        b[0] = d.trail;
        b[1] = static_cast<float>(d.kind);
        p.drops++;
    }
    return p;
}

} // namespace lenspreview
