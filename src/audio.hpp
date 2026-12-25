#pragma once
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace naval_audio {
enum class Sound { Hit, Miss, Sunk, Mine, Win, Lose };
inline SDL_AudioDeviceID device = 0;
inline constexpr int Rate = 22050;
inline float masterVolume = 1.0f;
inline void setVolume(float value) { masterVolume = std::clamp(value, 0.0f, 2.0f); }

inline bool init() {
    SDL_AudioSpec want{};
    want.freq = Rate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    device = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (!device) return false;
    SDL_PauseAudioDevice(device, 0);
    return true;
}
inline void tone(std::vector<int16_t>& out, double frequency, double duration,
                 double volume, double slide = 0.0, double phase = 0.0) {
    const int count = static_cast<int>(duration * Rate);
    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / Rate;
        const double envelope = std::exp(-t * (duration > 0.5 ? 5.0 : 11.0));
        const double f = std::max(20.0, frequency + slide * t);
        const double sample = std::sin(phase + 6.283185307179586 * f * t) * volume * envelope;
        const int value = static_cast<int>(sample * 32767.0);
        out.push_back(static_cast<int16_t>(std::clamp(value, -32767, 32767)));
    }
}
inline void play(Sound sound, float pan = 0.0f) {
    if (!device) return;
    std::vector<int16_t> samples;
    switch (sound) {
        case Sound::Hit: tone(samples, 185, .30, .34, -390); break;
        case Sound::Miss: tone(samples, 420, .22, .18, -850); break;
        case Sound::Sunk:
            tone(samples, 105, .72, .34, -90);
            tone(samples, 330, .42, .12, -350, .3);
            break;
        case Sound::Mine:
            tone(samples, 78, .58, .38, -100);
            tone(samples, 31, .52, .20, -42, .7);
            break;
        case Sound::Win:
            for (double f : {523.0, 659.0, 784.0, 1047.0}) tone(samples, f, .22, .20);
            break;
        case Sound::Lose:
            for (double f : {400.0, 300.0, 200.0, 150.0}) tone(samples, f, .24, .20, -25);
            break;
    }
    if (!samples.empty()) {
        const float p = std::clamp(pan, -1.0f, 1.0f);
        const float left = p > 0.0f ? 1.0f - p : 1.0f;
        const float right = p < 0.0f ? 1.0f + p : 1.0f;
        std::vector<int16_t> stereo;
        stereo.reserve(samples.size() * 2);
        for (int16_t sample : samples) {
            stereo.push_back(static_cast<int16_t>(std::clamp(std::tanh(sample * left * masterVolume * 1.7f) * 32767.0f, -32767.0f, 32767.0f)));
            stereo.push_back(static_cast<int16_t>(std::clamp(std::tanh(sample * right * masterVolume * 1.7f) * 32767.0f, -32767.0f, 32767.0f)));
        }
        SDL_QueueAudio(device, stereo.data(), static_cast<Uint32>(stereo.size() * sizeof(int16_t)));
    }
}
inline void shutdown() {
    if (device) { SDL_ClearQueuedAudio(device); SDL_CloseAudioDevice(device); device = 0; }
}
} // namespace naval_audio
