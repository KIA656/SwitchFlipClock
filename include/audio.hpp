#pragma once

#include <SDL.h>

inline constexpr int kTimerSoundCount = 4;

class SoundEngine {
public:
    SoundEngine() = default;
    ~SoundEngine();

    SoundEngine(const SoundEngine&) = delete;
    SoundEngine& operator=(const SoundEngine&) = delete;

    bool init();
    void shutdown();

    void playAlert(int soundIndex);

private:
    SDL_AudioDeviceID deviceId_ = 0;
    int sampleRate_ = 48000;
    int channels_ = 2;
};
