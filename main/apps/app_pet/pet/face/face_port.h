/*
 * Compatibility shim that lets TamaFi's face renderer (Arduino + TFT_eSPI)
 * build unchanged-in-spirit on ESP-IDF + M5GFX.
 *
 * TamaFi: https://github.com/CiferTech/TamaFi (MIT, see LICENSE.TamaFi)
 * Vendored from commit 91aab7d4a73bbd78e17b86d0a35ee92c7b070995.
 */
#pragma once

#include <type_traits>

#include <M5GFX.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <cmath>
#include <cstdint>
#include <cstdlib>

// TFT_eSPI -> M5GFX. LovyanGFX keeps TFT_eSPI-compatible drawing names, and
// treats uint16_t / int colours as RGB565 exactly like TFT_eSPI.
using TFT_eSPI    = LGFX_Device;
using TFT_eSprite = LGFX_Sprite;

inline uint32_t millis()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

// TamaFi prints a few diagnostics; they are not needed on the watch.
struct TamafiSerialStub {
    template <typename... Args>
    void printf(const char*, Args...)
    {
    }
    void println(const char*)
    {
    }
};
inline TamafiSerialStub Serial;  // C++17 inline variable: no unused warning

// Arduino's min/max are macros that accept mixed argument types; std::min/max don't.
template <typename A, typename B>
constexpr std::common_type_t<A, B> min(A a, B b)  // by value: decltype(a<b?a:b) would be a dangling A&
{
    return b < a ? b : a;
}
template <typename A, typename B>
constexpr std::common_type_t<A, B> max(A a, B b)
{
    return a < b ? b : a;
}

// TamaFi defines its own static lerp(); C++20 <cmath> already exports std::lerp
// into the global namespace. Rename TamaFi's (headers above are already included).
#define lerp tamafi_lerp

// Face configuration (TamaFi config.h equivalents).
#define TAMAFI_FACE_USE_FULL_SPRITE   1
#define TAMAFI_FACE_USE_STATIC_SPRITE 0  // static sprite relies on TFT_eSPI internals
#define TAMAFI_FACE_SPRITE_BPP        16
