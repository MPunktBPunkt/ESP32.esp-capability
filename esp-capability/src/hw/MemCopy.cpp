#include "MemCopy.h"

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

DRAM_ATTR volatile uint32_t gDmaDone;

bool dmaIsr(async_memcpy_handle_t, async_memcpy_event_t*, void*) {
    gDmaDone++;
    return false;
}

enum class Where { Internal, Psram };

const uint32_t kSizes[5] = {1024, 4096, 16384, 65536, 262144};
const int64_t kBurstUs = 50000;
const int64_t kHoldUs = 3000000;
const int64_t kYieldUs = 400000;
const int64_t kDmaTimeoutUs = 500000;

void setWhy(cap::MemStep& step, const char* text) {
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

bool endsOk(const uint8_t* p, uint32_t n, uint32_t seq) {
    if (n < 16 || get32(p) != seq || get32(p + 4) != 0 || p[8] != 0 || p[9] != 0xFF) {
        return false;
    }
    const uint32_t last = ((n - 8) / 2) - 1;
    const uint8_t il = static_cast<uint8_t>(last & 0xFF);
    return p[n - 2] == il && p[n - 1] == static_cast<uint8_t>(~il);
}

void noteSeq(cap::MemStep& step, uint32_t got, uint32_t seq) {
    if (got == seq) {
        return;
    }
    if (seq > 0 && got + 1 == seq) {
        step.duplicates++;
    } else {
        step.drops++;
    }
}

uint32_t capsFor(Where where, bool dma) {
    if (where == Where::Psram) {
        return MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    }
    uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    if (dma) {
        caps |= MALLOC_CAP_DMA;
    }
    return caps;
}

uint8_t* allocOne(Where where, uint32_t size, bool dma) {
    uint8_t* p = static_cast<uint8_t*>(heap_caps_aligned_alloc(32, size, capsFor(where, dma)));
    if (p == nullptr && where == Where::Internal && dma) {
        p = static_cast<uint8_t*>(
            heap_caps_aligned_alloc(32, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    }
    return p;
}

bool regionOk(Where where, const uint8_t* p, bool dma) {
    if (p == nullptr) {
        return false;
    }
    const bool external = esp_ptr_external_ram(p);
    if (where == Where::Psram) {
        return external;
    }
    if (external) {
        return false;
    }
    return !dma || esp_ptr_dma_capable(p);
}

struct Pair {
    uint8_t* src;
    uint8_t* dst;
    uint32_t cap;
    char why[24];
};

void freePair(Pair& pair) {
    if (pair.src != nullptr) {
        heap_caps_free(pair.src);
    }
    if (pair.dst != nullptr) {
        heap_caps_free(pair.dst);
    }
    pair.src = nullptr;
    pair.dst = nullptr;
    pair.cap = 0;
}

bool allocPair(Where srcWhere, Where dstWhere, uint32_t size, bool dma, Pair& pair) {
    freePair(pair);
    pair.why[0] = 0;
    pair.src = allocOne(srcWhere, size, dma);
    pair.dst = allocOne(dstWhere, size, dma);
    if (pair.src == nullptr || pair.dst == nullptr ||
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 32768) {
        freePair(pair);
        memcpy(pair.why, "no_mem", 7);
        return false;
    }
    if (!regionOk(srcWhere, pair.src, dma) || !regionOk(dstWhere, pair.dst, dma)) {
        freePair(pair);
        memcpy(pair.why, "wrong_heap", 11);
        return false;
    }
    pair.cap = size;
    return true;
}

void allocMax(Where srcWhere, Where dstWhere, bool dma, const uint32_t* sizes, unsigned count, Pair& pair) {
    pair.src = nullptr;
    pair.dst = nullptr;
    pair.cap = 0;
    pair.why[0] = 0;
    for (int i = static_cast<int>(count) - 1; i >= 0; --i) {
        if (allocPair(srcWhere, dstWhere, sizes[i], dma, pair)) {
            return;
        }
    }
}

struct Engine {
    bool dma;
    async_memcpy_handle_t mcp;
};

bool cacheSync(void* p, uint32_t n, int flags, cap::MemStep& step) {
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

bool oneCopy(Engine& engine, uint8_t* dst, uint8_t* src, uint32_t n, cap::MemStep& step) {
    if (!engine.dma) {
        memcpy(dst, src, n);
        return true;
    }
    if (!cacheSync(src, n, ESP_CACHE_MSYNC_FLAG_DIR_C2M, step) ||
        !cacheSync(dst, n, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE, step)) {
        if (step.copies == 0) {
            step.rejected = true;
            step.accepted = false;
        } else {
            step.overruns++;
        }
        return false;
    }
    const uint32_t before = gDmaDone;
    const esp_err_t err = esp_async_memcpy(engine.mcp, dst, src, n, dmaIsr, nullptr);
    if (err != ESP_OK) {
        setWhy(step, esp_err_to_name(err));
        if (step.copies == 0) {
            step.rejected = true;
            step.accepted = false;
        } else {
            step.overruns++;
        }
        return false;
    }
    const int64_t deadline = esp_timer_get_time() + kDmaTimeoutUs;
    while (gDmaDone == before) {
        if (esp_timer_get_time() > deadline) {
            step.timeouts++;
            setWhy(step, "timeout");
            return false;
        }
    }
    // The completion callback has run. A failed invalidate must not hide the bytes from the compare.
    cacheSync(dst, n, ESP_CACHE_MSYNC_FLAG_DIR_M2C, step);
    return true;
}

void runWindow(Engine& engine, uint8_t* dst, uint8_t* src, uint32_t n, int64_t windowUs, bool sustain,
               cap::MemStep& step) {
    step.accepted = true;
    step.block = n;
    step.sustain = sustain;
    fillIq(src, n);
    const int64_t t0 = esp_timer_get_time();
    int64_t lastYield = t0;
    uint32_t seq = 1;
    bool lastOk = false;
    while (true) {
        put32(src, seq);
        put32(src + 4, 0);
        if (!oneCopy(engine, dst, src, n, step)) {
            lastOk = false;
            break;
        }
        lastOk = true;
        if (!endsOk(dst, n, seq)) {
            step.mismatches++;
            noteSeq(step, get32(dst), seq);
            if (step.why[0] == 0) {
                setWhy(step, "ends");
            }
        }
        step.copies++;
        ++seq;
        if ((step.copies & 31u) == 0) {
            esp_task_wdt_reset();
        }
        int64_t now = esp_timer_get_time();
        if (sustain && now - lastYield >= kYieldUs) {
            vTaskDelay(pdMS_TO_TICKS(1));
            esp_task_wdt_reset();
            lastYield = esp_timer_get_time();
            now = lastYield;
        }
        if (now - t0 >= windowUs) {
            break;
        }
    }
    step.duration_us = esp_timer_get_time() - t0;
    if (lastOk && step.copies > 0 && memcmp(dst, src, n) != 0) {
        step.mismatches++;
        if (step.why[0] == 0) {
            setWhy(step, "payload");
        }
    }
    if (step.rejected) {
        step.accepted = false;
    }
}

cap::MemStep* addStep(cap::MemSample& out, const char* path) {
    if (out.step_count >= cap::kMemSteps) {
        return nullptr;
    }
    cap::MemStep& step = out.steps[out.step_count++];
    memset(&step, 0, sizeof(step));
    step.ran = true;
    step.path[0] = path[0];
    step.path[1] = path[1];
    step.path[2] = 0;
    return &step;
}

void markUncopied(cap::MemStep& step, const Pair& pair, uint32_t block, bool sustain) {
    step.block = block;
    step.sustain = sustain;
    if (strcmp(pair.why, "wrong_heap") == 0) {
        step.accepted = true;
        step.mismatches = 1;
        setWhy(step, "wrong_heap");
    }
}

void runSizes(cap::MemSample& out, const char* path, Where srcWhere, Where dstWhere, bool dma, bool sustain,
              const uint32_t* sizes, unsigned count, int64_t windowUs, Engine& engine) {
    Pair pair = {};
    allocMax(srcWhere, dstWhere, dma, sizes, count, pair);
    for (unsigned i = 0; i < count; ++i) {
        cap::MemStep* step = addStep(out, path);
        if (step == nullptr) {
            break;
        }
        if (pair.src == nullptr || sizes[i] > pair.cap) {
            markUncopied(*step, pair, sizes[i], sustain);
            continue;
        }
        runWindow(engine, pair.dst, pair.src, sizes[i], windowUs, sustain, *step);
    }
    freePair(pair);
}

void stamp(cap::MemSample& out, bool after) {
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

void beginCpu(cap::MemSample& out) {
    memset(&out, 0, sizeof(out));
    memcpy(out.engine, "cpu", 4);
    memcpy(out.api, "memcpy", 7);
    stamp(out, false);
}

const char* kPaths[4] = {"rr", "pp", "rp", "pr"};
const Where kSrc[4] = {Where::Internal, Where::Psram, Where::Internal, Where::Psram};
const Where kDst[4] = {Where::Internal, Where::Psram, Where::Psram, Where::Internal};

}  // namespace

void measureMemBurst(cap::MemSample& out) {
    beginCpu(out);
    Engine engine = {};
    for (int i = 0; i < 4; ++i) {
        runSizes(out, kPaths[i], kSrc[i], kDst[i], false, false, kSizes, 5, kBurstUs, engine);
    }
    stamp(out, true);
}

void measureMemHold(cap::MemSample& out) {
    beginCpu(out);
    Engine engine = {};
    for (int i = 0; i < 4; ++i) {
        Pair pair = {};
        allocMax(kSrc[i], kDst[i], false, kSizes, 5, pair);
        const uint32_t want[2] = {16384, 65536};
        bool any = false;
        for (unsigned w = 0; w < 2; ++w) {
            if (pair.cap < want[w]) {
                continue;
            }
            cap::MemStep* step = addStep(out, kPaths[i]);
            if (step == nullptr) {
                break;
            }
            runWindow(engine, pair.dst, pair.src, want[w], kHoldUs, true, *step);
            any = true;
        }
        if (!any) {
            if (pair.cap >= 1024) {
                cap::MemStep* step = addStep(out, kPaths[i]);
                if (step != nullptr) {
                    runWindow(engine, pair.dst, pair.src, pair.cap, kHoldUs, true, *step);
                }
            } else {
                cap::MemStep* step = addStep(out, kPaths[i]);
                if (step != nullptr) {
                    markUncopied(*step, pair, 16384, true);
                }
            }
        }
        if (i == 1 && pair.cap >= 262144) {
            cap::MemStep* step = addStep(out, "pp");
            if (step != nullptr) {
                runWindow(engine, pair.dst, pair.src, 262144, kHoldUs, true, *step);
            }
        }
        freePair(pair);
    }
    stamp(out, true);
}

void measureMemDma(cap::MemSample& out) {
    memset(&out, 0, sizeof(out));
    memcpy(out.engine, "dma", 4);
    memcpy(out.api, "gdma_ahb", 9);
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
    engine.dma = true;
    engine.mcp = mcp;

    const uint32_t internalSizes[3] = {4096, 16384, 65536};
    runSizes(out, "rr", Where::Internal, Where::Internal, true, false, internalSizes, 3, kBurstUs, engine);

    Pair held = {};
    if (allocPair(Where::Internal, Where::Internal, 16384, true, held)) {
        cap::MemStep* step = addStep(out, "rr");
        if (step != nullptr) {
            runWindow(engine, held.dst, held.src, 16384, kHoldUs, true, *step);
        }
    } else {
        cap::MemStep* step = addStep(out, "rr");
        if (step != nullptr) {
            markUncopied(*step, held, 16384, true);
        }
    }
    freePair(held);

    bool psramDma = false;
    const char* cross[3] = {"pp", "rp", "pr"};
    const Where crossSrc[3] = {Where::Psram, Where::Internal, Where::Psram};
    const Where crossDst[3] = {Where::Psram, Where::Psram, Where::Internal};
    for (int i = 0; i < 3; ++i) {
        cap::MemStep* step = addStep(out, cross[i]);
        if (step == nullptr) {
            break;
        }
        Pair pair = {};
        if (!allocPair(crossSrc[i], crossDst[i], 16384, true, pair)) {
            markUncopied(*step, pair, 16384, false);
            freePair(pair);
            continue;
        }
        runWindow(engine, pair.dst, pair.src, 16384, kBurstUs, false, *step);
        if (i == 0 && step->accepted && step->copies > 0 && step->mismatches == 0 && step->timeouts == 0 &&
            step->overruns == 0) {
            psramDma = true;
        }
        freePair(pair);
    }

    if (psramDma) {
        const uint32_t larger[2] = {65536, 262144};
        runSizes(out, "pp", Where::Psram, Where::Psram, true, false, larger, 2, kBurstUs, engine);
        Pair pair = {};
        if (allocPair(Where::Psram, Where::Psram, 16384, true, pair)) {
            cap::MemStep* step = addStep(out, "pp");
            if (step != nullptr) {
                runWindow(engine, pair.dst, pair.src, 16384, kHoldUs, true, *step);
            }
        }
        freePair(pair);
    }

    esp_async_memcpy_uninstall(mcp);
    stamp(out, true);
}

}  // namespace caphw
