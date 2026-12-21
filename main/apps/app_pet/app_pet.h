/*
 * Pocket pet: a little creature that rolls around the round screen when you
 * tilt the watch, gets dizzy when shaken, naps face-down, startles at claps,
 * listens when you talk and dances to music.
 *
 * Face: TamaFi (MIT). Body physics pattern: FluidBox. See THIRD_PARTY_NOTICES.md.
 */
#pragma once

#include "pet/body.h"
#include "pet/brain.h"
#include "pet/hearing.h"
#include "pet/motion.h"
#include "speech_ear.h"

#include <apps/common/key_manager/key_manager.h>
#include <mooncake.h>
#include <atomic>
#include <memory>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

class AppPet : public mooncake::AppAbility {
public:
    AppPet();

    void onCreate() override;
    void onOpen() override;
    void onRunning() override;
    void onClose() override;

    // Everything the render task needs for one frame (copied under a spinlock).
    struct Frame {
        float x = 233, y = 233, sx = 1, sy = 1, lean = 0, hop = 0;
        uint8_t mood       = 0;
        bool sleeping      = false;
        bool dancing       = false;
        bool spinning      = false;  // full clear + no clip while rotated
        float beatPhase    = 0;
        bool lookActive    = false;
        float lookX = 0, lookY = 0;
        char say[17]       = {};
        uint16_t sayMs     = 0;
        uint32_t saySeq    = 0;
        bool treat         = false;
        float treatX = 0, treatY = 0, treatAlpha = 1;
        bool showStats     = false;
        float fullness = 0, energy = 0, happiness = 0;
        float soundLevel   = 0;
        bool hearing       = false;
    };

private:
    std::unique_ptr<input::KeyManager> _keys;
    std::unique_ptr<pet::Body> _body;
    std::unique_ptr<pet::Body> _treat;
    pet::MotionDetector _motion;
    pet::Brain _brain;

    // --- shared with tasks ---
    portMUX_TYPE _frame_lock = portMUX_INITIALIZER_UNLOCKED;
    Frame _frame;
    std::atomic<bool> _running{false};
    std::atomic<uint32_t> _sound_events{0};
    std::atomic<bool> _hearing{false};
    std::atomic<bool> _music{false};
    std::atomic<float> _beat_phase{0.0f};
    std::atomic<float> _sound_level{0.0f};
    std::atomic<uint32_t> _holdoff_until{0};
    TaskHandle_t _render_task = nullptr, _audio_task = nullptr;
    SemaphoreHandle_t _render_done = nullptr, _audio_done = nullptr;

    // --- main-loop state ---
    int64_t _last_us        = 0;
    int64_t _next_imu_us    = 0;
    int64_t _next_brain_us  = 0;
    int64_t _next_tick_us   = 0;  // onRunning work is throttled to kTickHz
    int64_t _tick_busy_us   = 0;  // CPU spent in onRunning since the last log
    uint32_t _ticks         = 0;
    int64_t _next_tick_log  = 0;
    int64_t _next_save_us   = 0;
    float _hx = 0, _hy = 0;  // high-pass accel (g)
    bool _treat_active      = false;
    uint32_t _treat_spawn_ms = 0;
    bool _touching          = false;
    bool _petting           = false;
    uint32_t _touch_since   = 0;
    int _touch_x = -1, _touch_y = -1;
    uint32_t _next_purr_ms  = 0;
    uint32_t _last_bump_buzz = 0;
    uint32_t _stats_until   = 0;
    uint32_t _next_imu_log  = 0;
    float _last_phase       = 0;
    pet::Output _out;
    SpeechEar _ear;
    // voice-triggered action animations (ms timestamps)
    uint32_t _spin_t0 = 0, _shiver_until = 0, _nod_until = 0, _headshake_until = 0, _wiggle_until = 0,
             _home_until = 0;
    char _say_buf[17]       = {};
    uint16_t _say_ms        = 0;
    uint32_t _say_seq       = 0;

    void startTasks();
    void stopTasks();
    static void renderEntry(void* arg);
    static void audioEntry(void* arg);
    void renderLoop();
    void audioLoop();
    void drawFrame(const Frame& f);

    void tick();  // one onRunning step at kTickHz
    void updateTouch(uint32_t nowMs);
    void spawnTreat(uint32_t nowMs);
    void playVoice(pet::Voice voice, uint32_t ms);
    void doAction(pet::Action action, uint32_t ms);
    void playChirp(pet::Chirp chirp, uint32_t nowMs);
    void loadState();
    void saveState();
    void publishFrame(uint32_t nowMs);
};
