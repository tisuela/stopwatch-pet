#!/usr/bin/env bash
# Build and run the pet logic tests on the host (no ESP-IDF needed).
set -euo pipefail
cd "$(dirname "$0")"
P=../../main/apps/app_pet/pet
c++ -std=c++17 -O1 -Wall -Wextra -o /tmp/pet_host_test test_pet.cpp $P/motion.cpp $P/hearing.cpp $P/body.cpp $P/brain.cpp $P/vocab.cpp $P/vocab_phonemes.cpp
/tmp/pet_host_test
