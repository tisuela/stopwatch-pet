# ESP-SR (speech recognition) for the Pet app

The Pet app understands ~350 English phrases with Espressif's ESP-SR MultiNet7
(offline, on the ESP32-S3). The registry package is a 191 MB zip with every chip
and language, so the build uses a trimmed copy of ESP-SR 2.6.2 (git commit
376985dc51ba8f801f524df898f760f5a315ddb3): the esp32s3 libraries, headers and
the English MultiNet7 model, about 26 MB.

Fetch it next to this repo (main/idf_component.yml points at ../../refs/sr262/esp-sr):

    curl -s "https://api.github.com/repos/espressif/esp-sr/git/trees/376985dc51ba8f801f524df898f760f5a315ddb3?recursive=1" -o /tmp/sr_tree.json
    python3 tools/esp_sr/fetch_sr.py /tmp/sr_tree.json ../refs/sr262/esp-sr

The model is packed into srmodels.bin and flashed to the `model` partition
(3 MB, see partitions.csv) by `idf.py flash`.

ESP-SR license: Espressif MIT-style, models may only be used on Espressif chips.

Pronunciations for the phrases are generated offline by `gen_phonemes.py` (g2p_en,
the same conversion as esp-sr's tool/multinet_g2p.py); see the main README.
