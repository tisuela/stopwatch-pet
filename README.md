# stopwatch-pet

Firmware for the [M5Stack StopWatch](https://docs.m5stack.com/) (ESP32-S3, round AMOLED) with
**Pet**: a little glowing creature that lives on the watch and reacts to how you treat it.
It's built on top of M5Stack's official user demo (everything from the original demo still works;
see [below](#original-m5stack-demo)).

## What the pet does

- **Motion** – tilt the watch and it rolls around the screen; shake it and it gets dizzy (keep shaking and it gets cross);
  tap the case and it notices; lay the watch face-down and it goes to sleep.
- **Sound** – reacts to claps and dances when music with a beat is playing.
- **Touch** – stroke it to pet it (it purrs with the vibration motor); poke empty space and it comes to look.
- **Buttons** – button A ("previous") drops a treat that rolls downhill; button B ("next") shows its needs ring
  (fullness, energy, happiness). Needs change over time and are saved between sessions.
- **Speech** – always listening, fully offline. It understands ~350 English phrases
  ("hello", "are you hungry", "tell me a joke", "go to sleep", "who's a good boy", "spin around",
  "I love you", …) and answers with a speech bubble, a babbling voice and an animation.
  Its name is **Pip**. Questions like "are you hungry" or "how are you" are answered from its
  real stats. Recognition is Espressif's [ESP-SR](https://github.com/espressif/esp-sr) MultiNet7
  running on the chip; nothing is sent anywhere.

Open it from the launcher: **Pet**.

Code: `main/apps/app_pet/` (the platform-independent parts – motion, hearing, physics, brain,
vocabulary – are in `pet/` and have host tests).

## Build and flash

You need [ESP-IDF v5.5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/index.html)
(`. ~/esp/esp-idf/export.sh`).

**1. Fetch the board dependencies** (M5Stack's script):

```bash
python3 ./fetch_repos.py
```

**2. Fetch the speech library.** The ESP-SR registry package is a 191 MB zip, so the build uses
a trimmed copy (~26 MB) kept *next to* this repo, at `../refs/sr262/esp-sr`:

```bash
curl -s "https://api.github.com/repos/espressif/esp-sr/git/trees/376985dc51ba8f801f524df898f760f5a315ddb3?recursive=1" -o /tmp/sr_tree.json
python3 tools/esp_sr/fetch_sr.py /tmp/sr_tree.json ../refs/sr262/esp-sr
```

The script resumes and verifies every file, so just re-run it if your connection drops.
Details: [tools/esp_sr/README.md](tools/esp_sr/README.md).

**3. Build and flash:**

```bash
idf.py -DIDF_TARGET=esp32s3 build
idf.py -p /dev/cu.usbmodemXXXX flash
```

> **Heads-up: this changes the partition table.** The `storage` partition shrinks from 4 MB to
> 1 MB to make room for a 3 MB `model` partition holding the speech model. On first boot the
> badge storage is reformatted, so anything saved there by the stock firmware is lost.
> Take a full backup before the first flash so you can always go back:
>
> ```bash
> esptool.py --port /dev/cu.usbmodemXXXX read_flash 0 0x1000000 stopwatch-backup.bin
> # restore later with:
> esptool.py --port /dev/cu.usbmodemXXXX write_flash 0x0 stopwatch-backup.bin
> ```

After the first full flash, `idf.py -p … app-flash` is enough for code changes (it leaves the
model and storage alone).

The PlatformIO build described below does not include the speech library; use ESP-IDF for the pet.

## Tests

The pet's logic runs on your computer, no hardware needed:

```bash
test/pet_host/run.sh
```

## Changing what it understands

Phrases and reactions live in `main/apps/app_pet/pet/vocab.cpp` (max 400 phrases). Each phrase
is registered with a dictionary pronunciation from `pet/vocab_phonemes.cpp`, which is generated:

```bash
python3 -m venv .g2p && .g2p/bin/pip install g2p_en
.g2p/bin/python -c "import nltk; nltk.download('averaged_perceptron_tagger_eng')"
.g2p/bin/python tools/esp_sr/gen_phonemes.py
```

Re-run it after editing phrases (the host tests fail if the table is stale). Words the dictionary
doesn't know can be spelled out in `OVERRIDES` in that script.

The serial log (`idf.py monitor`) shows what the pet heard (`Pet-Speech HEARD …` with a score)
and how busy the recognizer is, which is handy for tuning.

## Credits

- Base firmware: [M5Stack M5StopWatch-UserDemo](https://github.com/m5stack/M5StopWatch-UserDemo) (MIT).
- Pet face: adapted from [TamaFi](https://github.com/CiferTech/TamaFi) by CiferTech (MIT, see
  `main/apps/app_pet/pet/face/LICENSE.TamaFi`).
- Speech recognition: [Espressif ESP-SR](https://github.com/espressif/esp-sr) (Espressif license;
  the models may only be used on Espressif chips).

## Original M5Stack demo
M5Stack StopWatch user demo for hardware evaluation. The same firmware supports the C152 and C152-V11 touch controllers, with a multitouch test under **Settings → Diagnostics** on the V11.

### Build

#### Fetch Dependencies

```bash
python3 ./fetch_repos.py
```

#### Tool Chains

[ESP-IDF v5.5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/index.html)

#### Build

```bash
idf.py -DIDF_TARGET=esp32s3 build
```

#### Flash

```bash
idf.py flash
```

### FluidBox Integration
With genuine thanks to [omiya-bonsai](https://github.com/omiya-bonsai) for the open-source "FluidBox" fluid simulation demo for the M5Stack Stopwatch.
Incorporated into the *M5StopWatch-UserDemo* project by [Simon J. Stuart](https://github.com/LK-Simon)

### Power LED Off while Display On
Incorporated into the *M5StopWatch-UserDemo* project by [Simon J. Stuart](https://github.com/LK-Simon) the green power indicator LED will now switch off when the AMOLED display is on. This will save a small amount of power, but also eliminate the distracting green LED when it is not necessary.

### PlatformIO/PIOArduino build support
Incorporated into the *M5StopWatch-UserDemo* project by [Simon J. Stuart](https://github.com/LK-Simon) you can now load the repository folder in Visual Studio Code with either PlatformIO or PIOArduino installed, and build/upload the demo directly to your M5Stack StopWatch device.

The pinned platform requires Core 6.2 or newer. The command below uses [PIOArduino Core 6.2.0](https://pypi.org/project/pioarduino/6.2.0/).

```bash
pio run -e m5stack-stopwatch
```

See [the SDL simulator instructions](simu/README.md) for desktop builds.
