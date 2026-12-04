#include "OnChip.h"

#include <driver/gptimer.h>
#include <esp_clk_tree.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <soc/clk_tree_defs.h>
#include <string.h>

namespace caphw {
namespace {

void copyErr(char* dst, unsigned cap, esp_err_t err) {
    if (cap == 0) {
        return;
    }
    const char* name = esp_err_to_name(err);
    unsigned i = 0;
    for (; name != 0 && name[i] != 0 && i + 1 < cap; ++i) {
        dst[i] = name[i];
    }
    dst[i] = 0;
}

bool readOne(soc_module_clk_t src, uint32_t& hz) {
    hz = 0;
    return esp_clk_tree_src_get_freq_hz(src, ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &hz) == ESP_OK;
}

}  // namespace

void readClock(cap::ClockSample& out) {
    memset(&out, 0, sizeof(out));
    out.xtal_ok = readOne(SOC_MOD_CLK_XTAL, out.xtal_hz);
    out.apb_ok = readOne(SOC_MOD_CLK_APB, out.apb_hz);
    out.cpu_ok = readOne(SOC_MOD_CLK_CPU, out.cpu_hz);
    if (!out.xtal_ok || !out.apb_ok || !out.cpu_ok) {
        const char* msg = "clk_tree_failed";
        for (unsigned i = 0; msg[i] != 0 && i + 1 < sizeof(out.api_error); ++i) {
            out.api_error[i] = msg[i];
        }
    }
}

void measureTimer(cap::TimerSample& out) {
    memset(&out, 0, sizeof(out));
    gptimer_config_t cfg = {};
    cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    cfg.direction = GPTIMER_COUNT_UP;
    cfg.resolution_hz = 1000000;

    gptimer_handle_t timer = 0;
    esp_err_t err = gptimer_new_timer(&cfg, &timer);
    if (err != ESP_OK || timer == 0) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return;
    }

    err = gptimer_enable(timer);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        gptimer_del_timer(timer);
        return;
    }

    uint32_t resolution = 0;
    err = gptimer_get_resolution(timer, &resolution);
    if (err != ESP_OK || resolution == 0) {
        copyErr(out.api_error, sizeof(out.api_error), err == ESP_OK ? ESP_FAIL : err);
        gptimer_disable(timer);
        gptimer_del_timer(timer);
        return;
    }
    out.resolution_hz = resolution;

    err = gptimer_set_raw_count(timer, 0);
    if (err == ESP_OK) {
        err = gptimer_start(timer);
    }
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        gptimer_disable(timer);
        gptimer_del_timer(timer);
        return;
    }

    const int64_t t0 = esp_timer_get_time();
    while ((esp_timer_get_time() - t0) < 100000) {
    }
    const int64_t elapsed = esp_timer_get_time() - t0;
    uint64_t count = 0;
    err = gptimer_get_raw_count(timer, &count);
    gptimer_stop(timer);
    gptimer_disable(timer);
    gptimer_del_timer(timer);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return;
    }

    out.completed = true;
    out.elapsed_us = elapsed;
    out.count_delta = static_cast<int64_t>(count);
    out.expected_counts = elapsed * static_cast<int64_t>(resolution) / 1000000;
    out.error_counts = out.count_delta - out.expected_counts;
}

}  // namespace caphw
