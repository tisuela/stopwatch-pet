# Pet app

A small blob that lives in the round screen. Built on TamaFi's face renderer
(MIT) and this repo's FluidBox IMU-physics pattern; see `THIRD_PARTY_NOTICES.md`.

## What it does
| You do | Pet does |
|---|---|
| Tilt the watch | rolls downhill, eyes lead; bumps the rim with a squash + buzz |
| Lay it flat | drifts back to the middle |
| Shake | dizzy ("whoaa~"); 3 shakes within 20 s → angry ("stop that!") |
| Knock / tap the case | hops, confused "?" |
| Turn face-down | yawns and sleeps; turn face-up to wake it |
| Clap | startles ("!"), hop, chirp |
| Talk near it | listening face + a small pulse at the top of the rim |
| Play music (steady beat) | excited, hops on the beat |
| Hold a finger on it | love eyes + purr vibration; happy chirp when you let go |
| Tap empty screen | scoots towards your finger |
| **KeyA** | drops a treat from the top: tilt to roll it into the pet (it also wanders over) |
| **KeyB** | needs ring: food (orange), energy (green), joy (pink) |
| **A + B** | back to the launcher |

Needs drift while the app is open and (using the RTC) while it's closed: it gets
hungry, rests, and gets lonely if ignored. If it's exhausted and left alone it
dozes off; a tap or clap wakes it (grumpily). State is saved to NVS namespace
`pet` on close and every 2 minutes.

## Layout
```
app_pet.{h,cpp}     app: threads, input, rendering, chirps, persistence
pet/motion.*        accel-only shake / tap / face-down detector
pet/hearing.*       noise-floor "hearing", clap, beat/music detector
pet/body.*          gravity ball in the circle + squash/stretch + hop
pet/brain.*         needs, mood selection, reactions
pet/face/           TamaFi face (vendored) + face_port.h shim
```
Host tests for the pure-logic modules: `test/pet_host/run.sh`.

## Tuning on the device
`idf.py -p /dev/cu.usbmodem2101 monitor` prints `Pet-Ear level … floor … hearing …`
every 2 s and `motion event N` on gestures. Thresholds live in
`MotionTuning` (motion.h), `HearingTuning` (hearing.h) and `BodyTuning` (body.h).
If face-down never triggers, flip the sign of `faceDownZ`/`faceUpZ`.
