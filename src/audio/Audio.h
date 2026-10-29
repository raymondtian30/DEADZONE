#pragma once

#include <memory>
#include <string>

// Sample playback (gunshot / reload files) plus a small synthesiser for the
// procedural effect tones. Everything runs on the main thread; raylib's
// audio device mixes in the background.
class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void init(const std::string& assetsDir);
    void shutdown();

    // Frees synthesised voices that have finished. Call once per frame.
    void update();

    bool hasGunshot() const;
    bool hasReload() const;
    void playGunshot();
    void playReload();

    // Layered, decaying tone (fundamental + sub harmonic + crack + noise
    // burst). delayMs is rendered as leading silence, so sequenced effects
    // keep sample-accurate spacing without timers.
    void playTone(double frequency, int durationMs, double volume, int delayMs = 0);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
