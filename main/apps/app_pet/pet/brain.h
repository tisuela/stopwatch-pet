/*
 * Pet needs + mood selection.
 *
 * Modelled on TamaFi's pet_state (MIT, https://github.com/CiferTech/TamaFi):
 * needs that decay over time, a baseline mood derived from them, and
 * event hooks (petted / heard / shaken / nudged) that trigger timed one-shot
 * reactions. TamaFi's Wi-Fi/BLE "hunting" is dropped; persistence is a small
 * POD the app stores in NVS. Pure C++.
 */
#pragma once

#include <cstdint>

#include "vocab.h"

namespace pet {

// Same order/meaning as TamafiMood so the app can cast directly.
enum class Mood : uint8_t {
    Idle = 0, Happy, Sad, Angry, Surprised, Love, Confused, Bored, Scared, Excited,
    Shy, Laugh, Wink, Dizzy, Cry, Sleep, Listen, Think, Speak, Blink,
};

enum class Chirp : uint8_t { None, Happy, Yum, Startle, Grumble, Yawn, Hello };

enum class Stimulus : uint8_t {
    Shake, Tap, Bump, Clap, Eat, PetStart, PetStop, FaceDown, FaceUp, TreatDropped,
};

struct Stats {
    float fullness  = 70;  // 0 = starving, 100 = stuffed
    float energy    = 80;  // 0 = exhausted
    float happiness = 60;
};

// Persisted in NVS (bump version when the layout changes).
struct SaveData {
    uint8_t version   = 1;
    uint8_t reserved[3] = {};
    Stats stats;
    int64_t savedUnix   = 0;
    uint32_t treatsEaten = 0;
    uint32_t timesPetted = 0;
    uint32_t ageMinutes  = 0;
};

struct Output {
    Mood mood = Mood::Idle;
    const char* say = nullptr;  // non-null once when a new line should be spoken
    uint16_t sayMs  = 0;
    float hop       = 0;        // >0: request a hop of this strength (once)
    Chirp chirp     = Chirp::None;
    uint16_t buzzMs = 0;        // vibration request (once)
    uint8_t buzzStrength = 0;
    bool dance      = false;    // bob to the beat
    bool sleeping   = false;
    Voice voice     = Voice::None;    // creature voice line (once)
    Action action   = Action::None;   // extra action for the app (once)
};

struct Context {
    bool hearing   = false;
    bool music     = false;
    bool touching  = false;
    bool faceDown  = false;
};

class Brain {
public:
    // Call when the app opens (nowMs = monotonic ms) so idle timers start fresh.
    void begin(uint32_t nowMs)
    {
        _last_input     = nowMs;
        _next_idle_line = nowMs + 8000;
    }
    void load(const SaveData& save, int64_t nowUnix);
    SaveData save(int64_t nowUnix) const;

    void stimulus(Stimulus s, uint32_t nowMs, float strength = 1.0f);
    // A phrase from kPhrases was recognized (intent = index into kIntents).
    void heard(uint8_t intent, uint32_t nowMs);
    Output tick(uint32_t nowMs, float dt, const Context& ctx);

    const Stats& stats() const
    {
        return _s;
    }
    bool sleeping() const
    {
        return _sleeping;
    }

private:
    Stats _s;
    uint32_t _treats = 0, _petted = 0;
    float _age_min   = 0;

    bool _sleeping       = false;
    bool _sleep_forced   = false;  // face-down sleep (wakes when turned up)
    uint32_t _sleep_at   = 0;
    uint32_t _last_input = 0;
    uint32_t _next_idle_line = 0;

    // baseline mood hysteresis
    static constexpr uint32_t kBaseHoldMs = 1200;
    Mood _base_mood      = Mood::Idle;
    Mood _base_candidate = Mood::Idle;
    uint32_t _base_since = 0;

    // one-shot reaction
    Mood _react_mood       = Mood::Idle;
    uint32_t _react_until  = 0;
    uint8_t _react_prio    = 0;

    // pending once-only outputs
    const char* _say   = nullptr;
    uint16_t _say_ms   = 0;
    float _hop         = 0;
    Chirp _chirp       = Chirp::None;
    uint16_t _buzz_ms  = 0;
    uint8_t _buzz_str  = 0;

    Voice _voice       = Voice::None;
    Action _action     = Action::None;
    uint32_t _dance_until = 0;      // voice-requested dancing
    uint32_t _sleep_hold_until = 0; // "go to sleep": don't auto-wake before this
    char _line[24]     = {};        // generated speech line (stats answers)

    uint32_t _shake_times[3] = {};
    uint8_t _shake_head      = 0;

    void react(Mood m, uint32_t nowMs, uint16_t ms, uint8_t prio);
    void say(const char* text, uint16_t ms = 1600)
    {
        _say    = text;
        _say_ms = ms;
    }
    void wake(uint32_t nowMs, bool grumpy);
};

}  // namespace pet
