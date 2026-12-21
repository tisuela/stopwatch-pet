// Fixed make-up gain with a soft limiter, for the speech-recognizer path only.
// The StopWatch mic sits around -35..-47 dBFS for normal talking, well below what ESP-SR
// models are trained on. Linear below the knee; above it, tanh-compressed so loud sounds
// (claps, shouting) saturate smoothly at full scale instead of hard-clipping. Pure C++.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace pet {

class SpeechGain {
public:
    float gain = 6.0f;  // +15.6 dB
    float knee = 0.5f;  // fraction of full scale where limiting starts

    void process(int16_t* pcm, std::size_t count) const
    {
        const float range = 1.0f - knee;
        for (std::size_t i = 0; i < count; ++i) {
            float x       = pcm[i] * (gain / 32768.0f);
            const float a = std::fabs(x);
            if (a > knee) {
                const float y = knee + range * std::tanh((a - knee) / range);
                x             = x < 0 ? -y : y;
            }
            pcm[i] = static_cast<int16_t>(std::lrint(x * 32767.0f));
        }
    }
};

}  // namespace pet
