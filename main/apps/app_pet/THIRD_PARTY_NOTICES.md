# Pet app — third-party notices

## TamaFi (MIT)
<https://github.com/CiferTech/TamaFi>, commit `91aab7d4a73bbd78e17b86d0a35ee92c7b070995`.
Copyright (c) 2024 CiferTech. Full licence text: `pet/face/LICENSE.TamaFi`.

- `pet/face/face.cpp`, `pet/face/face.h`, `pet/face/ui_glcd.h` are vendored from `TamaFi/`.
  Changes are limited to: building against `face_port.h` (TFT_eSPI→M5GFX aliases, `millis()`,
  `min`/`max`, `lerp` rename), allocating the sprite in PSRAM, and an added `faceShutdown()`.
- `pet/hearing.cpp` adapts the noise-floor / hysteresis / holdoff logic of `TamaFi/mic.cpp`.
- `pet/motion.cpp` adapts the windowed gesture idea of `TamaFi/mpu.cpp` to accelerometer-only input.
- `pet/brain.cpp` is modelled on the needs + mood + event-hook structure of `TamaFi/pet_state.cpp`.

## claude-desktop-buddy-cardputer (MIT)
<https://github.com/y88huang/claude-desktop-buddy-cardputer> — Copyright 2026 Anthropic, PBC.
The face-down nap and shake→dizzy behaviours follow its approach on the same BMI270 IMU.
No code or artwork (including the `bufo` GIFs, which are not MIT) is included.

## FluidBox (this repository)
The IMU → gravity / shake-kick body physics follows `main/apps/app_fluidbox/`.
