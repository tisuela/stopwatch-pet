// Streaming mono resampler (e.g. 44100 -> 16000 Hz for ESP-SR): windowed-sinc low-pass
// evaluated at the two input positions around each output instant, then linear
// interpolation between them. Cheap (2 x taps MACs per output sample) and plenty clean
// for speech recognition. Pure C++.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace pet {

class Resampler {
public:
    static constexpr int kTaps = 33;  // odd

    void init(float inRate, float outRate)
    {
        _step = inRate / outRate;
        // Cut off a bit below the output Nyquist.
        const float fc = 0.45f * outRate / inRate;  // normalized to input rate
        float sum      = 0;
        for (int i = 0; i < kTaps; ++i) {
            const float m   = i - (kTaps - 1) / 2.0f;
            const float sn  = (m == 0) ? 2 * fc : std::sin(2 * 3.14159265f * fc * m) / (3.14159265f * m);
            const float win = 0.54f - 0.46f * std::cos(2 * 3.14159265f * i / (kTaps - 1));  // Hamming
            _h[i]           = sn * win;
            sum += _h[i];
        }
        for (float& h : _h) h /= sum;
        _pos = 0;
        _n   = 0;
        for (float& v : _hist) v = 0;
    }

    // Feed `count` input samples; writes up to `outCap` outputs and returns how many.
    std::size_t process(const int16_t* in, std::size_t count, int16_t* out, std::size_t outCap)
    {
        std::size_t produced = 0;
        for (std::size_t i = 0; i < count; ++i) {
            _hist[_n % kHist] = in[i];
            ++_n;
            // Emit every output whose interpolation pair (k, k+1) is now filtered-available:
            // filtering at index j needs inputs up to j + half.
            while (produced < outCap) {
                const double k = std::floor(_pos);
                if (static_cast<int64_t>(k) + 1 + kHalf >= _n) break;
                const float frac = static_cast<float>(_pos - k);
                const float a    = filterAt(static_cast<int64_t>(k));
                const float b    = filterAt(static_cast<int64_t>(k) + 1);
                float v          = a + (b - a) * frac;
                v                = v > 32767.f ? 32767.f : (v < -32768.f ? -32768.f : v);
                out[produced++]  = static_cast<int16_t>(std::lrint(v));
                _pos += _step;
            }
        }
        return produced;
    }

private:
    static constexpr int kHalf = (kTaps - 1) / 2;
    static constexpr int kHist = 64;  // > kTaps + 2
    float _h[kTaps]   = {};
    float _hist[kHist] = {};
    int64_t _n  = 0;    // input samples received
    double _pos = 0;    // next output position, in input samples
    double _step = 1;

    float filterAt(int64_t j) const
    {
        float acc = 0;
        for (int t = 0; t < kTaps; ++t) {
            const int64_t idx = j - kHalf + t;
            if (idx < 0) continue;
            acc += _h[t] * _hist[idx % kHist];
        }
        return acc;
    }
};

}  // namespace pet
