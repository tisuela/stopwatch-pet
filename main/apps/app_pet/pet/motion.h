/*
 * Accelerometer-only gesture detector for the pet.
 *
 * The StopWatch HAL runs the BMI270 in accelerometer-only mode, so TamaFi's
 * gyro-based classifier (mpu.cpp) is adapted here to jerk / high-pass energy /
 * zero-crossing features. Face-down detection follows the debounced approach of
 * claude-desktop-buddy-cardputer. Pure C++: no hardware access.
 */
#pragma once

#include <cstdint>

namespace pet {

enum class MotionEvent : uint8_t {
    None,
    Shake,     // vigorous back-and-forth
    Tap,       // single sharp knock on the case / table
    FaceDown,  // turned face-down and held (sleep)
    FaceUp,    // left the face-down pose
};

struct MotionTuning {
    float shakeThresholdG    = 0.35f;  // |high-pass| needed for a shake swing
    uint8_t shakeSwings      = 3;      // alternating swings inside the window
    uint32_t shakeWindowMs   = 900;
    uint32_t shakeCooldownMs = 1500;

    float tapJerkG          = 0.45f;  // sample-to-sample |a| change for a knock
    float tapQuietG         = 0.40f;  // high-pass allowed after a knock (the case rings briefly)
    uint32_t tapSettleMs    = 120;    // must stay quiet this long after the knock
    uint32_t tapCooldownMs  = 700;

    float faceDownZ         = -0.75f;  // low-passed accelZ (g) when face-down
    float faceUpZ           = -0.30f;
    uint32_t faceDownHoldMs = 1200;
    uint32_t faceUpHoldMs   = 400;
};

class MotionDetector {
public:
    explicit MotionDetector(const MotionTuning& tuning = MotionTuning()) : _t(tuning)
    {
    }

    // Feed one accelerometer sample (g, display-oriented axes) at time nowMs.
    // Returns at most one event per call.
    MotionEvent update(float ax, float ay, float az, uint32_t nowMs);

    bool isFaceDown() const
    {
        return _face_down;
    }
    // Recent movement energy 0..1 (useful for "being carried around" behaviour).
    float activity() const
    {
        return _activity;
    }
    // Peak high-pass magnitude and jerk (g) since the last call; for tuning logs.
    void takePeaks(float& hp, float& jerk)
    {
        hp = _peak_hp, jerk = _peak_jerk;
        _peak_hp = _peak_jerk = 0;
    }
    // Low-passed gravity vector (g), screen axes.
    float gravityX() const
    {
        return _lp_x;
    }
    float gravityY() const
    {
        return _lp_y;
    }
    float gravityZ() const
    {
        return _lp_z;
    }

private:
    MotionTuning _t;
    bool _primed = false;
    float _lp_x = 0, _lp_y = 0, _lp_z = 1;
    float _lp_mag     = 1.0f;
    float _prev_x = 0, _prev_y = 0, _prev_z = 1;
    float _ref_x = 1, _ref_y = 0, _ref_z = 0;  // first swing direction
    float _activity   = 0.0f;
    float _peak_hp = 0, _peak_jerk = 0;
    uint32_t _last_ms = 0;

    // shake
    int8_t _last_swing_sign   = 0;
    uint8_t _swings           = 0;
    uint32_t _first_swing_ms  = 0;
    uint32_t _shake_cool_until = 0;

    // tap
    bool _tap_pending        = false;
    uint32_t _tap_at_ms      = 0;
    uint32_t _tap_cool_until = 0;

    // face down
    bool _face_down          = false;
    uint32_t _pose_since_ms  = 0;
    bool _pose_candidate     = false;
};

}  // namespace pet
