#include "motion.h"
#include <cmath>

namespace pet {

MotionEvent MotionDetector::update(float ax, float ay, float az, uint32_t nowMs)
{
    const float mag = std::sqrt(ax * ax + ay * ay + az * az);
    if (!_primed) {
        _lp_x = ax, _lp_y = ay, _lp_z = az;
        _lp_mag = mag;
        _prev_x = ax, _prev_y = ay, _prev_z = az;
        _last_ms = _pose_since_ms = nowMs;
        _primed = true;
        return MotionEvent::None;
    }

    const float dt = std::fmax(0.001f, (nowMs - _last_ms) * 0.001f);
    _last_ms       = nowMs;

    // Gravity estimate: ~1.5 Hz low-pass.
    const float k = 1.0f - std::exp(-dt * 2.0f * 3.14159f * 1.5f);
    _lp_x += (ax - _lp_x) * k;
    _lp_y += (ay - _lp_y) * k;
    _lp_z += (az - _lp_z) * k;
    _lp_mag += (mag - _lp_mag) * k;

    // Dynamic (high-pass) acceleration as a vector: a sideways shake barely changes
    // |a| because gravity dominates it, so work per axis.
    const float hx = ax - _lp_x, hy = ay - _lp_y, hz = az - _lp_z;
    const float hpMag = std::sqrt(hx * hx + hy * hy + hz * hz);
    const float jx = ax - _prev_x, jy = ay - _prev_y, jz = az - _prev_z;
    const float jerk  = std::sqrt(jx * jx + jy * jy + jz * jz);
    _prev_x = ax, _prev_y = ay, _prev_z = az;
    _peak_hp   = std::fmax(_peak_hp, hpMag);
    _peak_jerk = std::fmax(_peak_jerk, jerk);

    // Activity envelope (fast attack, slow release).
    const float a = std::fmin(1.0f, hpMag / 1.2f);
    _activity += (a - _activity) * (a > _activity ? 0.5f : 0.02f);

    MotionEvent out = MotionEvent::None;

    // ---- Shake: several alternating high-pass swings within a short window.
    // Swings are classified by direction relative to the first swing of the window.
    if (hpMag > _t.shakeThresholdG) {
        if (_swings == 0 || nowMs - _first_swing_ms > _t.shakeWindowMs) {
            _swings          = 1;
            _first_swing_ms  = nowMs;
            _last_swing_sign = 1;
            _ref_x = hx / hpMag, _ref_y = hy / hpMag, _ref_z = hz / hpMag;
        } else if (const int8_t sign = (hx * _ref_x + hy * _ref_y + hz * _ref_z) > 0 ? 1 : -1;
                   sign != _last_swing_sign) {
            _swings++;
            _last_swing_sign = sign;
        }
        if (_swings >= _t.shakeSwings && nowMs >= _shake_cool_until) {
            _swings           = 0;
            _shake_cool_until = nowMs + _t.shakeCooldownMs;
            _tap_pending      = false;  // a shake is not a tap
            out               = MotionEvent::Shake;
        }
    }

    // ---- Tap: one sharp spike, then quiet for tapSettleMs.
    if (out == MotionEvent::None) {
        if (!_tap_pending && jerk > _t.tapJerkG && nowMs >= _tap_cool_until && nowMs >= _shake_cool_until) {
            _tap_pending = true;
            _tap_at_ms   = nowMs;
        } else if (_tap_pending) {
            const uint32_t since = nowMs - _tap_at_ms;
            if (_swings >= 2 || (since > 40 && hpMag > _t.tapQuietG)) {
                _tap_pending = false;  // ringing on / turned into shaking: not a clean knock
            } else if (since >= _t.tapSettleMs) {
                _tap_pending    = false;
                _tap_cool_until = nowMs + _t.tapCooldownMs;
                out             = MotionEvent::Tap;
            }
        }
    }

    // ---- Face down / up with hysteresis + hold time.
    if (out == MotionEvent::None) {
        const bool want_change = _face_down ? (_lp_z > _t.faceUpZ) : (_lp_z < _t.faceDownZ);
        if (want_change) {
            if (!_pose_candidate) {
                _pose_candidate = true;
                _pose_since_ms  = nowMs;
            }
            const uint32_t hold = _face_down ? _t.faceUpHoldMs : _t.faceDownHoldMs;
            if (nowMs - _pose_since_ms >= hold) {
                _face_down      = !_face_down;
                _pose_candidate = false;
                out             = _face_down ? MotionEvent::FaceDown : MotionEvent::FaceUp;
            }
        } else {
            _pose_candidate = false;
        }
    }

    return out;
}

}  // namespace pet
