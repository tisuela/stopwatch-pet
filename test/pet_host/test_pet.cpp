// Host-side tests for the pet's hardware-free modules (motion, hearing, body, brain).
// Build & run: test/pet_host/run.sh
#include "../../main/apps/app_pet/pet/body.h"
#include "../../main/apps/app_pet/pet/brain.h"
#include "../../main/apps/app_pet/pet/hearing.h"
#include "../../main/apps/app_pet/pet/motion.h"
#include "../../main/apps/app_pet/pet/resample.h"
#include "../../main/apps/app_pet/pet/speech_gain.h"
#include "../../main/apps/app_pet/pet/vocab.h"

#include <cctype>
#include <cstring>
#include <set>
#include <string>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

static int g_fail = 0;
#define CHECK(cond, ...)                                  \
    do {                                                  \
        if (cond) {                                       \
            std::printf("  ok   " __VA_ARGS__);           \
        } else {                                          \
            std::printf("  FAIL " __VA_ARGS__);           \
            g_fail++;                                     \
        }                                                 \
        std::printf("\n");                                \
    } while (0)

using namespace pet;

/* --------------------------------- motion --------------------------------- */
static std::vector<MotionEvent> runMotion(MotionDetector& m, uint32_t& t, int ms,
                                          float (*fx)(float), float (*fy)(float), float (*fz)(float))
{
    std::vector<MotionEvent> evs;
    std::mt19937 rng(1);
    std::normal_distribution<float> noise(0, 0.01f);
    for (int i = 0; i < ms / 10; ++i, t += 10) {
        const float s = i * 0.01f;
        auto e        = m.update(fx(s) + noise(rng), fy(s) + noise(rng), fz(s) + noise(rng), t);
        if (e != MotionEvent::None) evs.push_back(e);
    }
    return evs;
}
static int count(const std::vector<MotionEvent>& v, MotionEvent e)
{
    int n = 0;
    for (auto x : v) n += x == e;
    return n;
}

static void testMotion()
{
    std::printf("motion\n");
    {
        MotionDetector m;
        uint32_t t = 0;
        auto evs   = runMotion(m, t, 5000, [](float) { return 0.0f; }, [](float) { return 0.0f; },
                               [](float) { return 1.0f; });
        CHECK(evs.empty(), "resting flat: no events (%zu)", evs.size());
        // Wrist walk-like gentle sway should not trigger anything either.
        evs = runMotion(m, t, 5000, [](float s) { return 0.15f * std::sin(s * 6.0f); },
                        [](float s) { return 0.1f * std::sin(s * 4.0f); }, [](float) { return 0.98f; });
        CHECK(evs.empty(), "gentle sway: no events (%zu)", evs.size());
    }
    {
        MotionDetector m;
        uint32_t t = 0;
        runMotion(m, t, 1000, [](float) { return 0.0f; }, [](float) { return 0.0f; }, [](float) { return 1.0f; });
        // 5 Hz shake, ±1.6 g along X for 1.5 s.
        auto evs = runMotion(m, t, 1500, [](float s) { return 1.6f * std::sin(s * 2 * 3.14159f * 5); },
                             [](float) { return 0.0f; }, [](float) { return 1.0f; });
        CHECK(count(evs, MotionEvent::Shake) >= 1, "5 Hz shake detected (%d)", count(evs, MotionEvent::Shake));
        CHECK(count(evs, MotionEvent::Tap) == 0, "shake is not reported as tap (%d)", count(evs, MotionEvent::Tap));
    }
    {
        MotionDetector m;
        uint32_t t = 0;
        runMotion(m, t, 1000, [](float) { return 0.0f; }, [](float) { return 0.0f; }, [](float) { return 1.0f; });
        // 4 Hz shake along the watch's Y axis, held tilted 30 degrees.
        auto evs = runMotion(m, t, 1500, [](float) { return 0.0f; },
                             [](float s) { return 0.5f + 1.4f * std::sin(s * 2 * 3.14159f * 4); },
                             [](float) { return 0.87f; });
        CHECK(count(evs, MotionEvent::Shake) >= 1, "4 Hz Y-axis shake while tilted (%d)", count(evs, MotionEvent::Shake));
    }
    {
        MotionDetector m;
        uint32_t t = 0;
        runMotion(m, t, 1000, [](float) { return 0.0f; }, [](float) { return 0.0f; }, [](float) { return 1.0f; });
        // Knock: one 20 ms spike of +1.2 g on Z, then rest.
        auto evs = runMotion(m, t, 800, [](float) { return 0.0f; }, [](float) { return 0.0f; },
                             [](float s) { return s < 0.02f ? 2.2f : 1.0f; });
        CHECK(count(evs, MotionEvent::Tap) == 1, "single knock → one tap (%d)", count(evs, MotionEvent::Tap));
        CHECK(count(evs, MotionEvent::Shake) == 0, "knock is not a shake");
    }
    {
        MotionDetector m;
        uint32_t t = 0;
        runMotion(m, t, 1000, [](float) { return 0.0f; }, [](float) { return 0.0f; }, [](float) { return 1.0f; });
        auto evs = runMotion(m, t, 3000, [](float) { return 0.0f; }, [](float) { return 0.0f; },
                             [](float) { return -1.0f; });
        CHECK(count(evs, MotionEvent::FaceDown) == 1 && m.isFaceDown(), "face-down after hold");
        auto evs2 = runMotion(m, t, 1500, [](float) { return 0.0f; }, [](float) { return 0.0f; },
                              [](float) { return 1.0f; });
        CHECK(count(evs2, MotionEvent::FaceUp) == 1 && !m.isFaceDown(), "face-up again");
    }
}

/* --------------------------------- hearing -------------------------------- */
static constexpr int kSr = 44100, kBlock = 256;

struct AudioSim {
    Hearing h;
    uint32_t t = 0;
    double sampleIdx = 0;
    std::mt19937 rng{7};
    std::vector<SoundEvent> run(float seconds, float (*gen)(double tSec, std::mt19937&))
    {
        std::vector<SoundEvent> evs;
        std::vector<int16_t> buf(kBlock);
        const int blocks = static_cast<int>(seconds * kSr / kBlock);
        for (int b = 0; b < blocks; ++b) {
            for (int i = 0; i < kBlock; ++i, sampleIdx++) {
                float v = gen(sampleIdx / kSr, rng);
                v       = std::fmax(-1.0f, std::fmin(1.0f, v));
                buf[i]  = static_cast<int16_t>(v * 32767);
            }
            t      = static_cast<uint32_t>(sampleIdx * 1000 / kSr);
            auto e = h.process(buf.data(), buf.size(), t);
            if (e != SoundEvent::None) evs.push_back(e);
        }
        return evs;
    }
};
static float roomNoise(double, std::mt19937& r)
{
    std::normal_distribution<float> n(0, 0.003f);
    return n(r) + 0.02f;  // includes a DC offset like a real mic path
}
static int count(const std::vector<SoundEvent>& v, SoundEvent e)
{
    int n = 0;
    for (auto x : v) n += x == e;
    return n;
}

static void testHearing()
{
    std::printf("hearing\n");
    {
        AudioSim a;
        auto evs = a.run(6, roomNoise);
        CHECK(a.h.calibrated(), "calibrates on room noise (floor %.4f)", a.h.noiseFloor());
        CHECK(evs.empty(), "quiet room: no events (%zu)", evs.size());
        // Clap: 15 ms burst of loud noise.
        static double clapAt;
        clapAt = a.sampleIdx / kSr + 0.5;
        evs    = a.run(1.5, [](double t, std::mt19937& r) {
            std::normal_distribution<float> n(0, 1.0f);
            const double dt = t - clapAt;
            return roomNoise(t, r) + ((dt >= 0 && dt < 0.015) ? 1.0f * n(r) * float(std::exp(-dt * 100)) : 0.0f);  // ~0.7 peak like real claps
        });
        CHECK(count(evs, SoundEvent::Clap) == 1, "clap detected once (%d)", count(evs, SoundEvent::Clap));
    }
    {
        AudioSim a;
        a.run(4, roomNoise);
        // Voice-ish: 180 Hz tone with 4 Hz syllable amplitude modulation for 1.5 s.
        auto evs = a.run(1.5, [](double t, std::mt19937& r) {
            const float env = 0.5f + 0.5f * float(std::sin(t * 2 * 3.14159 * 4));
            return roomNoise(t, r) + 0.05f * env * float(std::sin(t * 2 * 3.14159 * 180));
        });
        CHECK(count(evs, SoundEvent::HeardStart) >= 1, "speech-like sound → hearing (%d starts)",
              count(evs, SoundEvent::HeardStart));
        CHECK(count(evs, SoundEvent::Clap) == 0, "speech is not a clap (%d)", count(evs, SoundEvent::Clap));
    }
    {
        AudioSim a;
        a.run(4, roomNoise);
        // Music-ish: 120 BPM kick (decaying 60 Hz thump) over a quiet pad.
        auto evs = a.run(8, [](double t, std::mt19937& r) {
            const double beat = std::fmod(t, 0.5);
            const float kick  = 0.5f * float(std::exp(-beat * 30) * std::sin(beat * 2 * 3.14159 * 60));
            return roomNoise(t, r) + kick + 0.01f * float(std::sin(t * 2 * 3.14159 * 220));
        });
        const int bpm = a.h.music() ? 60000 / a.h.beatPeriodMs() : 0;
        CHECK(count(evs, SoundEvent::MusicStart) >= 1 && a.h.music(), "120 BPM kick → music");
        CHECK(std::abs(bpm - 120) <= 8, "tempo estimate ≈120 BPM (%d)", bpm);
    }
    {
        AudioSim a;
        a.run(4, roomNoise);
        a.h.holdoff(a.t, 1000);
        static double clapAt;
        clapAt   = a.sampleIdx / kSr + 0.2;
        auto evs = a.run(0.6, [](double t, std::mt19937& r) {
            std::normal_distribution<float> n(0, 1.0f);
            const double dt = t - clapAt;
            return roomNoise(t, r) + ((dt >= 0 && dt < 0.015) ? 0.6f * n(r) : 0.0f);
        });
        CHECK(evs.empty(), "holdoff suppresses sounds (own chirps) (%zu)", evs.size());
    }
}

/* ---------------------------------- body ---------------------------------- */
static void testBody()
{
    std::printf("body\n");
    Body b(233, 233, 226, 100);
    float impact = 0;
    // Watch tilted: accel reads +0.6 g on X (support force) → the pet should roll to -X.
    for (int i = 0; i < 200; ++i) impact = std::fmax(impact, b.step(0.01f, 0.6f, 0, 0, 0));
    CHECK(b.x() < 233 - 100, "tilt rolls the pet downhill (x=%.0f)", b.x());
    CHECK(impact > 0, "hits the rim with an impact (%.0f px/s)", impact);
    const float d = std::hypot(b.x() - 233, b.y() - 233);
    CHECK(d <= 126.5f, "stays inside the arena (d=%.1f, limit 126)", d);
    // Flat again → drifts home.
    for (int i = 0; i < 600; ++i) b.step(0.01f, 0, 0, 0, 0);
    CHECK(std::hypot(b.x() - 233, b.y() - 233) < 10, "lying flat: drifts back to centre");
    // Squash returns to ~1.
    CHECK(std::fabs(b.scaleX() - 1) < 0.05f && std::fabs(b.scaleY() - 1) < 0.05f, "squash settles (%.2f, %.2f)",
          b.scaleX(), b.scaleY());
    b.hop(1.0f);
    float maxLift = 0;
    for (int i = 0; i < 100; ++i) {
        b.step(0.01f, 0, 0, 0, 0);
        maxLift = std::fmax(maxLift, b.hopLift());
    }
    CHECK(maxLift > 20 && b.hopLift() == 0, "hop goes up and lands (peak %.0f px)", maxLift);
}

/* ---------------------------------- brain --------------------------------- */
static void testBrain()
{
    std::printf("brain\n");
    Context ctx;
    {
        Brain br;
        uint32_t t = 1000;
        br.tick(t, 0.05f, ctx);
        br.stimulus(Stimulus::Shake, t);
        Output o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.mood == Mood::Dizzy, "shake → dizzy (%d)", int(o.mood));
        br.stimulus(Stimulus::Shake, t += 2000);
        br.stimulus(Stimulus::Shake, t += 2000);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.mood == Mood::Angry, "3 shakes in 20 s → angry (%d)", int(o.mood));
        o = br.tick(t += 5000, 0.05f, ctx);
        CHECK(o.mood != Mood::Angry, "anger wears off (%d)", int(o.mood));
    }
    {
        Brain br;
        uint32_t t = 1000;
        const float before = br.stats().fullness;
        br.stimulus(Stimulus::Eat, t);
        Output o = br.tick(t += 50, 0.05f, ctx);
        CHECK(br.stats().fullness > before + 15, "eating fills it up (%.0f → %.0f)", before, br.stats().fullness);
        CHECK(o.say && o.chirp == Chirp::Yum, "says yum + chirps");
    }
    {
        Brain br;
        uint32_t t = 1000;
        br.stimulus(Stimulus::FaceDown, t);
        Output o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.sleeping && o.mood == Mood::Sleep, "face-down → sleep");
        br.stimulus(Stimulus::Clap, t += 100);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.sleeping, "face-down sleep ignores claps");
        br.stimulus(Stimulus::FaceUp, t += 10000);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(!o.sleeping, "turning it face-up wakes it");
    }
    {
        Brain br;
        uint32_t t = 1000;
        br.begin(t);
        Context c2;
        c2.hearing = true;
        Output o;
        for (int i = 0; i < 30; ++i) o = br.tick(t += 50, 0.05f, c2);
        CHECK(o.mood == Mood::Listen, "sustained hearing → listen");
        c2.music = true;
        for (int i = 0; i < 30; ++i) o = br.tick(t += 50, 0.05f, c2);
        CHECK(o.mood == Mood::Excited && o.dance, "music → excited + dance");
        Context c3;
        c3.touching = true;
        CHECK(br.tick(t += 50, 0.05f, c3).mood == Mood::Love, "petting → love");
    }
    {
        // Flicker guard: hearing toggling every 150 ms must not flip the face mood.
        Brain br;
        uint32_t t = 1000;
        br.begin(t);
        int changes = 0;
        Mood last   = br.tick(t, 0.05f, ctx).mood;
        for (int i = 0; i < 80; ++i) {
            Context c;
            c.hearing = (i / 3) % 2;
            Mood m    = br.tick(t += 50, 0.05f, c).mood;
            changes += m != last;
            last = m;
        }
        CHECK(changes == 0, "flickery hearing does not flip the mood (%d changes)", changes);
    }
    {
        // Save / load with 5 h away.
        Brain br;
        SaveData s     = br.save(1766300000);
        s.stats.energy = 20;
        Brain br2;
        br2.load(s, 1766300000 + 5 * 3600);
        CHECK(br2.stats().fullness < s.stats.fullness - 30, "time away makes it hungry (%.0f → %.0f)",
              s.stats.fullness, br2.stats().fullness);
        CHECK(br2.stats().energy > 90, "...and rested (%.0f)", br2.stats().energy);
        Brain br3;
        br3.load(s, 0);  // RTC unset
        CHECK(std::fabs(br3.stats().fullness - s.stats.fullness) < 0.01f, "unset clock: no decay applied");
    }
    {
        // Opening the app long after boot must not start "lonely".
        Brain br;
        const uint32_t t0 = 3600u * 1000u;
        br.begin(t0);
        Output o = br.tick(t0 + 50, 0.05f, ctx);
        CHECK(o.mood != Mood::Bored && o.mood != Mood::Think && !o.say, "fresh open after 1 h uptime is not lonely (%d)",
              int(o.mood));
    }
    {
        // Exhausted + ignored → falls asleep by itself; a tap wakes it.
        Brain br;
        SaveData s     = br.save(0);
        s.stats.energy = 10;
        br.load(s, 0);
        uint32_t t = 1000;
        Output o;
        for (int i = 0; i < 25 * 20; ++i) o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.sleeping, "tired and ignored → dozes off");
        br.stimulus(Stimulus::Tap, t);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(!o.sleeping, "tap wakes it");
    }
}

/* ---------------------------------- speech -------------------------------- */
static void testVocab()
{
    std::printf("vocab\n");
    CHECK(kPhraseCount <= 400, "phrase count %zu within MultiNet limit (400)", kPhraseCount);
    std::set<std::string> seen;
    std::vector<int> per(kIntentCount, 0);
    int bad_text = 0, dupes = 0, bad_intent = 0;
    for (std::size_t i = 0; i < kPhraseCount; ++i) {
        const std::string t = kPhrases[i].text;
        if (t.size() < 2 || t.size() > 63) bad_text++;
        for (char c : t)
            if (!(std::islower(static_cast<unsigned char>(c)) || c == ' ' || c == '\'')) bad_text++;
        if (!seen.insert(t).second) {
            dupes++;
            std::printf("    duplicate: %s\n", t.c_str());
        }
        if (kPhrases[i].intent >= kIntentCount) bad_intent++;
        else per[kPhrases[i].intent]++;
    }
    CHECK(bad_text == 0, "phrases are lowercase ascii, 2..63 chars");
    CHECK(dupes == 0, "no duplicate phrases");
    CHECK(bad_intent == 0, "every phrase maps to an intent");
    int orphan = 0;
    for (std::size_t i = 0; i < kIntentCount; ++i)
        if (per[i] == 0) orphan++, std::printf("    no phrase for intent %s\n", kIntents[i].name);
    CHECK(orphan == 0, "every intent has a phrase (%zu intents)", kIntentCount);
    int long_lines = 0;
    for (std::size_t i = 0; i < kIntentCount; ++i)
        for (const char* l : kIntents[i].lines)
            if (l && (std::strlen(l) > 16 || std::any_of(l, l + std::strlen(l), [](char c) { return (unsigned char)c > 126; })))
                long_lines++, std::printf("    line too long / non-ascii: %s\n", l);
    CHECK(long_lines == 0, "speech lines fit the bubble (<=16 ascii chars)");
}

static int intentIndex(const char* name)
{
    for (std::size_t i = 0; i < kIntentCount; ++i)
        if (std::strcmp(kIntents[i].name, name) == 0) return static_cast<int>(i);
    return -1;
}

static void testHeard()
{
    std::printf("heard\n");
    Context ctx;
    {
        Brain br;
        uint32_t t = 1000;
        br.begin(t);
        br.heard(intentIndex("hello"), t);
        Output o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.mood == Mood::Happy && o.voice == Voice::Hello && o.say && o.hop > 0, "hello → happy, voice, line, hop");
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.voice == Voice::None && !o.say, "voice and line are one-shot");

        br.heard(intentIndex("dance"), t);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.dance && o.action == Action::Dance, "\"dance\" dances without music");
        for (int i = 0; i < 120; ++i) o = br.tick(t += 50, 0.05f, ctx);
        CHECK(!o.dance, "voice dance stops after a few seconds");

        br.heard(intentIndex("sleep"), t);
        for (int i = 0; i < 100; ++i) o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.sleeping, "\"go to sleep\" sleeps even with full energy");
        br.heard(intentIndex("cute"), t);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.sleeping && o.mood == Mood::Sleep, "compliment doesn't wake it");
        br.heard(intentIndex("wake_up"), t);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(!o.sleeping && o.mood == Mood::Surprised, "\"wake up\" wakes it");
    }
    {
        Brain br;
        uint32_t t = 1000;
        br.begin(t);
        SaveData d;
        d.stats.fullness  = 10;
        d.stats.energy    = 80;
        d.stats.happiness = 60;
        br.load(d, 0);
        br.heard(intentIndex("hungry"), t);
        Output o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.say && std::string(o.say) == "starving!!" && o.action == Action::ShowStats, "\"are you hungry\" answers from stats (%s)", o.say ? o.say : "-");
        br.heard(intentIndex("how_are_you"), t);
        o = br.tick(t += 50, 0.05f, ctx);
        CHECK(o.say && std::string(o.say) == "hungry :(", "\"how are you\" reflects hunger");
    }
}

static void testResampler()
{
    std::printf("resampler\n");
    auto run = [](float freq, std::vector<int16_t>& out) {
        Resampler rs;
        rs.init(44100, 16000);
        std::vector<int16_t> in(44100);
        for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<int16_t>(10000 * std::sin(2 * M_PI * freq * i / 44100.0));
        out.assign(20000, 0);
        std::size_t n = 0;
        for (std::size_t i = 0; i < in.size(); i += 256) n += rs.process(&in[i], std::min<std::size_t>(256, in.size() - i), &out[n], out.size() - n);
        out.resize(n);
    };
    std::vector<int16_t> o;
    run(1000, o);
    CHECK(o.size() > 15950 && o.size() <= 16000, "1 s in → ~16000 samples out (%zu)", o.size());
    double cos_s = 0, sin_s = 0, pw = 0;
    for (std::size_t i = 200; i < o.size(); ++i) {
        cos_s += o[i] * std::cos(2 * M_PI * 1000 * i / 16000.0);
        sin_s += o[i] * std::sin(2 * M_PI * 1000 * i / 16000.0);
        pw += double(o[i]) * o[i];
    }
    const double tone = 2 * (cos_s * cos_s + sin_s * sin_s) / (o.size() - 200) / pw;
    CHECK(tone > 0.97, "1 kHz stays a clean 1 kHz (%.3f of power)", tone);
    double rms_pass = std::sqrt(pw / (o.size() - 200));
    run(12000, o);
    double pw2 = 0;
    for (std::size_t i = 200; i < o.size(); ++i) pw2 += double(o[i]) * o[i];
    const double rms_stop = std::sqrt(pw2 / (o.size() - 200));
    CHECK(rms_stop < rms_pass * 0.05, "12 kHz (above new Nyquist) is filtered out (%.0f vs %.0f)", rms_stop, rms_pass);
}

static void testPhonemes()
{
    std::printf("phonemes\n");
    CHECK(kPhrasePhonemeCount == kPhraseCount,
          "phoneme table matches phrase count (%zu vs %zu): re-run tools/esp_sr/gen_phonemes.py", kPhrasePhonemeCount,
          kPhraseCount);
    // The MultiNet7 English alphabet, as mapped by esp-sr tool/multinet_g2p.py.
    const std::string alphabet = "abcdefghijklmnopqrstuvwBDFGKLMNPRSTVWYZ ";
    int stale = 0, bad = 0;
    for (std::size_t i = 0; i < kPhraseCount && i < kPhrasePhonemeCount; ++i) {
        if (std::strcmp(kPhrases[i].text, kPhrasePhonemes[i].text) != 0) {
            if (!stale++) std::printf("    first stale entry %zu: \"%s\" vs \"%s\"\n", i, kPhrases[i].text,
                                      kPhrasePhonemes[i].text);
        }
        const std::string ph = kPhrasePhonemes[i].phonemes;
        if (ph.empty() || ph.find_first_not_of(alphabet) != std::string::npos) bad++;
    }
    CHECK(stale == 0, "phoneme table in phrase order (%d stale): re-run gen_phonemes.py", stale);
    CHECK(bad == 0, "phoneme strings use only the MultiNet alphabet (%d bad)", bad);
}

static void testSpeechGain()
{
    std::printf("speech gain\n");
    SpeechGain g;
    int16_t quiet[3] = {100, -100, 0};
    g.process(quiet, 3);
    CHECK(std::abs(quiet[0] - 600) <= 1 && std::abs(quiet[1] + 600) <= 1 && quiet[2] == 0,
          "quiet speech gets x6, sign kept (%d %d %d)", quiet[0], quiet[1], quiet[2]);
    // Sweep the whole input range: output must be monotonic and never wrap.
    int16_t prev = -32768;
    bool mono = true;
    for (int x = -32768; x <= 32767; x += 7) {
        int16_t v = static_cast<int16_t>(x);
        g.process(&v, 1);
        if (v < prev) mono = false;
        prev = v;
    }
    CHECK(mono, "limiter is monotonic with no wrap-around");
    int16_t loud[2] = {32767, -32768};
    g.process(loud, 2);
    CHECK(loud[0] > 30000 && loud[1] < -30000, "full-scale input saturates smoothly (%d %d)", loud[0], loud[1]);
}

int main()
{
    testMotion();
    testHearing();
    testBody();
    testBrain();
    testVocab();
    testHeard();
    testResampler();
    testPhonemes();
    testSpeechGain();
    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
