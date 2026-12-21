// Spoken-English vocabulary for the pet: intents (what a phrase means and how the pet
// reacts) and the phrases ESP-SR MultiNet listens for. Pure data, host-testable.
#pragma once
#include <cstddef>
#include <cstdint>

namespace pet {

enum class Mood : uint8_t;

// Little creature "voice" lines, synthesized as babble with a pitch contour.
enum class Voice : uint8_t {
    None,
    Hello,     // bright rising two-syllable greeting
    Happy,     // bouncy
    Laugh,     // quick hee-hee-hee
    Question,  // rising "hm?"
    Yes,       // short up-down nod sound
    No,        // low down-up
    Sad,       // falling, slow
    Sleepy,    // long yawn
    Excited,   // fast, high, many syllables
    Love,      // soft, warm warble
    Angry,     // low grumble
    Scared,    // trembling high
    Proud,     // ta-daa
    Sing,      // little melody
    Yum,       // nom nom
    Shy,       // tiny, quiet
    Count,
};

// Things the pet can do besides changing face, beyond what Brain does by itself.
enum class Action : uint8_t {
    None,
    Hop,        // small hop
    BigHop,     // jump
    Dance,      // dance for a few seconds even without music
    Spin,       // spin around once
    Sleep,      // go to sleep (until woken)
    Wake,       // wake up
    ComeHome,   // roll back to the centre
    Shiver,     // tremble in place
    Nod,        // bob up and down
    ShakeHead,  // wobble left-right
    Wiggle,     // squishy wiggle
    ShowStats,  // show the needs ring
    Treat,      // drop a treat
    Hide,       // scoot to the edge
    Count,
};

struct Intent {
    const char* name;      // debug name
    Mood mood;             // face while reacting
    uint16_t moodMs;       // how long
    Voice voice;
    Action action;
    int8_t happiness;      // stat change
    int8_t energy;
    const char* lines[3];  // speech-bubble options (nullptr-terminated)
};

struct Phrase {
    uint8_t intent;    // index into kIntents
    const char* text;  // lowercase English, max 63 chars
};

extern const Intent kIntents[];
extern const std::size_t kIntentCount;
extern const Phrase kPhrases[];
extern const std::size_t kPhraseCount;

// Dictionary pronunciations for kPhrases, same order (generated: vocab_phonemes.cpp).
// `text` repeats the phrase so a stale table can be detected.
struct PhrasePhonemes {
    const char* text;
    const char* phonemes;  // MultiNet7 English alphabet
};
extern const PhrasePhonemes kPhrasePhonemes[];
extern const std::size_t kPhrasePhonemeCount;

// Placeholder for "{name}" in lines: the pet's name.
constexpr const char* kPetName = "pip";

}  // namespace pet
