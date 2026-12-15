// stb_vorbis must precede the implementation to enable miniaudio's Vorbis backend.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wtautological-compare"   // third-party code, warning not ours to fix
#endif
#include "stb_vorbis.c"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#define MINIAUDIO_IMPLEMENTATION
#include "MiniDevice.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <vector>

namespace mini {
struct Voice {
    ma_engine* engine;
    std::shared_ptr<const std::vector<int16_t>> pcm;
    ma_audio_buffer buffer{};
    ma_sound sound{};
    float panGain = 0.6875f; // raylib stereo center gain
    float volume = 1;
    bool initialized = false;
    bool attached = false;

    Voice(ma_engine* owner, std::shared_ptr<const std::vector<int16_t>> data)
        : engine(owner), pcm(std::move(data)) {}
    ~Voice() {
        if (attached) ma_sound_uninit(&sound);
        if (initialized) ma_audio_buffer_uninit(&buffer);
    }
};

static Sound makeVoice(ma_engine* engine, std::shared_ptr<const std::vector<int16_t>> pcm,
                       unsigned channels, unsigned rate) {
    auto voice = std::make_shared<Voice>(engine, std::move(pcm));
    auto config = ma_audio_buffer_config_init(ma_format_s16, channels, voice->pcm->size() / channels,
                                               voice->pcm->data(), nullptr);
    config.sampleRate = rate;
    voice->initialized = ma_audio_buffer_init(&config, &voice->buffer) == MA_SUCCESS;
    if (!voice->initialized) return {};
    voice->attached = ma_sound_init_from_data_source(engine, &voice->buffer, MA_SOUND_FLAG_NO_SPATIALIZATION,
                                                      nullptr, &voice->sound) == MA_SUCCESS;
    if (voice->attached) SetSoundPan(voice, 0);
    return voice->attached ? voice : Sound{};
}

bool Device::open() { return ma_engine_init(nullptr, &engine_) == MA_SUCCESS; }
void Device::close() { ma_engine_uninit(&engine_); }
void Device::volume(float value) { ma_engine_set_volume(&engine_, value); }

bool IsWaveValid(const Wave& w) { return w.data && w.frameCount && w.channels && w.sampleRate; }

Wave LoadWave(const char* path, unsigned channels) {
    auto config = ma_decoder_config_init(ma_format_s16, channels, 0);
    ma_uint64 frames = 0;
    void* data = nullptr;
    if (ma_decode_file(path, &config, &frames, &data) != MA_SUCCESS) return {};
    return {frames, config.sampleRate, 16, config.channels, data};
}
void UnloadWave(Wave& wave) {
    ma_free(wave.data, nullptr);
    wave = {};
}

Sound Device::fromWave(const Wave& wave) {
    if (!IsWaveValid(wave)) return {};
    const auto* data = static_cast<const int16_t*>(wave.data);
    auto pcm = std::make_shared<std::vector<int16_t>>(data, data + wave.frameCount * wave.channels);
    return makeVoice(&engine_, pcm, wave.channels, wave.sampleRate);
}
Sound Device::fromFile(const char* path) {
    auto wave = LoadWave(path);
    auto sound = fromWave(wave);
    UnloadWave(wave);
    return sound;
}
Sound LoadSoundAlias(const Sound& source) {
    if (!source) return {};
    return makeVoice(source->engine, source->pcm, source->buffer.ref.channels, source->buffer.ref.sampleRate);
}
bool IsSoundPlaying(const Sound& s) { return s && ma_sound_is_playing(&s->sound); }
void StopSound(const Sound& s) { if (s) ma_sound_stop(&s->sound); }
bool FadeOut(const Sound& s, unsigned ms) {
    return s && ma_sound_stop_with_fade_in_milliseconds(&s->sound, ms) == MA_SUCCESS;
}
void PlaySound(const Sound& s) {
    if (s) ma_sound_reset_stop_time_and_fade(&s->sound);
    if (s && ma_sound_seek_to_pcm_frame(&s->sound, 0) == MA_SUCCESS) ma_sound_start(&s->sound);
}
void SetSoundPitch(const Sound& s, float pitch) { if (s) ma_sound_set_pitch(&s->sound, pitch); }
void SetSoundPan(const Sound& s, float pan) {
    if (!s) return;
    if (ma_engine_get_channels(s->engine) == 2) {
        // Match the legacy stereo mixer. miniaudio balance attenuates only
        // the quieter side, so put the louder side's gain into the volume.
        const auto gain = [](float x) { return 0.5f * x * (3 - x * x); };
        const float right = (pan + 1) * 0.5f;
        const float l = gain(1 - right), r = gain(right);
        s->panGain = std::max(l, r);
        ma_sound_set_pan(&s->sound, (r - l) / s->panGain);
    } else {
        s->panGain = 1;
    }
    ma_sound_set_volume(&s->sound, s->volume * s->panGain);
}
void SetSoundVolume(const Sound& s, float volume) {
    if (!s) return;
    s->volume = volume;
    ma_sound_set_volume(&s->sound, volume * s->panGain);
}
void SetSoundLooping(const Sound& s, bool looping) {
    if (s) ma_sound_set_looping(&s->sound, looping);
}

bool FileExists(const char* path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}
double GetTime() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace mini
