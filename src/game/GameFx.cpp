#include <cmath>

#include "audio/Audio.h"
#include "core/Parallel.h"
#include "core/SoundTravel.h"
#include "game/Game.h"
#include "game/StepEcho.h"
#include "world/Materials.h"

using namespace cfg;

// ============================================================
// SOUND
// ============================================================

namespace {

const char* const kVoiceFiles[static_cast<int>(Voice::Count)] = {
    "target_engaged", "call_for_backup", "cover_me", "go_go_go", "hold", "look_out",
    "reloading", "suppressing_fire", "watch_my_back", "get_down", "medic", "target_destroyed",
};

} // namespace

void Game::loadSounds() {
    auto many = [&](const char* base, int count, int voices) {
        std::vector<SampleId> ids;
        for (int i = 1; i <= count; i++) {
            SampleId id = audio.loadSample(std::string("sounds/") + base + std::to_string(i), voices);
            if (id >= 0) {
                ids.push_back(id);
            }
        }
        return ids;
    };
    // The single-sample reports are the first take of each class's recorded set (assets/sounds/real, see CREDITS.md).
    sfx.rifle = audio.loadSample("sounds/real/gun_rifle_out_1", 8);
    sfx.rifleFar = audio.loadSample("sounds/real/gun_rifle_far_1", 6);
    sfx.pistol = audio.loadSample("sounds/real/gun_pistol_out_1", 4);
    sfx.suppressed = audio.loadSample("sounds/real/gun_supp_rifle_out_1", 6);
    sfx.explosion = audio.loadSample("sounds/explosion", 3);
    sfx.doorOpen = audio.loadSample("sounds/door_open", 3);
    sfx.doorKick = audio.loadSample("sounds/door_kick", 2);
    sfx.doorSlam = audio.loadSample("sounds/door_slam", 2);
    sfx.bulletWhiz = audio.loadSample("sounds/bullet_whiz", 4);
    sfx.carEngine = audio.loadSample("sounds/car_engine", 8);
    sfx.magClick = audio.loadSample("sounds/mag_click", 2);
    sfx.smg = audio.loadSample("sounds/real/gun_smg_out_1", 6);
    sfx.shotgun = audio.loadSample("sounds/real/gun_shotgun_out_1", 3);
    sfx.sniper = audio.loadSample("sounds/real/gun_sniper_out_1", 3);
    sfx.revolver = audio.loadSample("sounds/real/gun_revolver_out_1", 3);
    sfx.shotgunPump = audio.loadSample("sounds/real/shotgun_pump", 2);
    sfx.shotgunReload = audio.loadSample("sounds/real/shotgun_reload", 2);
    sfx.shotgunShell = audio.hasFile("sounds/real/shotgun_shell") ? audio.loadSample("sounds/real/shotgun_shell", 3) : -1;
    for (int f = 0; f < kReloadFamilyCount; f++) {
        for (int e = 0; e < kReloadEventCount; e++) {
            // Optional: a family without its own set borrows its base family's (reloadFamilyBase).
            const std::string base = std::string("sounds/real/reload_") + reloadFamilyName(static_cast<ReloadFamily>(f)) + "_"
                                     + reloadEventName(static_cast<ReloadEvent>(e)) + "_";
            for (int i = 1; i <= 3 && audio.hasFile(base + std::to_string(i)); i++) {
                const SampleId id = audio.loadSample(base + std::to_string(i), 2);
                if (id >= 0) sfx.reloadStage[f][e].push_back(id);
            }
        }
    }
    sfx.reloadPistol = audio.hasFile("sounds/real/reload_pistol") ? audio.loadSample("sounds/real/reload_pistol", 2) : -1;
    sfx.flashbang = audio.loadSample("sounds/flashbang", 3);
    sfx.thunderFar = audio.loadSample("sounds/thunder_far", 2);
    sfx.thunderClose = audio.loadSample("sounds/thunder_close", 2);
    sfx.tinnitus = audio.loadSample("sounds/tinnitus", 1);
    sfx.heartbeat = audio.loadSample("sounds/heartbeat", 2);
    for (int i = 0; i < 2; i++) {
        sfx.breathIn[i] = audio.loadSample("sounds/breath_in_" + std::to_string(i + 1), 1);
        sfx.breathOut[i] = audio.loadSample("sounds/breath_out_" + std::to_string(i + 1), 1);
    }
    sfx.whoosh = audio.loadSample("sounds/throw_whoosh", 3);
    // The surface-less footsteps (an unknown surface): five concrete takes and a gravel one, in that order.
    sfx.steps = many("real/step_concrete_", 5, 3);
    for (SampleId id : many("real/step_gravel_", 1, 3)) sfx.steps.push_back(id);
    for (int c = 0; c < kGunClassCount; c++) {
        const std::string base = std::string("gun_") + gunClassName(static_cast<GunClass>(c));
        // Recorded CC0 / CC-BY clips (assets/sounds/real, see CREDITS.md).
        sfx.guns[c].in = many(("real/" + base + "_in_").c_str(), 3, 4);
        sfx.guns[c].out = many(("real/" + base + "_out_").c_str(), 3, 4);
        sfx.guns[c].far = many(("real/" + base + "_far_").c_str(), 2, 3);
    }
    for (int s = 0; s < kSurfaceCount; s++) {
        const std::string sn = std::string("step_") + surfaceName(static_cast<Surface>(s)) + "_";
        sfx.stepsOn[s] = many(("real/" + sn).c_str(), 5, 3);
    }
    sfx.hit = many("hit_marker_", 3, 3);
    sfx.dryFire = many("dry_fire_", 2, 2);
    sfx.glass = many("glass_", 3, 3);
    for (int m = 0; m < kImpactMatCount; m++) {
        sfx.impact[m] = many((std::string("real/impact_") + impactMatName(static_cast<ImpactMat>(m)) + "_").c_str(), 3, 3);
    }
    sfx.ricochet = many("real/ricochet_", 3, 2);
    sfx.lockClick = many("lock_click_", 3, 2);
    sfx.lockOpen = audio.loadSample("sounds/lock_open", 2);
    auto optional = [&](const char* rel, int voices) {
        return audio.hasFile(rel) ? audio.loadSample(rel, voices) : -1;
    };
    sfx.uiClick = optional("sounds/ui_click", 2);
    sfx.ambient[0] = optional("sounds/ambient_gust", 1);
    sfx.ambient[1] = optional("sounds/ambient_aircraft", 1);
    sfx.ambient[2] = optional("sounds/ambient_traffic", 1);
    sfx.nvg = optional("sounds/nvg_toggle", 1);
    sfx.medkit = optional("sounds/medkit", 1);
    sfx.stageClear = optional("sounds/stage_clear", 1);
    sfx.playerImpacts = many("player_impact_", 3, 4);
    sfx.pain = many("pain_", 4, 2);
    sfx.death = many("death_", 2, 2);
    // The first enemy reload is the player's own recording (assets/gun-reload.wav).
    for (SampleId id : {audio.loadSample("gun-reload", 2), audio.loadSample("sounds/enemy_reload_2", 2)}) {
        if (id >= 0) sfx.enemyReload.push_back(id);
    }
    sfx.radioStatic = many("radio_static_", 3, 2);
    // Initialize voice takes (support multiple takes per line, indexed by voice set)
    sfx.voice.assign(static_cast<int>(Voice::Count), std::vector<SampleId>());
    sfx.radio.assign(static_cast<int>(Voice::Count), std::vector<SampleId>());
    for (int i = 0; i < static_cast<int>(Voice::Count); i++) {
        const std::string base = std::string("sounds/vo_") + kVoiceFiles[i];
        const std::string radioBase = std::string("sounds/radio_") + kVoiceFiles[i];
        // Numbered takes are optional. Only ask the decoder for files that
        // exist, but keep its warning if a present take cannot be decoded.
        for (int take = 1; take <= 4; ++take) {
            const std::string path = base + "_" + std::to_string(take);
            if (!audio.hasFile(path)) continue;
            const SampleId id = audio.loadSample(path, 2);
            if (id >= 0) sfx.voice[i].push_back(id);
        }
        if (sfx.voice[i].empty()) {
            const SampleId id = audio.loadSample(base, 2);
            if (id >= 0) sfx.voice[i].push_back(id);
        }
        const SampleId radioId = audio.loadSample(radioBase, 2);
        if (radioId >= 0) sfx.radio[i].push_back(radioId);
    }
    tagSoundChannels();
}

// Which volume slider each sample answers to (#98); everything not named here is EFFECTS.
void Game::tagSoundChannels() {
    auto tag = [&](const std::vector<SampleId>& ids, int ch) {
        for (SampleId id : ids) audio.setSampleChannel(id, ch);
    };
    for (const auto& takes : sfx.voice) tag(takes, audiomix::CH_VOICE);
    for (const auto& takes : sfx.radio) tag(takes, audiomix::CH_VOICE);
    tag(sfx.pain, audiomix::CH_VOICE);
    tag(sfx.death, audiomix::CH_VOICE);
    tag({sfx.thunderFar, sfx.thunderClose}, audiomix::CH_AMBIENCE);
    tag({sfx.uiClick, sfx.stageClear}, audiomix::CH_UI);
}

// A short sample on volume channel `ch`, so a moved slider is heard at its new level (#98).
void Game::previewChannel(settings::VolumePreview preview) {
    switch (preview.channel) {
        case audiomix::CH_EFFECTS:
            playLocal(audio.valid(sfx.pistol) ? sfx.pistol : pick(sfx.steps), 0.5);
            break;
        case audiomix::CH_AMBIENCE:
            playLocal(sfx.thunderFar, 0.6 * (preview.weather ? settings_.weatherVolume : 1.0));
            break;
        case audiomix::CH_VOICE:
            if (static_cast<int>(sfx.voice.size()) > static_cast<int>(Voice::Hold)) {
                playLocal(pick(sfx.voice[static_cast<int>(Voice::Hold)]), 0.7);
            }
            break;
        case audiomix::CH_UI:
            uiSound(UiSound::Click);
            break;
        case audiomix::CH_MUSIC:
            audio.playStinger(music::STING_CLEAR, static_cast<float>(bal::MUSIC_STING_VOL));
            break;
        default:
            break;
    }
}

SampleId Game::pick(const std::vector<SampleId>& ids) {
    return ids.empty() ? -1 : ids[static_cast<size_t>(fxRand.nextInt(static_cast<int>(ids.size())))];
}

// An open way round for a sound the straight line to the player is walled off from (#178): the doorway or gap (an
// open door, or a chokepoint) with a clear line to both ends and the shortest way through, if that way is no more than
// bal::SOUND_PATH_DETOUR times the straight distance. `len` is the way's length.
bool Game::soundOpening(double x, double y, Vec2& via, double& len) const {
    const double direct = std::hypot(x - player.x, y - player.y);
    const double limit = direct * bal::SOUND_PATH_DETOUR;
    double best = limit;
    bool found = false;
    auto consider = [&](double ox, double oy) {
        const double l = std::hypot(ox - x, oy - y) + std::hypot(ox - player.x, oy - player.y);
        if (l >= best || !los(x, y, ox, oy) || !los(ox, oy, player.x, player.y)) {
            return;
        }
        best = l;
        via = {ox, oy};
        found = true;
    };
    for (const Door& d : doors) {
        if (!d.closed()) {
            consider(d.centerX(), d.centerY());
        }
    }
    for (const Vec2& c : chokepoints) {
        consider(c.x, c.y);
    }
    len = best;
    return found;
}

// Positional playback around the listener (the player): distance falloff,
// stereo pan from the bearing, softer from behind, and muffled (quieter,
// slightly lower) through walls and closed doors.
bool Game::spatialize(double x, double y, double volume, double range, float& vol, float& pan, float& pitch,
                      bool& muffled) const {
    const double dx = x - player.x;
    const double dy = y - player.y;
    const double d = std::hypot(dx, dy);
    if (d > range) {
        return false;
    }
    double v = volume * (d < 80 ? 1.0 : std::pow(1.0 - d / range, 1.6));
    double p = pitch;
    int wallsCrossed = 0;
    int doorsCrossed = 0;
    occluders(player.x, player.y, x, y, wallsCrossed, doorsCrossed);
    // Through walls / closed doors the highs are gone (the low-passed copy
    // is played) and every extra wall takes more level.
    muffled = wallsCrossed + doorsCrossed > 0;
    double fromX = x, fromY = y;   // where the sound seems to come from
    if (muffled) {
        // ...unless it comes round through an open doorway nearby: then it is clear, a little quieter for the longer
        // way, and heard from the doorway (#178).
        Vec2 via{};
        double len = 0;
        if (!offFloorSim && soundOpening(x, y, via, len)) {   // (another floor's doors are not between you)
            if (len > range) {
                return false;
            }
            muffled = false;
            v = volume * (len < 80 ? 1.0 : std::pow(1.0 - len / range, 1.6));
            fromX = via.x;
            fromY = via.y;
        }
    }
    if (muffled) {
        v *= 1.25 * std::pow(0.55, std::min(3, wallsCrossed)) * std::pow(0.7, std::min(2, doorsCrossed));
        p *= 0.97;
    }
    const double rel = normAng(std::atan2(fromY - player.y, fromX - player.x) - player.angle);
    if (std::fabs(rel) > kPi / 2) {
        v *= 0.82;
    }
    vol = static_cast<float>(v);
    pan = static_cast<float>(std::sin(rel) * std::min(1.0, std::hypot(fromX - player.x, fromY - player.y) / 120.0) * 0.9);
    pitch = static_cast<float>(p);
    return true;
}

bool Game::playAt(SampleId id, double x, double y, double volume, double range, double pitch) {
    float vol, pan, pf = static_cast<float>(pitch);
    bool muffled = false;
    if (audio.valid(id) && spatialize(x, y, volume, range, vol, pan, pf, muffled)) {
        vol = static_cast<float>(vol * mixer.admit(timeNow));   // a pile-up of voices is turned down (#175)
        if (soundtravel::airMuffled(std::hypot(x - player.x, y - player.y))) {   // the air took the highs on the way (#02)
            muffled = true;
        }
        if (suppression::muffles(suppressionLevel) && id != sfx.bulletWhiz) {   // ears ringing: the world comes through dull
            muffled = true;
            vol = static_cast<float>(vol * bal::SUPPRESS_MUFFLE_VOLUME);
        }
        audio.play(id, vol, pan, pf, muffled);
        return vol > 0;
    }
    return false;
}

VoiceHandle Game::playLocal(SampleId id, double volume, double pitch, bool playerReport) {
    return audio.play(id, static_cast<float>(volume * mixer.admit(timeNow)), 0.0f, static_cast<float>(pitch), false, playerReport);
}

// The report of whatever the player is holding. Suppressed shots use the
// soft sample; everything else picks the sample of its weapon class.
void Game::gunSound() {
    const double gain = bal::GUNSHOT_VOLUME * mixer.weaponsGain();
    mixer.duckAmbience(0.5);   // your own shot drowns the rain for a moment (#175)
    using loadout::Report;
    const loadout::WeaponDef& wd = wdef();
    const double jitter = fxRand.nextDouble() * 0.06;
    // Synthesised report: the sample set of this weapon class, with the reverb of where you stand.
    const GunClass cls = gunClassFor(wd.report, wd.style, suppressedNow());
    const double classVol = cls == GunClass::Pistol || cls == GunClass::Smg ? 0.85 : cls == GunClass::SuppRifle || cls == GunClass::SuppPistol ? 0.9 : 1.0;
    if (gunReport(cls, player.x, player.y, false, classVol * gain, 0.97 + jitter, false)) {
        // The space answers (#78): the distant recording of the shot, a moment later and quieter, as the tail of a
        // room, a hall, open ground or a street. Its loudness follows the report's (suppressed shots are quiet too).
        const Sfx::GunSet& set = sfx.guns[static_cast<int>(cls)];
        const shotspace::Tail tl = shotspace::tail(shotSpace());
        if (tl.volume > 0 && !set.far.empty()) {
            const SampleId tailId = pick(set.far);
            if (audio.valid(tailId)) {
                pendingSounds_.push_back({tailId, tl.delay, classVol * gain * tl.volume, tl.pitch * (0.97 + jitter)});
            }
        }
        return;
    }
    if (suppressedNow() && audio.valid(sfx.suppressed)) {
        double pitch = wd.report == Report::Sniper ? 0.8 : wd.report == Report::Smg ? 1.15 : 0.95;
        playLocal(sfx.suppressed, 0.75 * gain, pitch + jitter, true);
        return;
    }
    SampleId id = -1;
    double vol = 1.0;
    double pitch = 0.97;
    switch (wd.report) {
        case Report::Rifle: id = sfx.rifle; pitch = wd.style == loadout::GunStyle::Lmg ? 0.88
                : wd.style == loadout::GunStyle::Ak ? 0.93 : 0.97; break;
        case Report::Pistol: id = sfx.pistol; vol = 0.85; break;
        case Report::Smg: id = sfx.smg; vol = 0.85; pitch = 0.98; break;
        case Report::Shotgun: id = sfx.shotgun; break;
        case Report::Sniper: id = sfx.sniper; pitch = 1.0; break;
        case Report::Revolver: id = sfx.revolver; pitch = 0.98; break;
    }
    if (audio.valid(id)) {
        playLocal(id, vol * gain, pitch + jitter, true);
        return;
    }
    // Synthesized fallback when the sample is missing.
    audio.playTone(52 + fxRand.nextDouble() * 12, 155, 1.0 * gain);
    audio.playTone(1800 + fxRand.nextDouble() * 500, 30, 0.58 * gain, 8);
    audio.playTone(320 + fxRand.nextDouble() * 80, 95, 0.22 * gain, 8);
}

// Plays one random variant of a gun class: the room set when the shooter stands indoors, the open-air set
// outside, or the distant set. Returns false when that set did not load (the caller falls back).
bool Game::gunReport(GunClass cls, double x, double y, bool positional, double volume, double pitch, bool far) {
    const Sfx::GunSet& set = sfx.guns[static_cast<int>(cls)];
    const std::vector<SampleId>& bank = far && !set.far.empty() ? set.far : outdoor(zoneAt(x, y)) ? set.out : set.in;
    const SampleId id = pick(bank);
    if (!audio.valid(id)) {
        return false;
    }
    if (positional) {
        // A shot from far off is heard late (#02); playAt runs when its sound arrives, so occlusion and pan are then.
        const double delay = soundtravel::delaySeconds(std::hypot(x - player.x, y - player.y));
        if (delay > 0) {
            pendingAt_.push_back({id, delay, x, y, volume, bal::GUNFIRE_RANGE, pitch});
        } else {
            playAt(id, x, y, volume, bal::GUNFIRE_RANGE, pitch);
        }
    } else {
        playLocal(id, volume, pitch, true);
    }
    return true;
}

double Game::hitSoundPitch(bool head, double jitter01) {
    return (head ? bal::HIT_HEAD_PITCH : 0.95) + jitter01 * 0.15;
}

void Game::confirmHit(const Bullet& bullet, bool head, bool kill) {
    // #740: accuracy counts at most one hit per trigger pull, as shots are counted (shootOne). The pellets of one
    // shotgun shot share their feedback, so only the first to land counts: nine pellets on one pull used to show
    // as 900% in the debrief and gave full accuracy marks at half a hit per pull.
    if (!bullet.feedback || !bullet.feedback->hit) {
        shotsHit++;
    }
    if (auto* feedback = bullet.feedback.get()) {
        if (feedback->hit) {
            // Upgrade the first contact without replaying its tick or restarting the marker.
            if (kill && !feedback->kill) {
                killChirp();
                feedback->kill = true;
                hitMarkerKill = true;
                hitMarkerHead = head;
                camFeel_.confirmHit(head, true);
            } else if (head && !feedback->head && !feedback->kill) {
                hitMarkerHead = true;
                camFeel_.confirmHit(true, false);
            }
            feedback->head |= head;
            return;
        }
        *feedback = {true, kill, head};
    }
    hitMarkerT = 0.22;
    hitMarkerKill = kill;
    camFeel_.confirmHit(head, kill);
    hitSound(head, kill);
}

void Game::killChirp() {
    audio.playTone(660, 55, 0.19, 48);
    audio.playTone(990, 75, 0.19, 108);
}

// The tick of a round landing on a soldier; a head hit is higher and louder (both HUD modes: realistic has no marker).
void Game::hitSound(bool head, bool kill) {
    if (kill) {
        killChirp();
    }
    hitMarkerHead = head;
    lastHitPitch = hitSoundPitch(head, fxRand.nextDouble());
    const SampleId id = pick(sfx.hit);
    if (audio.valid(id)) {
        playLocal(id, head ? bal::HIT_HEAD_VOLUME : 0.55, lastHitPitch);
        return;
    }
    audio.playTone(head ? 900 : 430, head ? 70 : 45, head ? 0.3 : 0.22);
}

void Game::selectorClick() {
    const SampleId id = pick(sfx.dryFire);
    if (audio.valid(id)) {
        playLocal(id, 0.5, 0.95 + fxRand.nextDouble() * 0.1);
        return;
    }
    clickSound();
}

void Game::glassSound(double x, double y) {
    const SampleId id = pick(sfx.glass);
    if (audio.valid(id)) {
        playAt(id, x, y, 0.8, 2000, 0.9 + fxRand.nextDouble() * 0.2);
        return;
    }
    audio.playTone(3100 + fxRand.nextDouble() * 500, 90, 0.16);
}

ImpactMat Game::impactMatAt(int wall, double x, double y) const {
    if (wall >= 0 && static_cast<size_t>(wall) < wallMat.size()) {
        return impactMatForWall(wallMat[static_cast<size_t>(wall)]);
    }
    return impactMatForSurface(surfaceAt(x, y));
}

// A round striking a wall, a prop or the floor (#81). Only near the player, and only a few per short window.
bool Game::impactSound(double x, double y, ImpactMat mat) {
    if (impactsInWindow >= bal::MAX_IMPACT_SOUNDS
        || std::hypot(x - player.x, y - player.y) > bal::IMPACT_SOUND_RANGE) {
        return false;
    }
    impactsInWindow++;
    playAt(pick(sfx.impact[static_cast<int>(mat)]), x, y, bal::IMPACT_VOLUME, bal::IMPACT_SOUND_RANGE,
           0.92 + fxRand.nextDouble() * 0.16);
    if (impactCanRicochet(mat) && fxRand.nextDouble() < bal::RICOCHET_CHANCE) {
        playAt(pick(sfx.ricochet), x, y, bal::IMPACT_VOLUME * 0.8, bal::IMPACT_SOUND_RANGE,
               0.9 + fxRand.nextDouble() * 0.2);
    }
    return true;
}

void Game::lockSound(bool opened) {
    if (opened && audio.valid(sfx.lockOpen)) {
        playLocal(sfx.lockOpen, 0.6);
        return;
    }
    const SampleId id = pick(sfx.lockClick);
    if (audio.valid(id)) {
        playLocal(id, opened ? 0.7 : 0.45, 0.9 + fxRand.nextDouble() * 0.25);
        return;
    }
    audio.playTone(opened ? 900 : 2400 + fxRand.nextDouble() * 900, opened ? 40 : 12, opened ? 0.18 : 0.08);
}

// Enemy gunfire: the full report up close, the muffled long-distance
// sample far away or behind walls.
void Game::enemyShotSound(const Enemy& enemy) {
    const double gain = bal::GUNSHOT_VOLUME * mixer.weaponsGain();
    double d = std::hypot(enemy.x - player.x, enemy.y - player.y);
    bool far = d > bal::FAR_GUNFIRE_AT || !los(player.x, player.y, enemy.x, enemy.y);
    if (gunReport(gunClassForEnemy(enemy.type), enemy.x, enemy.y, true, (far ? 0.95 : 0.8) * gain,
                  0.94 + fxRand.nextDouble() * 0.12, far)) {
        return;
    }
    SampleId id = far && audio.valid(sfx.rifleFar) ? sfx.rifleFar : sfx.rifle;
    if (!audio.valid(id)) {
        audio.playTone(105 + fxRand.nextDouble() * 20, 95, mixer.weaponsGain() * 0.25 * std::max(0.1, 1 - d / 3000));
        return;
    }
    const double vol = (far ? 0.95 : 0.8) * gain;
    const double pitch = 0.9 + fxRand.nextDouble() * 0.12;
    const double delay = soundtravel::delaySeconds(d);
    if (delay > 0) {
        pendingAt_.push_back({id, delay, enemy.x, enemy.y, vol, bal::GUNFIRE_RANGE, pitch});
    } else {
        playAt(id, enemy.x, enemy.y, vol, bal::GUNFIRE_RANGE, pitch);
    }
}

void Game::clickSound() {
    if (audio.valid(sfx.uiClick)) {
        playLocal(sfx.uiClick, 0.5);
        return;
    }
    audio.playTone(1200, 25, 0.18, 0, audiomix::CH_UI);
}

void Game::uiSound(UiSound s) {
    // The recorded UI click, pitched up and quiet for a hover, lower for a tab; a purchase adds a two-note chime.
    const double vol = s == UiSound::Hover ? bal::UI_HOVER_VOL : bal::UI_CLICK_VOL;
    const double pitch = s == UiSound::Hover ? 1.45 : s == UiSound::Tab ? 0.8 : 1.0;
    if (audio.valid(sfx.uiClick)) {
        audio.play(sfx.uiClick, static_cast<float>(vol), 0.0f, static_cast<float>(pitch));
    } else {
        audio.playTone(1200 * pitch, 25, vol * 0.4, 0, audiomix::CH_UI);
    }
    if (s == UiSound::Buy) {
        audio.playTone(1320, 60, 0.12, 40, audiomix::CH_UI);
        audio.playTone(1760, 110, 0.12, 110, audiomix::CH_UI);
    }
}

void Game::kickSound(double x, double y) {
    if (audio.valid(sfx.doorKick)) {
        playAt(sfx.doorKick, x, y, 1.0, 2000, 0.9 + fxRand.nextDouble() * 0.1);
        return;
    }
    audio.playTone(70 + fxRand.nextDouble() * 15, 160, 0.9);
    audio.playTone(300 + fxRand.nextDouble() * 60, 90, 0.35, 30);
}

void Game::shellInSound() {
    if (audio.valid(sfx.shotgunShell)) {
        playLocal(sfx.shotgunShell, 0.8, 0.96 + fxRand.nextDouble() * 0.08);
        return;
    }
    audio.playTone(540 + fxRand.nextDouble() * 60, 40, 0.18);
    audio.playTone(260, 60, 0.2, 60);
}

void Game::reloadSound() {
    {
        // A magazine gun with a staged set plays it step by step (updateReloadSounds) instead of one clip.
        const ReloadFamily fam = reloadFamilyFor(wdef().style);
        const ReloadFamily base = reloadFamilyBase(fam);
        auto has = [&](ReloadEvent e) {
            return !sfx.reloadStage[static_cast<int>(fam)][static_cast<int>(e)].empty()
                || !sfx.reloadStage[static_cast<int>(base)][static_cast<int>(e)].empty();
        };
        if (!loadout::traits(player.slotWeapon[player.weapon]).shellFed && has(ReloadEvent::MagOut) && has(ReloadEvent::MagIn)) {
            return;
        }
    }
    if (loadout::traits(player.slotWeapon[player.weapon]).shellFed && wdef().style == loadout::GunStyle::Shotgun
        && audio.valid(sfx.shotgunReload)) {
        reloadVoice_ = playLocal(sfx.shotgunReload, 0.8);
        return;
    }
    const loadout::GunStyle st = wdef().style;
    if ((st == loadout::GunStyle::Pistol || st == loadout::GunStyle::MachinePistol || st == loadout::GunStyle::Smg) &&
        audio.valid(sfx.reloadPistol)) {
        reloadVoice_ = playLocal(sfx.reloadPistol, 0.8, 0.97 + fxRand.nextDouble() * 0.06);
        return;
    }
    if (audio.hasReload()) {
        reloadVoice_ = audio.playReload();
        return;
    }
    audio.playTone(620, 55, 0.22);
    audio.playTone(920, 75, 0.25, 180);
    audio.playTone(420, 110, 0.3, 400);
}

// Seconds into the magazine reload running now at which a staged sound is due (#93).
double Game::reloadEventAt(ReloadEvent e) const {
    const double total = player.reloadTotal;
    switch (e) {
        case ReloadEvent::MagOut: return bal::RELOAD_MAGOUT_AT * total;
        case ReloadEvent::MagIn: return std::max(bal::RELOAD_MAGOUT_AT * total, bal::RELOAD_COMMIT * total - bal::RELOAD_MAGIN_LEAD);
        default: return bal::RELOAD_BOLT_AT * total;
    }
}

// A magazine reload in steps (#93): the old magazine out, the new one home and, only from empty, the bolt or slide let
// go, each when the animation gets there, so a long LMG box change and a quick pistol swap both line up. Each event
// plays one of its family's takes (or its base family's, pitched); with no recorded set the single clip played when
// the reload started (reloadSound) stands in, and the steps run silent.
void Game::updateReloadSounds() {
    const ReloadFamily fam = reloadFamilyFor(wdef().style);
    auto bank = [&](ReloadEvent e) -> const std::vector<SampleId>& {
        const std::vector<SampleId>& own = sfx.reloadStage[static_cast<int>(fam)][static_cast<int>(e)];
        return own.empty() ? sfx.reloadStage[static_cast<int>(reloadFamilyBase(fam))][static_cast<int>(e)] : own;
    };
    const bool staged = !bank(ReloadEvent::MagOut).empty() && !bank(ReloadEvent::MagIn).empty();
    const bool own = !sfx.reloadStage[static_cast<int>(fam)][static_cast<int>(ReloadEvent::MagIn)].empty();
    const double pitch = own ? 1.0 : reloadFamilyPitch(fam);
    static const double kVolume[kReloadEventCount] = {0.6, 0.75, 0.8};
    while (reloadStage < kReloadEventCount) {
        const ReloadEvent e = static_cast<ReloadEvent>(reloadStage);
        if (player.reloadT < reloadEventAt(e)) {
            break;
        }
        reloadStage++;
        if (e == ReloadEvent::BoltRelease && !player.reloadEmpty) {
            continue;   // a tactical reload keeps its round chambered: nothing to let go
        }
        reloadEvents = static_cast<uint8_t>(reloadEvents | (1u << static_cast<int>(e)));
        if (staged) {
            playLocal(pick(bank(e)), kVolume[static_cast<int>(e)], pitch * (0.97 + fxRand.nextDouble() * 0.06));
        }
    }
}

// The player's own footsteps: quiet, but they tell you how loud you are.
// What the floor is made of at a world point. Mirrors the choices of renderGroundAndCeiling (zone, floor paint,
// the grass patches and the puddles when it is wet) so the sound matches the picture.
Surface Game::surfaceAt(double x, double y) const {
    if (zoneGrid.empty()) {
        return Surface::Concrete;
    }
    const int wx = static_cast<int>(x);
    const int wy = static_cast<int>(y);
    uint8_t kind = kPaintNone;
    const int pgW = mapW / PAINT_CELL;
    const int pgH = mapH / PAINT_CELL;
    if (!paint.empty() && pgW > 0 && pgH > 0) {
        const int pcx = std::max(0, std::min(pgW - 1, wx / PAINT_CELL));
        const int pcy = std::max(0, std::min(pgH - 1, wy / PAINT_CELL));
        kind = paint[static_cast<size_t>(pcy) * pgW + pcx];
    }
    return classifySurface(zoneAt(x, y), kind, materialNoise(wx >> 7, wy >> 7), materialNoise(wx >> 6, wy >> 6),
                           envLook.wet, levelKind);
}

// The sample bank of a surface (the old generic steps if the synthesised ones are missing).
static const std::vector<SampleId>& stepBank(const std::vector<SampleId>* bySurface, const std::vector<SampleId>& generic,
                                             Surface s) {
    const std::vector<SampleId>& own = bySurface[static_cast<int>(s)];
    return own.empty() ? generic : own;
}

void Game::playerStepSound(double volumeScale, double pitchScale) {
    const Surface s = surfaceAt(player.x, player.y);
    // Crouching is soft and low, walking normal, sprinting hard and a touch higher; the surface scales it.
    double vol = player.crouched ? 0.07 : player.sprinting ? 0.3 : 0.15;
    vol *= surfaceLoudness(s) * volumeScale;
    const double pitch = ((player.crouched ? 0.9 : player.sprinting ? 1.06 : 1.0) + fxRand.nextDouble() * 0.12) * pitchScale;
    const SampleId id = pick(stepBank(sfx.stepsOn, sfx.steps, s));
    playLocal(id, vol, pitch);
    // The room answers faintly off a hard floor (#10): re-read the space at most every half second, not every step.
    if (stepSpaceT_ <= 0 || timeNow < stepSpaceT_ - 0.5 || timeNow >= stepSpaceT_) {
        stepSpace_ = shotSpace();
        stepSpaceT_ = timeNow + 0.5;
    }
    const shotspace::StepEcho echo = shotspace::stepEcho(stepSpace_, s);
    if (echo.level > 0 && audio.valid(id)) {
        const double delay = echo.delay + (fxRand.nextDouble() - 0.5) * 0.008;
        pendingSounds_.push_back({id, delay, vol * echo.level, pitch * 0.98});
    }
}

// Enemy footsteps, louder when running. Only a few per short window so a
// squad running past is readable instead of a wall of noise.
void Game::enemyStepSound(const Enemy& enemy) {
    double range = enemy.gait == 4 ? bal::STEP_RANGE_RUN : enemy.gait == 1 ? bal::STEP_RANGE_SNEAK : bal::STEP_RANGE_WALK;
    double vol = enemy.gait == 4 ? 0.8 : enemy.gait == 1 ? 0.22 : 0.48;
    // What the boot kicks up: droplets from standing water, or a puff of dust from gravel or dry grass. Cosmetic only,
    // and before the sound's rate limit so the picture keeps pace with the step.
    if (!offFloorSim && std::hypot(enemy.x - player.x, enemy.y - player.y) <= 1800 && particles.size() <= 600) {
        const Surface s = surfaceAt(enemy.x, enemy.y);
        if (s == Surface::Puddle) {
            const int n = 4 + fxRand.nextInt(3);
            for (int i = 0; i < n; i++) {
                const double a = fxRand.nextDouble() * kPi * 2;
                const double sp = 30 + fxRand.nextDouble() * 40;
                Particle p(enemy.x, enemy.y, std::cos(a) * sp, std::sin(a) * sp, 0.35,
                           RGBA(176 + fxRand.nextInt(24), 194 + fxRand.nextInt(20), 210 + fxRand.nextInt(20)),
                           1 + fxRand.nextInt(2));
                p.height01 = 0.02;
                p.vz = 0.25 + fxRand.nextDouble() * 0.2;
                p.gravity = 2.5;
                particles.push_back(p);
            }
        } else if (enemy.gait == 4 && !envLook.rain && (s == Surface::Gravel || s == Surface::Grass)) {
            const double a = fxRand.nextDouble() * kPi * 2;
            const double drift = 6 + fxRand.nextDouble() * 10;
            Particle puff(enemy.x, enemy.y, std::cos(a) * drift, std::sin(a) * drift, 0.7,
                          s == Surface::Gravel ? RGBA(168, 158, 138) : RGBA(124, 126, 82), 5 + fxRand.nextInt(4));
            puff.height01 = 0.02;
            puff.vz = 0.05;
            puff.dust = true;
            particles.push_back(puff);
        }
    }
    if (std::hypot(enemy.x - player.x, enemy.y - player.y) > range || stepsInWindow >= bal::MAX_STEP_SOUNDS) {
        return;
    }
    stepsInWindow++;
    const Surface s = surfaceAt(enemy.x, enemy.y);
    playAt(pick(stepBank(sfx.stepsOn, sfx.steps, s)), enemy.x, enemy.y, vol * surfaceLoudness(s), range,
           0.9 + fxRand.nextDouble() * 0.2);
}

// Central cap on concurrent enemy voices (see VoiceLimiter): closer and more
// important lines win, the rest stay silent.
bool Game::voiceSlot(const Enemy& e, VoiceLimiter::Priority prio, double duration) {
    return voiceLimiter.request(e.id, prio, std::hypot(e.x - player.x, e.y - player.y), duration);
}

// Pain or death cry; urgent, so it can displace a callout or chatter.
void Game::enemyCry(const Enemy& e, const std::vector<SampleId>& bank, bool death, double volume, double range,
                    double pitch) {
    if (!voiceSlot(e, VoiceLimiter::Urgent, death ? bal::VOICE_LEN_DEATH : bal::VOICE_LEN_PAIN)) {
        return;
    }
    playAt(pick(bank), e.x, e.y, volume, range, pitch);
}

// Shouted callout from the enemy's position. Per-enemy and global
// cooldowns keep a firefight from turning into a chorus, and the voice
// limiter caps how many play at once.
void Game::enemyVoice(Enemy& enemy, Voice line, bool force) {
    if (!force && (enemy.voiceCd > 0 || voiceGlobalCd > 0)) {
        return;
    }
    if (force && voiceGlobalCd > 0 && enemy.voiceCd > 0) {
        return;
    }
    const bool urgent = line == Voice::TargetEngaged;   // spotting the player
    if (!voiceSlot(enemy, urgent ? VoiceLimiter::Urgent : VoiceLimiter::Callout, bal::VOICE_LEN_CALLOUT)) {
        return;
    }
    // Pick a take that is not the same as the last one used for this line by this enemy
    const int lineIdx = static_cast<int>(line);
    const auto& takes = sfx.voice[lineIdx];
    SampleId chosen = -1;
    if (!takes.empty()) {
        if (takes.size() == 1) {
            chosen = takes[0];
        } else {
            // Track last take used per enemy per line (simple: use enemy.id as seed)
            int lastTake = (enemy.id / 7 + lineIdx) % takes.size(); // pseudo-random per enemy/line
            int pickIdx = (lastTake + 1 + fxRand.nextInt(static_cast<int>(takes.size()) - 1)) % takes.size();   // (fxRand: sound never moves the game, #220)
            chosen = takes[pickIdx];
        }
    }
    // Reduced pitch variation: ±3% instead of ±6%
    const double pitch = 0.97 + 0.06 * fxRand.nextDouble();
    if (chosen >= 0 && playAt(chosen, enemy.x, enemy.y, 0.95, 1800, pitch)) {
        mixer.duckWeapons(0.6);
    }
    enemy.voiceCd = bal::VOICE_COOLDOWN * (0.8 + rand.nextDouble() * 0.5);
    voiceGlobalCd = bal::VOICE_GLOBAL_GAP;
}

// Squelch + filtered voice from a receiving enemy's radio: you can hear
// the squad coordinating if you are close to one of them.
void Game::radioChatter(const Enemy& receiver, Voice line) {
    if (std::hypot(receiver.x - player.x, receiver.y - player.y) > 1100) {
        return;
    }
    if (!voiceSlot(receiver, VoiceLimiter::Chatter, bal::VOICE_LEN_RADIO)) {
        return;
    }
    playAt(pick(sfx.radioStatic), receiver.x, receiver.y, 0.5, 1100);
    if (voiceGlobalCd <= 0) {
        voiceGlobalCd = bal::VOICE_GLOBAL_GAP * 0.5;
        const auto& radioTakes = sfx.radio[static_cast<int>(line)];
        if (!radioTakes.empty()) {
            playAt(radioTakes[0], receiver.x, receiver.y, 0.55, 1100, 1.0);
        }
    }
}

void Game::explosionSound(double x, double y) {
    mixer.duckAmbience(std::max(0.0, 1.0 - std::hypot(x - player.x, y - player.y) / 2000.0));   // (#175)
    if (audio.valid(sfx.explosion)) {
        const double pitch = 0.9 + fxRand.nextDouble() * 0.15;
        const double delay = soundtravel::delaySeconds(std::hypot(x - player.x, y - player.y));
        if (delay > 0) {
            pendingAt_.push_back({sfx.explosion, delay, x, y, 1.0, 6000, pitch});
        } else {
            playAt(sfx.explosion, x, y, 1.0, 6000, pitch);
        }
        return;
    }
    audio.playTone(45, 400, 1.0);
    audio.playTone(90, 300, 0.6, 20);
}

// ============================================================
// WALL / GROUND SHADING
// ============================================================

// Lights a wall albedo: distance light, fog toward blue-black, the bright
// top edge and the contact shadow at the base.
int Game::texturedWallRgb(int albedo, double lit, double fog, bool highlight, bool shadow, double tr, double tg,
                          double tb) const {
    const RGBA fc = envLook.fog;
    if (albedo & 0x1000000) {
        // Self-lit surface (lit windows, lamp heads): ignores the light level, fades only in thick fog.
        uint32_t c = static_cast<uint32_t>(albedo) & 0xFFFFFFu;
        double keep = 1.0 - fog * 0.35;
        int r = static_cast<int>(((c >> 16) & 255) * keep + fc.r * (1 - keep));
        int g = static_cast<int>(((c >> 8) & 255) * keep + fc.g * (1 - keep));
        int b = static_cast<int>((c & 255) * keep + fc.b * (1 - keep));
        return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
    }
    uint32_t src = static_cast<uint32_t>(albedo);
    double keep = 1.0 - fog * (0.58 + (1.0 - envLook.fogScale) * 0.3);
    int r = static_cast<int>(((src >> 16) & 255) * lit * tr * keep + fc.r * (1 - keep));
    int g = static_cast<int>(((src >> 8) & 255) * lit * tg * keep + fc.g * (1 - keep));
    int b = static_cast<int>((src & 255) * lit * tb * keep + fc.b * (1 - keep));
    if (highlight) {
        r += 18;
        g += 17;
        b += 12;
    }
    if (shadow) {
        r = r * 62 / 100;
        g = g * 62 / 100;
        b = b * 62 / 100;
    }
    return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
}

// Is this point of a shelving rack's face open (an empty bay, or the space between a shelf's cartons and the beam
// above)? Uprights, beams and cartons are solid. `along` runs along the rack, v01 from its top (0) to the floor (1).
// The raycaster draws nothing there, so whatever stands behind the rack shows through.
bool Game::rackOpen(double along, double v01) {
    const double bay = std::fmod(std::fabs(along), 170.0);
    const double shelf = std::max(0.0, std::min(3.999, v01 * 4));
    const int shelfI = static_cast<int>(shelf);
    const double fs = shelf - shelfI;
    if (bay < 12 || fs < 0.07) {
        return false;   // an upright or a beam
    }
    const uint32_t h = materialNoise(static_cast<int>(std::floor(along / 170.0)), shelfI);
    if ((h >> 28) < 4) {
        return true;    // an empty bay
    }
    const double carton = 0.5 + 0.4 * ((h >> 20) & 7) / 7.0;   // share of the shelf's height the cartons fill
    return fs < 1.0 - carton;
}

// Per-material wall albedo (0xRRGGBB, before lighting and fog). Concrete
// uses the photo texture; the rest are procedural patterns that borrow the
// photo's luminance as grit so they do not look flat.
// Walls of a building with an upper floor get a cornice, a belt course under the window storey and a darker
// plinth below it, so from outside it reads as a two-storey building.
int Game::materialRgb(int wallIdx, bool xFace, double along, double v01, int texU, int texV, const windows::Row* upperRow) const {
    const int c = materialRgbBase(wallIdx, xFace, along, v01, texU, texV, upperRow);
    if (!(wallTint[wallIdx] & kTintStorey) || wallHeight[wallIdx] <= 0.99f || (c & 0x1000000)) {
        return c;
    }
    if (v01 < 0.03 || (v01 >= 0.72 && v01 < 0.76)) {
        return 0xc6c2b6;   // cornice and belt course
    }
    if (v01 >= 0.76 && v01 < 0.775) {
        return 0x544f46;   // the shadow under the belt course
    }
    if (v01 >= 0.775) {
        const int r = ((c >> 16) & 255) * 84 / 100, g = ((c >> 8) & 255) * 84 / 100, b = (c & 255) * 84 / 100;
        return (r << 16) | (g << 8) | b;   // the plinth of the ground storey
    }
    return c;
}

int Game::materialRgbBase(int wallIdx, bool xFace, double along, double v01, int texU, int texV, const windows::Row* upperRow) const {
    const bool textured = !wallTexture.empty();
    uint32_t src = textured ? wallTexture.px[static_cast<size_t>(texV) * wallTexture.width + texU] : 0x7d6952;
    const WallMat mat = wallMat[wallIdx];
    const IRect& wr = walls[wallIdx];
    // Windows on exterior walls: dark glass reflecting a bit of sky, in a
    // light frame with a sill. Two panes per window, whole windows centred on
    // each wall (world/Windows.h, which the bullet code shares).
    if ((upperRow || (wallTint[wallIdx] & kTintWindows)) && wallHeight[wallIdx] > 0.99f && v01 > windows::kTop - 0.04
        && v01 < windows::kSill + 0.06) {
        const bool longFace = xFace != (wr.width >= wr.height);   // an x face runs along y
        int winK = 0;
        double u = 0;
        if ((upperRow || longFace) && windows::windowAt(upperRow ? *upperRow : windowRow(wallIdx), along, winK, u)) {
            bool frame = u < windows::kFrame || u > windows::kWidth - windows::kFrame || v01 < windows::kTop
                    || (v01 > windows::kBottom && v01 < windows::kSill) || std::fabs(u - windows::kWidth / 2) < 3;
            if (v01 >= windows::kSill) {
                return 0x8a8780;  // sill
            }
            if (frame) {
                return 0xb4b0a6;
            }
            const double t = (v01 - windows::kTop) / (windows::kBottom - windows::kTop);
            // At dusk and night a share of the windows are lit from inside.
            if (envLook.lampsOn && (materialNoise(winK, wallIdx) >> 29) < 3) {
                int glow = static_cast<int>(40 * (0.5 - std::fabs(t - 0.5)));
                return 0x1000000 | ((232 + glow) << 16) | ((178 + glow) << 8) | 98;
            }
            int r = static_cast<int>(70 - 44 * t);
            int g = static_cast<int>(86 - 50 * t);
            int b = static_cast<int>(104 - 50 * t);
            if (static_cast<int>(u + v01 * 300) % 90 < 10) {
                r += 30;
                g += 32;
                b += 34;  // glint
            }
            return (r << 16) | (g << 8) | b;
        }
    }
    if (mat == WallMat::Concrete) {
        return static_cast<int>(src);
    }
    double lum = ((src >> 16 & 255) * 0.3 + (src >> 8 & 255) * 0.59 + (src & 255) * 0.11) / 150.0;
    lum = 0.8 + 0.2 * std::max(0.4, std::min(1.6, lum));
    double rel = along - (xFace ? wr.y : wr.x);
    double len = xFace ? wr.height : wr.width;
    int r = 128, g = 128, b = 128;

    switch (wallMat[wallIdx]) {
        case WallMat::Plaster: {
            r = 192; g = 186; b = 172;
            if (v01 > 0.93) {
                r = 72; g = 68; b = 62;
            } else if (v01 > 0.55 && v01 < 0.57) {
                r = 150; g = 144; b = 134;
            } else if (v01 > 0.57) {
                r = 168; g = 160; b = 146;
            }
            // Now and then a whiteboard or framed print.
            if (wallHeight[wallIdx] > 0.99f && v01 > 0.26 && v01 < 0.48) {
                int seg = static_cast<int>(std::floor(along / 320.0));
                uint32_t h = materialNoise(seg, wallIdx);
                double u = std::fmod(std::fabs(along), 320.0);
                if ((h >> 28) < 4 && u > 90 && u < 230) {
                    bool frameP = u < 96 || u > 224 || v01 < 0.275 || v01 > 0.465;
                    if (frameP) {
                        r = 60; g = 58; b = 56;
                    } else if ((h >> 26 & 3) == 0) {
                        r = 224; g = 226; b = 222;  // whiteboard
                    } else {
                        static const int kArt[3][3] = {{70, 100, 130}, {150, 96, 60}, {90, 120, 80}};
                        const int* a = kArt[(h >> 24) % 3];
                        int k = static_cast<int>((v01 - 0.26) * 200);
                        r = a[0] + k; g = a[1] + k / 2; b = a[2];
                    }
                }
            }
            break;
        }
        case WallMat::Brick: {
            const double rows = 24;
            int row = static_cast<int>(v01 * rows);
            double fv = v01 * rows - row;
            double colF = (along + ((row & 1) ? 15 : 0)) / 30.0;
            int col = static_cast<int>(std::floor(colF));
            double fu = colF - col;
            if (fv < 0.14 || fu < 0.07) {
                r = 146; g = 140; b = 128;
            } else {
                uint32_t h = materialNoise(col, row);
                int v = static_cast<int>(h >> 27) - 16;
                r = 132 + v; g = 64 + v / 2; b = 50 + v / 3;
            }
            // Stone coping along the top and rain-stained streaks running down.
            if (v01 < 0.045) {
                r = 168; g = 164; b = 154;
            } else if ((materialNoise(static_cast<int>(std::floor(along / 9.0)), 7) >> 28) < 3) {
                double k = 1.0 - 0.22 * std::min(1.0, v01 * 1.4);
                r = static_cast<int>(r * k);
                g = static_cast<int>(g * k);
                b = static_cast<int>(b * k);
            }
            break;
        }
        case WallMat::Rack: {
            double bay = std::fmod(std::fabs(along), 170.0);
            double shelf = v01 * 4;
            int shelfI = static_cast<int>(shelf);
            double fs = shelf - shelfI;
            if (bay < 12) {
                r = 196; g = 112; b = 34;  // orange upright
            } else if (fs < 0.07) {
                r = 42; g = 78; b = 148;   // blue beam
            } else {
                uint32_t h = materialNoise(static_cast<int>(std::floor(along / 170.0)), shelfI);
                if ((h >> 28) < 4 || rackOpen(along, v01)) {   // (the raycaster leaves these see-through)
                    r = 26; g = 27; b = 30;  // empty bay
                } else {
                    int v = static_cast<int>(h >> 27 & 15) - 7;
                    r = 150 + v; g = 114 + v; b = 74 + v;  // cardboard
                    double box = std::fmod(bay, 52.0);
                    if (box < 3 || fs > 0.92) {
                        r -= 40; g -= 32; b -= 22;
                    }
                }
            }
            break;
        }
        case WallMat::Container: {
            static const int kTints[5][3] = {{150, 56, 42}, {42, 86, 140}, {58, 112, 70}, {184, 124, 40}, {112, 112, 106}};
            const int* t = kTints[wallTint.empty() ? 0 : wallTint[wallIdx] % 5];
            double rib = std::fmod(std::fabs(along), 16.0) / 16.0;
            double k = rib < 0.5 ? 0.86 + rib * 0.4 : 1.06 - (rib - 0.5) * 0.4;
            if (v01 < 0.04 || v01 > 0.96 || std::fabs(v01 - 0.5) < 0.012) {
                k = 0.5;  // rails and the seam between two stacked boxes
            }
            r = static_cast<int>(t[0] * k);
            g = static_cast<int>(t[1] * k);
            b = static_cast<int>(t[2] * k);
            break;
        }
        case WallMat::Crate: {
            r = 158; g = 114; b = 66;
            double plank = v01 * 15;
            double fp = plank - static_cast<int>(plank);
            double band = std::fmod(v01 * 3, 1.0);
            bool frame = rel < 7 || rel > len - 7 || band < 0.05 || band > 0.95;
            if (frame) {
                r = 112; g = 78; b = 44;
            } else if (fp < 0.08) {
                r = 120; g = 86; b = 50;
            }
            break;
        }
        case WallMat::Car: {
            static const int kPaint[5][3] = {{160, 30, 32}, {40, 70, 130}, {200, 200, 196}, {40, 42, 46}, {170, 150, 60}};
            const int* t = kPaint[(wallTint[wallIdx] & 7) % 5];
            r = t[0]; g = t[1]; b = t[2];
            bool wheel = v01 > 0.66 && ((rel > 18 && rel < 52) || (rel > len - 52 && rel < len - 18));
            if (v01 < 0.42) {
                // Glasshouse with pillars.
                bool pillar = rel < 10 || rel > len - 10 || std::fabs(rel - len * 0.5) < 4;
                if (!pillar) {
                    r = 34 + static_cast<int>(v01 * 60); g = 42 + static_cast<int>(v01 * 60); b = 52 + static_cast<int>(v01 * 60);
                }
            } else if (wheel) {
                r = g = b = 18;
            } else if (std::fabs(v01 - 0.62) < 0.02) {
                r = r * 7 / 10; g = g * 7 / 10; b = b * 7 / 10;  // trim line
            }
            return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
        }
        case WallMat::Sandbag: {
            int row = static_cast<int>(v01 * 3);
            double fv = v01 * 3 - row;
            double u = std::fmod(std::fabs(along) + (row & 1) * 22, 44.0) / 44.0;
            double bulge = std::sin(u * cfg::kPi) * std::sin(fv * cfg::kPi);
            r = static_cast<int>(92 + 70 * bulge);
            g = static_cast<int>(82 + 60 * bulge);
            b = static_cast<int>(58 + 40 * bulge);
            break;
        }
        case WallMat::Desk: {
            const Furniture f = furnitureOf(wallTint[wallIdx]);
            if (f == Furniture::Bed) {
                r = 226; g = 226; b = 220;   // white sheet over a grey frame
                if (v01 > 0.55) {
                    r = 140; g = 144; b = 150;
                }
                break;
            }
            if (f != Furniture::Desk) {
                r = 122; g = 86; b = 54;     // a counter, table or workbench: wood all the way down
                if (v01 < 0.12) {
                    const bool worktop = f == Furniture::Counter;
                    r = worktop ? 206 : 168; g = worktop ? 198 : 128; b = worktop ? 180 : 84;
                }
                break;
            }
            r = 58; g = 56; b = 54;
            if (v01 < 0.14) {
                r = 128; g = 98; b = 66;  // desktop edge
            } else if (rel > 10 && rel < len - 10 && v01 > 0.25 && v01 < 0.32) {
                r = 90; g = 88; b = 84;   // drawer line
            }
            break;
        }
        case WallMat::Planter: {
            r = 150; g = 144; b = 134;
            if (v01 < 0.12) {
                r = 172; g = 166; b = 156;
            }
            break;
        }
        case WallMat::Lamp: {
            const bool lit = envLook.lampsOn && !(wallLight[wallIdx] >= 0 && lights[wallLight[wallIdx]].broken);
            if (wallTint[wallIdx] & 1) {
                // A floodlight mast (#35), as the 3D renderer builds it: two square white lamp heads on a cross arm,
                // a thicker braced steel mast and a concrete footing.
                const double u = len > 0 ? rel / len : 0.5;
                if (v01 < 0.12) {
                    const bool head = (u > 0.04 && u < 0.44) || (u > 0.56 && u < 0.96);
                    if (head && v01 > 0.02) {
                        if (lit) {
                            return 0x1000000 | (244 << 16) | (246 << 8) | 255;   // a hard white light
                        }
                        r = 216; g = 216; b = 206;
                    } else {
                        r = 52; g = 54; b = 58;   // the arm and the heads' housings
                    }
                } else if (v01 > 0.94) {
                    r = 154; g = 150; b = 140;    // concrete footing
                } else {
                    r = 90; g = 92; b = 96;
                    const double a = std::fmod(u + v01 * 6.0, 1.0), c = std::fmod(u - v01 * 6.0 + 6.0, 1.0);
                    if (a < 0.1 || c < 0.1) {
                        r = 64; g = 66; b = 70;   // cross bracing
                    }
                }
                break;
            }
            r = 70; g = 72; b = 78;
            if (v01 < 0.11) {
                if (lit) {
                    return 0x1000000 | (255 << 16) | (226 << 8) | 150;   // glowing head
                }
                r = 214; g = 214; b = 204;
            } else if (std::fabs(v01 - 0.5) < 0.012 || v01 > 0.93) {
                r = 44; g = 46; b = 50;
            }
            break;
        }
        case WallMat::Barrel: {
            static const int kDrum[5][3] = {{150, 44, 38}, {40, 72, 134}, {58, 110, 70}, {170, 128, 40}, {96, 98, 100}};
            const int* t = kDrum[wallTint[wallIdx] % 5];
            double round = 0.62 + 0.38 * std::sin(kPi * std::max(0.0, std::min(1.0, rel / std::max(1.0, len))));
            double k = round;
            // Red drums are the explosive ones: a yellow hazard band across the middle.
            if (materials::explosive(mat, wallTint[wallIdx]) && std::fabs(v01 - 0.34) < 0.07) {
                return (clamp255(static_cast<int>(236 * k)) << 16) | (clamp255(static_cast<int>(196 * k)) << 8)
                        | clamp255(static_cast<int>(48 * k));
            }
            if (std::fabs(v01 - 0.16) < 0.03 || std::fabs(v01 - 0.5) < 0.03 || std::fabs(v01 - 0.84) < 0.03) {
                k *= 0.62;   // rolling hoops
            }
            r = static_cast<int>(t[0] * k);
            g = static_cast<int>(t[1] * k);
            b = static_cast<int>(t[2] * k);
            return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
        }
        case WallMat::Dumpster: {
            const bool blue = wallTint[wallIdx] & 1;
            r = blue ? 40 : 44; g = blue ? 66 : 86; b = blue ? 104 : 58;
            if (v01 < 0.16) {
                r = 26; g = 30; b = 28;                       // black lid
            } else if (std::fmod(std::fabs(along), 24.0) < 3) {
                r = r * 7 / 10; g = g * 7 / 10; b = b * 7 / 10;  // ribs
            }
            if (v01 > 0.82) {
                r = r * 8 / 10; g = g * 8 / 10; b = b * 8 / 10;  // grimy base
            }
            break;
        }
        case WallMat::Hedge: {
            uint32_t h = materialNoise(static_cast<int>(along * 0.25), static_cast<int>(v01 * 24));
            int leaf = static_cast<int>(h >> 27) - 12;
            r = 38 + leaf / 2; g = 88 + leaf; b = 40 + leaf / 3;
            if (v01 < 0.12) {
                r = 30; g = 66; b = 32;   // shaded foot
            }
            break;
        }
        case WallMat::Cardboard: {
            r = 184; g = 146; b = 94;
            const bool edge = rel < 3 || rel > len - 3;
            if (edge) {
                r = 140; g = 108; b = 68;
            } else if (std::fabs(rel - len * 0.5) < 4 && v01 < 0.55) {
                r = 214; g = 190; b = 140;                    // packing tape
            } else if (v01 < 0.07 || std::fabs(v01 - 0.55) < 0.012) {
                r = 150; g = 116; b = 74;                     // flap seam
            }
            break;
        }
        case WallMat::Cooler: {
            r = 226; g = 230; b = 232;
            if (v01 < 0.42) {
                // The blue water jug.
                r = 96; g = 156; b = 214;
                if (std::fabs(rel - len * 0.35) < len * 0.08) {
                    r += 40; g += 36; b += 24;                // highlight
                }
            } else if (std::fabs(v01 - 0.58) < 0.03) {
                r = 70; g = 120; b = 190;                     // the tap
            } else if (v01 > 0.9) {
                r = 140; g = 144; b = 148;
            }
            break;
        }
        case WallMat::Rock: {
            const uint32_t h = materialNoise(static_cast<int>(along * 0.12), static_cast<int>(v01 * 14));
            const int n = static_cast<int>(h >> 27) - 16;
            const bool earth = (wallTint[wallIdx] & 7) == 7;
            r = (earth ? 110 : 134) + n; g = (earth ? 90 : 128) + n; b = (earth ? 62 : 116) + n;
            if (v01 > 0.85) {
                r -= 20; g -= 20; b -= 18;   // shaded foot
            }
            break;
        }
        case WallMat::Tree: {
            const bool crown = v01 < 0.45;
            const uint32_t h = materialNoise(static_cast<int>(along * 0.3), static_cast<int>(v01 * 30));
            const int n = static_cast<int>(h >> 28) - 8;
            if (crown) {
                r = 54 + n; g = 104 + n * 2; b = 46 + n;
            } else {
                r = 90 + n; g = 66 + n; b = 46 + n;
            }
            break;
        }
        case WallMat::Barrier: {
            r = 164; g = 160; b = 150;
            if (v01 > 0.12 && v01 < 0.22) {
                bool stripe = static_cast<int>((std::fabs(along) + v01 * 40) / 18) % 2 == 0;
                r = stripe ? 210 : 180; g = stripe ? 170 : 40; b = stripe ? 40 : 36;
            }
            if (v01 > 0.85) {
                r -= 30; g -= 30; b -= 28;
            }
            break;
        }
        default:
            break;
    }
    r = clamp255(static_cast<int>(r * lum));
    g = clamp255(static_cast<int>(g * lum));
    b = clamp255(static_cast<int>(b * lum));
    return (r << 16) | (g << 8) | b;
}

// Colour of the top surface of a piece of low cover at a world point.
int Game::capRgb(int wallIdx, int wx, int wy) const {
    int grain = static_cast<int>((materialNoise(wx >> 3, wy >> 3) >> 28) & 7) - 3;
    int r = 130, g = 130, b = 128;
    switch (wallMat[wallIdx]) {
        case WallMat::Crate: {
            bool plank = ((wx + wy) & 31) < 2;
            r = plank ? 120 : 176; g = plank ? 86 : 132; b = plank ? 50 : 80;
            break;
        }
        case WallMat::Container: {
            static const int kTints[5][3] = {{150, 56, 42}, {42, 86, 140}, {58, 112, 70}, {184, 124, 40}, {112, 112, 106}};
            const int* t = kTints[wallTint[wallIdx] % 5];
            r = t[0] * 8 / 10; g = t[1] * 8 / 10; b = t[2] * 8 / 10;
            break;
        }
        case WallMat::Car: {
            static const int kPaint[5][3] = {{160, 30, 32}, {40, 70, 130}, {200, 200, 196}, {40, 42, 46}, {170, 150, 60}};
            const int* t = kPaint[(wallTint[wallIdx] & 7) % 5];
            const IRect& w = walls[wallIdx];
            double along = w.width > w.height ? (wx - w.x) / static_cast<double>(w.width)
                                              : (wy - w.y) / static_cast<double>(w.height);
            bool glass = along > 0.28 && along < 0.4;  // windscreen
            r = glass ? 40 : t[0]; g = glass ? 50 : t[1]; b = glass ? 62 : t[2];
            break;
        }
        case WallMat::Sandbag: r = 150; g = 132; b = 96; break;
        case WallMat::Lamp: r = 80; g = 82; b = 88; break;
        case WallMat::Barrel: r = 84; g = 88; b = 94; break;
        case WallMat::Dumpster: r = 34; g = 38; b = 36; break;
        case WallMat::Hedge: {
            int leaf = static_cast<int>((materialNoise(wx >> 2, wy >> 2) >> 27) & 31);
            r = 40 + leaf / 2; g = 92 + leaf; b = 42 + leaf / 3;
            break;
        }
        case WallMat::Desk:
            switch (furnitureOf(wallTint[wallIdx])) {
                case Furniture::Bed: r = 230; g = 230; b = 224; break;      // the sheet
                case Furniture::Counter: r = 206; g = 198; b = 180; break;  // a pale worktop
                default: r = 132; g = 102; b = 70; break;
            }
            break;
        case WallMat::Cardboard: {
            const bool tape = std::abs((wx & 63) - 32) < 3;
            r = tape ? 214 : 190; g = tape ? 190 : 152; b = tape ? 140 : 100;
            break;
        }
        case WallMat::Cooler: r = 150; g = 190; b = 228; break;
        case WallMat::Water: {
            const int ripple = static_cast<int>(((materialNoise(wx >> 3, wy >> 3) >> 28) & 7)) - 3 + static_cast<int>(std::sin((wx + wy) * 0.03 + timeNow * 1.2) * 5);
            r = 36 + ripple; g = 82 + ripple * 2; b = 118 + ripple * 2;
            break;
        }
        case WallMat::Planter: {
            int leaf = static_cast<int>((materialNoise(wx >> 2, wy >> 2) >> 27) & 31);
            r = 40 + leaf; g = 82 + leaf; b = 36 + leaf / 2;
            break;
        }
        case WallMat::Plaster: r = 186; g = 182; b = 172; break;
        case WallMat::Rack: r = 60; g = 62; b = 66; break;
        case WallMat::Rock: r = 140; g = 134; b = 122; break;
        case WallMat::Tree: r = 50; g = 100; b = 44; break;
        default: r = 150; g = 148; b = 140; break;
    }
    return (clamp255(r + grain) << 16) | (clamp255(g + grain) << 8) | clamp255(b + grain);
}

// Perspective-mapped floor and ceiling, shaded per zone: concrete office
// floors and panelled ceilings, a warehouse with lane markings and roof
// trusses, asphalt streets, paved courtyards, gravel yards, and open sky
// over every outdoor zone. Rows are independent, so they run in parallel.
void Game::renderGroundAndCeiling(int horizon, double ex, double ey) {
    const bool flash = flashlightOn();
    const double aimForward = std::cos(player.pitch), aimUp = std::sin(player.pitch);
    viewAngle.resize(WIDTH);
    for (int x = 0; x < WIDTH; x++) {
        double a = player.angle + columnAngle(x + 0.5);
        viewAngle[static_cast<size_t>(x)] = a;
        viewDirX[x] = std::cos(a);
        viewDirY[x] = std::sin(a);
        viewInvCos[x] = 1.0 / std::max(0.2, std::cos(a - player.angle));
    }

    // On a stair flight the eye can be below this floor or above its ceiling (the GPU view shows the well); this old
    // raycaster keeps floor and ceiling on their own sides of the eye.
    const double eyeCast = onStairs ? std::clamp(eyeFrac(), 0.05, 0.95) : eyeFrac();
    const double projection = projScale() * 0.96 * eyeCast;
    // The ceiling is (1 - eyeFrac) of a wall height above the eye, so crouching must push it further away, not nearer.
    const double ceilProjection = projScale() * 0.96 * std::max(0.0, 1.0 - eyeCast);
    const bool hasFloorTex = !floorTexture.empty();
    const int ftW = floorTexture.width;
    const int ftH = floorTexture.height;
    uint32_t* px = worldPx.data();
    const uint8_t* zgrid = zoneGrid.data();
    const uint8_t* paintGrid = paint.data();
    const int pgW = mapW / PAINT_CELL;
    const int pgH = mapH / PAINT_CELL;
    const int zgW = gridW;
    const int zgH = gridH;

    // Time of day and weather: lighting, sky, fog and wet surfaces.
    const env::Look& E = envLook;
    const double amb = ambientNow();
    const int ambOutR = static_cast<int>(256 * amb * E.tintR);
    const int ambOutG = static_cast<int>(256 * amb * E.tintG);
    const int ambOutB = static_cast<int>(256 * amb * E.tintB);
    const int ambIn = static_cast<int>(256 * lightAt(ZoneType::Interior));
    const int fogR = E.fog.r, fogG = E.fog.g, fogB = E.fog.b;
    const double fogK = 0.038 / E.fogScale;
    const double fogMax = E.fogScale < 0.4 ? 235.0 : 190.0;
    const bool wet = E.wet;
    const bool stars = E.stars;
    const int* lightCells = lightCell.data();
    const LightFixture* fixtures = lights.data();
    const uint8_t* darkCells = darkGrid.data();
    const bool lampsOn = E.lampsOn;
    const bool shadeOn = !shadeGrid.empty();
    const uint8_t* shadeCells = shadeGrid.data();
    const int shCols = shadeW;
    const int shRows = shadeH;
    const int flashAdd = static_cast<int>(flashVisual() * 70);

    parallelFor(0, HEIGHT, [&](int yBegin, int yEnd) {
        for (int y = yBegin; y < yEnd; y++) {
            int dy = y - horizon;
            bool floor = dy >= 0;
            double distance = (floor ? projection : ceilProjection) / std::max(1.0, static_cast<double>(std::abs(dy)));
            distance = std::min(9000.0, distance);
            // All floor samples in this row have the same height / forward-distance ratio.
            const double slope = flash && floor ? -eyeCast * cfg::WALL_WORLD_HEIGHT / distance : 0;
            const double beamDot = aimForward + slope * aimUp;
            int fog = static_cast<int>(std::min(fogMax, distance * fogK));
            // Sky colour for this row (only used over outdoor zones).
            double skyT = std::max(0.0, std::min(1.0, (horizon - y) / (HEIGHT * 0.6)));
            skyT = std::sqrt(skyT);
            int skyR = static_cast<int>(E.skyHorizon.r + (E.skyTop.r - E.skyHorizon.r) * skyT) + flashAdd;
            int skyG = static_cast<int>(E.skyHorizon.g + (E.skyTop.g - E.skyHorizon.g) * skyT) + flashAdd;
            int skyB = static_cast<int>(E.skyHorizon.b + (E.skyTop.b - E.skyHorizon.b) * skyT) + flashAdd;
            int row = y * WIDTH;
            for (int x = 0; x < WIDTH; x++) {
                // A row sits at a fixed depth along the view axis; off to the side the ray is longer.
                const double along = distance * viewInvCos[x];
                int wx = static_cast<int>(ex + viewDirX[x] * along);
                int wy = static_cast<int>(ey + viewDirY[x] * along);
                int zcx = std::max(0, std::min(zgW - 1, wx / GRID_CELL));
                int zcy = std::max(0, std::min(zgH - 1, wy / GRID_CELL));
                ZoneType zone = static_cast<ZoneType>(zgrid[zcy * zgW + zcx]);
                const bool open = outdoor(zone);

                if (!floor && (open || eyeCast >= 1.0)) {
                    if (stars) {
                        // Stars are pinned to the sky: hashed by bearing and height above the horizon.
                        int ia = static_cast<int>(std::floor(viewAngle[static_cast<size_t>(x)] * 1400.0));
                        uint32_t h = materialNoise(ia, horizon - y);
                        if ((h >> 21) == 0) {
                            int sb = 110 + static_cast<int>((h >> 8) & 127);
                            px[row + x] = static_cast<uint32_t>((sb << 16) | (sb << 8) | std::min(255, sb + 20));
                            continue;
                        }
                    }
                    int dither = ((x * 7 + y * 13) & 3) - 1;
                    px[row + x] = static_cast<uint32_t>((clamp255(skyR + dither) << 16)
                            | (clamp255(skyG + dither) << 8) | clamp255(skyB + dither));
                    continue;
                }

                int grain = static_cast<int>((materialNoise(wx >> 4, wy >> 4) >> 27) & 15) - 7;
                int tileX = wx >> 8;
                int tileY = wy >> 8;
                int localX = wx & 255;
                int localY = wy & 255;
                bool seam = localX < 3 || localY < 3;
                int r, g, b;
                if (floor) {
                    switch (zone) {
                        case ZoneType::Street: {
                            int crack = (materialNoise(wx >> 5, wy >> 5) >> 28) == 0 ? -10 : 0;
                            r = 50 + grain + crack;
                            g = 52 + grain + crack;
                            b = 56 + grain + crack;
                            break;
                        }
                        case ZoneType::Courtyard: {
                            int lx = wx & 127;
                            int ly = wy & 127;
                            uint32_t patch = materialNoise(wx >> 7, wy >> 7);
                            if ((patch >> 29) == 0) {
                                r = 58 + grain;
                                g = 86 + grain;
                                b = 46 + grain / 2;
                            } else {
                                int v = static_cast<int>(patch >> 27 & 15) - 7;
                                r = 118 + grain + v;
                                g = 110 + grain + v;
                                b = 96 + grain + v;
                                if (lx < 3 || ly < 3) {
                                    r -= 30;
                                    g -= 30;
                                    b -= 28;
                                }
                            }
                            break;
                        }
                        case ZoneType::Yard: {
                            int speck = static_cast<int>((materialNoise(wx >> 2, wy >> 2) >> 28) & 7) - 3;
                            r = 88 + grain + speck * 3;
                            g = 80 + grain + speck * 3;
                            b = 66 + grain + speck * 2;
                            break;
                        }
                        case ZoneType::Field: {
                            const uint32_t patch = materialNoise(wx >> 7, wy >> 7);
                            const int blade = static_cast<int>((materialNoise(wx >> 1, wy >> 1) >> 28) & 7) - 3;
                            if ((patch >> 29) == 0) {
                                r = 112 + grain + blade; g = 98 + grain + blade; b = 72 + grain;   // bare dirt
                            } else {
                                r = 70 + grain + blade; g = 104 + grain + blade * 2; b = 50 + grain / 2;   // grass
                            }
                            break;
                        }
                        default: {
                            if (hasFloorTex) {
                                // 1 texture pixel = half a world unit: anchored, no swimming.
                                int tu = floorMod(wx * 2, ftW);
                                int tv = floorMod(wy * 2, ftH);
                                uint32_t src = floorTexture.px[static_cast<size_t>(tv) * ftW + tu];
                                r = static_cast<int>((src >> 16) & 255) + grain / 3;
                                g = static_cast<int>((src >> 8) & 255) + grain / 3;
                                b = static_cast<int>(src & 255) + grain / 3;
                            } else {
                                int stain = static_cast<int>((materialNoise(tileX, tileY) >> 24) & 15) - 7;
                                r = 48 + grain + stain;
                                g = 52 + grain + stain;
                                b = 50 + grain;
                            }
                            if (zone == ZoneType::Warehouse) {
                                r = r * 85 / 100;
                                g = g * 85 / 100;
                                b = b * 85 / 100;
                                if ((wx & 511) < 10 || (wy & 511) < 10) {
                                    r = 168;
                                    g = 138;
                                    b = 42;
                                }
                            } else if (seam) {
                                r -= 12;
                                g -= 12;
                                b -= 11;
                            }
                            break;
                        }
                    }
                    // Floor paint: road and parking lines, carpets, stains.
                    if (!paint.empty()) {
                        int pcx = std::max(0, std::min(pgW - 1, wx / PAINT_CELL));
                        int pcy = std::max(0, std::min(pgH - 1, wy / PAINT_CELL));
                        switch (paintGrid[pcy * pgW + pcx]) {
                            case kPaintWhite: r = 196 + grain; g = 196 + grain; b = 190 + grain; break;
                            case kPaintYellow: r = 200 + grain; g = 168 + grain; b = 52; break;
                            case kPaintCarpetBlue: {
                                int weave = ((wx ^ wy) & 4) ? 3 : -3;
                                r = 54 + grain / 2 + weave; g = 64 + grain / 2 + weave; b = 88 + grain / 2 + weave;
                                break;
                            }
                            case kPaintCarpetSand: {
                                int weave = ((wx ^ wy) & 4) ? 3 : -3;
                                r = 118 + grain / 2 + weave; g = 102 + grain / 2 + weave; b = 80 + grain / 2 + weave;
                                break;
                            }
                            case kPaintStain: r = r * 6 / 10; g = g * 6 / 10; b = b * 62 / 100; break;
                            case kPaintStairUp:
                            case kPaintStairDown: {
                                // A real staircase: treads and risers along the way it runs, light and rising
                                // going up, dark and sinking going down, with yellow handrail strips either side.
                                const bool up = paintGrid[pcy * pgW + pcx] == kPaintStairUp;
                                const Stair* st = nullptr;
                                for (const Stair& cand : stairs) {
                                    if (cand.rect.contains(wx, wy)) {
                                        st = &cand;
                                        break;
                                    }
                                }
                                if (st == nullptr) {
                                    r = g = b = up ? 170 : 40;
                                    break;
                                }
                                const bool alongX = st->rect.width > st->rect.height;
                                const double len = alongX ? st->rect.width : st->rect.height;
                                const double wid = alongX ? st->rect.height : st->rect.width;
                                const double along = (alongX ? wx - st->rect.x : wy - st->rect.y) / len;
                                const double across = (alongX ? wy - st->rect.y : wx - st->rect.x);
                                const double steps = len / 26.0;
                                const double fs = along * steps - std::floor(along * steps);
                                const bool tread = fs < 0.72;
                                double k = up ? 0.62 + 0.38 * along : 0.1 + 0.9 * along;   // the flight rises towards its high end: lit up there, dark at the bottom
                                if (!tread) {
                                    k *= 0.55;   // the riser in shadow
                                }
                                const int base = up ? 190 : 120;
                                r = static_cast<int>(base * k) + grain;
                                g = static_cast<int>((base - 4) * k) + grain;
                                b = static_cast<int>((base - 18) * k) + grain;
                                if (across < 9 || across > wid - 9) {
                                    r = 214; g = 178; b = 52;   // handrails
                                }
                                break;
                            }
                            case kPaintCrack:
                                if (((wx * 3 + wy * 5) >> 1 & 7) < 5) {
                                    r = r * 5 / 10; g = g * 5 / 10; b = b * 52 / 100;
                                }
                                break;
                            case kPaintManhole: {
                                const double mx = wx % 48 - 24.0, my = wy % 48 - 24.0;
                                const double d = std::sqrt(mx * mx + my * my);
                                if (d < 21) {
                                    const bool ring = d > 18;
                                    const int tex = ((wx >> 2) + (wy >> 2)) & 1 ? 6 : -6;
                                    r = (ring ? 92 : 58) + tex + grain / 2;
                                    g = (ring ? 92 : 58) + tex + grain / 2;
                                    b = (ring ? 96 : 62) + tex + grain / 2;
                                } else if (d < 23) {
                                    r = r * 55 / 100; g = g * 55 / 100; b = b * 55 / 100;   // the seat
                                }
                                break;
                            }
                            case kPaintDrain: {
                                const int lx = wx % 16, ly = wy % 16;
                                if (lx >= 1 && lx < 15 && ly >= 3 && ly < 13) {
                                    const bool slot = (lx & 3) < 2;
                                    r = g = slot ? 22 : 74; b = slot ? 24 : 78;
                                }
                                break;
                            }
                            case kPaintBlood: {
                                // Dark red, wetter at the middle of each cell, with the noise of a splatter.
                                // #895: darker, and each cell its own shade (some drier and browner), not one flat red.
                                const int n = static_cast<int>((materialNoise(wx >> 2, wy >> 2) >> 27) & 31);
                                const uint32_t cellH = materialNoise(pcx, pcy + 4099);
                                const int cv = static_cast<int>(cellH & 15) - 8, brown = static_cast<int>((cellH >> 4) & 7);
                                if (n < 20) {
                                    r = 58 + n * 2 + cv + brown * 2; g = 6 + n / 3 + brown * 2; b = 8 + n / 3 + brown;   // wet blood
                                } else {
                                    r = r * 72 / 100; g = g * 66 / 100; b = b * 66 / 100;   // soaked floor between the drops
                                }
                                break;
                            }
                            case kPaintScuff:
                                if (((wx * 2 + wy) & 7) < 3) {
                                    r = std::min(255, r + 9); g = std::min(255, g + 9); b = std::min(255, b + 8);
                                } else {
                                    r = r * 94 / 100; g = g * 94 / 100; b = b * 94 / 100;
                                }
                                break;
                            case kPaintHazard: {
                                bool yellow = ((wx + wy) >> 4) & 1;
                                r = yellow ? 206 : 34; g = yellow ? 168 : 32; b = yellow ? 40 : 30;
                                break;
                            }
                            case kPaintGrass:
                                r = r * 80 / 100; g = std::min(255, g * 112 / 100); b = b * 76 / 100;
                                break;
                            case kPaintGravel:
                                if (((wx * 3 + wy * 5) & 7) < 4) {
                                    r = std::min(255, r + 26); g = std::min(255, g + 24); b = std::min(255, b + 22);
                                } else {
                                    r = r * 86 / 100; g = g * 86 / 100; b = b * 86 / 100;
                                }
                                break;
                            case kPaintPuddle:
                                r = r * 50 / 100 + 20; g = g * 56 / 100 + 26; b = b * 62 / 100 + 34;
                                break;
                            case kPaintPath:
                                r = (r * 6 + 122 * 4) / 10; g = (g * 6 + 98 * 4) / 10; b = (b * 6 + 70 * 4) / 10;
                                break;
                            case kPaintScorch:
                                // Soot over the lit floor, mottled by the same cell hash as the shader texel.
                                if (((pcx * 13 + pcy * 7) % 4) == 0) {
                                    r = r * 26 / 100; g = g * 22 / 100; b = b * 18 / 100;
                                } else {
                                    r = r * 14 / 100; g = g * 12 / 100; b = b * 10 / 100;
                                }
                                break;
                            default: break;
                        }
                    }
                } else if (zone == ZoneType::Warehouse) {
                    // High roof: dark sheeting, steel trusses, sparse high-bay lamps.
                    r = 24 + grain / 2;
                    g = 26 + grain / 2;
                    b = 30 + grain / 2;
                    if ((wx & 255) < 14 || (wy & 511) < 14) {
                        r = 48;
                        g = 50;
                        b = 56;
                    }
                    // High-bay lamps: the room's light fixtures (dead ones are dark).
                    const int li = lightCells[zcy * zgW + zcx];
                    if (li >= 0 && std::abs(wx - fixtures[li].x) < 22 && std::abs(wy - fixtures[li].y) < 22) {
                        if (fixtures[li].broken) {
                            r = 16;
                            g = 17;
                            b = 20;
                        } else {
                            r = 210;
                            g = 206;
                            b = 180;
                        }
                    }
                } else {
                    int panel = ((tileX + tileY) & 1) == 0 ? 2 : -2;
                    r = 30 + grain / 2 + panel;
                    g = 35 + grain / 2 + panel;
                    b = 42 + grain / 2 + panel;
                    if (seam) {
                        r -= 9;
                        g -= 9;
                        b -= 7;
                    }
                    // Recessed fluorescent fixtures: one per room (a dead one is a dark panel).
                    const int li = lightCells[zcy * zgW + zcx];
                    if (li >= 0 && std::abs(wx - fixtures[li].x) < 30 && std::abs(wy - fixtures[li].y) < 11) {
                        if (fixtures[li].broken) {
                            r = 12;
                            g = 13;
                            b = 15;
                        } else {
                            r = 206;
                            g = 218;
                            b = 226;
                        }
                    }
                }
                // Wet ground: darker, with puddles that mirror the sky.
                if (wet && floor && open) {
                    uint32_t pn = materialNoise(wx >> 6, wy >> 6);
                    int pcx = std::max(0, std::min(pgW - 1, wx / PAINT_CELL));
                    int pcy = std::max(0, std::min(pgH - 1, wy / PAINT_CELL));
                    bool puddle = (pn >> 28) < 2 || (!paint.empty() && paintGrid[pcy * pgW + pcx] == kPaintStain);
                    r = r * 80 / 100;
                    g = g * 80 / 100;
                    b = b * 82 / 100;
                    if (puddle) {
                        double mirror = 0.5 + 0.3 * std::min(1.0, distance / 2500.0);
                        r = static_cast<int>(r * (1 - mirror) + E.skyHorizon.r * 0.8 * mirror);
                        g = static_cast<int>(g * (1 - mirror) + E.skyHorizon.g * 0.8 * mirror);
                        b = static_cast<int>(b * (1 - mirror) + E.skyHorizon.b * 0.8 * mirror);
                    }
                }
                const int texR = r, texG = g, texB = b;   // the unlit ground colour, for the torch beam below
                // Light level: open air follows the sky, buildings keep their own lights on.
                // Where fixtures have been shot out it is darker (outside, only after dark).
                int lit = open && !lampsOn ? 256 : 256 - ((darkCells[zcy * zgW + zcx] * 102) >> 8);
                if (zone == ZoneType::Basement) {
                    lit = lit * 205 >> 8;   // underground: dim
                }
                if (open) {
                    r = (r * ambOutR >> 8) * lit >> 8;
                    g = (g * ambOutG >> 8) * lit >> 8;
                    b = (b * ambOutB >> 8) * lit >> 8;
                } else {
                    r = (r * ambIn >> 8) * lit >> 8;
                    g = (g * ambIn >> 8) * lit >> 8;
                    b = (b * ambIn >> 8) * lit >> 8;
                }
                if (flash && floor && along < flashlight::reach && beamDot > 0) {
                    const double length = std::hypot(viewInvCos[x], slope);
                    const double beam = flashlight::beam(beamDot / length, distance * length);
                    r += static_cast<int>(texR * beam);
                    g += static_cast<int>(texG * beam * 0.97);
                    b += static_cast<int>(texB * beam * 0.90);
                }
                if (floor && shadeOn) {
                    // Baked shadows and corner darkening (bilinear), see buildShading().
                    const double gx = wx * (1.0 / 16.0) - 0.5, gy = wy * (1.0 / 16.0) - 0.5;
                    const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
                    const int fxp = static_cast<int>((gx - ix) * 256), fyp = static_cast<int>((gy - iy) * 256);
                    auto cellAt = [&](int cx2, int cy2) {
                        return static_cast<int>(shadeCells[std::max(0, std::min(shRows - 1, cy2)) * shCols + std::max(0, std::min(shCols - 1, cx2))]);
                    };
                    const int top = (cellAt(ix, iy) * (256 - fxp) + cellAt(ix + 1, iy) * fxp) >> 8;
                    const int bot = (cellAt(ix, iy + 1) * (256 - fxp) + cellAt(ix + 1, iy + 1) * fxp) >> 8;
                    const int sh = (top * (256 - fyp) + bot * fyp) >> 8;   // 0..255
                    r = r * (sh + 1) >> 8;
                    g = g * (sh + 1) >> 8;
                    b = b * (sh + 1) >> 8;
                }
                // Fog heads toward the haze colour of the time and weather.
                r = (r * (255 - fog) + fogR * fog) >> 8;
                g = (g * (255 - fog) + fogG * fog) >> 8;
                b = (b * (255 - fog) + fogB * fog) >> 8;
                px[row + x] = static_cast<uint32_t>((clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b));
            }
        }
    });
}

// F02c: the rain drops and splash rings in view (drawWeather paints them; appendRain makes them OGRE geometry).
void Game::rainDrops(std::vector<RainDrop>& out) const {
    out.clear();
    if (!envLook.rain || rainIndoor >= 0.5) return;
    // Rain as it falls in the world round you: drops in a box that stays with you (fixed in the world, so you walk
    // through them).
    const double dens = envLook.rainDensity;
    const Vec2 e = eye();
    const double box = 1100;
    const int count = static_cast<int>(320 + 900 * dens);
    const double fallWalls = 2.3;   // wall heights a second (about 9 m/s)
    const double top = 2.8;
    auto wrap = [box](double v) { return v - box * std::floor(v / box + 0.5); };
    // The view cone as a dot-product test (#890): no atan2 per drop. A drop is in the cone when the cosine of its
    // angle off the view direction is at least cosHalf, that is dot >= cosHalf * |offset|.
    const double ca = std::cos(player.angle), sa = std::sin(player.angle);
    const double cosHalf = std::cos(std::min(kPi, viewFov() * 0.62 + 0.1));
    out.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; i++) {
        const uint32_t h1 = materialNoise(i, 17), h2 = materialNoise(i, 91), h3 = materialNoise(i, 313);
        const double wx = e.x + wrap((h1 & 0xFFFF) / 65535.0 * box - e.x);
        const double wy = e.y + wrap((h2 & 0xFFFF) / 65535.0 * box - e.y);
        // (Off to the side or behind: skipped before any projection.)
        const double dx = wx - e.x, dy = wy - e.y;
        if (dx * ca + dy * sa < cosHalf * std::sqrt(dx * dx + dy * dy)) {
            continue;
        }
        if (!outdoor(zoneAt(wx, wy))) {
            continue;   // under a roof
        }
        const double speed = fallWalls * (0.85 + ((h3 >> 16) & 255) / 255.0 * 0.3);
        const double hgt = top - std::fmod((h3 & 0xFFFF) / 65535.0 * top + timeNow * speed, top);
        const double light = std::max(0.25, std::min(1.2, 0.35 + 0.75 * lightAt(zoneAt(static_cast<int>(wx), static_cast<int>(wy)))
                                                              * litFactor(wx, wy)));
        out.push_back({wx, wy, hgt, speed / 30.0, light});   // the streak a frame's exposure draws
    }
}

void Game::rainRings(std::vector<RainRing>& out) const {
    out.clear();
    if (!envLook.rain || rainIndoor >= 0.5) return;
    // Splashes: rings spreading where drops hit the ground near you. They are scattered over a grid fixed to the
    // world (a cell and a time slot pick each splash), so a splash stays where its drop landed as you turn or walk
    // (#58; they used to be placed round the view, and slid with it).
    const Vec2 e = eye();
    constexpr double kCell = 40, kNear = 60, kFar = 480, kCycle = 0.55;
    const double halfCone = viewFov() * 0.55;
    const double ca = std::cos(player.angle), sa = std::sin(player.angle), cosHalf = std::cos(std::min(kPi, halfCone));
    // About as many splashes in view as before: 24 to 94 over the cone between kNear and kFar.
    const double cells = halfCone * (kFar * kFar - kNear * kNear) / (kCell * kCell);
    const double chance = std::min(1.0, (24 + 70 * envLook.rainDensity) / std::max(1.0, cells));
    const int c0x = static_cast<int>(std::floor((e.x - kFar) / kCell)), c1x = static_cast<int>(std::floor((e.x + kFar) / kCell));
    const int c0y = static_cast<int>(std::floor((e.y - kFar) / kCell)), c1y = static_cast<int>(std::floor((e.y + kFar) / kCell));
    for (int cy = c0y; cy <= c1y; cy++) {
        for (int cx = c0x; cx <= c1x; cx++) {
            const int key = cx * 7919 + cy * 104729;
            const double offset = (materialNoise(key, 769) & 0xFFFF) / 65535.0;   // each cell on its own beat
            const double beat = timeNow / kCycle + offset;
            const int gen = static_cast<int>(std::floor(beat));
            const uint32_t hg = materialNoise(key + gen * 31, 977);   // a new splash (or none) every cycle
            if ((hg & 0xFFFF) / 65535.0 >= chance) {
                continue;
            }
            const uint32_t hp = materialNoise(key ^ gen, 701);
            const double wx = (cx + (hp & 0xFFFF) / 65535.0) * kCell, wy = (cy + (hp >> 16) / 65535.0) * kCell;
            const double dx = wx - e.x, dy = wy - e.y;
            const double r = std::sqrt(dx * dx + dy * dy);
            if (r < kNear || r > kFar || dx * ca + dy * sa < cosHalf * r || !outdoor(zoneAt(wx, wy))) {
                continue;
            }
            const double ph = beat - gen;
            out.push_back({wx, wy, 1.5 + 5.0 * ph, ph});   // world units (about 4 to 15 cm)
        }
    }
}

// Eight short rays from the eye (#78): how open the space round the player is.
shotspace::Space Game::shotSpace() const {
    const Vec2 e = eye();
    std::array<double, 8> reach{};
    for (int k = 0; k < 8; k++) {
        const RayHit h = raycast(e.x, e.y, player.angle + k * kPi / 4, shotspace::kReach, 0.6);
        reach[static_cast<size_t>(k)] = h.idx >= 0 || h.door >= 0 ? h.dist : shotspace::kReach;
    }
    return shotspace::classify(reach, levelKind == 0 && outdoor(zoneAt(player.x, player.y)));
}

// Sounds held back a moment (a shot's environment tail) play when their time comes.
void Game::updatePendingSounds(double dt) {
    for (PendingSound& p : pendingSounds_) {
        p.t -= dt;
        if (p.t <= 0) {
            playLocal(p.id, p.volume, p.pitch);
        }
    }
    pendingSounds_.erase(std::remove_if(pendingSounds_.begin(), pendingSounds_.end(),
                                        [](const PendingSound& p) { return p.t <= 0; }),
                         pendingSounds_.end());
    // Distant fire, heard once its sound has crossed the distance (#02).
    for (PendingAt& p : pendingAt_) {
        p.t -= dt;
        if (p.t <= 0) {
            playAt(p.id, p.x, p.y, p.volume, p.range, p.pitch);
        }
    }
    pendingAt_.erase(std::remove_if(pendingAt_.begin(), pendingAt_.end(),
                                    [](const PendingAt& p) { return p.t <= 0; }),
                     pendingAt_.end());
}
