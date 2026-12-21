#include "vocab.h"
#include "brain.h"

namespace pet {

namespace {
enum I : uint8_t {
    kHello, kGoodbye, kGoodMorning, kGoodNight, kName, kHowAreYou, kLove, kGoodPet, kBadPet,
    kCute, kPretty, kSmart, kSilly, kThanks, kSorry, kHungry, kTreat, kEat, kThirsty, kTired,
    kSleep, kWakeUp, kDance, kSing, kJump, kSpin, kComeHere, kGoAway, kSit, kStay, kPlay,
    kJoke, kSecret, kScary, kSurprise, kHappy, kSad, kAngry, kBored, kYes, kNo, kHighFive,
    kStats, kCold, kHot, kBirthday, kMusic, kQuiet, kFriend, kWhoAmI, kWow,
    kIntentCountEnum
};
}  // namespace

// clang-format off
const Intent kIntents[] = {
    /* kHello       */ {"hello",      Mood::Happy,     1800, Voice::Hello,    Action::Hop,       3,  0, {"hi hi!", "hello!", "oh, hi!"}},
    /* kGoodbye     */ {"goodbye",    Mood::Sad,       2000, Voice::Sad,      Action::None,      0,  0, {"bye bye...", "come back soon", nullptr}},
    /* kGoodMorning */ {"morning",    Mood::Happy,     2000, Voice::Hello,    Action::Wake,      3,  2, {"morning!", "*stretch*", nullptr}},
    /* kGoodNight   */ {"goodnight",  Mood::Sleep,     2000, Voice::Sleepy,   Action::Sleep,     2,  0, {"night night", "zzz...", nullptr}},
    /* kName        */ {"name",       Mood::Shy,       2200, Voice::Shy,      Action::Wiggle,    1,  0, {"i'm pip!", "pip!", "it's pip"}},
    /* kHowAreYou   */ {"how_are_you",Mood::Think,     2200, Voice::Question, Action::None,      2,  0, {nullptr, nullptr, nullptr}},  // line from stats
    /* kLove        */ {"love",       Mood::Love,      2600, Voice::Love,     Action::Wiggle,    8,  0, {"love you too!", "<3", "aww!"}},
    /* kGoodPet     */ {"good_pet",   Mood::Happy,     2200, Voice::Proud,    Action::Hop,       6,  0, {"hehe!", "i am good!", "yay!"}},
    /* kBadPet      */ {"bad_pet",    Mood::Cry,       2400, Voice::Sad,      Action::Hide,     -6,  0, {"sorry...", "i'll be good", ":("}},
    /* kCute        */ {"cute",       Mood::Shy,       2200, Voice::Shy,      Action::Wiggle,    5,  0, {"stop it~", "hehe...", "you're cute!"}},
    /* kPretty      */ {"pretty",     Mood::Shy,       2200, Voice::Shy,      Action::Spin,      4,  0, {"really?", "*blush*", nullptr}},
    /* kSmart       */ {"smart",      Mood::Wink,      2000, Voice::Proud,    Action::Nod,       4,  0, {"i know ;)", "big brain", nullptr}},
    /* kSilly       */ {"silly",      Mood::Laugh,     2000, Voice::Laugh,    Action::Wiggle,    3,  0, {"you're silly!", "hehehe", nullptr}},
    /* kThanks      */ {"thanks",     Mood::Happy,     1800, Voice::Yes,      Action::Nod,       2,  0, {"you're welcome", "anytime!", nullptr}},
    /* kSorry       */ {"sorry",      Mood::Love,      2000, Voice::Love,     Action::None,      4,  0, {"it's okay", "forgiven!", nullptr}},
    /* kHungry      */ {"hungry",     Mood::Think,     2200, Voice::Question, Action::ShowStats, 0,  0, {nullptr, nullptr, nullptr}},  // line from stats
    /* kTreat       */ {"treat",      Mood::Excited,   2000, Voice::Excited,  Action::Treat,     3,  0, {"treat!!", "gimme!", nullptr}},
    /* kEat         */ {"eat",        Mood::Excited,   1800, Voice::Yum,      Action::Treat,     2,  0, {"food!", "nom?", nullptr}},
    /* kThirsty     */ {"thirsty",    Mood::Think,     1800, Voice::Question, Action::None,      0,  0, {"slurp?", "water pls", nullptr}},
    /* kTired       */ {"tired",      Mood::Bored,     2200, Voice::Sleepy,   Action::None,      0,  0, {nullptr, nullptr, nullptr}},  // line from stats
    /* kSleep       */ {"sleep",      Mood::Sleep,     2000, Voice::Sleepy,   Action::Sleep,     1,  0, {"okay... zzz", "*yawn*", nullptr}},
    /* kWakeUp      */ {"wake_up",    Mood::Surprised, 1600, Voice::Question, Action::Wake,      0,  0, {"huh? i'm up!", "five more min", nullptr}},
    /* kDance       */ {"dance",      Mood::Excited,   4000, Voice::Excited,  Action::Dance,     5, -3, {"dance party!", "watch this!", nullptr}},
    /* kSing        */ {"sing",       Mood::Speak,     3000, Voice::Sing,     Action::Nod,       4, -1, {"la la la~", "do re mi~", nullptr}},
    /* kJump        */ {"jump",       Mood::Excited,   1600, Voice::Happy,    Action::BigHop,    2, -2, {"boing!", "wheee!", nullptr}},
    /* kSpin        */ {"spin",       Mood::Dizzy,     2200, Voice::Excited,  Action::Spin,      2, -2, {"wheee!", "dizzy...", nullptr}},
    /* kComeHere    */ {"come_here",  Mood::Happy,     1800, Voice::Hello,    Action::ComeHome,  2,  0, {"coming!", "here!", nullptr}},
    /* kGoAway      */ {"go_away",    Mood::Sad,       2400, Voice::Sad,      Action::Hide,     -4,  0, {"okay...", "hmph", nullptr}},
    /* kSit         */ {"sit",        Mood::Idle,      1800, Voice::Yes,      Action::ComeHome,  2,  0, {"*sits*", "like this?", nullptr}},
    /* kStay        */ {"stay",       Mood::Think,     1800, Voice::Yes,      Action::None,      1,  0, {"staying!", "not moving", nullptr}},
    /* kPlay        */ {"play",       Mood::Excited,   2400, Voice::Excited,  Action::BigHop,    6, -3, {"yes! play!", "tag! you're it", nullptr}},
    /* kJoke        */ {"joke",       Mood::Laugh,     3200, Voice::Laugh,    Action::Wiggle,    4,  0, {"bugs? features!", "i byte!", "ram ran away"}},
    /* kSecret      */ {"secret",     Mood::Wink,      2400, Voice::Shy,      Action::None,      2,  0, {"i'm a pixel", "shh...", "i ate a bug"}},
    /* kScary       */ {"scary",      Mood::Scared,    2400, Voice::Scared,   Action::Shiver,   -2,  0, {"eek!", "hide me!", nullptr}},
    /* kSurprise    */ {"surprise",   Mood::Surprised, 1800, Voice::Excited,  Action::BigHop,    3,  0, {"whoa!", "!!", nullptr}},
    /* kHappy       */ {"user_happy", Mood::Happy,     2200, Voice::Happy,    Action::Hop,       4,  0, {"yay for you!", "me too!", nullptr}},
    /* kSad         */ {"user_sad",   Mood::Love,      2600, Voice::Love,     Action::ComeHome,  0,  0, {"*hug*", "i'm here", "it'll be ok"}},
    /* kAngry       */ {"user_angry", Mood::Scared,    2200, Voice::Shy,      Action::Hide,     -1,  0, {"was it me?", "deep breaths", nullptr}},
    /* kBored       */ {"user_bored", Mood::Excited,   2200, Voice::Excited,  Action::Dance,     2, -1, {"play with me!", "let's dance!", nullptr}},
    /* kYes         */ {"yes",        Mood::Happy,     1400, Voice::Yes,      Action::Nod,       1,  0, {"yay!", "okay!", nullptr}},
    /* kNo          */ {"no",         Mood::Confused,  1400, Voice::No,       Action::ShakeHead, 0,  0, {"no?", "aww", nullptr}},
    /* kHighFive    */ {"high_five",  Mood::Excited,   1800, Voice::Proud,    Action::BigHop,    4,  0, {"*slap!*", "yeah!", nullptr}},
    /* kStats       */ {"stats",      Mood::Think,     2000, Voice::Question, Action::ShowStats, 0,  0, {"here's me", nullptr, nullptr}},
    /* kCold        */ {"cold",       Mood::Scared,    2200, Voice::Scared,   Action::Shiver,    0,  0, {"brrr!", "so cold", nullptr}},
    /* kHot         */ {"hot",        Mood::Dizzy,     2200, Voice::Sad,      Action::Wiggle,    0, -1, {"melting...", "phew", nullptr}},
    /* kBirthday    */ {"birthday",   Mood::Excited,   3500, Voice::Sing,     Action::Dance,     8,  0, {"happy bday!!", "cake?!", nullptr}},
    /* kMusic       */ {"music",      Mood::Excited,   3000, Voice::Sing,     Action::Dance,     3, -1, {"yes! music!", "turn it up!", nullptr}},
    /* kQuiet       */ {"quiet",      Mood::Shy,       2000, Voice::None,     Action::None,      0,  0, {"...", "*whispers*", nullptr}},
    /* kFriend      */ {"friend",     Mood::Love,      2400, Voice::Love,     Action::Hop,       6,  0, {"best friends!", "forever!", nullptr}},
    /* kWhoAmI      */ {"who_am_i",   Mood::Love,      2200, Voice::Happy,    Action::Nod,       3,  0, {"my human!", "my favorite!", nullptr}},
    /* kWow         */ {"wow",        Mood::Surprised, 1600, Voice::Excited,  Action::Hop,       1,  0, {"right?!", "wow!", nullptr}},
};
const std::size_t kIntentCount = sizeof(kIntents) / sizeof(kIntents[0]);
static_assert(sizeof(kIntents) / sizeof(kIntents[0]) == kIntentCountEnum, "intent table out of sync");

// Phrases MultiNet listens for. Always-listening mode, so very short single words
// ("no", "hi") are avoided in favour of distinctive 2+ word phrases.
const Phrase kPhrases[] = {
    // hello
    {kHello, "hello"}, {kHello, "hello there"}, {kHello, "hey there"}, {kHello, "hi there"},
    {kHello, "hi pip"}, {kHello, "hello pip"}, {kHello, "hey pip"}, {kHello, "hey buddy"},
    {kHello, "hi buddy"}, {kHello, "hello friend"}, {kHello, "hey little guy"}, {kHello, "howdy"},
    {kHello, "greetings"}, {kHello, "what's up pip"}, {kHello, "yo pip"}, {kHello, "i'm back"},
    {kHello, "i'm home"},
    // goodbye
    {kGoodbye, "goodbye"}, {kGoodbye, "bye bye"}, {kGoodbye, "see you later"}, {kGoodbye, "see you soon"},
    {kGoodbye, "bye pip"}, {kGoodbye, "i have to go"}, {kGoodbye, "i'm leaving"}, {kGoodbye, "talk to you later"},
    {kGoodbye, "catch you later"},
    // morning / night
    {kGoodMorning, "good morning"}, {kGoodMorning, "morning pip"}, {kGoodMorning, "rise and shine"},
    {kGoodMorning, "time to get up"},
    {kGoodNight, "good night"}, {kGoodNight, "goodnight pip"}, {kGoodNight, "night night"},
    {kGoodNight, "sweet dreams"}, {kGoodNight, "sleep tight"}, {kGoodNight, "time for bed"},
    // name
    {kName, "what's your name"}, {kName, "what is your name"}, {kName, "who are you"},
    {kName, "tell me your name"}, {kName, "do you have a name"}, {kName, "what are you"},
    {kName, "introduce yourself"}, {kName, "what do i call you"}, {kName, "what should i call you"}, {kName, "your name"}, {kName, "tell me who you are"},
    // how are you
    {kHowAreYou, "how are you"}, {kHowAreYou, "how are you doing"}, {kHowAreYou, "how do you feel"},
    {kHowAreYou, "are you okay"}, {kHowAreYou, "how's it going"}, {kHowAreYou, "are you happy"},
    {kHowAreYou, "what's wrong"}, {kHowAreYou, "how was your day"}, {kHowAreYou, "you doing okay"},
    // love
    {kLove, "i love you"}, {kLove, "love you"}, {kLove, "love you pip"}, {kLove, "i love you pip"},
    {kLove, "i like you"}, {kLove, "you're the best"}, {kLove, "i missed you"}, {kLove, "give me a kiss"},
    {kLove, "give me a hug"}, {kLove, "hug"}, {kLove, "big hug"}, {kLove, "you're my favorite"},
    {kLove, "i adore you"}, {kLove, "love ya"}, {kLove, "i love you so much"}, {kLove, "i love you buddy"}, {kLove, "i really love you"}, {kLove, "love you so much"},
    // good / bad pet
    {kGoodPet, "good boy"}, {kGoodPet, "good girl"}, {kGoodPet, "good job"}, {kGoodPet, "good pip"},
    {kGoodPet, "well done"}, {kGoodPet, "nice job"}, {kGoodPet, "great job"}, {kGoodPet, "way to go"},
    {kGoodPet, "i'm proud of you"}, {kGoodPet, "you did it"}, {kGoodPet, "nice work"}, {kGoodPet, "awesome job"}, {kGoodPet, "who's a good boy"}, {kGoodPet, "you're a good boy"}, {kGoodPet, "such a good boy"}, {kGoodPet, "good boy pip"}, {kGoodPet, "you're a good girl"}, {kGoodPet, "what a good boy"},
    {kBadPet, "bad boy"}, {kBadPet, "bad girl"}, {kBadPet, "bad pip"}, {kBadPet, "naughty"},
    {kBadPet, "shame on you"}, {kBadPet, "you're bad"}, {kBadPet, "stop it"}, {kBadPet, "don't do that"},
    {kBadPet, "cut it out"},
    // compliments
    {kCute, "you're cute"}, {kCute, "so cute"}, {kCute, "how cute"}, {kCute, "you are so cute"},
    {kCute, "adorable"}, {kCute, "aww cute"}, {kCute, "cutie"}, {kCute, "cutie pie"},
    {kPretty, "you're pretty"}, {kPretty, "you're beautiful"}, {kPretty, "you look nice"},
    {kPretty, "looking good"}, {kPretty, "you're so pretty"}, {kPretty, "nice eyes"},
    {kSmart, "you're smart"}, {kSmart, "so smart"}, {kSmart, "clever"}, {kSmart, "you're a genius"},
    {kSmart, "smart cookie"}, {kSmart, "big brain"},
    {kSilly, "you're silly"}, {kSilly, "silly pip"}, {kSilly, "you're funny"}, {kSilly, "that's funny"},
    {kSilly, "you goofball"}, {kSilly, "ha ha ha"}, {kSilly, "lol"},
    // manners
    {kThanks, "thank you"}, {kThanks, "thanks pip"}, {kThanks, "thanks a lot"}, {kThanks, "thank you so much"},
    {kThanks, "much appreciated"}, {kThanks, "thanks buddy"},
    {kSorry, "i'm sorry"}, {kSorry, "sorry pip"}, {kSorry, "my bad"}, {kSorry, "i apologize"},
    {kSorry, "forgive me"}, {kSorry, "sorry about that"},
    // food
    {kHungry, "are you hungry"}, {kHungry, "you hungry"}, {kHungry, "did you eat"},
    {kHungry, "have you eaten"}, {kHungry, "want some food"}, {kHungry, "is it dinner time"},
    {kTreat, "want a treat"}, {kTreat, "here's a treat"}, {kTreat, "have a treat"}, {kTreat, "who wants a treat"},
    {kTreat, "treat time"}, {kTreat, "here's a snack"}, {kTreat, "want a snack"}, {kTreat, "cookie"},
    {kTreat, "have a cookie"},
    {kEat, "time to eat"}, {kEat, "dinner time"}, {kEat, "lunch time"}, {kEat, "breakfast time"},
    {kEat, "let's eat"}, {kEat, "eat up"}, {kEat, "food time"}, {kEat, "pizza"},
    {kThirsty, "are you thirsty"}, {kThirsty, "want some water"}, {kThirsty, "drink some water"},
    // tired / sleep / wake
    {kTired, "are you tired"}, {kTired, "you look tired"}, {kTired, "are you sleepy"}, {kTired, "need a nap"},
    {kSleep, "go to sleep"}, {kSleep, "go to bed"}, {kSleep, "take a nap"}, {kSleep, "nap time"},
    {kSleep, "bedtime"}, {kSleep, "close your eyes"}, {kSleep, "get some rest"},
    {kWakeUp, "wake up"}, {kWakeUp, "wake up pip"}, {kWakeUp, "are you awake"}, {kWakeUp, "hey sleepyhead"},
    {kWakeUp, "get up"}, {kWakeUp, "up and at them"},
    // tricks
    {kDance, "dance"}, {kDance, "dance for me"}, {kDance, "let's dance"}, {kDance, "can you dance"},
    {kDance, "show me your moves"}, {kDance, "dance party"}, {kDance, "do a dance"}, {kDance, "bust a move"}, {kDance, "dance pip"}, {kDance, "pip dance"}, {kDance, "time to dance"}, {kDance, "start dancing"}, {kDance, "go dance"}, {kDance, "dance with me"}, {kDance, "can you dance for me"},
    {kSing, "sing"}, {kSing, "sing a song"}, {kSing, "sing for me"}, {kSing, "can you sing"},
    {kSing, "sing something"}, {kSing, "la la la"},
    {kJump, "jump"}, {kJump, "jump up"}, {kJump, "jump for me"}, {kJump, "can you jump"},
    {kJump, "jump jump"}, {kJump, "hop"}, {kJump, "bounce"},
    {kSpin, "spin"}, {kSpin, "spin around"}, {kSpin, "do a spin"}, {kSpin, "turn around"},
    {kSpin, "do a barrel roll"}, {kSpin, "roll over"},
    {kComeHere, "come here"}, {kComeHere, "come back"}, {kComeHere, "come to me"}, {kComeHere, "over here"},
    {kComeHere, "come here pip"}, {kComeHere, "get over here"}, {kComeHere, "follow me"},
    {kGoAway, "go away"}, {kGoAway, "leave me alone"}, {kGoAway, "shoo"}, {kGoAway, "get lost"},
    {kGoAway, "not now"},
    {kSit, "sit"}, {kSit, "sit down"}, {kSit, "sit pip"}, {kSit, "settle down"}, {kSit, "calm down"},
    {kStay, "stay"}, {kStay, "stay there"}, {kStay, "don't move"}, {kStay, "freeze"}, {kStay, "wait"},
    {kPlay, "let's play"}, {kPlay, "want to play"}, {kPlay, "play with me"}, {kPlay, "play time"},
    {kPlay, "let's have fun"}, {kPlay, "tag you're it"}, {kPlay, "catch"},
    // talk
    {kJoke, "tell me a joke"}, {kJoke, "say something funny"}, {kJoke, "make me laugh"}, {kJoke, "know any jokes"},
    {kSecret, "tell me a secret"}, {kSecret, "what's your secret"}, {kSecret, "tell me something"},
    {kSecret, "what are you thinking"}, {kSecret, "a penny for your thoughts"},
    {kScary, "boo"}, {kScary, "monster"}, {kScary, "watch out"}, {kScary, "look out"},
    {kScary, "there's a ghost"}, {kScary, "spider"}, {kScary, "be careful"},
    {kSurprise, "surprise"}, {kSurprise, "guess what"}, {kSurprise, "look at this"}, {kSurprise, "oh my god"},
    {kSurprise, "no way"},
    // how the human feels
    {kHappy, "i'm happy"}, {kHappy, "i'm so happy"}, {kHappy, "i feel great"}, {kHappy, "i had a good day"},
    {kHappy, "great news"}, {kHappy, "i did it"},
    {kSad, "i'm sad"}, {kSad, "i feel sad"}, {kSad, "i had a bad day"}, {kSad, "i'm lonely"},
    {kSad, "i'm stressed"}, {kSad, "i'm tired"}, {kSad, "i need a hug"}, {kSad, "cheer me up"},
    {kAngry, "i'm angry"}, {kAngry, "i'm mad"}, {kAngry, "i'm so annoyed"}, {kAngry, "i'm frustrated"},
    {kBored, "i'm bored"}, {kBored, "so bored"}, {kBored, "nothing to do"}, {kBored, "entertain me"},
    // yes / no
    {kYes, "yes please"}, {kYes, "yes pip"}, {kYes, "of course"}, {kYes, "sure thing"}, {kYes, "okay pip"},
    {kYes, "absolutely"}, {kYes, "you bet"},
    {kNo, "no pip"}, {kNo, "no thank you"}, {kNo, "no way pip"}, {kNo, "nope"}, {kNo, "not really"},
    {kHighFive, "high five"}, {kHighFive, "give me five"}, {kHighFive, "fist bump"}, {kHighFive, "up top"},
    {kStats, "show me your stats"}, {kStats, "status"}, {kStats, "how full are you"},
    {kStats, "how much energy"}, {kStats, "check your stats"},
    {kCold, "it's cold"}, {kCold, "it's freezing"}, {kCold, "are you cold"}, {kCold, "brr"},
    {kHot, "it's hot"}, {kHot, "it's so hot"}, {kHot, "are you hot"}, {kHot, "it's warm"},
    {kBirthday, "happy birthday"}, {kBirthday, "it's my birthday"}, {kBirthday, "party time"},
    {kBirthday, "let's party"}, {kBirthday, "celebrate"},
    {kMusic, "listen to this"}, {kMusic, "do you like music"}, {kMusic, "this is my song"},
    {kMusic, "turn it up"}, {kMusic, "drop the beat"},
    {kQuiet, "be quiet"}, {kQuiet, "shh"}, {kQuiet, "shush"}, {kQuiet, "quiet please"}, {kQuiet, "hush"},
    {kFriend, "you're my friend"}, {kFriend, "best friends"}, {kFriend, "be my friend"},
    {kFriend, "are we friends"}, {kFriend, "buddy"}, {kFriend, "my little buddy"},
    {kWhoAmI, "who am i"}, {kWhoAmI, "do you know me"}, {kWhoAmI, "do you remember me"},
    {kWhoAmI, "do you like me"}, {kWhoAmI, "do you love me"},
    {kWow, "wow"}, {kWow, "amazing"}, {kWow, "awesome"}, {kWow, "cool"}, {kWow, "incredible"},
    {kWow, "nice"}, {kWow, "sweet"},
};
// clang-format on
const std::size_t kPhraseCount = sizeof(kPhrases) / sizeof(kPhrases[0]);

}  // namespace pet
