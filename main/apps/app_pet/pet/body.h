/*
 * Bouncy body inside the round screen.
 *
 * Same idea as FluidBox in this repo (low-passed accel = gravity direction,
 * high-pass remainder = the enclosure being shaken), applied to one soft ball.
 * Pure C++; units are screen pixels and seconds.
 */
#pragma once

#include <cstdint>

namespace pet {

struct BodyTuning {
    float gravityPxPerG   = 1500.0f;  // tilt → acceleration
    float shakePxPerG     = 1500.0f;  // high-pass kick when shaken
    float shakeDeadzoneG  = 0.12f;    // ignore wrist wobble below this
    float tiltDeadzoneG   = 0.05f;
    float homeSpring      = 2.2f;     // gentle pull to centre when lying flat
    float damping         = 1.6f;     // per second
    float restitution     = 0.45f;
    float bumpMinSpeed    = 220.0f;   // rim impact speed that counts as a bump
    float squashSpring    = 180.0f;
    float squashDamping   = 14.0f;
};

class Body {
public:
    Body(float arenaCx, float arenaCy, float arenaRadius, float bodyRadius,
         const BodyTuning& tuning = BodyTuning());

    // gx/gy: low-passed gravity (g); hx/hy: high-pass accel (g); returns rim impact speed (px/s, 0 if none).
    float step(float dt, float gx, float gy, float hx, float hy);

    void impulse(float vx, float vy)
    {
        _vx += vx;
        _vy += vy;
    }
    void place(float x, float y)
    {
        _x = x, _y = y, _vx = 0, _vy = 0;
    }
    void hop(float strength);  // little jump "towards the viewer": squash then stretch
    void setHome(bool enabled)
    {
        _home = enabled;
    }

    float x() const
    {
        return _x;
    }
    float y() const
    {
        return _y;
    }
    float vx() const
    {
        return _vx;
    }
    float vy() const
    {
        return _vy;
    }
    float radius() const
    {
        return _r;
    }
    // Render scale factors for squash & stretch (≈1.0 at rest).
    float scaleX() const;
    float scaleY() const;
    float hopLift() const
    {
        return _hop;
    }

private:
    BodyTuning _t;
    float _cx, _cy, _limit, _r;
    float _x, _y, _vx = 0, _vy = 0;
    bool _home = true;
    // squash state: positive = flattened along the impact axis
    float _sq = 0, _sqv = 0;
    bool _sq_horizontal = false;
    float _hop = 0, _hopv = 0;
};

}  // namespace pet
