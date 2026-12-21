#include "audio/Audio.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <utility>
#include <cmath>
#include <cstdint>
#include <chrono>
#include <cstdio>
#include <future>
#include <vector>

#include "core/AmbientBeds.h"
#include "core/Music.h"
#include "core/Random.h"
#ifdef DEADZONE_MINIAUDIO
#include "MiniDevice.h"
using namespace mini;
#else
#include "raylib.h"
namespace {
struct Device {
    bool open() { InitAudioDevice(); return IsAudioDeviceReady(); }
    void close() { CloseAudioDevice(); }
    Sound fromWave(const Wave& wave) { return LoadSoundFromWave(wave); }
    Sound fromFile(const char* path) { return LoadSound(path); }
    void volume(float value) { SetMasterVolume(value); }
};
}
#endif

namespace {

constexpr const char* kSampleExtensions[] = {".wav", ".ogg", ".mp3"};
constexpr int kSampleRate = 44100;
constexpr size_t kMaxToneVoices = 32;
constexpr unsigned kFadeMs = 5;

#ifndef DEADZONE_MINIAUDIO
// raylib stream processors have no user-data argument. Give each concurrent
// fade its own callback, with a frame counter shared with the audio thread.
struct Ramp {
    bool busy = false;
    unsigned length = 0;
    std::atomic<unsigned> left{0};
};
constexpr size_t kRamps = 32;
Ramp ramps[kRamps];

template<size_t I>
void fadeStereo(void* data, unsigned frames) {
    auto& ramp = ramps[I];
    unsigned left = ramp.left.load();
    auto* samples = static_cast<float*>(data);
    for (unsigned i = 0; i < frames; ++i) {
        const float gain = static_cast<float>(left) / ramp.length;
        samples[2 * i] *= gain;
        samples[2 * i + 1] *= gain;
        if (left) --left;
    }
    ramp.left.store(left);
}

template<size_t... I>
constexpr auto processors(std::index_sequence<I...>) {
    return std::array<AudioCallback, sizeof...(I)>{fadeStereo<I>...};
}
constexpr auto fades = processors(std::make_index_sequence<kRamps>{});
#endif

} // namespace

struct Audio::Impl {
    Device device;
    struct Pool {
        std::vector<Sound> voices;  // [0] owns the samples, the rest are aliases
        std::vector<unsigned> gens; // per voice: bumped on every play, so an old VoiceHandle stops nothing
        struct Playback {
            uint64_t order = 0;
            bool protectedShot = false;
            int fade = -1;
        };
        std::vector<Playback> playback;
        size_t capacity = 0;
        uint64_t serial = 0;
        size_t fading = 0;

        bool startFade(size_t i) {
#ifdef DEADZONE_MINIAUDIO
            if (!FadeOut(voices[i], kFadeMs)) return false;
            playback[i].fade = 0;
#else
            size_t slot = 0;
            while (slot < kRamps && ramps[slot].busy) ++slot;
            if (slot == kRamps) return false;
            auto& ramp = ramps[slot];
            ramp.busy = true;
            ramp.length = std::max(1u, voices[i].stream.sampleRate * kFadeMs / 1000);
            ramp.left.store(ramp.length);
            AttachAudioStreamProcessor(voices[i].stream, fades[slot]);
            playback[i].fade = static_cast<int>(slot);
#endif
            ++gens[i]; // the superseded handle can no longer interrupt the fade
            ++fading;
            return true;
        }

        void reapFades(bool closing = false) {
            if (!fading) return;
            for (size_t i = 0; i < voices.size(); ++i) {
                const int slot = playback[i].fade;
                if (slot < 0) continue;
#ifdef DEADZONE_MINIAUDIO
                if (!closing && IsSoundPlaying(voices[i])) continue;
#else
                if (!closing && ramps[slot].left.load() && IsSoundPlaying(voices[i])) continue;
                StopSound(voices[i]);
                DetachAudioStreamProcessor(voices[i].stream, fades[slot]);
                ramps[slot].busy = false;
#endif
                playback[i].fade = -1;
                --fading;
            }
        }

        size_t acquire(bool playerReport) {
            reapFades();
            const size_t none = voices.size();
            size_t idle = none, oldest = none, active = 0;
            for (size_t i = 0; i < none; ++i) {
                if (playback[i].fade >= 0) continue;
                if (!IsSoundPlaying(voices[i])) {
                    if (idle == none) idle = i;
                    continue;
                }
                ++active;
                if (!playback[i].protectedShot && (oldest == none || playback[i].order < playback[oldest].order))
                    oldest = i;
            }
            // Extra aliases let a replacement start immediately while its
            // predecessor fades. Bound bursts and never cut a protected shot.
            if (active >= capacity && oldest == none && !playerReport) return none;
            if (idle == none) {
                if (none >= capacity * 2) return none;
                Sound alias = LoadSoundAlias(voices[0]);
                if (!IsSoundValid(alias)) return none;
                voices.push_back(alias);
                gens.push_back(0);
                playback.emplace_back();
            }
            if (active >= capacity && oldest != none && !startFade(oldest)) return voices.size();
            playback[idle] = {++serial, playerReport, -1};
            return idle;
        }
    };
    // Each sample is loaded twice: as recorded ("dry") and low-pass
    // filtered ("wet") for sounds heard through walls and closed doors.
    struct Bank {
        Pool dry;
        Pool wet;
    };

    // Rain bed: one seamless noise buffer played by two overlapping voices.
    Sound rain[2]{};
    bool deviceLoopsRain = false;
    bool rainBuilt = false;
    bool rainOn = false;
    float rainVol = 0.2f;
    double rainLen = 3.0;
    double rainOverlap = 0.14;   // seconds two plays of the buffer overlap (0 for the recorded, already seamless loop)
    double rainNext = 0;
    int rainFlip = 0;

    // Ambient beds (setBed): one seamless buffer each, played by two overlapping voices like the synthesised rain.
    struct Bed {
        Sound s[2]{};
        bool built = false;
        bool playing = false;
        float vol = 0, target = 0;
        double len = 0, next = 0;
        double overlap = 0.25;   // seconds two plays overlap (the buffer's faded ends)
        int flip = 0;
    };
    static constexpr double kBedOverlap = 0.25;   // seconds two plays of a bed overlap (its faded ends)
    Bed beds[ambient::BED_COUNT];
    double bedClock = -1;
    // Music layers (setMusic, #174): beds of their own, cross-faded slower and scaled by the MUSIC channel.
    static constexpr double kMusicOverlap = 0.5;
    Bed music[music::LAYER_COUNT];
    float musicWanted[music::LAYER_COUNT] = {};
    // A layer's buffer takes a moment to synthesise: every layer is made on worker threads as soon as music is first
    // asked for, so a fight's layer is ready before the fight (no hitch on the frame it starts).
    // Set by shutdown: the loops check it so a future's destructor never waits out a synthesis on quit (#886).
    // Declared before the jobs so it outlives them.
    std::atomic<bool> cancelJobs{false};
    std::future<std::vector<int16_t>> musicJob[music::LAYER_COUNT];
    bool musicFailed[music::LAYER_COUNT] = {};   // build failed: do not re-synthesise it on every setMusic call
    std::future<std::vector<int16_t>> stingJob[music::STING_COUNT];   // (the stingers too)
    std::vector<int16_t> stingData[music::STING_COUNT];
    int stingRequests[music::STING_COUNT] = {};

    // Ramps a bed toward its target by `k`, keeps it looping while heard, stops it once faded out.
    void stepBed(Bed& b, float k, double now) {
        b.vol += (b.target - b.vol) * k;
        if (b.target <= 0.0f && b.vol < 0.003f) {
            b.vol = 0;
            if (b.playing) {
                StopSound(b.s[0]);
                StopSound(b.s[1]);
                b.playing = false;
            }
            return;
        }
        SetSoundVolume(b.s[0], b.vol);
        SetSoundVolume(b.s[1], b.vol);
        if (!b.playing || now >= b.next) {
            PlaySound(b.s[b.flip]);
            b.flip ^= 1;
            b.next = now + b.len - b.overlap;
            b.playing = true;
        }
    }

    bool ready = false;
    int toneRequests = 0;
    bool fakeLoaded = false;   // simulateLoadedForTest: ids without a device
    int fakeCount = 0;
    int stopRequests = 0;
    unsigned fakeGen = 0;
    unsigned reloadGen = 0;
    std::string assetsDir;
    std::vector<Bank> banks;
    std::vector<SampleId> loops;   // samples held looping by setLoop (raylib: restarted from update when they end)
    int missing = 0;
    Sound reload{};
    bool hasReload = false;
    std::vector<Sound> tones;
    Rng rng;
    float channelVol[audiomix::CH_COUNT] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::vector<unsigned char> sampleChannel;   // by SampleId; missing entries are EFFECTS

    float gainOf(SampleId id) const {
        const size_t i = static_cast<size_t>(id);
        return channelVol[id >= 0 && i < sampleChannel.size() ? sampleChannel[i] : audiomix::CH_EFFECTS];
    }

    bool loadSample(const std::string& dir, const char* base, Sound& out) {
        for (const char* ext : kSampleExtensions) {
            std::string path = dir + "/" + base + ext;
            if (!FileExists(path.c_str())) {
                continue;
            }
            Sound s = device.fromFile(path.c_str());
            if (IsSoundValid(s)) {
                std::printf("Loaded audio: %s%s\n", base, ext);
                out = s;
                return true;
            }
        }
        std::fprintf(stderr, "No playable audio file for %s/%s (using synthesized sound)\n", dir.c_str(), base);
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

Audio::~Audio() { shutdown(); }

void Audio::init(const std::string& assetsDir) {
    shutdown();
    impl_ = std::make_unique<Impl>();
    impl_->ready = impl_->device.open();
    impl_->assetsDir = assetsDir;
    if (!impl_->ready) {
        std::fprintf(stderr, "Audio device unavailable; running silent.\n");
        return;
    }
    impl_->hasReload = impl_->loadSample(assetsDir, "gun-reload", impl_->reload);
}

void Audio::shutdown() {
    // Stop any music synthesis in flight and clear its futures: destroying a std::async future waits for its task,
    // so quitting would otherwise hang until every layer had finished (#886).
    impl_->cancelJobs.store(true, std::memory_order_relaxed);
    for (auto& job : impl_->musicJob) {
        if (job.valid()) {
            job.wait();
            job = {};
        }
    }
    for (auto& job : impl_->stingJob) {
        if (job.valid()) {
            job.wait();
            job = {};
        }
    }
    if (!impl_->ready) {
        return;
    }
    for (Sound& s : impl_->tones) {
        UnloadSound(s);
    }
    impl_->tones.clear();
    if (impl_->rainBuilt) {
        StopSound(impl_->rain[0]);
        UnloadSoundAlias(impl_->rain[1]);
        UnloadSound(impl_->rain[0]);
        impl_->rainBuilt = false;
    }
    for (Impl::Bed& b : impl_->music) {
        if (b.built) {
            StopSound(b.s[0]);
            StopSound(b.s[1]);
            UnloadSoundAlias(b.s[1]);
            UnloadSound(b.s[0]);
            b.built = b.playing = false;
        }
    }
    for (Impl::Bed& b : impl_->beds) {
        if (b.built) {
            StopSound(b.s[0]);
            StopSound(b.s[1]);
            UnloadSoundAlias(b.s[1]);
            UnloadSound(b.s[0]);
            b.built = b.playing = false;
        }
    }
    for (Impl::Bank& bank : impl_->banks) {
        for (Impl::Pool* pool : {&bank.dry, &bank.wet}) {
            pool->reapFades(true);
            for (size_t i = pool->voices.size(); i-- > 0;) {
                if (i == 0) {
                    UnloadSound(pool->voices[i]);
                } else {
                    UnloadSoundAlias(pool->voices[i]);
                }
            }
        }
    }
    impl_->loops.clear();
    impl_->banks.clear();
    if (impl_->hasReload) {
        UnloadSound(impl_->reload);
        impl_->hasReload = false;
    }
    impl_->device.close();
    impl_->ready = false;
}

void Audio::update() {
    if (!impl_->ready) {
        return;
    }
    impl_->reapTones();
    for (auto& bank : impl_->banks) {
        bank.dry.reapFades();
        bank.wet.reapFades();
    }
#ifndef DEADZONE_MINIAUDIO
    for (SampleId id : impl_->loops) {
        Sound& s = impl_->banks[static_cast<size_t>(id)].dry.voices[0];
        if (!IsSoundPlaying(s)) {
            PlaySound(s);   // (the file is cross-faded end into start, so a restart is seamless enough)
        }
    }
#endif
    if (impl_->rainOn && impl_->rainBuilt && !impl_->deviceLoopsRain && GetTime() >= impl_->rainNext) {
        Sound& s = impl_->rain[impl_->rainFlip];
        SetSoundVolume(s, impl_->rainVol);
        PlaySound(s);
        impl_->rainFlip ^= 1;
        impl_->rainNext = GetTime() + impl_->rainLen - impl_->rainOverlap;  // overlap the faded ends
    }
    // Ambient beds: ramp each toward its level, keep it looping while it is heard, stop it once it has faded out.
    const double now = GetTime();
    const double dt = impl_->bedClock < 0 ? 0.0 : std::max(0.0, now - impl_->bedClock);
    impl_->bedClock = now;
    const float k = static_cast<float>(std::min(1.0, dt * 3.0 / bal::AMB_RAMP_S));
    for (Impl::Bed& b : impl_->beds) {
        if (b.built) {
            impl_->stepBed(b, k, now);
        }
    }
    // Music: the layers cross-fade over MUSIC_FADE_S; the MUSIC slider applies at once.
    const float km = static_cast<float>(std::min(1.0, dt * 3.0 / bal::MUSIC_FADE_S));
    for (int l = 0; l < music::LAYER_COUNT; l++) {
        Impl::Bed& b = impl_->music[l];
        std::future<std::vector<int16_t>>& job = impl_->musicJob[l];
        if (!b.built && job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            buildMusic(l, job.get());
            if (!b.built) {
                impl_->musicFailed[l] = true;
            }
        }
        if (b.built) {
            b.target = impl_->musicWanted[l] * impl_->channelVol[audiomix::CH_MUSIC];
            impl_->stepBed(b, km, now);
        }
    }
}

bool Audio::hasReload() const { return impl_->hasReload; }

VoiceHandle Audio::playReload() {
    if (!impl_->hasReload) {
        return {};
    }
    SetSoundVolume(impl_->reload, impl_->channelVol[audiomix::CH_EFFECTS]);
    PlaySound(impl_->reload);
    return {VoiceHandle::kReloadClip, 0, ++impl_->reloadGen, false};
}

void Audio::stop(const VoiceHandle& voice) {
    if (!voice.valid()) {
        return;
    }
    impl_->stopRequests++;
    if (voice.bank == VoiceHandle::kReloadClip) {
        if (impl_->hasReload && voice.gen == impl_->reloadGen && IsSoundPlaying(impl_->reload)) {
            StopSound(impl_->reload);
        }
        return;
    }
    if (impl_->fakeLoaded || !valid(voice.bank)) {
        return;
    }
    Impl::Bank& bank = impl_->banks[static_cast<size_t>(voice.bank)];
    Impl::Pool& pool = voice.muffled ? bank.wet : bank.dry;
    const size_t i = static_cast<size_t>(voice.slot);
    if (i < pool.voices.size() && pool.gens[i] == voice.gen && IsSoundPlaying(pool.voices[i])) {
        StopSound(pool.voices[i]);
    }
}

int Audio::stopRequests() const { return impl_->stopRequests; }

int Audio::toneRequests() const { return impl_->toneRequests; }

void Audio::playTone(double frequency, int durationMs, double volume, int delayMs, int channel) {
    impl_->toneRequests++;
    volume *= channelVolume(channel);
    if (!impl_->ready || volume <= 0.003) {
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
    Sound s = impl_->device.fromWave(wave);
    if (!IsSoundValid(s)) {
        return;
    }
    PlaySound(s);
    impl_->tones.push_back(s);
}

namespace {

// Two cascaded one-pole low-passes per channel (12 dB/octave): what is left
// of a sound after a wall has eaten its highs.
void muffle(Wave& w, double cutoffHz) {
#ifndef DEADZONE_MINIAUDIO
    WaveFormat(&w, w.sampleRate, 16, w.channels);
#endif
    auto* data = static_cast<int16_t*>(w.data);
    const double a = 1.0 - std::exp(-2.0 * 3.14159265358979 * cutoffHz / w.sampleRate);
    for (unsigned c = 0; c < w.channels; c++) {
        double s1 = 0;
        double s2 = 0;
        for (size_t i = 0; i < w.frameCount; i++) {
            int16_t& v = data[i * w.channels + c];
            s1 += a * (v - s1);
            s2 += a * (s1 - s2);
            v = static_cast<int16_t>(std::max(-32768.0, std::min(32767.0, s2 * 1.15)));
        }
    }
}

void makePool(std::vector<Sound>& voices, Sound s, int count) {
    voices.push_back(s);
    for (int i = 1; i < std::max(1, count); i++) {
        voices.push_back(LoadSoundAlias(s));
    }
}

} // namespace

void Audio::simulateLoadedForTest() {
    impl_->fakeLoaded = true;
}

SampleId Audio::loadSample(const std::string& relPath, int voices) {
    if (impl_->fakeLoaded) {
        return impl_->fakeCount++;
    }
    if (!impl_->ready) {
        impl_->missing++;
        return -1;
    }
    for (const char* ext : kSampleExtensions) {
        std::string path = impl_->assetsDir + "/" + relPath + ext;
        if (!FileExists(path.c_str())) {
            continue;
        }
        Wave wave = LoadWave(path.c_str());
        if (!IsWaveValid(wave)) {
            continue;
        }
        Sound dry = impl_->device.fromWave(wave);
        muffle(wave, 650.0);
        Sound wet = impl_->device.fromWave(wave);
        UnloadWave(wave);
        if (!IsSoundValid(dry) || !IsSoundValid(wet)) {
            if (IsSoundValid(dry)) UnloadSound(dry);
            if (IsSoundValid(wet)) UnloadSound(wet);
            continue;
        }
        Impl::Bank bank;
        makePool(bank.dry.voices, dry, voices);
        makePool(bank.wet.voices, wet, std::max(1, voices / 2));
        for (auto* pool : {&bank.dry, &bank.wet}) {
            pool->capacity = pool->voices.size();
            pool->gens.resize(pool->capacity);
            pool->playback.resize(pool->capacity);
        }
        impl_->banks.push_back(std::move(bank));
        return static_cast<SampleId>(impl_->banks.size() - 1);
    }
    std::fprintf(stderr, "Audio file missing: %s/%s.wav (effect will be silent)\n", impl_->assetsDir.c_str(),
                 relPath.c_str());
    impl_->missing++;
    return -1;
}

bool Audio::hasFile(const std::string& relPath) const {
    for (const char* ext : kSampleExtensions) {
        if (FileExists((impl_->assetsDir + "/" + relPath + ext).c_str())) {
            return true;
        }
    }
    return false;
}

bool Audio::valid(SampleId id) const {
    if (impl_->fakeLoaded) {
        return id >= 0 && id < impl_->fakeCount;
    }
    return impl_->ready && id >= 0 && id < static_cast<int>(impl_->banks.size());
}

VoiceHandle Audio::play(SampleId id, float volume, float pan, float pitch, bool muffled, bool playerReport) {
    volume *= impl_->gainOf(id);
    if (!valid(id) || volume <= 0.003f) {
        return {};
    }
    if (impl_->fakeLoaded) {
        return {id, 0, ++impl_->fakeGen, muffled};   // nothing plays, but the handle can be stopped (tests)
    }
    Impl::Bank& bank = impl_->banks[static_cast<size_t>(id)];
    Impl::Pool& pool = muffled ? bank.wet : bank.dry;
    const size_t pick = pool.acquire(playerReport);
    if (pick == pool.voices.size()) return {};
    Sound& s = pool.voices[pick];
    SetSoundVolume(s, std::max(0.0f, std::min(1.0f, volume)));
    SetSoundPan(s, std::max(-1.0f, std::min(1.0f, pan)));
    SetSoundPitch(s, std::max(0.25f, std::min(3.0f, pitch)));
    PlaySound(s);
    return {id, static_cast<int>(pick), ++pool.gens[pick], muffled};
}

void Audio::setLoop(SampleId id, float volume, float pan) {
    if (!valid(id) || impl_->fakeLoaded) {
        return;
    }
    Sound& s = impl_->banks[static_cast<size_t>(id)].dry.voices[0];
    auto it = std::find(impl_->loops.begin(), impl_->loops.end(), id);
    if (volume <= 0.003f) {
        if (it != impl_->loops.end()) {
            StopSound(s);
            impl_->loops.erase(it);
        }
        return;
    }
    SetSoundVolume(s, std::min(1.0f, volume));
    SetSoundPan(s, std::max(-1.0f, std::min(1.0f, pan)));
    if (it == impl_->loops.end()) {
        impl_->loops.push_back(id);
        SetSoundPitch(s, 1.0f);
#ifdef DEADZONE_MINIAUDIO
        SetSoundLooping(s, true);
#endif
        PlaySound(s);
    }
}

int Audio::loadedSamples() const {
    return static_cast<int>(impl_->banks.size());
}

int Audio::missingSamples() const {
    return impl_->missing;
}

void Audio::setChannelVolume(int channel, float v) {
    if (channel >= 0 && channel < audiomix::CH_COUNT) {
        impl_->channelVol[channel] = std::max(0.0f, std::min(1.0f, v));
    }
}

float Audio::channelVolume(int channel) const {
    return channel >= 0 && channel < audiomix::CH_COUNT ? impl_->channelVol[channel] : 0.0f;
}

void Audio::setSampleChannel(SampleId id, int channel) {
    if (id < 0 || channel < 0 || channel >= audiomix::CH_COUNT) {
        return;
    }
    if (static_cast<size_t>(id) >= impl_->sampleChannel.size()) {
        impl_->sampleChannel.resize(static_cast<size_t>(id) + 1, audiomix::CH_EFFECTS);
    }
    impl_->sampleChannel[static_cast<size_t>(id)] = static_cast<unsigned char>(channel);
}

int Audio::sampleChannel(SampleId id) const {
    return id >= 0 && static_cast<size_t>(id) < impl_->sampleChannel.size() ? impl_->sampleChannel[static_cast<size_t>(id)]
                                                                               : audiomix::CH_EFFECTS;
}

void Audio::setMasterVolume(float v) {
    if (impl_->ready) {
        impl_->device.volume(std::max(0.0f, std::min(1.0f, v)));
    }
}

void Audio::setRainVolume(float volume) {
    if (!impl_->ready) {
        return;
    }
    impl_->rainVol = std::max(0.0f, std::min(1.0f, volume));
    if (impl_->rainBuilt) {
        SetSoundVolume(impl_->rain[0], impl_->rainVol);
        SetSoundVolume(impl_->rain[1], impl_->rainVol);
    }
}

// Rain: band-passed noise with sparse droplet ticks, faded at both ends so
// two overlapping plays of the buffer join without a click.
void Audio::setRain(bool on, float volume) {
    if (!impl_->ready) {
        return;
    }
    impl_->rainVol = std::max(0.0f, std::min(1.0f, volume));
    if (on && impl_->rainOn && impl_->rainBuilt) {
        // Already raining: only the level changes. Restarting the buffer every frame would chop the bed.
        SetSoundVolume(impl_->rain[0], impl_->rainVol);
        SetSoundVolume(impl_->rain[1], impl_->rainVol);
        return;
    }
    if (!on) {
        if (impl_->rainOn && impl_->rainBuilt) {
            StopSound(impl_->rain[0]);
            StopSound(impl_->rain[1]);
        }
        impl_->rainOn = false;
        return;
    }
    auto buildRain = [&](const Wave& wave, bool seamless) {
        impl_->rain[0] = impl_->device.fromWave(wave);
        if (!IsSoundValid(impl_->rain[0])) return false;
#ifdef DEADZONE_MINIAUDIO
        if (seamless) {
            SetSoundLooping(impl_->rain[0], true);
            impl_->deviceLoopsRain = true;
            return true;
        }
#else
        (void)seamless;
#endif
        impl_->rain[1] = LoadSoundAlias(impl_->rain[0]);
        if (IsSoundValid(impl_->rain[1])) return true;
        UnloadSound(impl_->rain[0]);
        impl_->rain[0] = {};
        return false;
    };
    if (!impl_->rainBuilt) {
        impl_->deviceLoopsRain = false;
        // A recorded loop (assets/sounds/rain_loop.wav, made by tools/fetch_openverse_sounds.py) wins over the synthesised bed.
        const std::string rainFile = impl_->assetsDir + "/sounds/rain_loop.wav";
        if (FileExists(rainFile.c_str())) {
#ifdef DEADZONE_MINIAUDIO
            Wave rw = LoadWave(rainFile.c_str(), 1);
#else
            Wave rw = LoadWave(rainFile.c_str());
#endif
            if (IsWaveValid(rw)) {
#ifndef DEADZONE_MINIAUDIO
                WaveFormat(&rw, rw.sampleRate, 16, 1);
#endif
                if (IsWaveValid(rw) && rw.sampleRate > 0 && buildRain(rw, true)) {
                    // Only a playable recording may replace the synthesized loop timing.
                    impl_->rainOverlap = 0.0;
                    impl_->rainLen = static_cast<double>(rw.frameCount) / rw.sampleRate;
                    impl_->rainBuilt = true;
                }
            }
            UnloadWave(rw);
        }
    }
    if (!impl_->rainBuilt) {
        impl_->rainLen = 3.0;
        impl_->rainOverlap = 0.14;
        const int rate = 22050;
        const int n = static_cast<int>(impl_->rainLen * rate);
        std::vector<int16_t> data(static_cast<size_t>(n));
        Rng rng(4242);
        double lp1 = 0, lp2 = 0;
        const int fade = static_cast<int>(impl_->rainOverlap * rate);
        for (int i = 0; i < n; i++) {
            double w = rng.nextDouble() * 2.0 - 1.0;
            lp1 += (w - lp1) * 0.42;      // roll off the highest hiss
            lp2 += (w - lp2) * 0.03;      // and the rumble below
            double v = (lp1 - lp2) * 0.9;
            if (rng.nextDouble() < 0.0016) {
                v += (rng.nextDouble() * 2.0 - 1.0) * 1.2;   // a droplet
            }
            double env = 1.0;
            if (i < fade) {
                env = static_cast<double>(i) / fade;
            } else if (i > n - fade) {
                env = static_cast<double>(n - i) / fade;
            }
            data[static_cast<size_t>(i)] = static_cast<int16_t>(std::max(-1.0, std::min(1.0, v * env * 0.6)) * 32767);
        }
        Wave w{};
        w.frameCount = static_cast<unsigned int>(n);
        w.sampleRate = rate;
        w.sampleSize = 16;
        w.channels = 1;
        w.data = data.data();
        impl_->rainBuilt = buildRain(w, false);
    }
    if (impl_->deviceLoopsRain) {
        SetSoundVolume(impl_->rain[0], impl_->rainVol);
        PlaySound(impl_->rain[0]);
    }
    impl_->rainOn = impl_->rainBuilt;
    impl_->rainNext = 0;
}

// ---- ambient beds ----

namespace {

// One ambient bed as a mono buffer `len` seconds long, its ends faded over `fade` so two overlapping plays join
// without a click. Everything periodic repeats a whole number of times over the buffer.
std::vector<int16_t> synthBed(int slot, int rate, double len, double fade) {
    const int n = static_cast<int>(len * rate);
    std::vector<double> v(static_cast<size_t>(n), 0.0);
    Rng rng(9100 + static_cast<uint64_t>(slot));
    const double tau = 6.283185307179586;
    switch (slot) {
        case ambient::WIND: {
            // Brown noise, rolled off, swelling and easing in slow gusts.
            double b = 0, lp = 0;
            for (int i = 0; i < n; i++) {
                const double t = static_cast<double>(i) / n;
                b = b * 0.996 + (rng.nextDouble() * 2 - 1) * 0.06;
                lp += (b - lp) * 0.09;
                const double gust = (0.55 + 0.45 * std::sin(tau * 2 * t + 0.3)) * (0.7 + 0.3 * std::sin(tau * 3 * t + 1.1));
                v[static_cast<size_t>(i)] = lp * (0.35 + 0.65 * gust);
            }
            break;
        }
        case ambient::BIRDS: {
            // A few phrases of two to five chirps: quick upward or downward sweeps between 2.2 and 4.8 kHz.
            for (int phrase = 0; phrase < 6; phrase++) {
                double at = fade + (len - 2 * fade - 1.2) * (phrase + rng.nextDouble() * 0.8) / 6.0;
                const int notes = 2 + rng.nextInt(4);
                const double base = 2200 + rng.nextDouble() * 2000;
                const double amp = 0.25 + rng.nextDouble() * 0.3;
                for (int k = 0; k < notes; k++) {
                    const double dur = 0.05 + rng.nextDouble() * 0.09;
                    const double f0 = base * (0.9 + rng.nextDouble() * 0.2), f1 = f0 * (rng.nextBoolean() ? 1.3 : 0.75);
                    const int i0 = static_cast<int>(at * rate), m = static_cast<int>(dur * rate);
                    double ph = 0;
                    for (int j = 0; j < m && i0 + j < n; j++) {
                        const double u = static_cast<double>(j) / m;
                        ph += tau * (f0 + (f1 - f0) * u) / rate;
                        v[static_cast<size_t>(i0 + j)] += std::sin(ph) * std::sin(3.14159265 * u) * amp;
                    }
                    at += dur + 0.04 + rng.nextDouble() * 0.08;
                }
            }
            break;
        }
        case ambient::INSECTS: {
            // Two crickets: bursts of three short pulses of a high tone, each cricket at its own pitch and pace.
            struct Cricket { double freq, every, amp, phase; };
            for (const Cricket c : {Cricket{4400, len / 11, 0.5, 0.0}, Cricket{3850, len / 7, 0.35, 0.21}}) {
                for (int i = 0; i < n; i++) {
                    const double t = static_cast<double>(i) / rate;
                    const double inGroup = std::fmod(t + c.phase * c.every, c.every);
                    const int pulse = static_cast<int>(inGroup / 0.045);
                    const double inPulse = std::fmod(inGroup, 0.045);
                    if (pulse < 3 && inPulse < 0.026) {
                        v[static_cast<size_t>(i)] += std::sin(tau * c.freq * t) * std::sin(3.14159265 * inPulse / 0.026) * c.amp;
                    }
                }
            }
            break;
        }
        case ambient::URBAN: {
            // Far traffic and the city's hum: deep rumble with a slow swell, a little mid-band roar over it.
            double b = 0, lp = 0, lp2 = 0, mid = 0;
            for (int i = 0; i < n; i++) {
                const double t = static_cast<double>(i) / n;
                b = b * 0.998 + (rng.nextDouble() * 2 - 1) * 0.05;
                lp += (b - lp) * 0.03;
                const double w = rng.nextDouble() * 2 - 1;
                lp2 += (w - lp2) * 0.12;
                mid += (lp2 - mid) * 0.05;
                v[static_cast<size_t>(i)] = lp * (0.75 + 0.25 * std::sin(tau * t + 0.8)) + (lp2 - mid) * 0.12;
            }
            break;
        }
        default: {
            // Room tone: the mains hum of the lights (50 Hz and its harmonics) over soft ventilation air.
            double lp = 0, lp2 = 0;
            for (int i = 0; i < n; i++) {
                const double t = static_cast<double>(i) / rate;
                const double w = rng.nextDouble() * 2 - 1;
                lp += (w - lp) * 0.06;
                lp2 += (lp - lp2) * 0.2;
                v[static_cast<size_t>(i)] = 0.18 * std::sin(tau * 50 * t) + 0.09 * std::sin(tau * 100 * t)
                                          + 0.05 * std::sin(tau * 150 * t) + lp2 * 1.6;
            }
            break;
        }
    }
    double peak = 1e-6;
    for (double x : v) peak = std::max(peak, std::fabs(x));
    const int f = static_cast<int>(fade * rate);
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
        const double env = i < f ? static_cast<double>(i) / f : i > n - f ? static_cast<double>(n - i) / f : 1.0;
        out[static_cast<size_t>(i)] = static_cast<int16_t>(std::max(-1.0, std::min(1.0, v[static_cast<size_t>(i)] / peak * 0.6 * env)) * 32767);
    }
    return out;
}

} // namespace

float Audio::bedTarget(int slot) const {
    return slot >= 0 && slot < ambient::BED_COUNT ? impl_->beds[slot].target : 0.0f;
}

void Audio::setBed(int slot, float volume) {
    if (slot < 0 || slot >= ambient::BED_COUNT) {
        return;
    }
    Impl::Bed& b = impl_->beds[slot];
    b.target = std::max(0.0f, std::min(1.0f, volume));
    if (!impl_->ready || b.built || b.target <= 0.0f) {
        return;
    }
    const int rate = 22050;
    static const double kLen[ambient::BED_COUNT] = {8.0, 10.0, 6.0, 8.0, 6.0};
    b.len = kLen[slot];
    std::vector<int16_t> data = synthBed(slot, rate, b.len, Impl::kBedOverlap);
    Wave w{};
    w.frameCount = static_cast<unsigned int>(data.size());
    w.sampleRate = rate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = data.data();
    b.s[0] = impl_->device.fromWave(w);   // copies the samples
    b.s[1] = LoadSoundAlias(b.s[0]);
    b.built = IsSoundValid(b.s[0]);
    b.vol = 0;   // (it fades in)
    b.playing = false;
}

// ---- music (#174) ----

namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr int kMusicRate = 22050;
constexpr double kMusicPeriod = 12.0;   // every layer repeats exactly every 12 s (4 bars at 80 bpm, 6 at 120)

double midiHz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }
// A frequency nudged to a whole number of cycles in the period, so the loop's end runs on into its start.
double onPeriod(double hz) { return std::max(1.0, std::round(hz * kMusicPeriod)) / kMusicPeriod; }
// A soft sustained tone (fundamental, octave and twelfth): strings or an organ pad.
double pad(double phase) { return std::sin(phase) + 0.35 * std::sin(2 * phase) + 0.15 * std::sin(3 * phase); }
// Time since an event at `onset` in a pattern that repeats every kMusicPeriod (0 .. period).
double since(double t, double onset) {
    const double u = std::fmod(t - onset, kMusicPeriod);
    return u < 0 ? u + kMusicPeriod : u;
}
// A struck bell: quick attack, ringing decay, a slightly inharmonic overtone.
double bell(double hz, double u, double decay) {
    if (u > 6.0 / decay) return 0;
    const double env = std::min(1.0, u / 0.006) * std::exp(-u * decay);
    return env * (std::sin(kTwoPi * hz * u) + 0.25 * std::sin(kTwoPi * hz * 2.76 * u));
}
// A raised-cosine window: 1 inside [a, b] of the period, easing over `edge` seconds on each side.
double window(double t, double a, double b, double edge) {
    const double u = since(t, a - edge), len = b - a + 2 * edge;
    if (u >= len) return 0;
    if (u < edge) return 0.5 - 0.5 * std::cos(3.14159265358979 * u / edge);
    if (u > len - edge) return 0.5 - 0.5 * std::cos(3.14159265358979 * (len - u) / edge);
    return 1;
}
// A low drum: a sine dropping from `hi` to `lo` Hz.
double drum(double u, double lo, double hi, double decay) {
    if (u > 6.0 / decay) return 0;
    const double phase = kTwoPi * (lo * u + (hi - lo) * (1 - std::exp(-u * 30)) / 30);
    return std::sin(phase) * std::exp(-u * decay);
}

// One music layer as a mono loop: kMusicPeriod seconds of a pattern that repeats exactly, plus `overlap` more, the
// ends faded so two plays overlapping by `overlap` join seamlessly. D minor throughout.
std::vector<int16_t> synthMusic(int layer, double overlap, const std::atomic<bool>* cancel) {
    const int period = static_cast<int>(kMusicPeriod * kMusicRate);
    const int n = period + static_cast<int>(overlap * kMusicRate);
    // A period of noise, smoothed and high-passed in a ring (twice round, so the filters have settled where it wraps).
    std::vector<double> noise(static_cast<size_t>(period)), hiss(static_cast<size_t>(period));
    {
        Rng rng(7400 + static_cast<uint64_t>(layer));
        for (double& x : noise) x = rng.nextDouble() * 2 - 1;
        double lp = 0, lp2 = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < period; i++) {
                if (cancel && (i & 1023) == 0 && cancel->load(std::memory_order_relaxed)) return {};
                lp += (noise[static_cast<size_t>(i)] - lp) * 0.04;
                lp2 += (noise[static_cast<size_t>(i)] - lp2) * 0.5;
                if (pass == 1) hiss[static_cast<size_t>(i)] = noise[static_cast<size_t>(i)] - lp2;   // the top end
                if (pass == 1) noise[static_cast<size_t>(i)] = lp * 4;                               // a soft rush
            }
        }
    }
    std::vector<double> v(static_cast<size_t>(n), 0.0);
    for (int i = 0; i < n; i++) {
        if (cancel && (i & 1023) == 0 && cancel->load(std::memory_order_relaxed)) return {};
        const double t = static_cast<double>(i) / kMusicRate;
        const double air = noise[static_cast<size_t>(i % period)], top = hiss[static_cast<size_t>(i % period)];
        double x = 0;
        switch (layer) {
            case music::MENU: {
                // Dm - Bb - F - C, three seconds a chord: a slow pad, a low root and a bell picking out the chord.
                static const int kChord[4][3] = {{50, 53, 57}, {46, 50, 53}, {53, 57, 60}, {48, 52, 55}};
                static const int kRoot[4] = {38, 34, 41, 36};
                for (int c = 0; c < 4; c++) {
                    const double w = window(t, 3.0 * c + 0.4, 3.0 * c + 2.6, 0.4);
                    if (w <= 0) continue;
                    for (int k = 0; k < 3; k++) {
                        const double f = onPeriod(midiHz(kChord[c][k]));
                        x += w * 0.16 * (pad(kTwoPi * f * t) + 0.6 * std::sin(kTwoPi * onPeriod(f * 1.004) * t));
                    }
                    x += w * 0.3 * std::sin(kTwoPi * onPeriod(midiHz(kRoot[c])) * t);
                }
                for (int b = 0; b < 8; b++) {   // a bell every 1.5 s, an octave up
                    const int c = b / 2;
                    x += 0.14 * bell(midiHz(kChord[c][(b * 2 + c) % 3] + 12), since(t, 1.5 * b), 1.3);
                }
                x += air * 0.05;
                break;
            }
            case music::EXPLORE: {
                // A low open fifth that swells and eases, air, and two far-off glassy notes.
                const double swell = 0.6 + 0.4 * std::sin(kTwoPi * t / kMusicPeriod);
                x += swell * 0.3 * (pad(kTwoPi * onPeriod(midiHz(38)) * t) + 0.7 * pad(kTwoPi * onPeriod(midiHz(45)) * t));
                x += air * 0.18 * (1.2 - swell);
                x += 0.12 * bell(midiHz(74), since(t, 2.0), 0.7) + 0.1 * bell(midiHz(81), since(t, 8.0), 0.7);
                break;
            }
            case music::TENSION: {
                // 80 bpm: the fifth with a rubbing minor second over it, a heartbeat every two beats, a tremolo string.
                x += 0.24 * (pad(kTwoPi * onPeriod(midiHz(38)) * t) + 0.6 * pad(kTwoPi * onPeriod(midiHz(45)) * t));
                x += 0.12 * (0.6 + 0.4 * std::sin(kTwoPi * 2 * t / kMusicPeriod)) * pad(kTwoPi * onPeriod(midiHz(51)) * t);
                for (int b = 0; b < 8; b++) {   // lub-dub every 1.5 s
                    x += 0.7 * drum(since(t, 1.5 * b), 48, 70, 16) + 0.45 * drum(since(t, 1.5 * b + 0.24), 46, 64, 18);
                }
                const double trem = 0.5 + 0.5 * std::sin(kTwoPi * (32 / kMusicPeriod) * t);   // eighth notes
                x += 0.16 * trem * trem * pad(kTwoPi * onPeriod(midiHz(50)) * t);
                x += air * 0.08;
                break;
            }
            default: {
                // 120 bpm: a driving sixteenth-note bass, kick and snare, hats, and strings changing chord each bar.
                static const int kBass[16] = {38, 38, 50, 38, 38, 38, 49, 38, 38, 38, 50, 38, 41, 41, 43, 44};
                const double step = 0.125;
                const int s = static_cast<int>(std::fmod(t, kMusicPeriod) / step) % 96;
                for (int back = 0; back < 2; back++) {   // the note sounding and the tail of the one before
                    const int k = (s - back + 96) % 96;
                    const double u = since(t, k * step);
                    if (u > 0.3) continue;
                    const double f = midiHz(kBass[k % 16]);
                    double saw = 0;
                    for (int h = 1; h <= 5; h++) saw += std::sin(kTwoPi * f * h * u) / h;
                    x += 0.28 * saw * std::exp(-u * 14) * ((k % 4) == 0 ? 1.0 : 0.7);
                }
                for (int bar = 0; bar < 6; bar++) {
                    const double b0 = 2.0 * bar;
                    x += 0.9 * drum(since(t, b0), 45, 135, 9) + 0.7 * drum(since(t, b0 + 1.0), 45, 135, 9);   // kick 1 and 3
                    x += 0.5 * drum(since(t, b0 + 1.75), 45, 120, 11);                                       // and a push
                    for (double sn : {0.5, 1.5}) {                                                           // snare 2 and 4
                        const double u = since(t, b0 + sn);
                        if (u < 0.4) x += std::exp(-u * 18) * (0.45 * top + 0.25 * std::sin(kTwoPi * 190 * u));
                    }
                    static const int kStrings[6][3] = {{50, 53, 57}, {50, 53, 57}, {46, 50, 53}, {46, 50, 53}, {48, 52, 55}, {45, 49, 52}};
                    const double w = window(t, b0 + 0.15, b0 + 1.85, 0.15);
                    for (int k = 0; k < 3 && w > 0; k++) {
                        x += w * 0.09 * pad(kTwoPi * onPeriod(midiHz(kStrings[bar][k] + 12)) * t);
                    }
                }
                const double hat = since(t, 0.25 * std::floor(std::fmod(t, kMusicPeriod) / 0.25));   // eighth notes
                x += 0.12 * top * std::exp(-hat * 55);
                break;
            }
        }
        v[static_cast<size_t>(i)] = x;
    }
    double peak = 1e-6;
    for (double x : v) peak = std::max(peak, std::fabs(x));
    const int f = static_cast<int>(overlap * kMusicRate);
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
        const double env = i < f ? static_cast<double>(i) / f : i >= n - f ? static_cast<double>(n - i) / f : 1.0;
        out[static_cast<size_t>(i)] = static_cast<int16_t>(std::max(-1.0, std::min(1.0, v[static_cast<size_t>(i)] / peak * 0.7 * env)) * 32767);
    }
    return out;
}

// A one-shot cue: SPOTTED a low hit and a clashing stab, CLEAR a D major chord that resolves, DEATH a minor chord
// sinking away.
std::vector<int16_t> synthStinger(int which, const std::atomic<bool>* cancel) {
    const double len = which == music::STING_SPOTTED ? 2.6 : which == music::STING_CLEAR ? 3.6 : 4.5;
    const int n = static_cast<int>(len * kMusicRate);
    std::vector<double> v(static_cast<size_t>(n), 0.0);
    Rng rng(7500 + static_cast<uint64_t>(which));
    double sink = 0;   // DEATH: the chord's phase, gliding two semitones down
    for (int i = 0; i < n; i++) {
        if (cancel && (i & 1023) == 0 && cancel->load(std::memory_order_relaxed)) return {};
        const double t = static_cast<double>(i) / kMusicRate;
        double x = 0;
        if (which == music::STING_SPOTTED) {
            x += 1.1 * drum(t, 40, 110, 5);
            const double env = std::min(1.0, t / 0.012) * std::exp(-t * 1.7);
            for (int note : {50, 51, 56, 62}) x += 0.22 * env * pad(kTwoPi * midiHz(note) * t);
            x += (rng.nextDouble() * 2 - 1) * 0.25 * std::exp(-t * 9);
        } else if (which == music::STING_CLEAR) {
            const double env = std::min(1.0, t / 0.45) * std::exp(-std::max(0.0, t - 0.6) * 1.1);
            for (int note : {50, 54, 57, 62}) x += 0.2 * env * pad(kTwoPi * midiHz(note) * t);
            x += 0.18 * bell(midiHz(69), t - 0.25 < 0 ? 99 : t - 0.25, 1.4) + 0.18 * bell(midiHz(74), t - 0.7 < 0 ? 99 : t - 0.7, 1.2);
        } else {
            const double glide = std::pow(2.0, -2.0 / 12.0 * std::min(1.0, t / len));
            sink += kTwoPi * glide / kMusicRate;
            const double env = std::min(1.0, t / 0.08) * std::exp(-t * 0.8);
            for (int note : {38, 41, 45, 50}) x += 0.22 * env * pad(sink * midiHz(note));
            x += 0.9 * drum(t, 36, 80, 3.5);
        }
        v[static_cast<size_t>(i)] = x;
    }
    double peak = 1e-6;
    for (double x : v) peak = std::max(peak, std::fabs(x));
    const int tail = static_cast<int>(0.3 * kMusicRate);
    std::vector<int16_t> out(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
        const double env = i > n - tail ? static_cast<double>(n - i) / tail : 1.0;
        out[static_cast<size_t>(i)] = static_cast<int16_t>(std::max(-1.0, std::min(1.0, v[static_cast<size_t>(i)] / peak * 0.8 * env)) * 32767);
    }
    return out;
}

} // namespace

float Audio::musicTarget(int layer) const {
    return layer >= 0 && layer < music::LAYER_COUNT ? impl_->musicWanted[layer] : 0.0f;
}

void Audio::setMusic(int layer, float volume) {
    if (layer < 0 || layer >= music::LAYER_COUNT) {
        return;
    }
    impl_->musicWanted[layer] = std::max(0.0f, std::min(1.0f, volume));
    if (!impl_->ready || impl_->musicWanted[layer] <= 0.0f) {
        return;
    }
    for (int l = 0; l < music::LAYER_COUNT; l++) {   // the first call starts every layer (update() picks them up)
        if (!impl_->music[l].built && !impl_->musicFailed[l] && !impl_->musicJob[l].valid()) {
            impl_->musicJob[l] = std::async(std::launch::async, synthMusic, l, Impl::kMusicOverlap, &impl_->cancelJobs);
        }
    }
    for (int w = 0; w < music::STING_COUNT; w++) {
        if (impl_->stingData[w].empty() && !impl_->stingJob[w].valid()) {
            impl_->stingJob[w] = std::async(std::launch::async, synthStinger, w, &impl_->cancelJobs);
        }
    }
}

void Audio::buildMusic(int layer, const std::vector<int16_t>& data) {
    Impl::Bed& b = impl_->music[layer];
    Wave w{};
    w.frameCount = static_cast<unsigned int>(data.size());
    w.sampleRate = kMusicRate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = const_cast<int16_t*>(data.data());
    b.s[0] = impl_->device.fromWave(w);   // copies the samples
    b.s[1] = LoadSoundAlias(b.s[0]);
    b.len = static_cast<double>(data.size()) / kMusicRate;
    b.overlap = Impl::kMusicOverlap;
    b.built = IsSoundValid(b.s[0]);
    b.vol = 0;   // (it fades in)
    b.playing = false;
}

int Audio::stingerRequests(int which) const {
    return which >= 0 && which < music::STING_COUNT ? impl_->stingRequests[which] : 0;
}

void Audio::playStinger(int which, float volume) {
    if (which < 0 || which >= music::STING_COUNT) {
        return;
    }
    impl_->stingRequests[which]++;
    volume *= impl_->channelVol[audiomix::CH_MUSIC];
    if (!impl_->ready || volume <= 0.003f) {
        return;
    }
    impl_->reapTones();
    if (impl_->tones.size() >= kMaxToneVoices) {
        return;
    }
    std::vector<int16_t>& data = impl_->stingData[which];
    if (data.empty()) {
        data = impl_->stingJob[which].valid() ? impl_->stingJob[which].get() : synthStinger(which, nullptr);
    }
    Wave w{};
    w.frameCount = static_cast<unsigned int>(data.size());
    w.sampleRate = kMusicRate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = data.data();
    Sound s = impl_->device.fromWave(w);
    if (!IsSoundValid(s)) {
        return;
    }
    SetSoundVolume(s, std::min(1.0f, volume));
    PlaySound(s);
    impl_->tones.push_back(s);
}

void Audio::startMusicJobsForTest() {
    for (int l = 0; l < music::LAYER_COUNT; l++) {
        if (!impl_->music[l].built && !impl_->musicJob[l].valid()) {
            impl_->musicJob[l] = std::async(std::launch::async, synthMusic, l, Impl::kMusicOverlap, &impl_->cancelJobs);
        }
    }
    for (int w = 0; w < music::STING_COUNT; w++) {
        if (impl_->stingData[w].empty() && !impl_->stingJob[w].valid()) {
            impl_->stingJob[w] = std::async(std::launch::async, synthStinger, w, &impl_->cancelJobs);
        }
    }
}

int Audio::pendingMusicJobs() const {
    int n = 0;
    for (const auto& job : impl_->musicJob) {
        if (job.valid()) ++n;
    }
    for (const auto& job : impl_->stingJob) {
        if (job.valid()) ++n;
    }
    return n;
}
