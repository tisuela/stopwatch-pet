/*
 * Pocket pet app for the M5Stack StopWatch.
 *
 *  - main loop (onRunning): keys, touch, IMU → motion events + body physics, brain
 *  - render task (other core): TamaFi face sprite + body, the only code touching face.*
 *  - audio task: mic PCM → pet::Hearing (clap / listening / music)
 */
#include "app_pet.h"
#include "pet/resample.h"
#include "pet/speech_gain.h"

#include <icon_pet.h>
#include <hal/hal.h>
#include <hal/utils/settings/settings.h>
#include <mooncake_log.h>
#include <esp_timer.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <vector>

// face.h pulls in the TamaFi Arduino shims (global min/max templates); keep it last.
#include "pet/face/face.h"

namespace {

constexpr int kScreen        = 466;
constexpr float kCenter      = kScreen / 2.0f;
constexpr float kArenaRadius = 226.0f;
constexpr float kBodyRadius  = 110.0f;  // physics radius ≈ half the eye span
constexpr float kFaceZoom    = 1.35f;  // "Glow" style: 240 px TamaFi sprite → eyes span ~210 px
constexpr float kHaloRadius  = 150.0f;
constexpr float kTreatRadius = 16.0f;
constexpr int kImuHz         = 100;
constexpr int kRenderHz      = 30;
constexpr int kRenderBusyHz  = 10;   // while the speech recognizer has a backlog
constexpr int kTickHz        = 200;  // onRunning: input, physics, brain

// Sine by table lookup, phase in cycles. libm sinf per sample at 44.1 kHz cost ~0.5 s of CPU
// per second of pet voice, on the speech recognizer's core.
float tsin(float cycles)
{
    static float table[1024];
    static bool ready = false;
    if (!ready) {
        for (int i = 0; i < 1024; ++i) table[i] = std::sin(i * 2 * 3.14159265f / 1024);
        ready = true;
    }
    return table[static_cast<int>(cycles * 1024.0f) & 1023];  // & wraps (two's complement)
}
constexpr int kBrainHz       = 20;
constexpr int64_t kSaveEveryUs = 120LL * 1000 * 1000;
constexpr size_t kMicBlock   = 256;  // 5.8 ms @ 44.1 kHz
constexpr const char* kSaveNs  = "pet";
constexpr const char* kSaveKey = "state";

static_assert(static_cast<int>(pet::Mood::Blink) == TAMAFI_MOOD_BLINK, "pet::Mood must mirror TamafiMood");
static_assert(static_cast<int>(pet::Mood::Listen) == TAMAFI_MOOD_LISTEN, "pet::Mood must mirror TamafiMood");

pet::BodyTuning treatTuning()
{
    pet::BodyTuning t;
    t.damping     = 0.9f;
    t.restitution = 0.6f;
    t.homeSpring  = 0.8f;
    return t;
}

uint32_t nowMs()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return lgfx::color565(r, g, b);
}

struct Rgb {
    float r, g, b;
};

// "Glow" style: tint for the eyes and halo per mood (eyes are multiplied towards it).
Rgb moodColor(uint8_t mood, bool sleeping)
{
    if (sleeping) return {90, 110, 170};
    switch (static_cast<pet::Mood>(mood)) {
        case pet::Mood::Love:
        case pet::Mood::Shy:
            return {255, 120, 190};
        case pet::Mood::Angry:
            return {255, 110, 90};
        case pet::Mood::Sad:
        case pet::Mood::Cry:
            return {110, 140, 255};
        case pet::Mood::Excited:
        case pet::Mood::Laugh:
        case pet::Mood::Happy:
        case pet::Mood::Wink:
            return {120, 255, 200};
        case pet::Mood::Scared:
        case pet::Mood::Surprised:
            return {255, 230, 120};
        case pet::Mood::Dizzy:
            return {190, 140, 255};
        case pet::Mood::Bored:
        case pet::Mood::Think:
            return {170, 180, 200};
        default:
            return {140, 210, 255};
    }
}

// Multiply the face sprite towards the tint, in place. LovyanGFX keeps 16-bit sprites
// as byte-swapped RGB565; black (0) stays black, so it remains the transparent key.
void tintSprite(LGFX_Sprite& spr, const Rgb& t)
{
    auto* px     = static_cast<uint16_t*>(spr.getBuffer());
    const int n  = spr.width() * spr.height();
    const int mr = static_cast<int>(256 * (0.55f + 0.45f * t.r / 255.0f));
    const int mg = static_cast<int>(256 * (0.55f + 0.45f * t.g / 255.0f));
    const int mb = static_cast<int>(256 * (0.55f + 0.45f * t.b / 255.0f));
    if (!px) return;
    for (int i = 0; i < n; ++i) {
        uint16_t c = px[i];
        if (!c) continue;
        c       = static_cast<uint16_t>((c >> 8) | (c << 8));
        int r   = ((c >> 11) & 31) * mr >> 8;
        int g   = ((c >> 5) & 63) * mg >> 8;
        int b   = (c & 31) * mb >> 8;
        c       = static_cast<uint16_t>((std::min(r, 31) << 11) | (std::min(g, 63) << 5) | std::min(b, 31));
        px[i]   = static_cast<uint16_t>((c >> 8) | (c << 8));
    }
}

}  // namespace

AppPet::AppPet()
{
    setAppInfo().name = "Pet";
    setAppInfo().icon = const_cast<mcui::render::SurfaceView*>(&stopwatch_assets::icon_pet);
}

void AppPet::onCreate()
{
    mclog::tagInfo(getAppInfo().name, "on create");
}

/* -------------------------------------------------------------------------- */
/*                                  Lifecycle                                 */
/* -------------------------------------------------------------------------- */

void AppPet::onOpen()
{
    mclog::tagInfo(getAppInfo().name, "on open");

    _keys  = std::make_unique<input::KeyManager>();
    _body  = std::make_unique<pet::Body>(kCenter, kCenter, kArenaRadius, kBodyRadius);
    _treat = std::make_unique<pet::Body>(kCenter, kCenter, kArenaRadius, kTreatRadius, treatTuning());
    _motion = pet::MotionDetector();
    _brain  = pet::Brain();
    loadState();
    _brain.begin(nowMs());

    _treat_active = false;
    _touching = _petting = false;
    _stats_until          = nowMs() + 3000;  // show needs briefly on open
    _last_phase           = 0;
    _say_seq              = 0;

    const int64_t now = esp_timer_get_time();
    _last_us = _next_imu_us = _next_brain_us = now;
    _next_save_us                             = now + kSaveEveryUs;

    publishFrame(nowMs());
    if (!_ear.ready()) _ear.begin(xPortGetCoreID());  // loads once; stays loaded while the app is open
    startTasks();
}

void AppPet::onClose()
{
    mclog::tagInfo(getAppInfo().name, "on close");
    stopTasks();
    _ear.end();  // frees the model's PSRAM for other apps
    saveState();
    _keys.reset();
    _body.reset();
    _treat.reset();
    GetHAL().stopVibrate();
    GetHAL().invalidateMooncakeFrame();
}

/* -------------------------------------------------------------------------- */
/*                                  Main loop                                 */
/* -------------------------------------------------------------------------- */

void AppPet::onRunning()
{
    // The main loop calls us every 1 ms on the same core as the speech recognizer; 200 Hz is
    // plenty for input and physics and leaves that core to the recognizer.
    const int64_t tick_start = esp_timer_get_time();
    if (tick_start < _next_tick_us) return;
    _next_tick_us = tick_start + 1000000 / kTickHz;
    tick();
    _tick_busy_us += esp_timer_get_time() - tick_start;
    _ticks++;
    if (tick_start >= _next_tick_log) {
        if (_next_tick_log) {
            mclog::tagInfo("Pet-Tick", "{} ticks, cpu {:.1f}%, speech backlog {} ms", _ticks,
                           _tick_busy_us / 50000.0f, _ear.backlogMs());
        }
        _ticks        = 0;
        _tick_busy_us = 0;
        _next_tick_log = tick_start + 5000000;
    }
}

void AppPet::tick()
{
    auto& hal       = GetHAL();
    const auto key  = _keys ? _keys->update() : input::KeyEvent::None;
    const uint32_t ms = nowMs();

    if (key == input::KeyEvent::GoHome) {
        close();
        return;
    }
    if (key == input::KeyEvent::GoPrevious) spawnTreat(ms);                      // KeyA: treat
    if (key == input::KeyEvent::GoNext) _stats_until = _stats_until > ms ? 0 : ms + 5000;  // KeyB: needs ring

    updateTouch(ms);

    const int64_t now_us = esp_timer_get_time();
    const float dt       = std::clamp((now_us - _last_us) * 1e-6f, 0.0f, 0.05f);
    _last_us             = now_us;

    // ---- IMU → motion events ----
    if (now_us >= _next_imu_us) {
        _next_imu_us = now_us + 1000000 / kImuHz;
        hal.updateImuData();
        const auto imu = hal.getImuData();
        const auto ev  = _motion.update(imu.accelX, imu.accelY, imu.accelZ, ms);
        _hx            = imu.accelX - _motion.gravityX();
        _hy            = imu.accelY - _motion.gravityY();
        if (ms >= _next_imu_log) {  // tuning aid
            _next_imu_log = ms + 250;
            float peak_hp = 0, peak_jerk = 0;
            _motion.takePeaks(peak_hp, peak_jerk);
            mclog::tagInfo("Pet-IMU", "peakHP {:.2f} peakJerk {:.2f} lpZ {:+.2f} act {:.2f} mood {}", peak_hp,
                           peak_jerk, _motion.gravityZ(), _motion.activity(), static_cast<int>(_out.mood));
        }

        switch (ev) {
            case pet::MotionEvent::Shake:
                _brain.stimulus(pet::Stimulus::Shake, ms);
                break;
            case pet::MotionEvent::Tap:
                _brain.stimulus(pet::Stimulus::Tap, ms);
                break;
            case pet::MotionEvent::FaceDown:
                _brain.stimulus(pet::Stimulus::FaceDown, ms);
                break;
            case pet::MotionEvent::FaceUp:
                _brain.stimulus(pet::Stimulus::FaceUp, ms);
                break;
            default:
                break;
        }
        if (ev != pet::MotionEvent::None) {
            mclog::tagInfo(getAppInfo().name, "motion event {}", static_cast<int>(ev));
            // Wrist thumps are loud in the mic: don't count them as sounds.
            _holdoff_until.store(ms + 250);
        }
    }

    // ---- sound events from the audio task ----
    const uint32_t sev = _sound_events.exchange(0);
    if (sev & (1u << static_cast<int>(pet::SoundEvent::Clap))) {
        mclog::tagInfo(getAppInfo().name, "clap");
        _brain.stimulus(pet::Stimulus::Clap, ms);
    }

    // ---- physics ----
    const bool sleeping = _brain.sleeping();
    _body->setHome(!_petting);
    if (ms < _home_until) {  // "come here": roll to the middle
        _body->impulse((kCenter - _body->x()) * 4.0f * dt - _body->vx() * 2.0f * dt,
                       (kCenter - _body->y()) * 4.0f * dt - _body->vy() * 2.0f * dt);
    }
    const float impact = _body->step(dt, _motion.gravityX(), _motion.gravityY(), _hx, _hy);
    if (impact > 0) {
        const float strength = std::min(impact / 900.0f, 1.0f);
        _brain.stimulus(pet::Stimulus::Bump, ms, strength);
        if (ms - _last_bump_buzz > 150) {
            _last_bump_buzz = ms;
            hal.vibrate(static_cast<uint16_t>(12 + 40 * strength), static_cast<uint8_t>(35 + 60 * strength));
        }
    }

    if (_treat_active) {
        _treat->step(dt, _motion.gravityX(), _motion.gravityY(), _hx, _hy);
        // The pet wanders towards food when the watch is flat.
        if (!sleeping) {
            const float dx = _treat->x() - _body->x(), dy = _treat->y() - _body->y();
            const float d  = std::sqrt(dx * dx + dy * dy);
            if (d > 1.0f) _body->impulse(dx / d * 260.0f * dt, dy / d * 260.0f * dt);
            if (d < kBodyRadius * 0.75f) {
                _treat_active = false;
                _brain.stimulus(pet::Stimulus::Eat, ms);
            }
        }
        if (ms - _treat_spawn_ms > 30000) _treat_active = false;  // it rolled away / spoiled
    }

    // ---- brain (20 Hz) ----
    if (now_us >= _next_brain_us) {
        _next_brain_us = now_us + 1000000 / kBrainHz;
        pet::Context ctx;
        ctx.hearing  = _hearing.load();
        ctx.music    = _music.load();
        ctx.touching = _petting;
        ctx.faceDown = _motion.isFaceDown();
        const SpeechEar::Heard heard = _ear.poll();
        if (heard.intent >= 0) _brain.heard(static_cast<uint8_t>(heard.intent), ms);
        _out = _brain.tick(ms, 1.0f / kBrainHz, ctx);

        if (_out.say) {
            std::strncpy(_say_buf, _out.say, sizeof(_say_buf) - 1);
            _say_buf[sizeof(_say_buf) - 1] = 0;
            _say_ms                        = _out.sayMs;
            _say_seq++;
        }
        if (_out.hop > 0) _body->hop(_out.hop);
        if (_out.buzzMs) hal.vibrate(_out.buzzMs, _out.buzzStrength);
        if (_out.voice != pet::Voice::None) {
            playVoice(_out.voice, ms);
        } else if (_out.chirp != pet::Chirp::None) {
            playChirp(_out.chirp, ms);
        }
        if (_out.action != pet::Action::None) doAction(_out.action, ms);

        // Dance: hop on every beat.
        // Dance: hop each time the beat phase wraps around.
        const float phase = _beat_phase.load();
        if (_out.dance && phase < _last_phase - 0.5f) _body->hop(0.35f);
        _last_phase = phase;
    }

    // ---- periodic save ----
    if (now_us >= _next_save_us) {
        _next_save_us = now_us + kSaveEveryUs;
        saveState();
    }

    publishFrame(ms);
}

/* -------------------------------------------------------------------------- */
/*                                Input helpers                               */
/* -------------------------------------------------------------------------- */

void AppPet::updateTouch(uint32_t ms)
{
    const auto tp   = GetHAL().getTouchPoint();
    const bool down = tp.num > 0 && tp.x >= 0 && tp.y >= 0;

    if (down) {
        const float dx    = tp.x - _body->x(), dy = tp.y - _body->y();
        const bool on_pet = dx * dx + dy * dy < (kBodyRadius * 1.25f) * (kBodyRadius * 1.25f);
        if (!_touching) {
            _touch_since = ms;
            if (!on_pet) {
                // Poke empty space: the pet scoots over to look.
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d > 1) _body->impulse(dx / d * 380.0f, dy / d * 380.0f);
            }
        }
        if (on_pet && !_petting && ms - _touch_since > 200) {
            _petting = true;
            _brain.stimulus(pet::Stimulus::PetStart, ms);
        }
        if (_petting) {
            // Hold the pet gently under the finger while stroking.
            _body->impulse(dx * 0.08f, dy * 0.08f);
            if (ms >= _next_purr_ms && !_brain.sleeping()) {
                _next_purr_ms = ms + 380;
                GetHAL().vibrate(28, 22);  // purr
            }
        }
        _touch_x = tp.x;
        _touch_y = tp.y;
    } else {
        if (_petting) _brain.stimulus(pet::Stimulus::PetStop, ms);
        _petting = false;
        _touch_x = _touch_y = -1;
    }
    _touching = down;
}

void AppPet::spawnTreat(uint32_t ms)
{
    // Drop it from "above". The accelerometer reads the support force, so the
    // low-passed (gx, gy) already points to the top of the tilted screen.
    float ux = _motion.gravityX(), uy = _motion.gravityY();
    float n  = std::sqrt(ux * ux + uy * uy);
    if (n < 0.15f) {
        // Lying flat: put it on the far side of the arena from the pet.
        ux = kCenter - _body->x();
        uy = kCenter - _body->y();
        n  = std::sqrt(ux * ux + uy * uy);
        if (n < 1.0f) ux = 0.0f, uy = -1.0f, n = 1.0f;  // pet centred: top of the screen
    }
    const float r = kArenaRadius - kTreatRadius - 4;
    _treat->place(kCenter + ux / n * r, kCenter + uy / n * r);
    _treat_active   = true;
    _treat_spawn_ms = ms;
    _brain.stimulus(pet::Stimulus::TreatDropped, ms);
}

/* -------------------------------------------------------------------------- */
/*                                    Sound                                   */
/* -------------------------------------------------------------------------- */

void AppPet::doAction(pet::Action action, uint32_t ms)
{
    using pet::Action;
    switch (action) {
        case Action::Spin: _spin_t0 = ms; break;
        case Action::Shiver: _shiver_until = ms + 1200; break;
        case Action::Nod: _nod_until = ms + 1200; break;
        case Action::ShakeHead: _headshake_until = ms + 1000; break;
        case Action::Wiggle: _wiggle_until = ms + 1000; break;
        case Action::ComeHome: _home_until = ms + 1800; break;
        case Action::ShowStats: _stats_until = ms + 4000; break;
        case Action::Treat: spawnTreat(ms); break;
        case Action::Hide: {
            const float a = (std::rand() % 360) * 0.01745f;
            _body->impulse(std::cos(a) * 900.0f, std::sin(a) * 900.0f);
            break;
        }
        default: break;  // Hop/BigHop/Dance/Sleep/Wake are handled by Brain outputs
    }
}

// The pet's "voice": babble syllables built from a few harmonics shaped like vowels,
// with a pitch contour per emotion. Tiny and procedural, like the chirps.
void AppPet::playVoice(pet::Voice voice, uint32_t ms)
{
    enum V : uint8_t { A, I, U };
    struct Syl {
        float f0, f1, dur;
        uint8_t vowel;
        float vol, vib, gap;
    };
    auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (std::rand() % 1000) / 1000.0f; };
    std::vector<Syl> syl;
    using pet::Voice;
    switch (voice) {
        case Voice::Hello: syl = {{520, 700, .10f, A, 1, 0, .03f}, {700, 920, .16f, I, 1, 0, 0}}; break;
        case Voice::Happy: syl = {{600, 760, .08f, A, 1, 0, .03f}, {660, 860, .08f, I, 1, 0, .03f}, {720, 960, .12f, A, 1, 0, 0}}; break;
        case Voice::Laugh:
            for (int i = 0; i < 4; ++i) syl.push_back({820 - i * 30.f, 720 - i * 30.f, .06f, I, 1 - i * .12f, 0, .04f});
            break;
        case Voice::Question: syl = {{460, 450, .08f, U, .9f, 0, .03f}, {500, 820, .18f, A, 1, 0, 0}}; break;
        case Voice::Yes: syl = {{620, 720, .08f, I, 1, 0, .03f}, {720, 600, .10f, A, 1, 0, 0}}; break;
        case Voice::No: syl = {{400, 330, .12f, U, 1, 0, .04f}, {340, 390, .12f, U, .9f, 0, 0}}; break;
        case Voice::Sad: syl = {{500, 380, .25f, U, .9f, 4, .05f}, {380, 290, .32f, U, .7f, 4, 0}}; break;
        case Voice::Sleepy: syl = {{520, 300, .60f, A, .8f, 3, 0}}; break;
        case Voice::Excited:
            for (int i = 0; i < 6; ++i) {
                const float f = rnd(780, 1050);
                syl.push_back({f, f * rnd(1.0f, 1.2f), .06f, static_cast<uint8_t>(std::rand() % 3), 1, 0, .025f});
            }
            break;
        case Voice::Love: syl = {{540, 660, .16f, U, .9f, 6, .04f}, {660, 600, .22f, A, .9f, 6, 0}}; break;
        case Voice::Angry: syl = {{230, 180, .30f, A, 1, 18, 0}}; break;
        case Voice::Scared:
            for (int i = 0; i < 3; ++i) syl.push_back({900, 1020, .07f, I, .9f, 30, .03f});
            break;
        case Voice::Proud: syl = {{520, 520, .09f, A, 1, 0, .04f}, {780, 780, .24f, A, 1, 5, 0}}; break;
        case Voice::Sing: {
            const float notes[] = {523, 659, 784, 659, 1047};
            for (float n : notes) syl.push_back({n, n, .14f, A, .9f, 5, .02f});
            break;
        }
        case Voice::Yum: syl = {{520, 460, .09f, U, 1, 0, .05f}, {520, 460, .09f, U, 1, 0, 0}}; break;
        case Voice::Shy: syl = {{720, 780, .07f, I, .5f, 0, .04f}, {780, 720, .07f, I, .5f, 0, 0}}; break;
        default: return;
    }
    // Harmonic amplitudes approximating vowel colour (1st..5th harmonic).
    static constexpr float kVowel[3][5] = {
        {0.55f, 0.50f, 0.35f, 0.18f, 0.08f},  // "a": open, bright
        {0.80f, 0.15f, 0.10f, 0.25f, 0.20f},  // "i": thin with high sparkle
        {0.90f, 0.30f, 0.06f, 0.03f, 0.02f},  // "u": round, dark
    };

    const int64_t synth_t0 = esp_timer_get_time();
    const int sr = GetHAL().getAudioSampleRate();
    std::vector<int16_t> pcm;
    float total_dur = 0;
    for (const auto& s : syl) total_dur += s.dur + s.gap;
    pcm.reserve(static_cast<std::size_t>(total_dur * sr) + syl.size() + 1);
    float phase = 0, total = 0;  // phase in cycles, kept in [0, 1)
    const float jitter = rnd(0.95f, 1.06f);  // never quite the same twice
    for (const auto& s : syl) {
        const int count = static_cast<int>(s.dur * sr);
        const float* h  = kVowel[s.vowel];
        for (int i = 0; i < count; ++i) {
            const float t = static_cast<float>(i) / count;
            float f       = (s.f0 + (s.f1 - s.f0) * t) * jitter;
            if (s.vib) f += tsin(i * 7.0f / sr) * s.vib;
            phase += f / sr;
            if (phase >= 1.0f) phase -= 1.0f;
            float v = 0;
            for (int k = 0; k < 5; ++k) v += h[k] * tsin(phase * (k + 1));
            const float env = std::min(1.0f, std::min(t * 10.0f, (1 - t) * 5.0f));
            pcm.push_back(static_cast<int16_t>(v * env * s.vol * 0.22f * 32767));
        }
        pcm.insert(pcm.end(), static_cast<std::size_t>(s.gap * sr), 0);
        total += s.dur + s.gap;
    }
    _holdoff_until.store(ms + static_cast<uint32_t>(total * 1000) + 300);  // don't hear ourselves
    GetHAL().audioPlay(pcm, true);
    mclog::tagInfo("Pet-Voice", "voice {} ms built in {:.1f} ms", static_cast<int>(total * 1000),
                   (esp_timer_get_time() - synth_t0) / 1000.0f);
}

void AppPet::playChirp(pet::Chirp chirp, uint32_t ms)
{
    struct Note {
        float f0, f1, dur, vib;
    };
    std::vector<Note> notes;
    switch (chirp) {
        case pet::Chirp::Happy:
            notes = {{880, 1320, 0.07f, 0}, {1100, 1650, 0.08f, 0}};
            break;
        case pet::Chirp::Yum:
            notes = {{660, 700, 0.05f, 0}, {880, 920, 0.05f, 0}, {990, 1200, 0.08f, 0}};
            break;
        case pet::Chirp::Startle:
            notes = {{600, 1900, 0.09f, 0}};
            break;
        case pet::Chirp::Grumble:
            notes = {{230, 170, 0.28f, 18}};
            break;
        case pet::Chirp::Yawn:
            notes = {{700, 330, 0.42f, 4}};
            break;
        case pet::Chirp::Hello:
            notes = {{990, 1320, 0.07f, 0}, {1320, 1320, 0.06f, 0}};
            break;
        default:
            return;
    }

    const int sr = GetHAL().getAudioSampleRate();
    std::vector<int16_t> pcm;
    float phase = 0, total = 0;
    for (const auto& n : notes) {
        const int count = static_cast<int>(n.dur * sr);
        for (int i = 0; i < count; ++i) {
            const float t   = static_cast<float>(i) / count;
            const float f   = n.f0 + (n.f1 - n.f0) * t + (n.vib ? tsin(i * n.vib / sr) * 25.0f : 0);
            phase += f / sr;  // cycles
            if (phase >= 1.0f) phase -= 1.0f;
            const float env = std::min(1.0f, std::min(t * 12.0f, (1 - t) * 6.0f));
            // A touch of 2nd harmonic makes it sound less like a test tone.
            const float s = (tsin(phase) * 0.8f + tsin(phase * 2) * 0.2f) * env * 0.32f;
            pcm.push_back(static_cast<int16_t>(s * 32767));
        }
        // short gap between notes
        pcm.insert(pcm.end(), sr / 100, 0);
        total += n.dur + 0.01f;
    }
    _holdoff_until.store(ms + static_cast<uint32_t>(total * 1000) + 250);  // don't hear ourselves
    GetHAL().audioPlay(pcm, true);
}

void AppPet::audioEntry(void* arg)
{
    auto* self = static_cast<AppPet*>(arg);
    self->audioLoop();
    xSemaphoreGive(self->_audio_done);
    vTaskDelete(nullptr);
}

void AppPet::audioLoop()
{
    pet::Hearing hearing;
    std::vector<int16_t> block(kMicBlock);
    pet::Resampler resampler;
    resampler.init(static_cast<float>(GetHAL().getAudioSampleRate()), 16000.0f);
    std::vector<int16_t> sr_block(kMicBlock);
    const pet::SpeechGain sr_gain;  // speech path only; Hearing keeps the raw levels it was tuned on
    bool was_holdoff = false;
    uint32_t applied_holdoff = 0;
    uint32_t next_log        = 0;

    while (_running.load()) {
        if (!GetHAL().audioReadMic(block.data(), block.size())) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        const uint32_t ms = nowMs();
        const uint32_t ho = _holdoff_until.load();
        if (ho != applied_holdoff && ho > ms) {
            hearing.holdoff(ms, ho - ms);
            applied_holdoff = ho;
        }

        // Speech: 16 kHz for MultiNet. While the pet itself is making a sound, feed silence
        // (so it doesn't hear itself) and reset the decoder afterwards.
        const bool in_holdoff = ms < ho;
        const std::size_t n16 = resampler.process(block.data(), block.size(), sr_block.data(), sr_block.size());
        if (in_holdoff) {
            std::fill(sr_block.begin(), sr_block.begin() + n16, 0);
        } else {
            sr_gain.process(sr_block.data(), n16);
        }
        if (was_holdoff && !in_holdoff) _ear.flush();
        was_holdoff = in_holdoff;
        _ear.feed(sr_block.data(), n16);

        const auto ev = hearing.process(block.data(), block.size(), ms);
        if (ev != pet::SoundEvent::None) _sound_events.fetch_or(1u << static_cast<int>(ev));
        if (ev == pet::SoundEvent::Clap) {
            mclog::tagInfo("Pet-Ear", "CLAP peak {:.3f} background {:.4f} floor {:.4f}", hearing.lastClapPeak(),
                           hearing.lastClapBackground(), hearing.noiseFloor());
        }
        _hearing.store(hearing.hearing());
        _music.store(hearing.music());
        _beat_phase.store(hearing.beatPhase(ms));
        _sound_level.store(hearing.level());

        if (ms >= next_log) {  // tuning aid: idf.py monitor
            next_log = ms + 2000;
            mclog::tagInfo("Pet-Ear", "level {:.4f} floor {:.4f} hearing {} music {} bpm {}", hearing.level(),
                           hearing.noiseFloor(), hearing.hearing(), hearing.music(),
                           hearing.music() ? 60000 / std::max<uint32_t>(1, hearing.beatPeriodMs()) : 0);
        }
        taskYIELD();
    }
}

/* -------------------------------------------------------------------------- */
/*                                  Rendering                                 */
/* -------------------------------------------------------------------------- */

void AppPet::publishFrame(uint32_t ms)
{
    Frame f;
    if (_body) {
        f.x    = _body->x();
        f.y    = _body->y();
        f.sx   = _body->scaleX();
        f.sy   = _body->scaleY();
        f.lean = std::clamp(_body->vx() / 45.0f, -10.0f, 10.0f);
        f.hop  = _body->hopLift();
    }
    // Voice-triggered animations layered on top of the physics.
    if (_spin_t0 && ms - _spin_t0 < 800) {
        const float t = (ms - _spin_t0) / 800.0f;
        f.lean += 360.0f * (t * t * (3 - 2 * t));  // eased full turn
        f.spinning = true;
    }
    if (ms < _shiver_until) f.x += ((ms / 30) % 2 ? 3.0f : -3.0f);
    if (ms < _nod_until) f.y += std::sin((_nod_until - ms) * 0.0157f) * 10.0f;  // ~2.5 nods/s
    if (ms < _headshake_until) f.lean += std::sin((_headshake_until - ms) * 0.0189f) * 12.0f;
    if (ms < _wiggle_until) {
        const float w = std::sin((_wiggle_until - ms) * 0.025f) * 0.07f;
        f.sx *= 1 + w, f.sy *= 1 - w;
    }
    f.mood      = static_cast<uint8_t>(_out.mood);
    f.sleeping  = _out.sleeping;
    f.dancing   = _out.dance;
    f.beatPhase = _beat_phase.load();
    f.hearing   = _hearing.load();
    f.soundLevel = _sound_level.load();

    // Where should the eyes look? (TamaFi gaze range is about ±22 x ±16 px)
    float tx = 0, ty = 0;
    bool look = false;
    if (_treat_active && _treat) {
        tx = _treat->x() - f.x, ty = _treat->y() - f.y, look = true;
    } else if (_touch_x >= 0) {
        tx = _touch_x - f.x, ty = _touch_y - f.y, look = true;
    } else if (_body) {
        const float sp = std::sqrt(_body->vx() * _body->vx() + _body->vy() * _body->vy());
        if (sp > 60) tx = _body->vx(), ty = _body->vy(), look = true;
    }
    if (look) {
        const float n = std::max(1.0f, std::sqrt(tx * tx + ty * ty));
        f.lookActive  = true;
        f.lookX       = tx / n * 20.0f;
        f.lookY       = ty / n * 14.0f;
    }

    std::memcpy(f.say, _say_buf, sizeof(f.say));
    f.sayMs  = _say_ms;
    f.saySeq = _say_seq;

    f.treat = _treat_active;
    if (_treat_active && _treat) {
        f.treatX     = _treat->x();
        f.treatY     = _treat->y();
        const uint32_t age = ms - _treat_spawn_ms;
        f.treatAlpha = age > 25000 ? std::max(0.0f, 1.0f - (age - 25000) / 5000.0f) : 1.0f;
    }
    f.showStats = ms < _stats_until;
    const auto& s = _brain.stats();
    f.fullness  = s.fullness;
    f.energy    = s.energy;
    f.happiness = s.happiness;

    portENTER_CRITICAL(&_frame_lock);
    _frame = f;
    portEXIT_CRITICAL(&_frame_lock);
}

void AppPet::renderEntry(void* arg)
{
    auto* self = static_cast<AppPet*>(arg);
    self->renderLoop();
    xSemaphoreGive(self->_render_done);
    vTaskDelete(nullptr);
}

void AppPet::renderLoop()
{
    auto& hal     = GetHAL();
    auto& display = hal.getDisplay();

    hal.beginDisplayFrame();
    faceInit(display);
    faceSetMood(TAMAFI_MOOD_BLINK);  // skips TamaFi's ASCII boot animation
    display.fillScreen(TFT_BLACK);
    hal.presentDisplayFrame();

    uint8_t mood     = 255;
    uint32_t say_seq = 0;
    bool looking     = false;
    const int64_t period      = 1000000 / kRenderHz;
    const int64_t busy_period = 1000000 / kRenderBusyHz;
    int64_t next         = esp_timer_get_time();
    int64_t next_log     = next + 2000000;
    int frames           = 0;
    int64_t us_face = 0, us_wait = 0, us_draw = 0, us_push = 0;

    while (_running.load()) {
        const int64_t now = esp_timer_get_time();
        if (now < next) {
            vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS((next - now) / 1000)));
            continue;
        }
        // Rendering competes with the recognizer for PSRAM bandwidth: ease off while it catches up.
        next = now + (_ear.backlogMs() > 250 ? busy_period : period);

        Frame f;
        portENTER_CRITICAL(&_frame_lock);
        f = _frame;
        portEXIT_CRITICAL(&_frame_lock);

        // Apply brain → face (TamaFi API is single-threaded: only called here).
        if (f.mood != mood) {
            mood = f.mood;
            faceSetMood(static_cast<TamafiMood>(mood));
        }
        if (f.saySeq != say_seq) {
            say_seq = f.saySeq;
            if (f.say[0]) faceSay(f.say, f.sayMs);
        }
        if (f.lookActive) {
            faceSetLook(f.lookX, f.lookY);
            looking = true;
        } else if (looking) {
            faceClearLook();
            looking = false;
        }
        const int64_t t0 = esp_timer_get_time();
        faceTick(false);  // advance + rasterise into the face sprite; we composite it ourselves
        if (auto* spr = faceSprite()) tintSprite(*spr, moodColor(f.mood, f.sleeping));
        const int64_t t1 = esp_timer_get_time();
        hal.beginDisplayFrame();
        const int64_t t2 = esp_timer_get_time();
        drawFrame(f);
        const int64_t t3 = esp_timer_get_time();
        hal.presentDisplayFrame();
        const int64_t t4 = esp_timer_get_time();
        us_face += t1 - t0, us_wait += t2 - t1, us_draw += t3 - t2, us_push += t4 - t3;
        frames++;
        if (now >= next_log) {
            const int n = std::max(1, frames);
            mclog::tagInfo("Pet-Render", "fps {} ms: face {:.1f} wait {:.1f} draw {:.1f} push {:.1f} | mood {} sleeping {}",
                           frames / 2, us_face / 1000.0f / n, us_wait / 1000.0f / n, us_draw / 1000.0f / n,
                           us_push / 1000.0f / n, static_cast<int>(mood), f.sleeping);
            frames   = 0;
            us_face = us_wait = us_draw = us_push = 0;
            next_log = now + 2000000;
        }
        vTaskDelay(1);
    }

    faceShutdown();
}

void AppPet::drawFrame(const Frame& f)
{
    auto& d = GetHAL().getDisplay();

    float bob = 0;
    if (f.dancing) bob = -std::sin(f.beatPhase * 3.14159f) * 12.0f;
    const float cx   = f.x;
    const float cy   = f.y - f.hop * 0.35f + bob;
    const float lift = 1.0f + f.hop / 600.0f;

    // Clear only what changed: the framebuffer lives in PSRAM and a full-screen clear
    // every frame costs a big chunk of the frame budget. Rim overlays force a full clear.
    struct Box {
        int x0, y0, x1, y1;
    };
    static Box prev       = {0, 0, kScreen, kScreen};
    static bool prev_full = true;
    const float ext       = std::max(kHaloRadius, 120.0f * kFaceZoom * 1.08f) * lift * std::max(f.sx, f.sy) + 6;
    const Box cur         = {std::max(0, static_cast<int>(cx - ext)), std::max(0, static_cast<int>(cy - ext)),
                             std::min(kScreen, static_cast<int>(cx + ext) + 1), std::min(kScreen, static_cast<int>(cy + ext) + 1)};
    const bool full       = f.showStats || f.treat || f.hearing || f.spinning;
    if (full || prev_full) {
        d.fillScreen(TFT_BLACK);
    } else {
        const int x0 = std::min(prev.x0, cur.x0), y0 = std::min(prev.y0, cur.y0);
        const int x1 = std::max(prev.x1, cur.x1), y1 = std::max(prev.y1, cur.y1);
        d.fillRect(x0, y0, x1 - x0, y1 - y0, TFT_BLACK);
    }
    prev      = cur;
    prev_full = full;

    // Arena rim.
    d.drawCircle(kCenter, kCenter, kArenaRadius + 3, rgb(28, 34, 44));

    // Needs ring (KeyB): fullness / energy / happiness as three 100° arcs.
    if (f.showStats) {
        struct Gauge {
            float value;
            uint16_t on, off;
            float start;
        };
        const Gauge gauges[3] = {
            {f.fullness, rgb(255, 150, 40), rgb(50, 30, 10), 130},
            {f.energy, rgb(150, 230, 60), rgb(30, 45, 12), 250},
            {f.happiness, rgb(255, 90, 170), rgb(50, 18, 34), 10},
        };
        for (const auto& g : gauges) {
            const float span = 100.0f;
            d.fillArc(kCenter, kCenter, 218, 228, g.start, g.start + span, g.off);
            if (g.value > 0.5f) d.fillArc(kCenter, kCenter, 218, 228, g.start, g.start + span * g.value / 100.0f, g.on);
        }
        d.setTextDatum(textdatum_t::middle_center);
        d.setTextColor(rgb(180, 180, 190));
        d.setTextSize(1);
        d.drawString("food", kCenter + std::cos(180 * 0.01745f) * 196, kCenter + std::sin(180 * 0.01745f) * 196);
        d.drawString("energy", kCenter + std::cos(300 * 0.01745f) * 196, kCenter + std::sin(300 * 0.01745f) * 196);
        d.drawString("joy", kCenter + std::cos(60 * 0.01745f) * 196, kCenter + std::sin(60 * 0.01745f) * 196);
    } else if (f.hearing) {
        // Little "listening" pulse at the rim.
        const float lv = std::min(1.0f, f.soundLevel * 40.0f);
        d.fillArc(kCenter, kCenter, 222, 222 + 2 + static_cast<int>(lv * 5), 250, 290, rgb(80, 160, 200));
    }

    // Treat.
    if (f.treat) {
        const uint8_t a = static_cast<uint8_t>(255 * f.treatAlpha);
        d.fillCircle(f.treatX, f.treatY, kTreatRadius, rgb(a * 0.85f, a * 0.55f, a * 0.2f));
        d.fillCircle(f.treatX - 5, f.treatY - 4, 3, rgb(a * 0.35f, a * 0.2f, a * 0.08f));
        d.fillCircle(f.treatX + 6, f.treatY + 2, 2, rgb(a * 0.35f, a * 0.2f, a * 0.08f));
        d.fillCircle(f.treatX - 1, f.treatY + 7, 2, rgb(a * 0.35f, a * 0.2f, a * 0.08f));
    }

    // Halo: soft radial glow in the (smoothed) mood colour, drawn as concentric discs.
    static Rgb col = {140, 210, 255};
    const Rgb target = moodColor(f.mood, f.sleeping);
    col.r += (target.r - col.r) * 0.10f;
    col.g += (target.g - col.g) * 0.10f;
    col.b += (target.b - col.b) * 0.10f;

    const float strength = f.sleeping ? 0.12f : 0.26f;
    constexpr int kRings = 3;
    for (int i = 0; i < kRings; ++i) {
        const float u = static_cast<float>(i) / kRings;  // 0 = outermost ring
        const float r = kHaloRadius * (1.0f - u) * lift;
        const float k = strength * u * u;
        d.fillEllipse(cx, cy, r * f.sx, r * f.sy, rgb(col.r * k, col.g * k, col.b * k));
    }

    // Face: tinted TamaFi sprite, black = transparent, following the squash.
    if (auto* face = faceSprite()) {
        // TamaFi draws within about x ±115, y -102..+114 of the sprite centre (love heart on top,
        // speech bubble at the bottom): clip the affine blit to that instead of the full 240x240.
        const float zx = kFaceZoom * f.sx * lift, zy = kFaceZoom * f.sy * lift;
        if (!f.spinning) {
            d.setClipRect(static_cast<int>(cx - 115 * zx), static_cast<int>(cy - 102 * zy), static_cast<int>(230 * zx),
                          static_cast<int>(216 * zy));
        }
        face->pushRotateZoom(&d, cx, cy, f.lean, zx, zy, TFT_BLACK);
        d.clearClipRect();
    }
}

void AppPet::startTasks()
{
    _running.store(true);
    _render_done = xSemaphoreCreateBinary();
    _audio_done  = xSemaphoreCreateBinary();

    const BaseType_t app_core   = xPortGetCoreID();
    const BaseType_t other_core = app_core == 0 ? 1 : 0;
    if (xTaskCreatePinnedToCore(renderEntry, "pet-render", 8192, this, 1, &_render_task, other_core) != pdPASS) {
        _render_task = nullptr;
        mclog::tagError(getAppInfo().name, "render task failed");
    }
    if (xTaskCreatePinnedToCore(audioEntry, "pet-audio", 4096, this, 2, &_audio_task, app_core) != pdPASS) {
        _audio_task = nullptr;
        mclog::tagError(getAppInfo().name, "audio task failed");
    }
}

void AppPet::stopTasks()
{
    _running.store(false);
    if (_render_task && _render_done) xSemaphoreTake(_render_done, portMAX_DELAY);
    if (_audio_task && _audio_done) xSemaphoreTake(_audio_done, portMAX_DELAY);
    _render_task = _audio_task = nullptr;
    if (_render_done) vSemaphoreDelete(_render_done);
    if (_audio_done) vSemaphoreDelete(_audio_done);
    _render_done = _audio_done = nullptr;
}

/* -------------------------------------------------------------------------- */
/*                                 Persistence                                */
/* -------------------------------------------------------------------------- */

void AppPet::loadState()
{
    Settings settings(kSaveNs, false);
    pet::SaveData data;
    size_t len = sizeof(data);
    if (settings.GetBlob(kSaveKey, &data, &len) == ESP_OK && len == sizeof(data)) {
        _brain.load(data, static_cast<int64_t>(time(nullptr)));
        const auto& s = _brain.stats();
        mclog::tagInfo(getAppInfo().name, "loaded: food {:.0f} energy {:.0f} joy {:.0f}", s.fullness, s.energy,
                       s.happiness);
    } else {
        mclog::tagInfo(getAppInfo().name, "new pet");
    }
}

void AppPet::saveState()
{
    const pet::SaveData data = _brain.save(static_cast<int64_t>(time(nullptr)));
    Settings settings(kSaveNs, true);
    settings.SetBlob(kSaveKey, &data, sizeof(data));
}
