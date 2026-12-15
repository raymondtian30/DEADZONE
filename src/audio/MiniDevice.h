#pragma once

#include <memory>
#include <cstdint>
#include "miniaudio.h"

namespace mini {
struct Wave {
    uint64_t frameCount{};
    unsigned sampleRate{}, sampleSize{}, channels{};
    void* data{};
};
struct Voice;
using Sound = std::shared_ptr<Voice>;

class Device {
public:
    bool open();
    void close();
    Sound fromWave(const Wave& wave);
    Sound fromFile(const char* path);
    void volume(float value);
private:
    ma_engine engine_{};
};

Wave LoadWave(const char* path, unsigned channels = 0);
bool IsWaveValid(const Wave& w);
void UnloadWave(Wave& w);
bool FileExists(const char* path);
double GetTime();
Sound LoadSoundAlias(const Sound& source);
inline bool IsSoundValid(const Sound& sound) { return bool(sound); }
inline void UnloadSound(Sound& s) { s.reset(); }
inline void UnloadSoundAlias(Sound& s) { s.reset(); }
bool IsSoundPlaying(const Sound& s);
void StopSound(const Sound& s);
bool FadeOut(const Sound& s, unsigned ms);
void PlaySound(const Sound& s);
void SetSoundLooping(const Sound& s, bool looping);
void SetSoundPitch(const Sound& s, float pitch);
void SetSoundPan(const Sound& s, float pan);
void SetSoundVolume(const Sound& s, float volume);
} // namespace mini
