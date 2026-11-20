// Display-independent hardware smoke test. Requires a working playback device.
#include "audio/MiniDevice.h"
#include "audio/Audio.h"

#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    mini::Device device;
    if (!device.open()) return 1;
    auto source = device.fromFile("assets/sounds/mag_click.wav");
    auto voice = mini::LoadSoundAlias(source);
    source.reset(); // the independent cursor still owns the decoded samples
    if (!voice || device.fromFile("assets/absent-p13.wav")) return 2;
    mini::PlaySound(voice);
    const bool started = mini::IsSoundPlaying(voice);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (mini::IsSoundPlaying(voice) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    const bool finished = !mini::IsSoundPlaying(voice);
    voice.reset();
    device.close();
    if (!started || !finished) return 3;

    Audio audio;
    for (int pass = 0; pass < 2; ++pass) {
        audio.init("assets");
        const auto id = audio.loadSample("sounds/mag_click", 2);
        if (!audio.hasGunshot() || !audio.hasReload() || !audio.valid(id)) return 4;
        audio.play(id, .2f);
        audio.shutdown(); // tear down during playback
        audio.shutdown();
        if (audio.valid(id) || audio.loadedSamples() != 0) return 5;
    }
    std::puts("Sample played to completion. Two Audio open/play/shutdown cycles passed.");
}
