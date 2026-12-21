#include "brain.h"
#include <algorithm>
#include <cstdlib>

namespace pet {

static float clamp100(float v)
{
    return std::clamp(v, 0.0f, 100.0f);
}

void Brain::load(const SaveData& save, int64_t nowUnix)
{
    if (save.version != 1) return;  // keep defaults
    _s       = save.stats;
    _treats  = save.treatsEaten;
    _petted  = save.timesPetted;
    _age_min = static_cast<float>(save.ageMinutes);

    // Time away (TamaFi-style "it lived while you were gone"), capped at 3 days.
    // Only trust the clock if both stamps look like real dates (RTC may be unset).
    constexpr int64_t kSane = 1700000000;  // Nov 2023
    if (save.savedUnix > kSane && nowUnix > save.savedUnix) {
        const float hours = std::min<int64_t>(nowUnix - save.savedUnix, 3 * 24 * 3600) / 3600.0f;
        _s.fullness  = clamp100(_s.fullness - hours * 8.0f);
        _s.happiness = clamp100(_s.happiness - hours * 4.0f);
        _s.energy    = clamp100(_s.energy + hours * 20.0f);  // it napped
        _age_min += hours * 60.0f;
    }
    _s.fullness  = clamp100(_s.fullness);
    _s.energy    = clamp100(_s.energy);
    _s.happiness = clamp100(_s.happiness);
}

SaveData Brain::save(int64_t nowUnix) const
{
    SaveData d;
    d.stats       = _s;
    d.savedUnix   = nowUnix;
    d.treatsEaten = _treats;
    d.timesPetted = _petted;
    d.ageMinutes  = static_cast<uint32_t>(_age_min);
    return d;
}

void Brain::react(Mood m, uint32_t nowMs, uint16_t ms, uint8_t prio)
{
    if (nowMs < _react_until && prio < _react_prio) return;
    _react_mood  = m;
    _react_until = nowMs + ms;
    _react_prio  = prio;
}

void Brain::wake(uint32_t nowMs, bool grumpy)
{
    if (!_sleeping) return;
    _sleeping     = false;
    _sleep_forced = false;
    if (grumpy) {
        react(Mood::Angry, nowMs, 1400, 3);
        say("zz.. hey!");
        _chirp = Chirp::Grumble;
    } else {
        react(Mood::Blink, nowMs, 900, 2);
        say(nowMs - _sleep_at > 8000 ? "good morning" : "hm?");
        _chirp = Chirp::Hello;
    }
}

void Brain::stimulus(Stimulus s, uint32_t nowMs, float strength)
{
    if (s != Stimulus::FaceDown && s != Stimulus::PetStop) _last_input = nowMs;

    switch (s) {
        case Stimulus::Shake: {
            if (_sleeping && !_sleep_forced) wake(nowMs, true);
            _shake_times[_shake_head] = nowMs;
            _shake_head               = (_shake_head + 1) % 3;
            const bool spree          = _shake_times[_shake_head] != 0 && nowMs - _shake_times[_shake_head] < 20000;
            _s.happiness              = clamp100(_s.happiness - (spree ? 6.0f : 2.0f));
            _s.energy                 = clamp100(_s.energy - 1.5f);
            if (spree) {
                react(Mood::Angry, nowMs, 2200, 4);
                say("stop that!");
                _chirp = Chirp::Grumble;
            } else {
                react(Mood::Dizzy, nowMs, 2400, 3);
                say("whoaa~");
            }
            break;
        }
        case Stimulus::Tap:
            if (_sleeping && !_sleep_forced) {
                wake(nowMs, false);
                break;
            }
            react(Mood::Confused, nowMs, 1300, 2);
            say("?", 900);
            _hop = 0.7f;
            _s.happiness = clamp100(_s.happiness + 1.0f);
            break;
        case Stimulus::Bump:
            if (_sleeping) break;
            if (strength > 0.85f) react(Mood::Surprised, nowMs, 700, 1);
            break;
        case Stimulus::Clap:
            if (_sleeping && !_sleep_forced) {
                wake(nowMs, true);
                break;
            }
            if (_sleeping) break;
            react(Mood::Scared, nowMs, 1500, 3);
            say("!", 800);
            _hop     = 1.0f;
            _chirp   = Chirp::Startle;
            _buzz_ms = 60;
            _buzz_str = 60;
            break;
        case Stimulus::Eat:
            _treats++;
            if (_s.fullness > 92) {
                react(Mood::Shy, nowMs, 1600, 3);
                say("so full...");
                _s.fullness = clamp100(_s.fullness + 3);
            } else {
                react(Mood::Laugh, nowMs, 1600, 3);
                say("yum!");
                _chirp       = Chirp::Yum;
                _s.fullness  = clamp100(_s.fullness + 22);
                _s.happiness = clamp100(_s.happiness + 5);
                _hop         = 0.5f;
            }
            _buzz_ms  = 40;
            _buzz_str = 50;
            break;
        case Stimulus::TreatDropped:
            if (_sleeping && !_sleep_forced) wake(nowMs, false);
            if (!_sleeping) {
                react(Mood::Excited, nowMs, 900, 1);
                say("food?!", 900);
            }
            break;
        case Stimulus::PetStart:
            if (_sleeping && !_sleep_forced) break;  // let it sleep while you stroke it
            _petted++;
            break;
        case Stimulus::PetStop:
            if (!_sleeping) {
                react(Mood::Happy, nowMs, 1800, 2);
                _chirp = Chirp::Happy;
            }
            break;
        case Stimulus::FaceDown:
            if (!_sleeping) {
                _sleeping     = true;
                _sleep_forced = true;
                _sleep_at     = nowMs;
                _chirp        = Chirp::Yawn;
            }
            break;
        case Stimulus::FaceUp:
            if (_sleeping && _sleep_forced) wake(nowMs, false);
            break;
    }
}

Output Brain::tick(uint32_t nowMs, float dt, const Context& ctx)
{
    dt = std::clamp(dt, 0.0f, 1.0f);
    const float mins = dt / 60.0f;
    _age_min += mins;

    // ---- needs drift (per minute while the app is open) ----
    _s.fullness = clamp100(_s.fullness - 0.6f * mins);
    if (_sleeping) {
        _s.energy = clamp100(_s.energy + 4.0f * mins);
    } else {
        _s.energy = clamp100(_s.energy - 0.4f * mins - (ctx.music ? 0.6f * mins : 0));
    }
    if (ctx.touching && !_sleeping) _s.happiness = clamp100(_s.happiness + 8.0f * dt);
    if (ctx.music && !_sleeping) _s.happiness = clamp100(_s.happiness + 2.0f * mins);
    if (nowMs - _last_input > 60000) _s.happiness = clamp100(_s.happiness - 0.5f * mins);  // lonely

    // ---- falling asleep / waking by itself ----
    if (!_sleeping && _s.energy < 15 && nowMs - _last_input > 20000 && !ctx.hearing && !ctx.music) {
        _sleeping = true;
        _sleep_at = nowMs;
        _chirp    = Chirp::Yawn;
        say("so sleepy..");
    }
    if (_sleeping && !_sleep_forced && _s.energy > 70) wake(nowMs, false);

    // ---- choose mood ----
    Output out;
    out.sleeping = _sleeping;
    out.dance    = ctx.music && !_sleeping;

    // Baseline (non-reaction) mood, with hysteresis so flickery inputs like
    // "hearing" don't restart the face animation several times a second.
    Mood base;
    if (_sleeping) {
        base = Mood::Sleep;
    } else if (ctx.touching) {
        base = Mood::Love;
    } else if (ctx.music) {
        base = Mood::Excited;
    } else if (ctx.hearing) {
        base = Mood::Listen;
    } else if (_s.fullness < 25) {
        base = (_s.fullness < 10) ? Mood::Cry : Mood::Sad;
    } else if (_s.energy < 25) {
        base = Mood::Bored;
    } else if (nowMs - _last_input > 45000) {
        base = ((nowMs / 9000) % 2) ? Mood::Think : Mood::Bored;
    } else if (_s.happiness > 75) {
        base = ((nowMs / 7000) % 5 == 0) ? Mood::Wink : Mood::Happy;
    } else {
        base = Mood::Idle;
    }
    if (base != _base_candidate) {
        _base_candidate = base;
        _base_since     = nowMs;
    }
    const bool urgent = base == Mood::Sleep || base == Mood::Love;  // respond to touch / sleep at once
    if (base != _base_mood && (urgent || nowMs - _base_since >= kBaseHoldMs)) _base_mood = base;

    out.mood = (nowMs < _react_until) ? _react_mood : _base_mood;

    // ---- occasional idle lines about needs ----
    if (!_sleeping && nowMs >= _next_idle_line && nowMs >= _react_until && !_say) {
        _next_idle_line = nowMs + 18000 + (std::rand() % 12000);
        if (_s.fullness < 25) {
            say("hungry...", 1800);
        } else if (_s.energy < 25) {
            say("*yawn*", 1400);
            _chirp = Chirp::Yawn;
        } else if (nowMs - _last_input > 45000) {
            say("play with me?", 1800);
        }
    }

    out.say          = _say;
    out.sayMs        = _say_ms;
    out.hop          = _hop;
    out.chirp        = _chirp;
    out.buzzMs       = _buzz_ms;
    out.buzzStrength = _buzz_str;
    _say             = nullptr;
    _hop             = 0;
    _chirp           = Chirp::None;
    _buzz_ms         = 0;
    return out;
}

}  // namespace pet
