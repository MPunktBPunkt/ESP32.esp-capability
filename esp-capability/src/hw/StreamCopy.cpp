#include "StreamCopy.h"

#include <esp_async_memcpy.h>
#include <esp_attr.h>
#include <esp_cache.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <string.h>

namespace caphw {
namespace {

DRAM_ATTR volatile uint32_t gStreamDone;

bool streamIsr(async_memcpy_handle_t, async_memcpy_event_t*, void*) {
    gStreamDone++;
    return false;
}

const uint32_t kSizes[] = {65536, 32768, 16384, 4096};
const int64_t kHoldUs = 5000000;
const int64_t kDmaTimeoutUs = 500000;
const unsigned kSingles = 8;

void setWhy(cap::StreamStep& step, const char* text) {
    unsigned i = 0;
    for (; text != 0 && text[i] != 0 && i + 1 < sizeof(step.why); ++i) {
        const char c = text[i];
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        step.why[i] = ok ? c : '_';
    }
    step.why[i] = 0;
}

void put32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16);
    p[3] = static_cast<uint8_t>(v >> 24);
}

uint32_t get32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void fillIq(uint8_t* p, uint32_t n) {
    uint32_t sample = 0;
    for (uint32_t i = 8; i + 1 < n; i += 2, ++sample) {
        const uint8_t iq = static_cast<uint8_t>(sample & 0xFF);
        p[i] = iq;
        p[i + 1] = static_cast<uint8_t>(~iq);
    }
}

bool cacheSync(void* p, uint32_t n, int flags, cap::StreamStep& step) {
    if (!esp_ptr_external_ram(p)) {
        return true;
    }
    const int base = flags | ESP_CACHE_MSYNC_FLAG_TYPE_DATA;
    esp_err_t err = esp_cache_msync(p, n, base);
    if (err != ESP_OK) {
        err = esp_cache_msync(p, n, base | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    }
    if (err == ESP_OK) {
        return true;
    }
    setWhy(step, esp_err_to_name(err));
    return false;
}

struct Engine {
    async_memcpy_handle_t mcp;
};

struct Pair {
    uint8_t* src[2];
    uint8_t* dst[2];
    int slots;
};

void freePair(Pair& pair) {
    for (int i = 0; i < 2; ++i) {
        if (pair.src[i] != nullptr) {
            heap_caps_free(pair.src[i]);
        }
        if (pair.dst[i] != nullptr) {
            heap_caps_free(pair.dst[i]);
        }
        pair.src[i] = nullptr;
        pair.dst[i] = nullptr;
    }
    pair.slots = 0;
}

bool regionOk(bool psram, const uint8_t* p) {
    if (p == nullptr) {
        return false;
    }
    const bool external = esp_ptr_external_ram(p);
    if (psram) {
        return external;
    }
    return !external && esp_ptr_dma_capable(p);
}

bool allocPair(uint32_t n, Pair& pair) {
    freePair(pair);
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) < n ||
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < n) {
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        pair.src[i] = static_cast<uint8_t*>(
            heap_caps_aligned_alloc(32, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
        pair.dst[i] = static_cast<uint8_t*>(heap_caps_aligned_alloc(32, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (pair.src[i] == nullptr || pair.dst[i] == nullptr ||
            heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 32768 || !regionOk(false, pair.src[i]) ||
            !regionOk(true, pair.dst[i])) {
            freePair(pair);
            return false;
        }
    }
    pair.slots = 2;
    return true;
}

bool submit(Engine& engine, uint8_t* dst, uint8_t* src, uint32_t n, cap::StreamStep& step, uint32_t& before) {
    if (!cacheSync(dst, n, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE, step)) {
        step.dma_errors++;
        return false;
    }
    before = gStreamDone;
    const esp_err_t err = esp_async_memcpy(engine.mcp, dst, src, n, streamIsr, nullptr);
    if (err != ESP_OK) {
        setWhy(step, esp_err_to_name(err));
        step.dma_errors++;
        step.overruns++;
        return false;
    }
    return true;
}

bool waitDma(uint8_t* dst, uint32_t n, uint32_t before, cap::StreamStep& step) {
    const int64_t t0 = esp_timer_get_time();
    const int64_t deadline = t0 + kDmaTimeoutUs;
    while (gStreamDone == before) {
        if (esp_timer_get_time() > deadline) {
            step.timeouts++;
            setWhy(step, "timeout");
            return false;
        }
    }
    step.dma_wait_us += esp_timer_get_time() - t0;
    cacheSync(dst, n, ESP_CACHE_MSYNC_FLAG_DIR_M2C, step);
    return true;
}

void noteSeq(cap::StreamStep& step, uint32_t got, uint32_t seq) {
    if (got == seq) {
        return;
    }
    if (seq > 0 && got + 1 == seq) {
        step.duplicates++;
    } else {
        step.drops++;
    }
}

void verify(uint8_t* dst, uint8_t* src, uint32_t n, uint32_t seq, cap::StreamStep& step) {
    const int64_t t0 = esp_timer_get_time();
    const uint32_t got = get32(dst);
    bool bad = got != seq;
    if (bad) {
        noteSeq(step, got, seq);
    }
    if (memcmp(dst, src, n) != 0) {
        bad = true;
        if (step.mismatches == 0) {
            for (uint32_t i = 0; i < n; ++i) {
                if (dst[i] != src[i]) {
                    step.first_off = i;
                    break;
                }
            }
        }
    }
    if (bad) {
        step.mismatches++;
        if (step.why[0] == 0) {
            setWhy(step, got == seq ? "payload" : "seq");
        }
    } else {
        step.last_seq = seq;
    }
    step.verify_us += esp_timer_get_time() - t0;
}

void noteLate(cap::StreamStep& step, uint32_t n, uint32_t svcUs) {
    if (svcUs > n / 32) {
        step.late32++;
    }
    if (svcUs > n / 80) {
        step.late80++;
    }
    if (svcUs > n / 160) {
        step.late160++;
    }
}

cap::StreamStep* addStep(cap::StreamSample& out, uint32_t n, bool sustain) {
    if (out.step_count >= cap::kStreamSteps) {
        return nullptr;
    }
    cap::StreamStep& step = out.steps[out.step_count++];
    memset(&step, 0, sizeof(step));
    step.ran = true;
    step.block = n;
    step.psram_bytes = n * 2;
    step.sustain = sustain;
    return &step;
}

void runSingles(Engine& engine, Pair& pair, uint32_t n, cap::StreamStep& step) {
    step.accepted = true;
    const int64_t t0 = esp_timer_get_time();
    for (unsigned i = 0; i < kSingles; ++i) {
        const uint32_t seq = i + 1;
        put32(pair.src[0], seq);
        put32(pair.src[0] + 4, 0);
        uint32_t before = 0;
        if (!submit(engine, pair.dst[0], pair.src[0], n, step, before) ||
            !waitDma(pair.dst[0], n, before, step)) {
            break;
        }
        verify(pair.dst[0], pair.src[0], n, seq, step);
        step.copies++;
    }
    step.duration_us = esp_timer_get_time() - t0;
}

void checkBlock(uint8_t* dst, uint8_t* src, uint32_t n, uint32_t seq, int fullEvery, cap::StreamStep& step) {
    const bool full = fullEvery <= 1 || (seq % static_cast<uint32_t>(fullEvery)) == 0;
    if (full) {
        verify(dst, src, n, seq, step);
        return;
    }
    const int64_t t0 = esp_timer_get_time();
    const uint32_t got = get32(dst);
    bool bad = got != seq;
    if (bad) {
        noteSeq(step, got, seq);
    } else {
        const uint32_t last = ((n - 8) / 2) - 1;
        const uint8_t il = static_cast<uint8_t>(last & 0xFF);
        bad = dst[8] != 0 || dst[9] != 0xFF || dst[n - 2] != il || dst[n - 1] != static_cast<uint8_t>(~il);
    }
    if (bad) {
        step.mismatches++;
        if (step.why[0] == 0) {
            setWhy(step, "ends");
        }
    } else {
        step.last_seq = seq;
    }
    step.verify_us += esp_timer_get_time() - t0;
}

void runHold(Engine& engine, Pair& pair, uint32_t n, cap::StreamStep& step, int fullEvery) {
    step.accepted = true;
    step.full_check = fullEvery <= 1;
    fillIq(pair.src[0], n);
    memcpy(pair.src[1], pair.src[0], n);

    // One warmup block, outside the timed window, so the first counted DMA is already in flight.
    put32(pair.src[0], 1);
    put32(pair.src[0] + 4, 0);
    uint32_t before = 0;
    if (!submit(engine, pair.dst[0], pair.src[0], n, step, before) ||
        !waitDma(pair.dst[0], n, before, step)) {
        step.duration_us = 0;
        return;
    }
    checkBlock(pair.dst[0], pair.src[0], n, 1, fullEvery, step);

    uint32_t seq = 2;
    put32(pair.src[0], seq);
    put32(pair.src[0] + 4, 0);
    const int64_t t0 = esp_timer_get_time();
    if (!submit(engine, pair.dst[0], pair.src[0], n, step, before)) {
        step.duration_us = esp_timer_get_time() - t0;
        return;
    }
    int inflight = 0;
    uint32_t seqInflight = seq;
    ++seq;
    int64_t prev = t0;
    bool needDrain = true;
    while (esp_timer_get_time() - t0 < kHoldUs) {
        const int nxt = inflight ^ 1;
        put32(pair.src[nxt], seq);
        put32(pair.src[nxt] + 4, 0);
        if (!waitDma(pair.dst[inflight], n, before, step)) {
            needDrain = false;
            break;
        }
        if (!submit(engine, pair.dst[nxt], pair.src[nxt], n, step, before)) {
            checkBlock(pair.dst[inflight], pair.src[inflight], n, seqInflight, fullEvery, step);
            step.copies++;
            needDrain = false;
            break;
        }
        checkBlock(pair.dst[inflight], pair.src[inflight], n, seqInflight, fullEvery, step);
        const int64_t now = esp_timer_get_time();
        if (step.copies > 2) {
            noteLate(step, n, static_cast<uint32_t>(now - prev));
        }
        prev = now;
        step.copies++;
        inflight = nxt;
        seqInflight = seq;
        ++seq;
        needDrain = true;
        if ((step.copies & 15u) == 0) {
            esp_task_wdt_reset();
        }
    }
    if (needDrain && waitDma(pair.dst[inflight], n, before, step)) {
        checkBlock(pair.dst[inflight], pair.src[inflight], n, seqInflight, fullEvery, step);
        step.copies++;
    }
    step.duration_us = esp_timer_get_time() - t0;
}

void stamp(cap::StreamSample& out, bool after) {
    const uint32_t internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if (after) {
        out.heap_internal_after = internal;
        out.psram_after = psram;
        return;
    }
    out.heap_internal_before = internal;
    out.psram_before = psram;
    out.psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    out.core = static_cast<int>(xPortGetCoreID());
}

}  // namespace

void measureMemStream(cap::StreamSample& out) {
    memset(&out, 0, sizeof(out));
    memcpy(out.engine, "dma", 4);
    memcpy(out.api, "gdma_ahb", 9);
    out.buffers = 2;
    stamp(out, false);

    async_memcpy_config_t cfg = {};
    cfg.backlog = 8;
    cfg.dma_burst_size = 16;
    cfg.flags = 0;
    async_memcpy_handle_t mcp = nullptr;
    const esp_err_t installed = esp_async_memcpy_install_gdma_ahb(&cfg, &mcp);
    if (installed != ESP_OK || mcp == nullptr) {
        const char* name = installed == ESP_OK ? "dma_install_failed" : esp_err_to_name(installed);
        snprintf(out.api_error, sizeof(out.api_error), "%s", name);
        stamp(out, true);
        return;
    }
    Engine engine = {};
    engine.mcp = mcp;

    for (unsigned s = 0; s < sizeof(kSizes) / sizeof(kSizes[0]); ++s) {
        const uint32_t n = kSizes[s];
        Pair pair = {};
        cap::StreamStep* single = addStep(out, n, false);
        cap::StreamStep* hold = addStep(out, n, true);
        cap::StreamStep* transport = addStep(out, n, true);
        if (!allocPair(n, pair)) {
            if (single != nullptr) {
                setWhy(*single, "no_mem");
            }
            if (hold != nullptr) {
                setWhy(*hold, "no_mem");
            }
            if (transport != nullptr) {
                setWhy(*transport, "no_mem");
            }
            freePair(pair);
            continue;
        }
        fillIq(pair.src[0], n);
        if (single != nullptr) {
            runSingles(engine, pair, n, *single);
        }
        if (hold != nullptr) {
            runHold(engine, pair, n, *hold, 1);
        }
        if (transport != nullptr) {
            runHold(engine, pair, n, *transport, 8);
        }
        freePair(pair);
    }

    esp_async_memcpy_uninstall(mcp);
    stamp(out, true);
}

}  // namespace caphw
