#include "speech_ear.h"
#include "pet/vocab.h"

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <mooncake_log.h>
#include <vector>

#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "model_path.h"
extern "C" {
#include "flite_g2p.h"  // header lacks C++ guards
}

#include <cstdlib>
#include <cstring>

namespace {
constexpr const char* kTag      = "Pet-Speech";
constexpr int kDurationMs       = 6000;    // MultiNet segment before it times out and resets
// MultiNet discards guesses below its own threshold (results never scored under ~0.14).
// The user prefers an eager pet over a deaf one, so let near misses through.
constexpr float kDetThreshold   = 0.08f;
constexpr std::size_t kStreamSz = 96000;   // bytes: 3 s of 16 kHz audio (PSRAM), so a
                                           // burst of speech never drops audio while the
                                           // decoder catches up

// Compare phoneme strings ignoring leading/trailing spaces.
bool samePhonemes(const char* a, const char* b)
{
    auto trim = [](const char*& s, std::size_t& n) {
        while (*s == ' ') ++s;
        n = std::strlen(s);
        while (n && s[n - 1] == ' ') --n;
    };
    std::size_t na, nb;
    trim(a, na);
    trim(b, nb);
    return na == nb && std::strncmp(a, b, na) == 0;
}
}  // namespace

bool SpeechEar::begin(int core)
{
    auto* models = esp_srmodel_init("model");
    if (!models) {
        mclog::tagError(kTag, "no speech models in the 'model' partition");
        return false;
    }
    char* name = esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
    if (!name) {
        mclog::tagError(kTag, "no English MultiNet model found");
        esp_srmodel_deinit(models);
        return false;
    }
    auto* mn = esp_mn_handle_from_name(name);
    auto* md = mn->create(name, kDurationMs);
    if (!md) {
        mclog::tagError(kTag, "MultiNet create failed");
        esp_srmodel_deinit(models);
        return false;
    }

    // Copy all weights to PSRAM if the model supports it (MultiNet7 leaves this NULL).
    if (mn->switch_loader_mode) {
        if (auto* fast = mn->switch_loader_mode(md, ESP_MN_LOAD_FROM_PSRAM)) md = fast;
    }

    esp_mn_commands_alloc(mn, md);
    esp_mn_commands_clear();
    // Prefer dictionary pronunciations (generated offline); fall back to the chip's own
    // letter-to-sound rules if the table doesn't match the phrase list.
    int by_dict = 0, by_rules = 0, differ = 0;
    for (std::size_t i = 0; i < pet::kPhraseCount; ++i) {
        const char* text = pet::kPhrases[i].text;
        const int id     = pet::kPhrases[i].intent + 1;  // command IDs must start at 1
        const char* ph   = (i < pet::kPhrasePhonemeCount && std::strcmp(pet::kPhrasePhonemes[i].text, text) == 0)
                               ? pet::kPhrasePhonemes[i].phonemes
                               : nullptr;
        if (ph) {
            if (char* rules = flite_g2p(text, 1)) {
                if (!samePhonemes(rules, ph)) {
                    differ++;
                    mclog::tagInfo(kTag, "pron \"{}\": rules \"{}\" -> dict \"{}\"", text, rules, ph);
                }
                free(rules);
            }
            if (esp_mn_commands_phoneme_add(id, text, ph) == ESP_OK) {
                by_dict++;
                continue;
            }
            mclog::tagWarn(kTag, "dict pronunciation rejected: \"{}\" ({})", text, ph);
        }
        if (esp_mn_commands_add(id, text) == ESP_OK) by_rules++;
    }
    mclog::tagInfo(kTag, "pronunciations: {} dictionary ({} differ from rules), {} rules-only", by_dict, differ,
                   by_rules);
    esp_mn_error_t* err = esp_mn_commands_update();
    if (err) {
        for (int i = 0; i < err->num; ++i) {
            mclog::tagWarn(kTag, "rejected phrase: {}", err->phrases[i]->string ? err->phrases[i]->string : "?");
        }
    }

    if (mn->set_det_threshold) {
        mn->set_det_threshold(md, kDetThreshold);
        mclog::tagInfo(kTag, "detection threshold {:.2f}", kDetThreshold);
    }

    _models = models;
    _mn     = mn;
    _md     = md;
    _chunk  = mn->get_samp_chunksize(md);
    mclog::tagInfo(kTag, "model {} ready: {} phrases, rate {} Hz, chunk {} samples, free psram {} KB, internal {} KB", name,
                   pet::kPhraseCount, mn->get_samp_rate(md), _chunk,
                   heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
                   heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    _stream_mem = static_cast<uint8_t*>(heap_caps_malloc(kStreamSz + 1, MALLOC_CAP_SPIRAM));
    if (_stream_mem) {
        _stream = xStreamBufferCreateStatic(kStreamSz, _chunk * sizeof(int16_t), _stream_mem, &_stream_ctl);
    }
    _done   = xSemaphoreCreateBinary();
    _running.store(true);
    if (!_stream || !_done || xTaskCreatePinnedToCore(entry, "pet-speech", 6144, this, 1, &_task, core) != pdPASS) {
        mclog::tagError(kTag, "speech task failed");
        _running.store(false);
        _task = nullptr;
        end();
        return false;
    }
    _ready = true;
    return true;
}

void SpeechEar::end()
{
    if (_task) {
        _running.store(false);
        xSemaphoreTake(_done, portMAX_DELAY);
        _task = nullptr;
    }
    if (_md) {
        esp_mn_commands_free();
        static_cast<const esp_mn_iface_t*>(_mn)->destroy(static_cast<model_iface_data_t*>(_md));
        _md = nullptr;
    }
    if (_models) {
        esp_srmodel_deinit(static_cast<srmodel_list_t*>(_models));
        _models = nullptr;
    }
    if (_stream) vStreamBufferDelete(_stream);
    if (_stream_mem) heap_caps_free(_stream_mem);
    _stream_mem = nullptr;
    if (_done) vSemaphoreDelete(_done);
    _stream = nullptr;
    _done   = nullptr;
    _ready  = false;
    _backlog_ms.store(0);
}

void SpeechEar::feed(const int16_t* pcm, std::size_t count)
{
    if (!_ready) return;
    // If the recognizer falls behind, drop audio rather than block the mic task.
    const std::size_t bytes = count * sizeof(int16_t);
    if (xStreamBufferSend(_stream, pcm, bytes, 0) < bytes) _dropped.fetch_add(1);
}

SpeechEar::Heard SpeechEar::poll()
{
    Heard h;
    h.intent = _heard_intent.exchange(-1);
    h.prob   = _heard_prob.load();
    return h;
}

void SpeechEar::entry(void* arg)
{
    auto* self = static_cast<SpeechEar*>(arg);
    self->loop();
    xSemaphoreGive(self->_done);
    vTaskDelete(nullptr);
}

void SpeechEar::loop()
{
    auto* mn = static_cast<const esp_mn_iface_t*>(_mn);
    auto* md = static_cast<model_iface_data_t*>(_md);
    std::vector<int16_t> buf(_chunk);
    const std::size_t want = _chunk * sizeof(int16_t);
    uint32_t chunks = 0, behind = 0;
    int64_t busy_us = 0, next_log = esp_timer_get_time() + 5000000;

    while (_running.load()) {
        if (_flush.exchange(false)) {
            xStreamBufferReset(_stream);
            mn->clean(md);
        }
        std::size_t got = 0;
        while (got < want && _running.load()) {
            got += xStreamBufferReceive(_stream, reinterpret_cast<uint8_t*>(buf.data()) + got, want - got,
                                        pdMS_TO_TICKS(50));
        }
        if (got < want) break;

        const int64_t t0 = esp_timer_get_time();
        const esp_mn_state_t st = mn->detect(md, buf.data());
        busy_us += esp_timer_get_time() - t0;
        chunks++;
        const std::size_t pending = xStreamBufferBytesAvailable(_stream);
        _backlog_ms.store(pending / 32, std::memory_order_relaxed);  // 32 bytes per ms at 16 kHz
        if (pending > 16000) behind++;                                // > 0.5 s backlog

        if (st == ESP_MN_STATE_DETECTED) {
            esp_mn_results_t* r = mn->get_results(md);
            if (r && r->num > 0) {
                const int intent = r->command_id[0] - 1;
                const float prob = r->prob[0];
                const bool ok    = intent >= 0 && static_cast<std::size_t>(intent) < pet::kIntentCount && prob >= minProb;
                mclog::tagInfo(kTag, "{} \"{}\" -> {} p={:.2f}{}", ok ? "HEARD" : "ignored", r->string,
                               intent >= 0 && static_cast<std::size_t>(intent) < pet::kIntentCount
                                   ? pet::kIntents[intent].name
                                   : "?",
                               prob, r->num > 1 ? " (+alts)" : "");
                if (ok) {
                    _heard_prob.store(prob);
                    _heard_intent.store(intent);
                }
            }
            mn->clean(md);
        } else if (st == ESP_MN_STATE_TIMEOUT) {
            mn->clean(md);
        }

        const int64_t now = esp_timer_get_time();
        if (now >= next_log) {
            // CPU share: chunk duration is _chunk / 16 kHz.
            const float load = chunks ? (busy_us / 1000.0f) / (chunks * _chunk / 16.0f) : 0;
            mclog::tagInfo(kTag, "load {:.0f}% chunks {} behind {} backlog {} ms dropped {}", load * 100, chunks,
                           behind, xStreamBufferBytesAvailable(_stream) / 32, _dropped.exchange(0));
            chunks = behind = 0;
            busy_us  = 0;
            next_log = now + 5000000;
        }
    }
}
