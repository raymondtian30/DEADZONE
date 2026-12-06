#include <algorithm>
#include <cmath>

#include "core/Objectives.h"
#include "game/Game.h"

using namespace cfg;

// ============================================================
// OPTIONAL STAGE OBJECTIVES
// ============================================================
//
// Some sections of a staged map hold an optional job besides clearing it: a briefcase of INTEL to pick up (it counts
// only if you carry it out through the extraction) or a weapons CACHE to blow up (hold interact to plant a charge,
// get clear, and it goes off loudly after a fuse). Each pays money and experience once and is listed in the debrief.

void Game::setupObjectives(const MapLayout& layout) {
    objectives_.clear();
    if (layout.stages.empty()) {
        return;
    }
    // The key comes from the map itself, so one seed always gives the same objectives in the same places.
    uint64_t key = 0x5eed;
    auto fold = [&](double v) { key = objective::mix(key ^ static_cast<uint64_t>(static_cast<int64_t>(v))); };
    for (const Stage& s : layout.stages) {
        fold(s.area.x);
        fold(s.area.y);
        fold(s.area.width);
        fold(s.area.height);
    }
    fold(layout.extraction.x);
    fold(layout.extraction.y);
    fold(layout.spawn.x);
    fold(layout.spawn.y);
    const std::vector<objective::Kind> kinds = objective::pick(key, static_cast<int>(layout.stages.size()));
    Rng r(key);
    for (size_t i = 0; i < kinds.size(); i++) {
        if (kinds[i] == objective::Kind::None) {
            continue;
        }
        IRect a = layout.stages[i].area;
        if (compound.width > 0) {
            const int x0 = std::max(a.x, compound.x), y0 = std::max(a.y, compound.y);
            const int x1 = std::min(a.x + a.width, compound.x + compound.width), y1 = std::min(a.y + a.height, compound.y + compound.height);
            if (x1 > x0 && y1 > y0) {
                a = {x0, y0, x1 - x0, y1 - y0};
            }
        }
        Objective o;
        o.kind = static_cast<int>(kinds[i]);
        o.stage = static_cast<int>(i);
        bool placed = false;
        for (int tries = 0; tries < 80 && !placed; tries++) {
            const double x = a.x + 150 + r.nextDouble() * std::max(1, a.width - 300);
            const double y = a.y + 150 + r.nextDouble() * std::max(1, a.height - 300);
            int cx, cy;
            if (isFree(x, y, 30) && nav.nearestWalkable(x, y, 0, cx, cy) && nav.component(cx, cy) == nav.largestComponent()
                && a.contains(x, y)
                && std::hypot(x - extraction.x, y - extraction.y) > 600
                && std::hypot(x - levelSpawn.x, y - levelSpawn.y) > 500) {
                o.x = x;
                o.y = y;
                placed = true;
            }
        }
        int cx, cy;
        if (!placed && nav.nearestWalkable(a.x + a.width / 2.0, a.y + a.height / 2.0, 30, cx, cy)
            && nav.component(cx, cy) == nav.largestComponent()) {
            const Vec2 c = nav.center(cx, cy);
            o.x = c.x;
            o.y = c.y;
            placed = true;
        }
        if (placed) {
            objectives_.push_back(o);
        }
    }
    if (!objectives_.empty()) {
        banner = "OPTIONAL OBJECTIVE: " + std::string(objective::name(static_cast<objective::Kind>(objectives_[0].kind)));
        bannerRadio = std::string("RADIO: ") + (objectives_[0].kind == static_cast<int>(objective::Kind::Intel)
                          ? "INTEL IS SOMEWHERE IN THE FIRST SECTIONS. BRING IT OUT."
                          : "THERE IS A WEAPONS CACHE ON SITE. BLOW IT.");
        bannerT = 6.0;
    }
}

int Game::objectiveInReach() const {
    if (curLevel != 0 || player.health <= 0) {
        return -1;
    }
    int best = -1;
    double bd = bal::OBJ_REACH;
    for (size_t i = 0; i < objectives_.size(); i++) {
        const Objective& o = objectives_[i];
        if (o.done || o.carried) {
            continue;
        }
        const double d = std::hypot(o.x - player.x, o.y - player.y);
        if (d <= bd) {
            bd = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void Game::takeObjective() {
    const int i = objectiveInReach();
    if (i < 0) {
        return;
    }
    Objective& o = objectives_[static_cast<size_t>(i)];
    if (o.kind != static_cast<int>(objective::Kind::Intel)) {
        return;
    }
    o.carried = true;
    shootMsg("INTEL TAKEN  -  GET IT OUT THROUGH THE EXTRACTION");
    if (audio.valid(sfx.stageClear)) {
        playLocal(sfx.stageClear, 0.25, 1.4);
    }
}

void Game::completeObjective(Objective& o, int reward, const char* radio) {
    if (o.done) {
        return;   // paid once
    }
    o.done = true;
    const int paid = earn(prog::MONEY_OBJECTIVE, reward);
    mission_.objectives++;
    addPoints(bal::XP_OBJECTIVE);
    requestProfileSave();
    banner = "OBJECTIVE COMPLETE: " + std::string(objective::name(static_cast<objective::Kind>(o.kind))) + "   +$" + std::to_string(paid);
    bannerRadio = radio;
    bannerT = 5.0;
}

void Game::detonateCache(Objective& o) {
    if (curLevel == 0) {   // (the fuse burns on while you are on another floor; the blast is then only the payout)
        addBlastEffect(o.x, o.y, 1.6);
        explosionSound(o.x, o.y);
        emitSound(o.x, o.y, bal::NOISE_EXPLOSION, sound::Category::Explosion, -1, 1.6);
        alertNoise(o.x, o.y, bal::ALERT_BLAST, bal::ALERT_BLAST_RADIUS * 1.3);
        blast(o.x, o.y, bal::OBJ_BLAST_RADIUS, bal::OBJ_BLAST_DAMAGE, "CAUGHT IN THE CACHE BLAST");
    }
    completeObjective(o, bal::OBJ_CACHE_REWARD, "RADIO: CACHE DESTROYED. NICE WORK.");
}

// Intel counts only when it reaches the extraction.
void Game::bankIntel() {
    for (Objective& o : objectives_) {
        if (o.kind == static_cast<int>(objective::Kind::Intel) && o.carried && !o.done) {
            completeObjective(o, bal::OBJ_INTEL_REWARD, "RADIO: INTEL RECEIVED. GOOD WORK.");
        }
    }
}

void Game::updateObjectives(double dt) {
    if (objectives_.empty() || missionDone) {
        return;
    }
    const int near = objectiveInReach();
    for (size_t i = 0; i < objectives_.size(); i++) {
        Objective& o = objectives_[i];
        if (o.done || o.kind != static_cast<int>(objective::Kind::Cache)) {
            continue;
        }
        if (o.fuse >= 0) {   // charge planted: it burns down whether or not you stay
            const double before = o.fuse;
            o.fuse -= dt;
            if (static_cast<int>(std::ceil(before)) != static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) {
                audio.playTone(1400, 50, 0.12);
            }
            if (o.fuse <= 0) {
                detonateCache(o);
            }
            continue;
        }
        if (curLevel == 0 && static_cast<int>(i) == near && input.interact && player.health > 0 && doorInFront() < 0) {
            const double before = o.plant;
            o.plant += dt;
            if (static_cast<int>(before * 4) != static_cast<int>(o.plant * 4)) {
                playerNoise(bal::OBJ_NOISE_PLANT, sound::Category::Door, "PLANTING A CHARGE");
            }
            if (o.plant >= bal::OBJ_PLANT_TIME) {
                o.fuse = bal::OBJ_FUSE;
                shootMsg("CHARGE SET  -  GET CLEAR");
            }
        } else {
            o.plant = 0;
        }
    }
}

std::string Game::objectiveHint(const Objective& o, const std::string& key) const {
    if (o.kind == static_cast<int>(objective::Kind::Intel)) {
        return key + "  TAKE INTEL";
    }
    if (o.fuse >= 0) {
        return "CHARGE SET  " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) + " s";
    }
    if (o.plant > 0) {
        return "PLANTING  " + std::to_string(static_cast<int>(100 * o.plant / bal::OBJ_PLANT_TIME)) + "%";
    }
    return "HOLD " + key + "  PLANT CHARGE";
}

std::string Game::objectiveSuffix() const {
    std::string s;
    for (const Objective& o : objectives_) {
        if (o.done) {
            continue;
        }
        s += s.empty() ? "   |   OPTIONAL: " : ", ";
        if (o.kind == static_cast<int>(objective::Kind::Intel)) {
            s += o.carried ? "INTEL TAKEN, EXTRACT WITH IT" : "GRAB THE INTEL";
        } else if (o.fuse >= 0) {
            s += "CACHE CHARGE " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) + " s";
        } else {
            s += "BLOW THE WEAPONS CACHE";
        }
    }
    return s;
}
