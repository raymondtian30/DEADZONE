#pragma once

#include <memory>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Mix.h"

// Handle to a loaded sample; -1 means "missing" and plays nothing.
using SampleId = int;

// One playback of a sample, so it can be stopped before it ends (a cancelled reload, #96). A default handle names
// nothing; a handle whose voice has since been reused for another sound stops nothing.
struct VoiceHandle {
    int bank = -1;          // the sample, or kReloadClip for playReload's clip
    int slot = 0;           // voice in the sample's pool
    unsigned gen = 0;       // the play on that voice
    bool muffled = false;   // in the low-passed pool
    static constexpr int kReloadClip = -2;
    bool valid() const { return bank != -1; }
};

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

    bool hasReload() const;
    VoiceHandle playReload();

    // Layered, decaying tone (fundamental + sub harmonic + crack + noise
    // burst). delayMs is rendered as leading silence, so sequenced effects
    // keep sample-accurate spacing without timers.
    // `channel` is the volume channel it plays on (audiomix::Channel).
    void playTone(double frequency, int durationMs, double volume, int delayMs = 0, int channel = audiomix::CH_EFFECTS);
    // Tests: how many tones were requested so far (counted even with no device), to check a sound is not a beep.
    int toneRequests() const;

    // ---- sample bank ----
    // Loads assets/<relPath>.wav (falling back to .ogg / .mp3) with `voices`
    // simultaneous playbacks. Returns -1 and logs once if the file is
    // missing or the device is off, so callers never need to check.
    SampleId loadSample(const std::string& relPath, int voices = 4);
    // True if assets/<relPath>.wav/.ogg/.mp3 exists (lets optional files be probed without a log line).
    bool hasFile(const std::string& relPath) const;
    bool valid(SampleId id) const;
    // Tests: behave as if every sample loaded (ids are handed out and valid) while playing nothing, so code that
    // only runs with sound can be exercised headless. Call before anything loads samples.
    void simulateLoadedForTest();
    // volume 0..1, pan -1 (left) .. 1 (right), pitch 1 = original. muffled
    // plays the low-passed copy (heard through a wall). When all voices are
    // busy, fade the oldest unprotected sound. Active player reports are protected.
    VoiceHandle play(SampleId id, float volume, float pan = 0.0f, float pitch = 1.0f, bool muffled = false, bool playerReport = false);
    // Stops that playback if it is still the one on its voice. No-op for a default handle.
    void stop(const VoiceHandle& voice);
    // Tests: how many valid handles were stopped so far (counted even with no device).
    int stopRequests() const;
    // Holds a loaded sample playing in a loop (an ambient bed, #102) at this level and pan, changed live without a
    // restart; volume <= 0 stops it. The sample should be a seamless loop and only be used this way.
    void setLoop(SampleId id, float volume, float pan = 0.0f);
    // Volume channels (#98): play(), playReload() and playTone() are scaled by their channel's level (a sample's
    // channel is set with setSampleChannel, EFFECTS until then). The looping beds (setLoop, setRain, setBed) are not:
    // the caller sets their level every frame and scales it itself. Kept without a device too (tests).
    void setChannelVolume(int channel, float v);
    float channelVolume(int channel) const;   // 0 for an unknown channel
    void setSampleChannel(SampleId id, int channel);
    int sampleChannel(SampleId id) const;
    // Overall level 0..1 (the deafness after a flashbang). No-op without a device.
    void setMasterVolume(float v);
    // Looping rain bed (synthesised). volume 0..1; off stops it.
    void setRain(bool on, float volume);
    // Changes the rain level without restarting it.
    void setRainVolume(float volume);
    // Ambient bed `slot` (ambient::Bed: wind, birds, insects, city hum, room tone; synthesised seamless loops) at
    // volume 0..1. The bed ramps to it over about bal::AMB_RAMP_S, starts when it rises from silence and stops once
    // it has faded out.
    void setBed(int slot, float volume);
    // Tests: the level a bed was last asked for (0 for an unknown slot), kept even with no device.
    float bedTarget(int slot) const;
    // ---- music (#174) ----
    // Music layer `layer` (music::Layer: menu theme, explore, tension, combat) toward volume 0..1, scaled here by the
    // MUSIC channel. Synthesised seamless loops built on first use; a layer cross-fades over bal::MUSIC_FADE_S, starts
    // when it rises from silence and stops once faded out.
    void setMusic(int layer, float volume);
    // Tests: the level a layer was last asked for (before the MUSIC channel; 0 for an unknown layer), kept with no device.
    float musicTarget(int layer) const;
    // A one-shot music cue (music::Stinger) at volume 0..1 on the MUSIC channel.
    void playStinger(int which, float volume);
    // Tests: how many times each stinger was asked for (counted even with no device).
    int stingerRequests(int which) const;
    // Tests: start the music/stinger synthesis jobs (normally started by setMusic) without a device, and count the
    // jobs still held. shutdown() cancels them and clears their futures, so quitting does not wait them out (#886).
    void startMusicJobsForTest();
    int pendingMusicJobs() const;
    int loadedSamples() const;
    int missingSamples() const;

private:
    void buildMusic(int layer, const std::vector<int16_t>& data);   // a synthesised layer into its looping voices
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
