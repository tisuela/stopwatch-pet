#include "body.h"
#include <algorithm>
#include <cmath>

namespace pet {

Body::Body(float arenaCx, float arenaCy, float arenaRadius, float bodyRadius, const BodyTuning& tuning)
    : _t(tuning), _cx(arenaCx), _cy(arenaCy), _limit(arenaRadius - bodyRadius), _r(bodyRadius), _x(arenaCx),
      _y(arenaCy)
{
}

void Body::hop(float strength)
{
    _hopv += 420.0f * strength;
    _sqv -= 9.0f * strength;  // stretch on take-off
}

float Body::step(float dt, float gx, float gy, float hx, float hy)
{
    dt = std::clamp(dt, 0.001f, 0.05f);

    // Accelerometer measures the support force: gravity is the opposite (see FluidBox).
    // Deadzones: a watch on a wrist is never perfectly still.
    const float hm = std::sqrt(hx * hx + hy * hy);
    if (hm < _t.shakeDeadzoneG) {
        hx = hy = 0;
    } else {
        const float k = (hm - _t.shakeDeadzoneG) / hm;
        hx *= k, hy *= k;
    }
    const float gm = std::sqrt(gx * gx + gy * gy);
    const float gxe = gm < _t.tiltDeadzoneG ? 0 : gx * (gm - _t.tiltDeadzoneG) / gm;
    const float gye = gm < _t.tiltDeadzoneG ? 0 : gy * (gm - _t.tiltDeadzoneG) / gm;
    float ax = -gxe * _t.gravityPxPerG - hx * _t.shakePxPerG;
    float ay = -gye * _t.gravityPxPerG - hy * _t.shakePxPerG;

    // When the watch lies flat there is no in-plane gravity; drift home so the pet
    // doesn't park against the rim forever.
    const float tilt = std::sqrt(gx * gx + gy * gy);
    if (_home) {
        const float k = _t.homeSpring * std::max(0.0f, 1.0f - tilt * 4.0f);
        ax -= (_x - _cx) * k;
        ay -= (_y - _cy) * k;
    }

    _vx += ax * dt;
    _vy += ay * dt;
    const float damp = std::exp(-_t.damping * dt);
    _vx *= damp;
    _vy *= damp;
    _x += _vx * dt;
    _y += _vy * dt;

    // Rim collision.
    float impact   = 0;
    const float dx = _x - _cx, dy = _y - _cy;
    const float d  = std::sqrt(dx * dx + dy * dy);
    if (d > _limit && d > 0.001f) {
        const float nx = dx / d, ny = dy / d;
        _x               = _cx + nx * _limit;
        _y               = _cy + ny * _limit;
        const float vn   = _vx * nx + _vy * ny;
        if (vn > 0) {
            _vx -= (1.0f + _t.restitution) * vn * nx;
            _vy -= (1.0f + _t.restitution) * vn * ny;
            // A little tangential friction on contact.
            _vx *= 0.96f;
            _vy *= 0.96f;
            if (vn > _t.bumpMinSpeed * 0.4f) {
                _sq_horizontal = std::fabs(nx) > std::fabs(ny);
                _sqv += std::min(vn / 900.0f, 1.0f) * 14.0f;
            }
            if (vn > _t.bumpMinSpeed) impact = vn;
        }
    }

    // Squash spring.
    const float sqa = -_sq * _t.squashSpring - _sqv * _t.squashDamping;
    _sqv += sqa * dt;
    _sq += _sqv * dt;
    _sq = std::clamp(_sq, -0.35f, 0.45f);

    // Hop: simple ballistic lift that falls back to 0.
    _hopv -= 1800.0f * dt;
    _hop += _hopv * dt;
    if (_hop <= 0) {
        if (_hopv < -150.0f) _sqv += 6.0f;  // landing squash
        _hop  = 0;
        _hopv = 0;
    }

    return impact;
}

float Body::scaleX() const
{
    // Moving fast stretches along the motion; impacts flatten across the impact axis.
    const float speed   = std::sqrt(_vx * _vx + _vy * _vy);
    const float stretch = std::min(speed / 2500.0f, 0.12f);
    const bool movingX  = std::fabs(_vx) > std::fabs(_vy);
    float s             = 1.0f + (movingX ? stretch : -stretch * 0.5f);
    s *= _sq_horizontal ? (1.0f - _sq) : (1.0f + _sq * 0.8f);
    return s;
}

float Body::scaleY() const
{
    const float speed   = std::sqrt(_vx * _vx + _vy * _vy);
    const float stretch = std::min(speed / 2500.0f, 0.12f);
    const bool movingX  = std::fabs(_vx) > std::fabs(_vy);
    float s             = 1.0f + (movingX ? -stretch * 0.5f : stretch);
    s *= _sq_horizontal ? (1.0f + _sq * 0.8f) : (1.0f - _sq);
    return s;
}

}  // namespace pet
