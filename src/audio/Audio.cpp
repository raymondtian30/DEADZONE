#include "audio/Audio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "core/Random.h"
#include "raylib.h"

namespace {

constexpr int kSampleRate = 44100;
// Overlapping gunshots: automatic fire no longer cuts off the previous
// report the way the single Java Clip did.
constexpr int kGunshotVoices = 4;
constexpr size_t kMaxToneVoices = 32;

} // namespace

struct Audio::Impl {
    struct Bank {
        std::vector<Sound> voices;  // [0] owns the samples, the rest are aliases
        size_t next = 0;
    };

    bool ready = false;
    std::string assetsDir;
    std::vector<Bank> banks;
    int missing = 0;
    std::vector<Sound> gunshot;  // [0] owns the samples, the rest are aliases
    size_t nextGunshot = 0;
    Sound reload{};
    bool hasReload = false;
    std::vector<Sound> tones;
    Rng rng;

    bool loadSample(const std::string& dir, const char* base, Sound& out) {
        for (const char* ext : {".wav", ".mp3"}) {
            std::string path = dir + "/" + base + ext;
            if (!FileExists(path.c_str())) {
                continue;
            }
            Sound s = LoadSound(path.c_str());
            if (IsSoundValid(s)) {
                std::printf("Loaded audio: %s%s\n", base, ext);
                out = s;
                return true;
            }
        }
        std::fprintf(stderr, "Audio file not found: %s/%s.wav (using synthesized sound)\n", dir.c_str(), base);
        return false;
    }

    void reapTones() {
        tones.erase(std::remove_if(tones.begin(), tones.end(), [](Sound& s) {
                        if (IsSoundPlaying(s)) {
                            return false;
                        }
                        UnloadSound(s);
                        return true;
                    }),
                    tones.end());
    }
};

Audio::Audio() : impl_(std::make_unique<Impl>()) {}

Audio::~Audio() = default;

void Audio::init(const std::string& assetsDir) {
    InitAudioDevice();
    impl_->ready = IsAudioDeviceReady();
    impl_->assetsDir = assetsDir;
    if (!impl_->ready) {
        std::fprintf(stderr, "Audio device unavailable; running silent.\n");
        return;
    }
    Sound shot{};
    if (impl_->loadSample(assetsDir, "gunshot", shot)) {
        impl_->gunshot.push_back(shot);
        for (int i = 1; i < kGunshotVoices; i++) {
            impl_->gunshot.push_back(LoadSoundAlias(shot));
        }
    }
    impl_->hasReload = impl_->loadSample(assetsDir, "gun-reload", impl_->reload);
}

void Audio::shutdown() {
    if (!impl_->ready) {
        return;
    }
    for (Sound& s : impl_->tones) {
        UnloadSound(s);
    }
    impl_->tones.clear();
    for (Impl::Bank& bank : impl_->banks) {
        for (size_t i = bank.voices.size(); i-- > 0;) {
            if (i == 0) {
                UnloadSound(bank.voices[i]);
            } else {
                UnloadSoundAlias(bank.voices[i]);
            }
        }
    }
    impl_->banks.clear();
    for (size_t i = impl_->gunshot.size(); i-- > 0;) {
        if (i == 0) {
            UnloadSound(impl_->gunshot[i]);
        } else {
            UnloadSoundAlias(impl_->gunshot[i]);
        }
    }
    impl_->gunshot.clear();
    if (impl_->hasReload) {
        UnloadSound(impl_->reload);
        impl_->hasReload = false;
    }
    CloseAudioDevice();
    impl_->ready = false;
}

void Audio::update() {
    if (impl_->ready) {
        impl_->reapTones();
    }
}

bool Audio::hasGunshot() const { return !impl_->gunshot.empty(); }

bool Audio::hasReload() const { return impl_->hasReload; }

void Audio::playGunshot() {
    if (impl_->gunshot.empty()) {
        return;
    }
    PlaySound(impl_->gunshot[impl_->nextGunshot]);
    impl_->nextGunshot = (impl_->nextGunshot + 1) % impl_->gunshot.size();
}

void Audio::playReload() {
    if (impl_->hasReload) {
        PlaySound(impl_->reload);
    }
}

void Audio::playTone(double frequency, int durationMs, double volume, int delayMs) {
    if (!impl_->ready) {
        return;
    }
    impl_->reapTones();
    if (impl_->tones.size() >= kMaxToneVoices) {
        return;
    }

    const int lead = std::max(0, delayMs) * kSampleRate / 1000;
    const int samples = static_cast<int>(durationMs * kSampleRate / 1000.0);
    std::vector<int16_t> data(static_cast<size_t>(lead + samples), 0);

    const double twoPi = 6.283185307179586;
    for (int i = 0; i < samples; i++) {
        double t = i / static_cast<double>(kSampleRate);
        double progress = i / static_cast<double>(std::max(1, samples - 1));
        double envelope = std::exp(-progress * 7.0);

        double wave = std::sin(twoPi * frequency * t);
        // Lower harmonic.
        wave += 0.45 * std::sin(twoPi * frequency * 0.47 * t);
        // High-frequency crack.
        wave += 0.20 * std::sin(twoPi * frequency * 2.8 * t);
        // Small amount of noise at the beginning.
        wave += (impl_->rng.nextDouble() * 2.0 - 1.0) * 0.18 * std::exp(-progress * 18.0);

        wave *= envelope * volume;
        wave = std::max(-1.0, std::min(1.0, wave));
        data[static_cast<size_t>(lead + i)] = static_cast<int16_t>(wave * 32767);
    }

    Wave wave{};
    wave.frameCount = static_cast<unsigned int>(data.size());
    wave.sampleRate = kSampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = data.data();

    // LoadSoundFromWave copies the samples into the audio buffer.
    Sound s = LoadSoundFromWave(wave);
    if (!IsSoundValid(s)) {
        return;
    }
    PlaySound(s);
    impl_->tones.push_back(s);
}

SampleId Audio::loadSample(const std::string& relPath, int voices) {
    if (!impl_->ready) {
        impl_->missing++;
        return -1;
    }
    for (const char* ext : {".wav", ".ogg", ".mp3"}) {
        std::string path = impl_->assetsDir + "/" + relPath + ext;
        if (!FileExists(path.c_str())) {
            continue;
        }
        Sound s = LoadSound(path.c_str());
        if (!IsSoundValid(s)) {
            continue;
        }
        Impl::Bank bank;
        bank.voices.push_back(s);
        for (int i = 1; i < std::max(1, voices); i++) {
            bank.voices.push_back(LoadSoundAlias(s));
        }
        impl_->banks.push_back(std::move(bank));
        return static_cast<SampleId>(impl_->banks.size() - 1);
    }
    std::fprintf(stderr, "Audio file missing: %s/%s.wav (effect will be silent)\n", impl_->assetsDir.c_str(),
                 relPath.c_str());
    impl_->missing++;
    return -1;
}

bool Audio::valid(SampleId id) const {
    return impl_->ready && id >= 0 && id < static_cast<int>(impl_->banks.size());
}

void Audio::play(SampleId id, float volume, float pan, float pitch) {
    if (!valid(id) || volume <= 0.003f) {
        return;
    }
    Impl::Bank& bank = impl_->banks[static_cast<size_t>(id)];
    // Prefer an idle voice; otherwise steal in round-robin order (oldest).
    size_t pick = bank.next;
    for (size_t k = 0; k < bank.voices.size(); k++) {
        size_t i = (bank.next + k) % bank.voices.size();
        if (!IsSoundPlaying(bank.voices[i])) {
            pick = i;
            break;
        }
    }
    Sound& s = bank.voices[pick];
    if (IsSoundPlaying(s)) {
        StopSound(s);
    }
    SetSoundVolume(s, std::max(0.0f, std::min(1.0f, volume)));
    SetSoundPan(s, std::max(-1.0f, std::min(1.0f, pan)));
    SetSoundPitch(s, std::max(0.25f, std::min(3.0f, pitch)));
    PlaySound(s);
    bank.next = (pick + 1) % bank.voices.size();
}

int Audio::loadedSamples() const {
    return static_cast<int>(impl_->banks.size());
}

int Audio::missingSamples() const {
    return impl_->missing;
}
