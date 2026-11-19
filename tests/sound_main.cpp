// Decode the shipped WAVs with the same raylib codec used by the game.
#include "TestRunner.h"
#include "game/SoundKinds.h"
#include "raylib.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

TEST(all_sound_assets_exist_and_decode) {
    const char* files[] = {
        "gunshot.wav", "gun-reload.wav",
        "sounds/step_1.wav", "sounds/step_2.wav", "sounds/step_3.wav", "sounds/step_4.wav", "sounds/step_5.wav",
        "sounds/step_6.wav", "sounds/pistol_shot.wav", "sounds/suppressed_shot.wav", "sounds/gunshot_far.wav",
        "sounds/enemy_reload_1.wav", "sounds/enemy_reload_2.wav", "sounds/mag_click.wav", "sounds/explosion.wav",
        "sounds/door_open.wav", "sounds/door_kick.wav", "sounds/door_slam.wav", "sounds/pain_1.wav",
        "sounds/pain_2.wav", "sounds/pain_3.wav", "sounds/pain_4.wav", "sounds/death_1.wav", "sounds/death_2.wav",
        "sounds/radio_static_1.wav", "sounds/radio_static_2.wav", "sounds/radio_static_3.wav",
        "sounds/real/reload_pistol.wav", "sounds/real/shotgun_pump.wav", "sounds/real/shotgun_reload.wav",
    };
    const char* voices[] = {"target_engaged", "call_for_backup", "cover_me", "go_go_go", "hold", "look_out",
                            "reloading", "suppressing_fire", "watch_my_back", "get_down", "medic", "target_destroyed"};
    std::vector<std::string> all(std::begin(files), std::end(files));
    for (const char* v : voices) {
        all.push_back(std::string("sounds/vo_") + v + ".wav");
        all.push_back(std::string("sounds/radio_") + v + ".wav");
    }
    int decoded = 0;
    for (const std::string& f : all) {
        std::string path = "assets/" + f;
        Wave w = LoadWave(path.c_str());
        bool ok = IsWaveValid(w) && w.frameCount > 1000;
        CHECK_MSG(ok, "%s", path.c_str());
        decoded += ok;
        UnloadWave(w);
    }
    std::printf("    %d/%zu sound files decoded\n", decoded, all.size());
}

namespace {

// Peak and RMS of a decoded WAV (16-bit mono). Returns false when it does not load.
bool waveLevels(const std::string& path, double& peak, double& rms, double& seconds) {
    Wave w = LoadWave(path.c_str());
    if (!IsWaveValid(w) || w.sampleSize != 16 || w.channels != 1) {
        UnloadWave(w);
        return false;
    }
    const auto* s = static_cast<const int16_t*>(w.data);
    double sum = 0;
    peak = 0;
    for (unsigned i = 0; i < w.frameCount; i++) {
        double v = s[i] / 32768.0;
        peak = std::max(peak, std::fabs(v));
        sum += v * v;
    }
    rms = std::sqrt(sum / std::max(1u, w.frameCount));
    seconds = static_cast<double>(w.frameCount) / w.sampleRate;
    UnloadWave(w);
    return true;
}

} // namespace

TEST(synthesised_sound_assets_exist_decode_and_do_not_clip) {
    int files = 0;
    auto check = [&](const std::string& name, double minSec, double maxSec) {
        const std::string path = "assets/sounds/" + name + ".wav";
        double peak = 0, rms = 0, sec = 0;
        bool ok = waveLevels(path, peak, rms, sec);
        CHECK_MSG(ok, "%s", path.c_str());
        if (!ok) {
            return;
        }
        files++;
        CHECK_MSG(peak > 0.1 && peak < 0.99, "%s peak %.3f", name.c_str(), peak);   // audible, not clipping
        CHECK_MSG(rms > 0.005, "%s rms %.4f", name.c_str(), rms);                  // not silent
        CHECK_MSG(sec >= minSec && sec <= maxSec, "%s %.2fs", name.c_str(), sec);
    };
    for (int c = 0; c < kGunClassCount; c++) {
        const std::string base = std::string("gun_") + gunClassName(static_cast<GunClass>(c));
        const bool supp = c >= static_cast<int>(GunClass::SuppRifle);
        for (int v = 1; v <= 3; v++) {
            check(base + "_in_" + std::to_string(v), 0.3, 2.0);
            check(base + "_out_" + std::to_string(v), 0.4, 2.5);
        }
        if (!supp) {
            for (int v = 1; v <= 2; v++) {
                check(base + "_far_" + std::to_string(v), 1.0, 3.0);
            }
        }
    }
    for (int s = 0; s < kSurfaceCount; s++) {
        for (int v = 1; v <= 5; v++) {
            check(std::string("step_") + surfaceName(static_cast<Surface>(s)) + "_" + std::to_string(v), 0.2, 0.6);
        }
    }
    for (int v = 1; v <= 3; v++) {
        check("hit_marker_" + std::to_string(v), 0.05, 0.4);
        check("glass_" + std::to_string(v), 0.4, 2.5);
        check("lock_click_" + std::to_string(v), 0.03, 0.6);
    }
    for (int v = 1; v <= 2; v++) {
        check("dry_fire_" + std::to_string(v), 0.05, 0.6);
    }
    check("lock_open", 0.1, 0.6);
    check("ui_click", 0.03, 1.0);
    check("nvg_toggle", 0.2, 3.0);
    check("medkit", 0.2, 2.0);
    check("stage_clear", 0.5, 6.0);
    check("rain_loop", 5.0, 60.0);   // the recorded, seamless rain bed (Audio::setRain)
    std::printf("    %d synthesised sound files decoded, none clipping\n", files);
}

TEST(footstep_surfaces_differ_in_tone_and_guns_differ_in_weight) {
    // Crude spectral check: zero-crossing rate per second separates dull (carpet, wood) from bright (gravel, tile).
    auto zcr = [](const std::string& name) {
        Wave w = LoadWave(("assets/sounds/" + name + ".wav").c_str());
        if (!IsWaveValid(w) || w.channels != 1 || w.sampleSize != 16) {
            UnloadWave(w);
            return std::nan("");
        }
        double crossings = 0;
        const auto* s = static_cast<const int16_t*>(w.data);
        for (unsigned i = 1; i < w.frameCount; i++) {
            crossings += (s[i - 1] < 0) != (s[i] < 0);
        }
        double rate = crossings / (static_cast<double>(w.frameCount) / w.sampleRate);
        UnloadWave(w);
        return rate;
    };
    CHECK(zcr("step_carpet_1") < zcr("step_gravel_1"));
    CHECK(zcr("step_wood_1") < zcr("step_gravel_1"));
    CHECK(zcr("step_concrete_1") < zcr("step_gravel_1"));
    // A distant shot is duller than the close one; a shotgun is heavier than a pistol.
    CHECK(zcr("gun_rifle_far_1") < zcr("gun_rifle_out_1"));
    CHECK(zcr("gun_shotgun_out_1") < zcr("gun_pistol_out_1"));
}

int main(int argc, char** argv) {
    SetTraceLogLevel(LOG_WARNING);
    return test::runTests(argc, argv);
}
