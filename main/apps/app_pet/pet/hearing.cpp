#include "hearing.h"
#include <algorithm>
#include <cmath>

namespace pet {

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void Hearing::holdoff(uint32_t nowMs, uint32_t ms)
{
    const uint32_t until = nowMs + ms;
    if (until > _holdoff_until) _holdoff_until = until;
    _hearing     = false;
    _loud_since  = 0;
    _quiet_since = nowMs;
    _hear_at     = 0;
}

float Hearing::beatPhase(uint32_t nowMs) const
{
    if (!_music || _beat_period_ms == 0 || _onset_count == 0) return 0.0f;
    const uint32_t last = _onsets[(_onset_head + _onsets.size() - 1) % _onsets.size()];
    return std::fmod((nowMs - last) / static_cast<float>(_beat_period_ms), 1.0f);
}

void Hearing::addOnset(uint32_t nowMs)
{
    _onsets[_onset_head] = nowMs;
    _onset_head          = (_onset_head + 1) % _onsets.size();
    if (_onset_count < _onsets.size()) _onset_count++;
}

bool Hearing::evaluateMusic(uint32_t nowMs)
{
    // Collect onsets inside the window, oldest first.
    uint32_t times[12];
    int n = 0;
    for (int i = 0; i < _onset_count; ++i) {
        const uint32_t t = _onsets[(_onset_head + _onsets.size() - _onset_count + i) % _onsets.size()];
        if (nowMs - t <= _t.musicWindowMs) times[n++] = t;
    }
    if (n < _t.musicMinOnsets || n < 2) return false;

    float iois[11] = {};
    int m = 0;
    for (int i = 1; i < n; ++i) iois[m++] = static_cast<float>(times[i] - times[i - 1]);
    std::sort(iois, iois + m);
    const float median = iois[m / 2];
    if (median < 250.0f || median > 1200.0f) return false;  // 50..240 BPM

    float mean = 0, var = 0;
    for (int i = 0; i < m; ++i) mean += iois[i];
    mean /= m;
    for (int i = 0; i < m; ++i) var += (iois[i] - mean) * (iois[i] - mean);
    const float cv = std::sqrt(var / m) / mean;
    if (cv > _t.musicMaxJitter) return false;

    _beat_period_ms = static_cast<uint32_t>(median);
    return true;
}

SoundEvent Hearing::process(const int16_t* pcm, std::size_t count, uint32_t nowMs)
{
    if (count == 0) return SoundEvent::None;

    // --- RMS with slow DC tracking (TamaFi mic.cpp) ---
    if (_warmup < 14) {
        for (std::size_t i = 0; i < count; ++i) _dc += (pcm[i] - _dc) * 0.08f;
        _warmup++;
        return SoundEvent::None;
    }
    double acc = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const float s = static_cast<float>(pcm[i]);
        _dc += (s - _dc) * 0.002f;
        const float x = s - _dc;
        acc += static_cast<double>(x) * x;
    }
    float rms = std::sqrt(static_cast<float>(acc / count)) / 32768.0f;
    rms       = std::min(rms, 1.2f);

    _level += (rms - _level) * 0.4f;
    _peak += (_level - _peak) * (_level > _peak ? 0.55f : 0.08f);
    _valley += (_level - _valley) * (_level < _valley ? 0.55f : 0.08f);
    const float mod = _peak - _valley;

    if (!_calibrated) {
        _cal_sum += _level;
        if (++_cal_n >= 40) {
            _noise      = clampf(_cal_sum / _cal_n, 0.0005f, 0.18f);
            _slow       = _noise;
            _calibrated = true;
        }
        return SoundEvent::None;
    }

    _noise += (_level - _noise) * (_hearing ? 0.008f : 0.018f);
    _noise = clampf(_noise, 0.0005f, 0.2f);
    _slow += (rms - _slow) * 0.03f;

    if (nowMs < _holdoff_until) {
        _hearing     = false;
        _loud_since  = 0;
        _quiet_since = nowMs;
        _hear_at     = 0;
        _prev_block   = rms;
        _prev_raw     = rms;
        _clap_pending = false;
        return SoundEvent::None;
    }

    SoundEvent ev = SoundEvent::None;

    // --- Clap (new): a sharp jump (vs the previous 6 ms block AND the slow average)
    // that decays within ~60 ms. Speech rises too gradually / lasts too long. ---
    if (_clap_pending) {
        _clap_peak = std::max(_clap_peak, rms);
        if (rms < _clap_peak * 0.5f) {
            _clap_pending    = false;
            _clap_cool_until = nowMs + _t.clapCoolMs;
            _last_clap_peak  = _clap_peak;
            _last_clap_bg    = _slow;
            ev               = SoundEvent::Clap;
        } else if (nowMs - _clap_at > 150) {
            _clap_pending = false;  // sustained: not a clap
        }
    } else if (rms > _slow * _t.clapRatio && rms > _noise + _t.clapMinOver && rms > std::min(_prev_raw, _prev_raw2) * 2.5f &&
               nowMs >= _clap_cool_until) {
        _clap_pending = true;
        _clap_peak    = rms;
        _clap_at      = nowMs;
    }
    _prev_raw2 = _prev_raw;
    _prev_raw  = rms;

    // --- Onsets → beat / music (new) ---
    if (rms > _prev_block * _t.onsetRatio && rms > _noise * 2.0f + _t.onsetMinLevel &&
        nowMs - _last_onset_ms >= _t.onsetMinGapMs) {
        _last_onset_ms = nowMs;
        addOnset(nowMs);
    }
    _prev_block = rms * 0.6f + _prev_block * 0.4f;

    const bool music_now = evaluateMusic(nowMs);
    if (music_now) _music_last_ok = nowMs;
    if (ev == SoundEvent::None) {
        if (!_music && music_now) {
            _music = true;
            ev     = SoundEvent::MusicStart;
        } else if (_music && nowMs - _music_last_ok > 2500) {
            _music = false;
            ev     = SoundEvent::MusicStop;
        }
    }

    // --- Hearing with hysteresis (TamaFi mic.cpp, relative thresholds) ---
    const float on  = _noise * _t.onFactor + _t.onOffset;
    const float off = _noise * _t.offFactor + _t.offOffset;
    const bool was  = _hearing;
    if (_level > on && mod > _t.minMod) {
        if (!_loud_since) _loud_since = nowMs;
        _quiet_since = 0;
        if (!_hearing && nowMs - _loud_since > _t.onAfterMs) {
            _hearing = true;
            _hear_at = nowMs;
        }
    } else if (_level < off || mod <= _t.minMod) {
        _loud_since = 0;
        if (!_quiet_since) _quiet_since = nowMs;
        if (_hearing && nowMs - _quiet_since > _t.offAfterMs) _hearing = false;
    }
    if (_hearing && nowMs - _hear_at > _t.rebaseMs) {
        _hearing = false;
        _noise   = clampf(_level, 0.0005f, 0.2f);
    }
    if (ev == SoundEvent::None && was != _hearing) ev = _hearing ? SoundEvent::HeardStart : SoundEvent::HeardStop;

    return ev;
}

}  // namespace pet
