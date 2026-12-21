# Notes for coding agents

ESP-IDF firmware for the M5Stack StopWatch (ESP32-S3, 8 MB octal PSRAM, 16 MB flash), based on
M5Stack's user demo. Our work is the **Pet** app in `main/apps/app_pet/`. See README.md for what
it does and how to set up.

## Working on the device

- **Ask before anything that writes to the watch** (`flash`, `app-flash`, `erase_flash`,
  `write_flash`, efuse). Reading (`chip_id`, `read_flash`, serial monitor) is fine. Show the command first.
- `idf.py app-flash` touches only the app. `idf.py flash` also writes the partition table, the
  3 MB speech model and the bootloader. Use it only when those changed.
- Serial port is `/dev/cu.usbmodem*` (USB-Serial-JTAG). Opening it doesn't reset the chip.
- To check behaviour, read the serial log rather than guessing. Tags: `Pet-Speech` (HEARD/ignored
  with score, load, backlog, dropped), `Pet-Tick` (CPU used by `onRunning`), `Pet-Render`
  (fps and timings), `Pet-Ear` (mic level), `Pet-IMU`, `Pet-Voice`.

## Build

```bash
. ~/esp/esp-idf/export.sh          # ESP-IDF v5.5.5
idf.py build
test/pet_host/run.sh               # pet logic tests on the host, run after touching pet/
```

- ESP-SR is **outside the repo** at `../refs/sr262/esp-sr` (`override_path` in
  `main/idf_component.yml`). Fetch it with `tools/esp_sr/fetch_sr.py` (see README).
- `main/CMakeLists.txt` globs sources: after adding a `.cpp`, run `idf.py reconfigure`, or the
  link fails with undefined references.
- The build uses `-O2` and `-Werror`. `-O2` surfaces warnings `-Og` didn't (dangling refs,
  maybe-uninitialized).
- Edit `sdkconfig.defaults`, not `sdkconfig`. `sdkconfig` is generated and not committed. Delete a
  line from `sdkconfig` to have the default re-applied.
- `-O2`, 64 KB data cache and 32 KB instruction cache are required: without them speech recognition
  runs slower than real time.

## Pet architecture

- `pet/` is pure C++ with no ESP-IDF, and has host tests: motion (IMU gestures), hearing
  (claps, music), body (physics), brain (moods, needs, reactions), vocab (intents and phrases),
  resample, speech_gain.
- `app_pet.cpp` runs on the app core: `onRunning` (throttled to 200 Hz) does input, physics and
  brain; the `pet-audio` task reads the mic; `pet-render` runs on the **other** core.
- `speech_ear.cpp` runs MultiNet7 in its own task on the app core. Speech input is 44.1 kHz
  → 16 kHz, ×6 gain with a soft limiter, and a 3 s PSRAM stream buffer.
- **CPU budget on the app core is tight.** The recognizer uses about 70–90% of it. Anything heavy
  in `onRunning` or the audio task makes speech lag, so check `Pet-Speech backlog`. For example,
  `sinf` per sample for the voice used to cost ~0.5 s of CPU per second of audio; it now uses a
  lookup table.

## Speech gotchas (ESP-SR 2.6.2, MultiNet7 English)

- `switch_loader_mode` is NULL for MultiNet7. Calling it crashes. Null-check every iface function pointer.
- `flite_g2p.h` has no `extern "C"` guard; wrap the include.
- Max 400 phrases. Phrase strings must be unique (ESP-SR dedups by string).
- After editing phrases in `pet/vocab.cpp`, regenerate `pet/vocab_phonemes.cpp` with
  `tools/esp_sr/gen_phonemes.py` (needs a g2p_en venv; see README). Host tests fail if it's stale.
- Detection threshold is 0.08 on purpose. The owner prefers some false triggers over a pet that
  doesn't hear, so don't raise it or add confidence filtering unless asked.
- Known weak spots: "dance" is rarely recognized; "good boy" is heard as "goodbye" (longer forms
  like "who's a good boy" work).

## Git

- Default branch `pet-app` holds our work. `main` mirrors M5Stack upstream (remote `upstream`).
- Keep vendored code licensed: TamaFi face (`pet/face/LICENSE.TamaFi`), M5Stack MIT `LICENSE`.
