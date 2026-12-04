#include "I2sDma.h"

#include <driver/i2s_std.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <stdlib.h>
#include <string.h>

namespace caphw {
namespace {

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
    // on_sent is not registered: with I2S_ISR_IRAM_SAFE the previous callback
    // rebooted the chip. Pacing of writes past the DMA pool is the DMA evidence.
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
    step.dma_bytes_sent = 0;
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
    if (tx != 0) {
        i2s_del_channel(tx);
        tx = 0;
    }
    free(buffer);
    out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
}

namespace {

struct RxIsrCount {
    volatile uint32_t events;
    volatile uint32_t bytes;
    volatile uint32_t ovf;
};

// CONFIG_I2S_ISR_IRAM_SAFE is set in this core. A callback in flash reboots the
// chip because the ISR runs with the flash cache off. Counters stay in DRAM.
static DRAM_ATTR RxIsrCount gRxIsr;

static bool IRAM_ATTR i2sRxRecvIsr(i2s_chan_handle_t, i2s_event_data_t* ev, void*) {
    gRxIsr.events += 1;
    if (ev != nullptr) {
        gRxIsr.bytes += static_cast<uint32_t>(ev->size);
    }
    return false;
}

static bool IRAM_ATTR i2sRxOvfIsr(i2s_chan_handle_t, i2s_event_data_t*, void*) {
    gRxIsr.ovf += 1;
    return false;
}

void clearRxIsr() {
    gRxIsr.events = 0;
    gRxIsr.bytes = 0;
    gRxIsr.ovf = 0;
}

i2s_data_bit_width_t dataWidth(uint32_t bits) {
    if (bits == 24) {
        return I2S_DATA_BIT_WIDTH_24BIT;
    }
    if (bits == 32) {
        return I2S_DATA_BIT_WIDTH_32BIT;
    }
    return I2S_DATA_BIT_WIDTH_16BIT;
}

bool openRx(i2s_chan_handle_t& rx, uint32_t hz, uint32_t bits, uint32_t slots, cap::I2sRxSample& out,
            uint32_t& desc_bytes) {
    rx = nullptr;
    desc_bytes = 0;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = out.dma_desc_num;
    chan.dma_frame_num = out.dma_frame_num;

    esp_err_t err = i2s_new_channel(&chan, nullptr, &rx);
    if (err != ESP_OK || rx == nullptr) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return false;
    }

    i2s_std_clk_config_t clk = {};
    clk.sample_rate_hz = hz;
    clk.clk_src = I2S_CLK_SRC_DEFAULT;
    clk.ext_clk_freq_hz = 0;
    clk.mclk_multiple = bits == 24 ? I2S_MCLK_MULTIPLE_384 : I2S_MCLK_MULTIPLE_256;
    clk.bclk_div = 8;

    i2s_std_slot_config_t slot = {};
    slot.data_bit_width = dataWidth(bits);
    slot.slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO;
    slot.slot_mode = slots == 1 ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;
    slot.slot_mask = slots == 1 ? I2S_STD_SLOT_LEFT : I2S_STD_SLOT_BOTH;
    slot.ws_width = bits;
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
    err = i2s_channel_init_std_mode(rx, &cfg);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        i2s_del_channel(rx);
        rx = nullptr;
        return false;
    }

    i2s_event_callbacks_t cbs = {};
    cbs.on_recv = i2sRxRecvIsr;
    cbs.on_recv_q_ovf = i2sRxOvfIsr;
    err = i2s_channel_register_event_callback(rx, &cbs, nullptr);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
    } else {
        out.callback_used = true;
    }

    i2s_chan_info_t info = {};
    if (i2s_channel_get_info(rx, &info) == ESP_OK) {
        if (out.driver_sclk_hz == 0) {
            out.driver_sclk_hz = info.sclk_hz;
            out.clk_src = static_cast<uint32_t>(info.clk_src);
        }
        if (info.total_dma_buf_size > 0 && out.dma_desc_num > 0) {
            desc_bytes = info.total_dma_buf_size / out.dma_desc_num;
        }
    }
    return true;
}

void closeRx(i2s_chan_handle_t& rx, cap::I2sRxSample& out) {
    if (rx == nullptr) {
        return;
    }
    if (out.enabled) {
        const esp_err_t dis = i2s_channel_disable(rx);
        out.enabled = false;
        if (dis != ESP_OK) {
            copyErr(out.api_error, sizeof(out.api_error), dis);
            out.stop_ok = false;
        }
    }
    const esp_err_t del = i2s_del_channel(rx);
    rx = nullptr;
    if (del != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), del);
        out.stop_ok = false;
    }
}

uint32_t frameBytes(uint32_t desc_bytes, uint32_t frames, uint32_t bits, uint32_t slots) {
    if (frames > 0 && desc_bytes >= frames && desc_bytes % frames == 0) {
        return desc_bytes / frames;
    }
    uint32_t slot_bytes = bits == 24 ? 4 : (bits / 8);
    if (slot_bytes == 0) {
        slot_bytes = 2;
    }
    if (slots == 0) {
        slots = 2;
    }
    return slot_bytes * slots;
}

void runRxStep(i2s_chan_handle_t rx, uint8_t* buf, uint32_t hz, uint32_t bits, uint32_t slots,
               uint32_t desc_bytes, bool reclock, cap::I2sRxSample& out) {
    if (out.step_count >= 6 || rx == nullptr) {
        return;
    }
    cap::I2sRxStep& step = out.steps[out.step_count++];
    step.ran = true;
    step.configured_hz = hz;
    step.data_bits = bits;
    step.slots = slots;
    step.desc_bytes = desc_bytes;
    const uint32_t per_frame = frameBytes(desc_bytes, out.dma_frame_num, bits, slots);
    step.configured_Bps = hz * per_frame;

    if (reclock) {
        i2s_std_clk_config_t clk = {};
        clk.sample_rate_hz = hz;
        clk.clk_src = I2S_CLK_SRC_DEFAULT;
        clk.ext_clk_freq_hz = 0;
        clk.mclk_multiple = bits == 24 ? I2S_MCLK_MULTIPLE_384 : I2S_MCLK_MULTIPLE_256;
        clk.bclk_div = 8;
        const esp_err_t err = i2s_channel_reconfig_std_clock(rx, &clk);
        if (err != ESP_OK) {
            copyErr(out.api_error, sizeof(out.api_error), err);
            step.error_count = 1;
            return;
        }
    }

    i2s_chan_info_t info = {};
    if (i2s_channel_get_info(rx, &info) == ESP_OK) {
        step.driver_bclk_hz = info.bclk_hz;
    }

    clearRxIsr();
    const esp_err_t en = i2s_channel_enable(rx);
    if (en != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), en);
        step.error_count = 1;
        return;
    }
    out.enabled = true;

    uint32_t chunk = desc_bytes & ~3u;
    if (chunk < 4) {
        chunk = 4;
    }
    if (chunk > 4096) {
        chunk = 4096;
    }
    uint32_t target = step.configured_Bps / 5;
    if (target < chunk) {
        target = chunk;
    }
    target = target / chunk * chunk;

    uint32_t read_total = 0;
    uint32_t nonzero = 0;
    bool read_ok = true;
    const int64_t t0 = esp_timer_get_time();
    const int64_t deadline = t0 + 800000;
    while (read_total + chunk <= target && esp_timer_get_time() < deadline) {
        size_t got = 0;
        const esp_err_t rd = i2s_channel_read(rx, buf, chunk, &got, 80);
        if (rd != ESP_OK || got != chunk) {
            read_ok = false;
            step.error_count += 1;
            if (rd != ESP_OK) {
                copyErr(out.api_error, sizeof(out.api_error), rd);
            }
            read_total += static_cast<uint32_t>(got);
            break;
        }
        for (uint32_t i = 0; i < chunk; ++i) {
            if (buf[i] != 0) {
                ++nonzero;
            }
        }
        read_total += chunk;
    }
    const int64_t t1 = esp_timer_get_time();
    if (read_ok && read_total != target) {
        read_ok = false;
        step.error_count += 1;
    }

    const esp_err_t dis = i2s_channel_disable(rx);
    if (dis == ESP_OK) {
        out.enabled = false;
    } else {
        copyErr(out.api_error, sizeof(out.api_error), dis);
        out.stop_ok = false;
    }

    step.duration_us = t1 - t0;
    step.bytes_read = read_total;
    step.nonzero_bytes = nonzero;
    step.dma_events = gRxIsr.events;
    step.dma_bytes = gRxIsr.bytes;
    step.dma_ovf = gRxIsr.ovf;
    step.read_ok = read_ok;
}

}  // namespace

void measureI2sRx(cap::I2sRxSample& out) {
    memset(&out, 0, sizeof(out));
    out.dma_desc_num = 6;
    out.dma_frame_num = 240;
    out.heap_before = static_cast<uint32_t>(esp_get_free_heap_size());
    out.stop_ok = true;

    uint8_t* buffer = static_cast<uint8_t*>(malloc(4096));
    if (buffer == nullptr) {
        const char* msg = "no_mem";
        for (unsigned i = 0; msg[i] != 0 && i + 1 < sizeof(out.api_error); ++i) {
            out.api_error[i] = msg[i];
        }
        out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
        return;
    }

    i2s_chan_handle_t rx = nullptr;
    uint32_t desc_bytes = 0;
    if (!openRx(rx, 48000, 16, 2, out, desc_bytes)) {
        free(buffer);
        out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
        return;
    }
    out.init_ok = true;

    const uint32_t rates[] = {48000, 96000, 192000};
    for (unsigned i = 0; i < 3; ++i) {
        runRxStep(rx, buffer, rates[i], 16, 2, desc_bytes, i != 0, out);
        if (!out.stop_ok || out.step_count == 0 || !cap::i2sRxStepStable(out.steps[out.step_count - 1])) {
            break;
        }
    }
    closeRx(rx, out);

    if (out.step_count > 0 && cap::i2sRxStepStable(out.steps[0]) && out.stop_ok) {
        const uint32_t bits[] = {24, 32, 16};
        const uint32_t slots[] = {2, 2, 1};
        for (unsigned i = 0; i < 3; ++i) {
            desc_bytes = 0;
            if (!openRx(rx, 48000, bits[i], slots[i], out, desc_bytes)) {
                if (out.step_count < 6) {
                    cap::I2sRxStep& step = out.steps[out.step_count++];
                    step.ran = true;
                    step.configured_hz = 48000;
                    step.data_bits = bits[i];
                    step.slots = slots[i];
                    step.error_count = 1;
                }
                continue;
            }
            runRxStep(rx, buffer, 48000, bits[i], slots[i], desc_bytes, false, out);
            closeRx(rx, out);
            if (!out.stop_ok) {
                break;
            }
        }
    }

    free(buffer);
    out.enabled = false;
    out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
}

}  // namespace caphw
