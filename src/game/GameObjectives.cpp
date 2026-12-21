#include <algorithm>
#include <cmath>

#include "core/Objectives.h"
#include "game/Game.h"

using namespace cfg;

// ============================================================
// STAGE OBJECTIVES
// ============================================================
//
// Some sections of a staged map hold an optional job besides clearing it: a briefcase of INTEL to pick up (it counts
// only if you carry it out through the extraction) or a weapons CACHE to blow up (hold interact to plant a charge,
// get clear, and it goes off loudly after a fuse). Each pays money and experience once and is listed in the debrief.
// A section's own goal (#97) uses the same props: a laptop to download from, or a radio relay to blow like a cache.

void Game::setupObjectives(const MapLayout& layout) {
    objectives_.clear();
    if (stages.empty()) {   // (free roam)
        return;
    }
    // The key comes from the map itself, so one seed always gives the same objectives in the same places.
    const uint64_t key = layout.objectiveKey();
    std::vector<objective::Kind> kinds = objective::pick(key, static_cast<int>(stages.size()));
    Rng r(key);
    auto place = [&](Objective& o, size_t i) {
        IRect a = stages[i].area;
        if (compound.width > 0) {
            const int x0 = std::max(a.x, compound.x), y0 = std::max(a.y, compound.y);
            const int x1 = std::min(a.x + a.width, compound.x + compound.width), y1 = std::min(a.y + a.height, compound.y + compound.height);
            if (x1 > x0 && y1 > y0) {
                a = {x0, y0, x1 - x0, y1 - y0};
            }
        }
        auto accept = [&](double x, double y) {
            if (!a.contains(x, y) || std::hypot(x - extraction.x, y - extraction.y) <= 600
                || std::hypot(x - levelSpawn.x, y - levelSpawn.y) <= 500
                || !nav.walkableAt(x, y) || nav.componentAt(x, y) != nav.largestComponent()
                || !isFree(x, y, 30)) {
                return false;
            }
            for (const Objective& other : objectives_) {
                if (std::hypot(x - other.x, y - other.y) < 250) return false;
            }
            o.x = x;
            o.y = y;
            return true;
        };
        for (int tries = 0; tries < 80; tries++) {
            const double x = a.x + 150 + r.nextDouble() * std::max(1, a.width - 300);
            const double y = a.y + 150 + r.nextDouble() * std::max(1, a.height - 300);
            if (accept(x, y)) return true;
        }
        // Search outwards from the section centre, skipping invalid walkable cells.
        const int mx = nav.cellX(a.x + a.width / 2.0);
        const int my = nav.cellY(a.y + a.height / 2.0);
        for (int radius = 0; radius <= 30; ++radius) {
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != radius || !nav.inBounds(mx + dx, my + dy)) continue;
                    const Vec2 c = nav.center(mx + dx, my + dy);
                    if (accept(c.x, c.y)) return true;
                }
            }
        }
        return false;
    };
    for (size_t i = 0; i < kinds.size(); i++) {
        if (kinds[i] == objective::Kind::None) {
            continue;
        }
        if (kinds[i] == objective::Kind::Cache && i < stages.size() && stages[i].goal == static_cast<uint8_t>(objective::Goal::Destroy)) {
            kinds[i] = objective::Kind::Intel;   // (one thing to blow up per section: its goal)
        }
        Objective o;
        o.kind = static_cast<int>(kinds[i]);
        o.stage = static_cast<int>(i);
        if (place(o, i)) {
            objectives_.push_back(o);
        }
    }
    // A section's own goal (#97): the laptop to download from, or the radio relay to blow (a primary charge). One
    // that finds no place goes back to a plain clear.
    for (size_t i = 0; i < stages.size(); i++) {
        const objective::Goal g = static_cast<objective::Goal>(stages[i].goal);
        if (g != objective::Goal::Data && g != objective::Goal::Destroy) {
            continue;
        }
        Objective o;
        o.kind = static_cast<int>(g == objective::Goal::Data ? objective::Kind::Data : objective::Kind::Cache);
        o.stage = static_cast<int>(i);
        o.primary = true;
        if (place(o, i)) {
            objectives_.push_back(o);
        } else {
            stages[i].goal = static_cast<uint8_t>(objective::Goal::Clear);
        }
    }
    const auto first = std::find_if(objectives_.begin(), objectives_.end(), [](const Objective& o) { return !o.primary; });
    if (first != objectives_.end()) {
        const bool mixed = std::any_of(first, objectives_.end(), [&](const Objective& o) {
            return !o.primary && o.kind != first->kind;
        });
        banner = mixed ? "OPTIONAL OBJECTIVES: INTEL AND CACHE"
                       : "OPTIONAL OBJECTIVE: " + std::string(objective::name(static_cast<objective::Kind>(first->kind)));
        bannerRadio = objectiveSuffix("RADIO: ");
        bannerT = 6.0;
    }
}

int Game::objectiveInReach() const {
    if (curLevel != 0 || player.health <= 0) {
        return -1;
    }
    // #778: a planted cache (fuse running) has nothing left to do, so a job still to do in reach (intel beside it,
    // a laptop) comes first; the ticking cache is only "in reach" when there is nothing else (its CHARGE SET hint).
    int best = -1, planted = -1;
    double bd = bal::OBJ_REACH, pd = bal::OBJ_REACH;
    for (size_t i = 0; i < objectives_.size(); i++) {
        const Objective& o = objectives_[i];
        if (o.done || o.carried) {
            continue;
        }
        const double d = std::hypot(o.x - player.x, o.y - player.y);
        const bool ticking = o.fuse >= 0;
        // Not through a wall, a closed door or glass (#536): low furniture under it does not count.
        if (d <= (ticking ? pd : bd) && los(player.x, player.y, o.x, o.y)) {
            (ticking ? pd : bd) = d;
            (ticking ? planted : best) = static_cast<int>(i);
        }
    }
    return best >= 0 ? best : planted;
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
        blast(o.x, o.y, bal::OBJ_BLAST_RADIUS, bal::OBJ_BLAST_DAMAGE, o.primary ? "CAUGHT IN THE RELAY BLAST" : "CAUGHT IN THE CACHE BLAST");
    }
    if (o.primary) {
        o.done = true;   // a section's goal: updateStages opens its gate (and pays it as the stage)
        return;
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
        if (o.done) {
            continue;
        }
        if (o.kind == static_cast<int>(objective::Kind::Data)) {
            // A section's laptop (#97): hold interact to download; what is done stays done when you let go.
            if (curLevel == 0 && static_cast<int>(i) == near && input.interact && player.health > 0 && doorInFront() < 0) {
                const double before = o.plant;
                o.plant = std::min(bal::OBJ_DOWNLOAD_TIME, o.plant + dt);
                if (static_cast<int>(before) != static_cast<int>(o.plant)) {
                    audio.playTone(1800, 30, 0.08);
                }
                if (o.plant >= bal::OBJ_DOWNLOAD_TIME) {
                    o.done = true;   // updateStages opens the gate
                }
            }
            continue;
        }
        if (o.kind != static_cast<int>(objective::Kind::Cache)) {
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
    if (o.kind == static_cast<int>(objective::Kind::Data)) {
        return o.plant > 0 ? "HOLD " + key + "  DOWNLOADING  " + std::to_string(static_cast<int>(100 * o.plant / bal::OBJ_DOWNLOAD_TIME)) + "%"
                           : "HOLD " + key + "  DOWNLOAD DATA";
    }
    if (o.fuse >= 0) {
        return "CHARGE SET  " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) + " s";
    }
    if (o.plant > 0) {
        return "PLANTING  " + std::to_string(static_cast<int>(100 * o.plant / bal::OBJ_PLANT_TIME)) + "%";
    }
    return "HOLD " + key + "  PLANT CHARGE";
}

std::string Game::objectiveSuffix(const std::string& prefix) const {
    // Intel jobs are grouped (#555): one entry naming the sections still holding intel, one counting what is carried.
    std::vector<int> intelSections;
    int carried = 0;
    std::vector<std::string> parts;
    for (const Objective& o : objectives_) {
        if (o.done || o.primary) {
            continue;   // (a section's goal is on the line already)
        }
        if (o.kind == static_cast<int>(objective::Kind::Intel)) {
            if (o.carried) {
                ++carried;
            } else {
                intelSections.push_back(o.stage + 1);
            }
        } else if (o.fuse >= 0) {
            parts.push_back("CACHE CHARGE " + std::to_string(static_cast<int>(std::ceil(std::max(0.0, o.fuse)))) + " s");
        } else {
            parts.push_back("BLOW THE WEAPONS CACHE");
        }
    }
    std::vector<std::string> intel;
    if (!intelSections.empty()) {
        const int left = static_cast<int>(intelSections.size());
        std::string grab = "GRAB THE INTEL";
        if (stages.size() > 1) {
            std::sort(intelSections.begin(), intelSections.end());
            intelSections.erase(std::unique(intelSections.begin(), intelSections.end()), intelSections.end());
            grab += intelSections.size() > 1 ? " IN SECTIONS " : " IN SECTION ";
            for (size_t i = 0; i < intelSections.size(); ++i) {
                grab += (i ? ", " : "") + std::to_string(intelSections[i]);
            }
        }
        if (left > 1) {
            grab += " (" + std::to_string(left) + " LEFT)";
        }
        intel.push_back(grab);
    }
    if (carried > 0) {
        intel.push_back(carried > 1 ? std::to_string(carried) + " INTEL TAKEN, EXTRACT WITH THEM" : "INTEL TAKEN, EXTRACT WITH IT");
    }
    parts.insert(parts.begin(), intel.begin(), intel.end());
    if (currentStage() < static_cast<int>(stages.size()) && contractOpen()) {   // (#871)
        const int par = contractPar(), sec = par % 60;
        parts.push_back((contract_ == static_cast<uint8_t>(objective::Contract::Swift)
                             ? "CONTRACT: CLEAR IN " + std::to_string(par / 60) + (sec < 10 ? ":0" : ":") + std::to_string(sec)
                             : std::string("CONTRACT: STAY UNSEEN"))
                        + " +$" + std::to_string(bal::CONTRACT_REWARD));
    }
    std::string s;
    for (const std::string& p : parts) {
        s += s.empty() ? prefix : ", ";
        s += p;
    }
    return s;
}
