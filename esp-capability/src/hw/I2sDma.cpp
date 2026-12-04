#include "I2sDma.h"

#include <driver/i2s_std.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <stdlib.h>
#include <string.h>

namespace caphw {
namespace {

struct DmaCount {
    volatile uint32_t sent;
    volatile uint32_t ovf;
};

DmaCount gCount;

bool IRAM_ATTR onSent(i2s_chan_handle_t, i2s_event_data_t* event, void* ctx) {
    DmaCount* count = static_cast<DmaCount*>(ctx);
    if (event != 0) {
        count->sent += static_cast<uint32_t>(event->size);
    }
    return false;
}

bool IRAM_ATTR onOverflow(i2s_chan_handle_t, i2s_event_data_t*, void* ctx) {
    static_cast<DmaCount*>(ctx)->ovf += 1;
    return false;
}

void copyErr(char* dst, unsigned cap, esp_err_t err) {
    if (cap == 0 || dst[0] != 0) {
        return;
    }
    const char* name = esp_err_to_name(err);
    unsigned i = 0;
    for (; name != 0 && name[i] != 0 && i + 1 < cap; ++i) {
        dst[i] = name[i];
    }
    dst[i] = 0;
}

const uint32_t kRates[] = {8000, 16000, 48000};

uint32_t byteRate(uint32_t hz) { return hz * 4; }

void fillPattern(uint8_t* buf, uint32_t bytes) {
    uint16_t n = 0;
    for (uint32_t i = 0; i + 1 < bytes; i += 2) {
        buf[i] = static_cast<uint8_t>(n & 0xff);
        buf[i + 1] = static_cast<uint8_t>((n >> 8) & 0xff);
        ++n;
    }
}

bool applyClock(i2s_chan_handle_t tx, uint32_t hz, bool first, cap::I2sSample& out) {
    i2s_std_clk_config_t clk = {};
    clk.sample_rate_hz = hz;
    clk.clk_src = I2S_CLK_SRC_DEFAULT;
    clk.ext_clk_freq_hz = 0;
    clk.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    clk.bclk_div = 8;

    esp_err_t err = ESP_OK;
    if (first) {
        i2s_std_slot_config_t slot = {};
        slot.data_bit_width = I2S_DATA_BIT_WIDTH_16BIT;
        slot.slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO;
        slot.slot_mode = I2S_SLOT_MODE_STEREO;
        slot.slot_mask = I2S_STD_SLOT_BOTH;
        slot.ws_width = 16;
        slot.ws_pol = false;
        slot.bit_shift = true;
        slot.left_align = true;
        slot.big_endian = false;
        slot.bit_order_lsb = false;

        i2s_std_gpio_config_t gpio = {};
        gpio.mclk = I2S_GPIO_UNUSED;
        gpio.bclk = I2S_GPIO_UNUSED;
        gpio.ws = I2S_GPIO_UNUSED;
        gpio.dout = I2S_GPIO_UNUSED;
        gpio.din = I2S_GPIO_UNUSED;

        i2s_std_config_t cfg = {};
        cfg.clk_cfg = clk;
        cfg.slot_cfg = slot;
        cfg.gpio_cfg = gpio;
        err = i2s_channel_init_std_mode(tx, &cfg);
    } else {
        err = i2s_channel_reconfig_std_clock(tx, &clk);
    }
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return false;
    }
    return true;
}

void runStep(i2s_chan_handle_t tx, uint8_t* buf, uint32_t hz, cap::I2sSample& out) {
    if (out.step_count >= 3) {
        return;
    }
    cap::I2sStep& step = out.steps[out.step_count++];
    step.configured_hz = hz;
    step.configured_Bps = byteRate(hz);
    step.ran = true;

    i2s_chan_info_t info = {};
    if (i2s_channel_get_info(tx, &info) == ESP_OK) {
        step.driver_bclk_hz = info.bclk_hz;
        if (out.driver_sclk_hz == 0) {
            out.driver_sclk_hz = info.sclk_hz;
            out.clk_src = static_cast<uint32_t>(info.clk_src);
            out.dma_buf_bytes = info.total_dma_buf_size;
        }
    }

    const esp_err_t en = i2s_channel_enable(tx);
    if (en != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), en);
        step.error_count = 1;
        return;
    }
    out.enabled = true;

    uint32_t chunk = 960;
    if (out.dma_desc_num > 0 && out.dma_buf_bytes / out.dma_desc_num >= 4) {
        chunk = (out.dma_buf_bytes / out.dma_desc_num) & ~3u;
    }
    if (chunk < 4) {
        chunk = 4;
    }
    if (chunk > 2048) {
        chunk = 2048;
    }
    uint32_t target = step.configured_Bps / 5 + out.dma_buf_bytes;
    target = target / chunk * chunk;
    if (target < chunk) {
        target = chunk;
    }
    fillPattern(buf, chunk);

    // One DMA buffer per call. A missed completion must cost one short timeout,
    // not the timeout times the number of buffers in a single write.
    gCount.sent = 0;
    gCount.ovf = 0;
    const uint32_t sent_before = gCount.sent;
    uint32_t wrote_total = 0;
    bool write_ok = true;
    const int64_t t0 = esp_timer_get_time();
    const int64_t deadline = t0 + 800000;
    while (wrote_total + chunk <= target && esp_timer_get_time() < deadline) {
        size_t wrote = 0;
        const esp_err_t wr = i2s_channel_write(tx, buf, chunk, &wrote, 80);
        wrote_total += static_cast<uint32_t>(wrote);
        if (wr != ESP_OK || wrote != chunk) {
            write_ok = false;
            step.error_count += 1;
            if (wr != ESP_OK) {
                copyErr(out.api_error, sizeof(out.api_error), wr);
            }
            break;
        }
    }
    const int64_t t1 = esp_timer_get_time();
    if (write_ok && wrote_total != target) {
        write_ok = false;
        step.error_count += 1;
    }
    step.duration_us = t1 - t0;
    step.bytes_written = wrote_total;
    step.dma_bytes_sent = gCount.sent - sent_before;
    step.error_count += gCount.ovf;
    step.write_ok = write_ok;

    const esp_err_t dis = i2s_channel_disable(tx);
    if (dis == ESP_OK) {
        out.enabled = false;
    } else {
        copyErr(out.api_error, sizeof(out.api_error), dis);
        out.stop_ok = false;
    }
}

}  // namespace

void measureI2sDma(cap::I2sSample& out) {
    memset(&out, 0, sizeof(out));
    out.dma_desc_num = 6;
    out.dma_frame_num = 240;
    out.heap_before = static_cast<uint32_t>(esp_get_free_heap_size());
    out.stop_ok = true;

    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = out.dma_desc_num;
    chan.dma_frame_num = out.dma_frame_num;

    i2s_chan_handle_t tx = 0;
    esp_err_t err = i2s_new_channel(&chan, &tx, 0);
    if (err != ESP_OK || tx == 0) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
        return;
    }

    uint8_t* buffer = static_cast<uint8_t*>(malloc(4096));
    if (buffer == 0) {
        const char* msg = "no_mem";
        for (unsigned i = 0; msg[i] != 0 && i + 1 < sizeof(out.api_error); ++i) {
            out.api_error[i] = msg[i];
        }
        i2s_del_channel(tx);
        out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
        return;
    }
    bool inited = false;
    for (unsigned i = 0; i < sizeof(kRates) / sizeof(kRates[0]); ++i) {
        if (!applyClock(tx, kRates[i], !inited, out)) {
            break;
        }
        if (!inited) {
            i2s_event_callbacks_t cb = {};
            cb.on_sent = onSent;
            cb.on_send_q_ovf = onOverflow;
            err = i2s_channel_register_event_callback(tx, &cb, &gCount);
            if (err != ESP_OK) {
                copyErr(out.api_error, sizeof(out.api_error), err);
                break;
            }
            inited = true;
            out.init_ok = true;
        }
        runStep(tx, buffer, kRates[i], out);
        if (!out.stop_ok || out.step_count == 0 ||
            !cap::i2sStepStable(out.steps[out.step_count - 1], out.dma_buf_bytes)) {
            break;
        }
    }

    if (out.enabled && tx != 0) {
        err = i2s_channel_disable(tx);
        out.enabled = false;
        out.stop_ok = err == ESP_OK;
        if (err != ESP_OK) {
            copyErr(out.api_error, sizeof(out.api_error), err);
        }
    }
    free(buffer);
    if (tx != 0) {
        i2s_del_channel(tx);
    }
    out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
}

}  // namespace caphw
