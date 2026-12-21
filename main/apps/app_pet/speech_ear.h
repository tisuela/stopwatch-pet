// Always-listening English phrase recognizer for the pet, on top of ESP-SR MultiNet.
// Runs its own task: feed() 16 kHz mono PCM from the mic task; poll() results.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

class SpeechEar {
public:
    struct Heard {
        int intent = -1;  // index into pet::kIntents, -1 if nothing
        float prob = 0;
    };

    // Loads the model from the "model" partition and registers pet::kPhrases.
    bool begin(int core);
    void end();
    bool ready() const
    {
        return _ready;
    }

    // Called from the mic task with 16 kHz samples. Never blocks.
    void feed(const int16_t* pcm, std::size_t count);
    // Drop buffered audio and reset the decoder (e.g. after the pet made a sound).
    void flush()
    {
        _flush.store(true);
    }
    // Audio waiting to be recognized, in ms (0 when caught up). Safe from any task.
    uint32_t backlogMs() const
    {
        return _backlog_ms.load(std::memory_order_relaxed);
    }
    // Latest result, once.
    Heard poll();

    // Detection threshold on MultiNet's probability (0..1); results below are only logged.
    float minProb = 0.0f;

private:
    static void entry(void* arg);
    void loop();

    bool _ready = false;
    std::atomic<bool> _running{false};
    std::atomic<bool> _flush{false};
    std::atomic<int> _heard_intent{-1};
    std::atomic<float> _heard_prob{0};
    StreamBufferHandle_t _stream = nullptr;
    StaticStreamBuffer_t _stream_ctl{};
    uint8_t* _stream_mem = nullptr;
    std::atomic<uint32_t> _dropped{0};
    std::atomic<uint32_t> _backlog_ms{0};  // feed() calls that didn't fit
    TaskHandle_t _task           = nullptr;
    SemaphoreHandle_t _done      = nullptr;

    // ESP-SR handles (opaque here)
    void* _models = nullptr;
    const void* _mn = nullptr;
    void* _md     = nullptr;
    int _chunk    = 0;
};
