// Being hurt without a health bar (realistic UI system 2, core/Injury.h): blood on the lens on the side the hit
// came from, the picture draining of colour and going soft, tunnel vision on the heartbeat, and heavy breathing
// and a heartbeat you can hear.
#include <algorithm>
#include <cmath>

#include "game/Game.h"

using namespace cfg;

void Game::playerHurt(double dmg, double bearing, bool directional) {
    if (dmg <= 0) {
        return;
    }
    const double gain = 0.35 + std::min(0.5, dmg / 60.0);
    playLocal(pick(sfx.playerImpacts), gain);
    if (player.health <= 0) {
        playLocal(pick(sfx.death), 0.70);
    } else if (painVoiceCooldown <= 0) {
        playLocal(pick(sfx.pain), gain * 0.8);
        painVoiceCooldown = 1.5;
    }
    hurtPulse = std::min(1.0, hurtPulse + 0.35 + dmg / 45.0);
    sinceHurt = 0;
    strain = std::min(1.0, strain + dmg / 50.0);
    if (player.health > 0) {   // aim punch: up, and away from the side it came from (a fall or an unseen source: up only)
        const double mag = flinch::Punch::magnitude(dmg, settings_.hitFlinch, bal::FLINCH_PER_DMG, bal::FLINCH_MAX);
        if (mag > 0) {
            const flinch::Delta d = flinch_.hit(mag, directional ? normAng(bearing - player.angle) : 0.0, bal::FLINCH_YAW_SHARE,
                                                bal::FLINCH_MAX_OFFSET);
            player.pitch += d.pitch;
            player.angle += d.yaw;
        }
    }
    if (directional) {
        lensDrops.splash(normAng(bearing - player.angle), dmg / 30.0, settings_.gore ? injury::BLOOD : injury::GRIME);
        camFeel_.recordDamage(bearing, dmg);
    }
}

void Game::updateInjury(double dt) {
    painVoiceCooldown = std::max(0.0, painVoiceCooldown - dt);
    hurtPulse = std::max(0.0, hurtPulse - dt * 1.8);
    if (suppressionLevel > 0) {
        suppressionLevel = suppression::decay(suppressionLevel, dt);
        // Rattled: the gun shakes in your hands (the same sway the mouse flick makes).
        swayX = std::max(-14.0, std::min(14.0, swayX + (fxRand.nextDouble() - 0.5) * suppressionLevel * bal::SUPPRESS_SWAY * dt * 60));
        swayY = std::max(-10.0, std::min(10.0, swayY + (fxRand.nextDouble() - 0.5) * suppressionLevel * bal::SUPPRESS_SWAY * dt * 60));
    }
    sinceHurt += dt;
    if (profile_.nvg > 0) {   // night-vision battery: drains while down, recharges while up
        nvgCharge = nvgbat::step(nvgCharge, nvgOn, dt);
        if (nvgOn && nvgCharge <= 0) {
            nvgOn = false;
            shootMsg("NVG BATTERY DEAD");
            if (audio.valid(sfx.nvg)) {
                playLocal(sfx.nvg, 0.3, 0.5);
            } else {
                audio.playTone(1800, 40, 0.08);
            }
        }
    }
    // Breathing and the heart are loud in a fight; after twenty quiet seconds they settle back so you can hear
    // footsteps again (never below a third).
    const double settle = std::max(0.35, std::min(1.0, 1 - (sinceHurt - 20) / 20));
    strain = std::max(0.0, strain - dt / 9.0);
    const bool alive = player.health > 0;
    exertion = alive && player.sprinting ? std::min(1.0, exertion + dt / 14.0) : std::max(0.0, exertion - dt / 8.0);
    lensDrops.update(dt);
    if (landDip_.active()) {
        landDip_.step(dt, bal::LAND_DIP_RATE);
    }
    if (flinch_.active()) {
        if (alive) {
            const flinch::Delta d = flinch_.step(dt, bal::FLINCH_RATE);
            player.pitch += d.pitch;
            player.angle += d.yaw;
        } else {
            flinch_ = flinch::Punch();
        }
    }
    {
        const bool grounded = player.jumpV == 0.0 && player.jumpH <= supportAt(player.x, player.y, 22) + 1e-6;
        const double speedRatio = std::hypot(velX, velY) / bal::WALK_SPEED;
        const double phase = (player.stepAccum + (player.alternateStep ? 1 : 0)) * kPi;
        camFeel_.step(dt, phase, speedRatio, player.crouched, player.sprinting, grounded, stairTread > 0, ads01,
                      suppressionLevel);
    }
    if (!alive) {
        return;
    }
    // Rain on the visor out of doors: more looking up into it, none looking down or under cover.
    if (envLook.rain && rainIndoor < 0.5) {
        const double up = std::max(0.0, std::min(1.0, 0.45 + player.pitch * 1.6));
        const double rate = envLook.rainDensity * (1.5 + 14.0 * up) * (1.0 - 0.5 * ads01);   // drops a second
        rainAcc += rate * dt;
        while (rainAcc >= 1.0) {
            rainAcc -= 1.0;
            lensDrops.rainDrop();
        }
    }
    // Sweat runs down from the brow after a long sprint.
    if (exertion > 0.6) {
        sweatT -= dt;
        if (sweatT <= 0) {
            lensDrops.sweatBead();
            sweatT = 1.2 + 2.5 * (1 - exertion) + std::fmod(timeNow * 7.31, 1.0);
        }
    } else {
        sweatT = std::max(sweatT, 0.5);
    }

    // The heart: heard once it races (from about 95 beats a minute), louder the faster.
    const double bpm = injury::heartRate(player.health, strain);
    heartPhase += dt * bpm / 60.0;
    if (heartPhase >= 1.0) {
        heartPhase -= std::floor(heartPhase);
        const double loud = std::max(0.0, std::min(1.0, (bpm - 95) / 45.0));
        if (loud > 0) {
            playLocal(sfx.heartbeat, (0.12 + 0.28 * loud) * settle);
        }
    }

    // Breathing: an inhale and an exhale, quicker and louder the worse it is.
    const double b = injury::breathing(player.health, strain, exertion * 0.7);
    if (b < 0.15) {
        breathT = 0;
        breathOut = false;
        return;
    }
    const double half = (3.6 - 2.0 * b) / 2;   // a full breath 3.6 s calm-ish .. 1.6 s gasping
    breathT += dt;
    if (breathT >= half) {
        breathT -= half;
        const SampleId id = breathOut ? sfx.breathOut[breathPick & 1] : sfx.breathIn[breathPick & 1];
        const double vol = (0.10 + 0.35 * b) * (exertion > b * 0.9 ? 1.0 : settle);
        playLocal(id, breathOut ? vol : vol * 0.8, 0.96 + 0.1 * b + 0.03 * ((breathPick * 7) % 3 - 1));
        if (breathOut) {
            breathPick++;
        }
        breathOut = !breathOut;
    }
}

