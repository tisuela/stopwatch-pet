/*
 * Sound perception for the pet.
 *
 * The "hearing" detector (DC removal, RMS level, peak/valley modulation,
 * self-calibrating noise floor with hysteresis and holdoff) is adapted from
 * TamaFi's mic.cpp (MIT, https://github.com/CiferTech/TamaFi). Absolute
 * thresholds became relative to the noise floor because the StopWatch's ES8311
 * path has a different gain from TamaFi's INMP441. Clap and beat detection are
 * new. Pure C++: feed PCM blocks, read state/events.
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace pet {

enum class SoundEvent : uint8_t {
    None,
    Clap,         // sudden loud transient
    HeardStart,   // sustained sound (voice etc.) began
    HeardStop,
    MusicStart,   // steady rhythmic onsets
    MusicStop,
};

struct HearingTuning {
    float onFactor   = 1.8f;    // hearing turns on at noise*onFactor + onOffset
    float onOffset   = 0.004f;
    float offFactor  = 1.3f;
    float offOffset  = 0.002f;
    float minMod     = 0.003f;  // peak-valley modulation needed (rejects steady hum)
    uint32_t onAfterMs  = 55;
    uint32_t offAfterMs = 550;
    uint32_t rebaseMs   = 2800;  // TamaFi: long steady sound becomes the new floor

    float clapRatio      = 6.0f;    // block RMS vs slow average
    float clapMinOver    = 0.40f;  // above the noise floor; on-device claps peak 0.57-0.82, speech/thumps 0.06-0.42
    uint32_t clapCoolMs  = 700;

    float onsetRatio        = 1.5f;
    float onsetMinLevel     = 0.02f;  // on-device: room noise ~0.005, voice/music 0.05-0.4
    uint32_t onsetMinGapMs  = 240;
    uint8_t musicMinOnsets  = 5;
    uint32_t musicWindowMs  = 4000;
    float musicMaxJitter    = 0.30f;  // coefficient of variation of inter-onset intervals
};

class Hearing {
public:
    explicit Hearing(const HearingTuning& tuning = HearingTuning()) : _t(tuning)
    {
    }

    // Process one block of mono PCM captured at nowMs. Returns at most one event.
    SoundEvent process(const int16_t* pcm, std::size_t count, uint32_t nowMs);

    // Ignore sound for a while (own chirps, wrist thumps). From TamaFi micHoldoff().
    void holdoff(uint32_t nowMs, uint32_t ms);

    bool calibrated() const
    {
        return _calibrated;
    }
    bool hearing() const
    {
        return _hearing;
    }
    bool music() const
    {
        return _music;
    }
    float level() const
    {
        return _level;
    }
    float noiseFloor() const
    {
        return _noise;
    }
    // Beat phase 0..1 when music() is true (0 = on the beat).
    float beatPhase(uint32_t nowMs) const;
    // Loudness of the last detected clap and the slow average at that moment (tuning).
    float lastClapPeak() const
    {
        return _last_clap_peak;
    }
    float lastClapBackground() const
    {
        return _last_clap_bg;
    }
    uint32_t beatPeriodMs() const
    {
        return _beat_period_ms;
    }

private:
    HearingTuning _t;

    // TamaFi-derived envelope state
    float _dc = 0, _level = 0, _noise = 0.01f, _peak = 0, _valley = 0;
    bool _calibrated = false;
    uint8_t _cal_n = 0, _warmup = 0;
    float _cal_sum = 0;
    bool _hearing = false;
    uint32_t _loud_since = 0, _quiet_since = 0, _hear_at = 0, _holdoff_until = 0;

    // clap / onset state
    float _slow = 0;
    uint32_t _clap_cool_until = 0;
    bool _clap_pending = false;
    float _clap_peak = 0, _prev_raw = 0, _prev_raw2 = 0;
    uint32_t _clap_at = 0;
    float _last_clap_peak = 0, _last_clap_bg = 0;
    uint32_t _last_onset_ms   = 0;
    float _prev_block = 0;
    std::array<uint32_t, 12> _onsets = {};
    uint8_t _onset_head = 0, _onset_count = 0;
    bool _music = false;
    uint32_t _beat_period_ms = 500;
    uint32_t _music_last_ok  = 0;

    void addOnset(uint32_t nowMs);
    bool evaluateMusic(uint32_t nowMs);
};

}  // namespace pet
