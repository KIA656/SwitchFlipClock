#include "audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

void appendHarmonicTone(std::vector<int16_t>& buf, int sampleRate, int channels,
                        double startSec, double durSec, double freqHz, double amp) {
    const size_t startFrame = static_cast<size_t>(std::max(0.0, startSec) * sampleRate);
    const size_t totalFrames = static_cast<size_t>(std::max(0.01, durSec) * sampleRate);
    const size_t endFrame = startFrame + totalFrames;
    if (buf.size() < endFrame * static_cast<size_t>(channels)) {
        buf.resize(endFrame * static_cast<size_t>(channels), 0);
    }

    const size_t attackFrames = static_cast<size_t>(0.012 * sampleRate);
    for (size_t i = 0; i < totalFrames; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(sampleRate);
        const double envAttack = (i < attackFrames)
            ? static_cast<double>(i) / static_cast<double>(std::max<size_t>(1, attackFrames))
            : 1.0;
        const double envDecay = std::exp(-3.8 * t / std::max(0.05, durSec));
        const double env = envAttack * envDecay;

        const double fundamental = std::sin(kTwoPi * freqHz * t);
        const double secondHarmonic = 0.30 * std::sin(kTwoPi * (freqHz * 2.0) * t);
        const double thirdHarmonic = 0.12 * std::sin(kTwoPi * (freqHz * 3.0) * t);
        const double sampleVal = amp * env * (fundamental + secondHarmonic + thirdHarmonic) * 24000.0;

        for (int ch = 0; ch < channels; ++ch) {
            const size_t idx = (startFrame + i) * static_cast<size_t>(channels) + static_cast<size_t>(ch);
            const double mixed = static_cast<double>(buf[idx]) + sampleVal;
            buf[idx] = static_cast<int16_t>(std::clamp(mixed, -32000.0, 32000.0));
        }
    }
}

} // namespace

SoundEngine::~SoundEngine() {
    shutdown();
}

bool SoundEngine::init() {
    if (deviceId_ != 0) {
        return true;
    }

    SDL_AudioSpec desired;
    SDL_zero(desired);
    desired.freq = 48000;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 1024;
    desired.callback = nullptr;

    SDL_AudioSpec obtained;
    SDL_zero(obtained);
    deviceId_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (deviceId_ == 0) {
        return false;
    }

    sampleRate_ = (obtained.freq > 0) ? obtained.freq : 48000;
    channels_ = (obtained.channels > 0) ? obtained.channels : 2;
    SDL_PauseAudioDevice(deviceId_, 0);
    return true;
}

void SoundEngine::shutdown() {
    if (deviceId_ != 0) {
        SDL_ClearQueuedAudio(deviceId_);
        SDL_CloseAudioDevice(deviceId_);
        deviceId_ = 0;
    }
}

void SoundEngine::playAlert(int soundIndex) {
    if (deviceId_ == 0 || soundIndex == 3) {
        return;
    }

    std::vector<int16_t> pcm;
    switch (soundIndex) {
        case 0:
            // Soft Wind Chime: C5 -> E5 -> G5 -> C6
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.00, 0.55, 523.25, 0.55);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.14, 0.55, 659.25, 0.55);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.28, 0.60, 783.99, 0.55);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.42, 0.85, 1046.50, 0.65);
            break;
        case 1:
            // Crisp Double Desk Bell: two bright strikes
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.00, 0.45, 880.00, 0.60);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.00, 0.35, 1760.00, 0.28);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.24, 0.65, 880.00, 0.65);
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.24, 0.50, 1760.00, 0.30);
            break;
        case 2:
            // Classic Academy 4-note Westminster-inspired cadence
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.00, 0.50, 659.25, 0.55); // E5
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.24, 0.50, 587.33, 0.55); // D5
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.48, 0.50, 523.25, 0.55); // C5
            appendHarmonicTone(pcm, sampleRate_, channels_, 0.72, 0.90, 392.00, 0.60); // G4
            break;
        default:
            return;
    }

    if (!pcm.empty()) {
        SDL_ClearQueuedAudio(deviceId_);
        SDL_QueueAudio(deviceId_, pcm.data(), static_cast<Uint32>(pcm.size() * sizeof(int16_t)));
    }
}
