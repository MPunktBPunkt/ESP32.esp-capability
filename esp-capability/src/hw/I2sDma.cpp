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

// Header pin with no boot, flash, USB, or UART function on the N8R2 DevKit
// class this board enumerates as. GPIO43/44 are the CH343 bridge.
constexpr gpio_num_t kLoopPin = GPIO_NUM_4;
const uint16_t kSlot1Pat[4] = {0x0000, 0xFFFF, 0xAAAA, 0x5555};

void putFrame(uint8_t* dst, uint32_t frame) {
    const uint16_t left = static_cast<uint16_t>(frame);
    const uint16_t right = kSlot1Pat[frame & 3];
    dst[0] = static_cast<uint8_t>(left & 0xff);
    dst[1] = static_cast<uint8_t>(left >> 8);
    dst[2] = static_cast<uint8_t>(right & 0xff);
    dst[3] = static_cast<uint8_t>(right >> 8);
}

uint16_t load16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

void fillLoopPattern(uint8_t* dst, uint32_t bytes) {
    for (uint32_t frame = 0; frame * 4 + 3 < bytes; ++frame) {
        putFrame(dst + frame * 4, frame);
    }
}

void comparePad(const uint8_t* tx, uint32_t tx_len, const uint8_t* rx, uint32_t rx_len,
                uint32_t desc_bytes, cap::I2sLoopStep& step) {
    const uint8_t marker[4] = {0x01, 0x00, 0xff, 0xff};
    uint32_t window = desc_bytes * 2;
    if (window < 64) {
        window = 64;
    }
    if (window > rx_len) {
        window = rx_len;
    }
    int found = -1;
    for (uint32_t o = 0; o + 4 <= rx_len; o += 4) {
        if (memcmp(rx + o, marker, 4) == 0) {
            found = static_cast<int>(o);
            break;
        }
    }
    step.marker_found = found >= 0 && static_cast<uint32_t>(found) + 4 <= window;
    if (found >= 0 && !step.marker_found) {
        step.align_bytes = static_cast<uint32_t>(found);
        step.compared_samples = rx_len / 2;
        step.mismatch_count = step.compared_samples;
        step.expected = 1;
        step.actual = load16(rx + static_cast<uint32_t>(found));
        return;
    }
    if (!step.marker_found) {
        const uint8_t swappedMark[4] = {0xff, 0xff, 0x01, 0x00};
        int swapAt = -1;
        for (uint32_t o = 0; o + 4 <= window; o += 4) {
            if (memcmp(rx + o, swappedMark, 4) == 0) {
                swapAt = static_cast<int>(o);
                break;
            }
        }
        if (swapAt >= 0 && tx_len >= 8) {
            uint32_t n = tx_len - 4;
            const uint32_t rx_left = rx_len - static_cast<uint32_t>(swapAt);
            if (rx_left < n) {
                n = rx_left;
            }
            n &= ~3u;
            uint32_t bad = 0;
            const uint32_t frames = n / 4;
            for (uint32_t f = 0; f < frames; ++f) {
                const uint16_t eL = load16(tx + 4 + f * 4);
                const uint16_t eR = load16(tx + 4 + f * 4 + 2);
                const uint16_t aL = load16(rx + static_cast<uint32_t>(swapAt) + f * 4);
                const uint16_t aR = load16(rx + static_cast<uint32_t>(swapAt) + f * 4 + 2);
                if (aL != eR || aR != eL) {
                    ++bad;
                }
            }
            if (frames >= 16 && bad == 0) {
                step.slot_swapped = true;
                step.align_bytes = static_cast<uint32_t>(swapAt);
                step.compared_samples = frames * 2;
                step.mismatch_count = step.compared_samples;
                step.expected = 1;
                step.actual = 0xFFFF;
                return;
            }
        }
        step.compared_samples = rx_len / 2;
        step.mismatch_count = step.compared_samples;
        step.first_sample = 0;
        step.expected = 1;
        step.actual = rx_len >= 2 ? load16(rx) : 0;
        return;
    }
    step.align_bytes = static_cast<uint32_t>(found);
    if (tx_len < 4) {
        step.mismatch_count = 1;
        return;
    }
    uint32_t n = tx_len - 4;
    const uint32_t rx_left = rx_len - static_cast<uint32_t>(found);
    if (rx_left < n) {
        n = rx_left;
    }
    n &= ~1u;
    step.compared_samples = n / 2;
    uint32_t mis = 0;
    for (uint32_t i = 0; i < n; i += 2) {
        const uint16_t exp = load16(tx + 4 + i);
        const uint16_t got = load16(rx + static_cast<uint32_t>(found) + i);
        if (exp != got) {
            if (mis == 0) {
                step.first_sample = i / 2;
                step.expected = exp;
                step.actual = got;
            }
            ++mis;
        }
    }
    step.mismatch_count = mis;
    if (mis == 0 || (n / 4) == 0) {
        return;
    }
    uint32_t swapped = 0;
    const uint32_t frames = n / 4;
    for (uint32_t f = 0; f < frames; ++f) {
        const uint16_t eL = load16(tx + 4 + f * 4);
        const uint16_t eR = load16(tx + 4 + f * 4 + 2);
        const uint16_t aL = load16(rx + static_cast<uint32_t>(found) + f * 4);
        const uint16_t aR = load16(rx + static_cast<uint32_t>(found) + f * 4 + 2);
        if (aL != eR || aR != eL) {
            ++swapped;
        }
    }
    step.slot_swapped = swapped == 0;
}

bool openDuplex(i2s_chan_handle_t& tx, i2s_chan_handle_t& rx, uint32_t hz, cap::I2sLoopSample& out,
                uint32_t& desc_bytes) {
    tx = nullptr;
    rx = nullptr;
    desc_bytes = 0;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = out.dma_desc_num;
    chan.dma_frame_num = out.dma_frame_num;
    esp_err_t err = i2s_new_channel(&chan, &tx, &rx);
    if (err != ESP_OK || tx == nullptr || rx == nullptr) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return false;
    }

    i2s_std_clk_config_t clk = {};
    clk.sample_rate_hz = hz;
    clk.clk_src = I2S_CLK_SRC_DEFAULT;
    clk.ext_clk_freq_hz = 0;
    clk.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    clk.bclk_div = 8;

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
    gpio.dout = kLoopPin;
    gpio.din = kLoopPin;

    i2s_std_config_t cfg = {};
    cfg.clk_cfg = clk;
    cfg.slot_cfg = slot;
    cfg.gpio_cfg = gpio;
    err = i2s_channel_init_std_mode(tx, &cfg);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
        return false;
    }
    err = i2s_channel_init_std_mode(rx, &cfg);
    if (err != ESP_OK) {
        copyErr(out.api_error, sizeof(out.api_error), err);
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
    if (i2s_channel_get_info(tx, &info) == ESP_OK && info.total_dma_buf_size > 0 &&
        out.dma_desc_num > 0) {
        desc_bytes = info.total_dma_buf_size / out.dma_desc_num;
    }
    return true;
}

void closeDuplex(i2s_chan_handle_t& tx, i2s_chan_handle_t& rx, cap::I2sLoopSample& out) {
    if (tx != nullptr) {
        const esp_err_t dis = i2s_channel_disable(tx);
        if (dis != ESP_OK && dis != ESP_ERR_INVALID_STATE) {
            out.stop_ok = false;
        }
    }
    if (rx != nullptr) {
        const esp_err_t dis = i2s_channel_disable(rx);
        if (dis != ESP_OK && dis != ESP_ERR_INVALID_STATE) {
            out.stop_ok = false;
        }
    }
    if (tx != nullptr) {
        i2s_del_channel(tx);
        tx = nullptr;
    }
    if (rx != nullptr) {
        i2s_del_channel(rx);
        rx = nullptr;
    }
}

void runLoopStep(i2s_chan_handle_t tx, i2s_chan_handle_t rx, uint8_t* pattern, uint8_t* got,
                 uint32_t hz, uint32_t desc_bytes, cap::I2sLoopSample& out) {
    if (out.step_count >= 3) {
        return;
    }
    cap::I2sLoopStep& step = out.steps[out.step_count++];
    step.ran = true;
    step.configured_hz = hz;
    step.pin_tx = static_cast<uint32_t>(kLoopPin);
    step.pin_rx = static_cast<uint32_t>(kLoopPin);

    uint32_t chunk = desc_bytes & ~3u;
    if (chunk < 4) {
        chunk = 960;
    }
    if (chunk > 2048) {
        chunk = 2048;
    }
    uint32_t target = chunk * 3;
    if (target > 4096) {
        target = (4096 / chunk) * chunk;
    }
    fillLoopPattern(pattern, target);
    memset(got, 0, target);

    size_t loaded = 0;
    const esp_err_t pre = i2s_channel_preload_data(tx, pattern, chunk, &loaded);
    if (pre != ESP_OK || loaded != chunk) {
        copyErr(out.api_error, sizeof(out.api_error), pre == ESP_OK ? ESP_FAIL : pre);
        step.error_count = 1;
        return;
    }

    clearRxIsr();
    if (i2s_channel_enable(rx) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) {
        step.error_count = 1;
        copyErr(out.api_error, sizeof(out.api_error), ESP_FAIL);
        return;
    }

    uint32_t sent = static_cast<uint32_t>(loaded);
    uint32_t recvd = 0;
    bool ok = true;
    const int64_t t0 = esp_timer_get_time();
    const int64_t deadline = t0 + 500000;
    while ((sent < target || recvd < target) && esp_timer_get_time() < deadline) {
        if (sent < target) {
            size_t wrote = 0;
            const esp_err_t wr = i2s_channel_write(tx, pattern + sent, chunk, &wrote, 80);
            if (wr != ESP_OK || wrote != chunk) {
                ok = false;
                step.error_count += 1;
                if (wr != ESP_OK) {
                    copyErr(out.api_error, sizeof(out.api_error), wr);
                }
                break;
            }
            sent += chunk;
        }
        if (recvd < target) {
            size_t nread = 0;
            const esp_err_t rd = i2s_channel_read(rx, got + recvd, chunk, &nread, 80);
            if (rd != ESP_OK || nread != chunk) {
                ok = false;
                step.error_count += 1;
                if (rd != ESP_OK) {
                    copyErr(out.api_error, sizeof(out.api_error), rd);
                }
                recvd += static_cast<uint32_t>(nread);
                break;
            }
            recvd += chunk;
        }
    }
    const int64_t t1 = esp_timer_get_time();
    if (ok && (sent != target || recvd != target)) {
        ok = false;
        step.error_count += 1;
    }
    i2s_channel_disable(tx);
    i2s_channel_disable(rx);

    step.duration_us = t1 - t0;
    step.sent_samples = sent / 2;
    step.recv_samples = recvd / 2;
    step.dma_events = gRxIsr.events;
    step.dma_ovf = gRxIsr.ovf;
    if (ok) {
        comparePad(pattern, sent, got, recvd, chunk, step);
    }
}

void measureI2sLoop(cap::I2sLoopSample& out) {
    memset(&out, 0, sizeof(out));
    out.pin_tx = static_cast<uint32_t>(kLoopPin);
    out.pin_rx = static_cast<uint32_t>(kLoopPin);
    out.dma_desc_num = 6;
    out.dma_frame_num = 240;
    out.heap_before = static_cast<uint32_t>(esp_get_free_heap_size());
    out.stop_ok = true;

    uint8_t* pattern = static_cast<uint8_t*>(malloc(4096));
    uint8_t* got = static_cast<uint8_t*>(malloc(4096));
    if (pattern == nullptr || got == nullptr) {
        const char* msg = "no_mem";
        for (unsigned i = 0; msg[i] != 0 && i + 1 < sizeof(out.api_error); ++i) {
            out.api_error[i] = msg[i];
        }
        free(pattern);
        free(got);
        out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
        return;
    }

    const uint32_t rates[] = {8000, 16000, 48000};
    for (unsigned i = 0; i < 3; ++i) {
        i2s_chan_handle_t tx = nullptr;
        i2s_chan_handle_t rx = nullptr;
        uint32_t desc_bytes = 0;
        if (!openDuplex(tx, rx, rates[i], out, desc_bytes)) {
            closeDuplex(tx, rx, out);
            if (out.step_count < 3) {
                cap::I2sLoopStep& step = out.steps[out.step_count++];
                step.ran = true;
                step.configured_hz = rates[i];
                step.pin_tx = out.pin_tx;
                step.pin_rx = out.pin_rx;
                step.error_count = 1;
            }
            break;
        }
        if (i == 0) {
            out.init_ok = true;
        }
        runLoopStep(tx, rx, pattern, got, rates[i], desc_bytes, out);
        closeDuplex(tx, rx, out);
        if (!out.stop_ok || out.step_count == 0 || !cap::i2sLoopStepOk(out.steps[out.step_count - 1])) {
            break;
        }
    }

    free(pattern);
    free(got);
    out.heap_after = static_cast<uint32_t>(esp_get_free_heap_size());
}

constexpr unsigned kCharCap = 8;
constexpr int kCharOk = 0;
constexpr int kCharReject = 1;
constexpr int kCharFail = 2;

uint32_t patternWord(uint32_t index, uint32_t nbytes) {
    const uint32_t words[4] = {0x00000000u, 0xFFFFFFFFu, 0xAAAAAAAAu, 0x55555555u};
    uint32_t value = words[index & 3];
    if (nbytes == 3) {
        value &= 0x00FFFFFFu;
    } else if (nbytes == 2) {
        value &= 0x0000FFFFu;
    }
    return value;
}

void putSample(uint8_t* dst, uint32_t value, uint32_t nbytes) {
    for (uint32_t i = 0; i < nbytes; ++i) {
        dst[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xff);
    }
}

uint32_t loadSample(const uint8_t* src, uint32_t nbytes) {
    uint32_t value = 0;
    for (uint32_t i = 0; i < nbytes && i < 4; ++i) {
        value |= static_cast<uint32_t>(src[i]) << (8 * i);
    }
    return value;
}

uint32_t monoWord(uint32_t sample, uint32_t nbytes) {
    if ((sample & 1u) == 0) {
        return (sample >> 1) & (nbytes == 2 ? 0xFFFFu : nbytes == 3 ? 0xFFFFFFu : 0xFFFFFFFFu);
    }
    return patternWord(((sample >> 1) & 3u) + 1u, nbytes);
}

void fillCharPattern(uint8_t* dst, uint32_t bytes, uint32_t sample_bytes, uint32_t slots) {
    const uint32_t frame = sample_bytes * slots;
    if (frame == 0) {
        return;
    }
    for (uint32_t f = 0; f * frame + frame <= bytes; ++f) {
        if (slots == 1) {
            putSample(dst + f * frame, monoWord(f, sample_bytes), sample_bytes);
        } else {
            putSample(dst + f * frame, f, sample_bytes);
            putSample(dst + f * frame + sample_bytes, patternWord(f & 3u, sample_bytes), sample_bytes);
        }
    }
}

void noteErr(cap::I2sCharStep& step, cap::I2sCharSample& out, esp_err_t err) {
    const char* name = esp_err_to_name(err);
    unsigned i = 0;
    for (; name != nullptr && name[i] != 0 && i + 1 < sizeof(step.err_name); ++i) {
        step.err_name[i] = name[i];
    }
    step.err_name[i] = 0;
    copyErr(out.api_error, sizeof(out.api_error), err);
}

bool openChar(i2s_chan_handle_t& tx, i2s_chan_handle_t& rx, uint32_t hz, uint32_t bits, uint32_t slots,
              uint32_t mclk_multiple, cap::I2sCharSample& out, cap::I2sCharStep& step, uint32_t& desc_bytes) {
    tx = nullptr;
    rx = nullptr;
    desc_bytes = 0;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = out.dma_desc_num;
    chan.dma_frame_num = out.dma_frame_num;
    esp_err_t err = i2s_new_channel(&chan, &tx, &rx);
    if (err != ESP_OK || tx == nullptr || rx == nullptr) {
        noteErr(step, out, err == ESP_OK ? ESP_FAIL : err);
        return false;
    }

    i2s_std_clk_config_t clk = {};
    clk.sample_rate_hz = hz;
    clk.clk_src = I2S_CLK_SRC_DEFAULT;
    clk.ext_clk_freq_hz = 0;
    clk.mclk_multiple = static_cast<i2s_mclk_multiple_t>(mclk_multiple);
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
    gpio.dout = kLoopPin;
    gpio.din = kLoopPin;

    i2s_std_config_t cfg = {};
    cfg.clk_cfg = clk;
    cfg.slot_cfg = slot;
    cfg.gpio_cfg = gpio;
    err = i2s_channel_init_std_mode(tx, &cfg);
    if (err != ESP_OK) {
        noteErr(step, out, err);
        return false;
    }
    err = i2s_channel_init_std_mode(rx, &cfg);
    if (err != ESP_OK) {
        noteErr(step, out, err);
        return false;
    }

    i2s_event_callbacks_t cbs = {};
    cbs.on_recv = i2sRxRecvIsr;
    cbs.on_recv_q_ovf = i2sRxOvfIsr;
    err = i2s_channel_register_event_callback(rx, &cbs, nullptr);
    if (err != ESP_OK) {
        noteErr(step, out, err);
    } else {
        out.callback_used = true;
    }

    i2s_chan_info_t info = {};
    if (i2s_channel_get_info(tx, &info) == ESP_OK) {
        step.bclk_hz = info.bclk_hz;
        if (out.sclk_hz == 0) {
            out.sclk_hz = info.sclk_hz;
        }
        if (info.total_dma_buf_size > 0 && out.dma_desc_num > 0) {
            desc_bytes = info.total_dma_buf_size / out.dma_desc_num;
        }
    }
    return true;
}

void closeChar(i2s_chan_handle_t& tx, i2s_chan_handle_t& rx, cap::I2sCharSample& out) {
    if (tx != nullptr) {
        const esp_err_t dis = i2s_channel_disable(tx);
        if (dis != ESP_OK && dis != ESP_ERR_INVALID_STATE) {
            out.stop_ok = false;
        }
    }
    if (rx != nullptr) {
        const esp_err_t dis = i2s_channel_disable(rx);
        if (dis != ESP_OK && dis != ESP_ERR_INVALID_STATE) {
            out.stop_ok = false;
        }
    }
    if (tx != nullptr) {
        i2s_del_channel(tx);
        tx = nullptr;
    }
    if (rx != nullptr) {
        i2s_del_channel(rx);
        rx = nullptr;
    }
}

void compareWidth(const uint8_t* tx, uint32_t tx_len, const uint8_t* rx, uint32_t rx_len,
                  uint32_t sample_bytes, uint32_t slots, uint32_t window, cap::I2sCharStep& step) {
    const uint32_t frame = sample_bytes * slots;
    if (frame == 0 || frame > 8 || tx_len < frame * 2) {
        step.mismatch_count = 1;
        return;
    }
    uint8_t marker[8];
    uint8_t swapped[8];
    if (slots == 1) {
        putSample(marker, monoWord(1, sample_bytes), sample_bytes);
    } else {
        putSample(marker, 1, sample_bytes);
        putSample(marker + sample_bytes, patternWord(1, sample_bytes), sample_bytes);
        putSample(swapped, patternWord(1, sample_bytes), sample_bytes);
        putSample(swapped + sample_bytes, 1, sample_bytes);
    }
    if (window < 64) {
        window = 64;
    }
    if (window > rx_len) {
        window = rx_len;
    }
    int found = -1;
    for (uint32_t o = 0; o + frame <= rx_len; o += frame) {
        if (memcmp(rx + o, marker, frame) == 0) {
            found = static_cast<int>(o);
            break;
        }
    }
    step.marker_found = found >= 0 && static_cast<uint32_t>(found) + frame <= window;
    if (!step.marker_found && slots == 2) {
        int swapAt = -1;
        for (uint32_t o = 0; o + frame <= window; o += frame) {
            if (memcmp(rx + o, swapped, frame) == 0) {
                swapAt = static_cast<int>(o);
                break;
            }
        }
        if (swapAt >= 0) {
            uint32_t n = tx_len - frame;
            const uint32_t rx_left = rx_len - static_cast<uint32_t>(swapAt);
            if (rx_left < n) {
                n = rx_left;
            }
            n -= n % frame;
            uint32_t bad = 0;
            const uint32_t frames = n / frame;
            for (uint32_t f = 0; f < frames; ++f) {
                const uint8_t* e = tx + frame + f * frame;
                const uint8_t* a = rx + static_cast<uint32_t>(swapAt) + f * frame;
                if (memcmp(a, e + sample_bytes, sample_bytes) != 0 ||
                    memcmp(a + sample_bytes, e, sample_bytes) != 0) {
                    ++bad;
                }
            }
            if (frames >= 16 && bad == 0) {
                step.slot_swapped = true;
                step.align_bytes = static_cast<uint32_t>(swapAt);
                step.compared_samples = frames * slots;
                step.mismatch_count = step.compared_samples;
                step.expected = 1;
                step.actual = patternWord(1, sample_bytes);
                return;
            }
        }
    }
    if (!step.marker_found) {
        if (found >= 0) {
            step.align_bytes = static_cast<uint32_t>(found);
        }
        step.compared_samples = sample_bytes ? rx_len / sample_bytes : 0;
        step.mismatch_count = step.compared_samples;
        step.expected = 1;
        step.actual = rx_len >= sample_bytes ? loadSample(rx, sample_bytes) : 0;
        return;
    }
    step.align_bytes = static_cast<uint32_t>(found);
    uint32_t n = tx_len - frame;
    const uint32_t rx_left = rx_len - static_cast<uint32_t>(found);
    if (rx_left < n) {
        n = rx_left;
    }
    n -= n % sample_bytes;
    step.compared_samples = n / sample_bytes;
    uint32_t mis = 0;
    for (uint32_t i = 0; i < n; i += sample_bytes) {
        const uint32_t exp = loadSample(tx + frame + i, sample_bytes);
        const uint32_t got = loadSample(rx + static_cast<uint32_t>(found) + i, sample_bytes);
        if (exp != got) {
            if (mis == 0) {
                step.first_sample = i / sample_bytes;
                step.expected = exp;
                step.actual = got;
            }
            ++mis;
        }
    }
    step.mismatch_count = mis;
}

int runChar(cap::I2sCharSample& out, uint32_t hz, uint32_t bits, uint32_t slots, uint8_t* pattern,
            uint8_t* got) {
    if (out.step_count >= kCharCap) {
        return kCharFail;
    }
    cap::I2sCharStep& step = out.steps[out.step_count++];
    step.ran = true;
    step.configured_hz = hz;
    step.data_bits = bits;
    step.slots = slots;
    uint32_t mclk = bits == 24 ? 384u : 256u;
    step.mclk_multiple = mclk;

    i2s_chan_handle_t tx = nullptr;
    i2s_chan_handle_t rx = nullptr;
    uint32_t desc_bytes = 0;
    bool opened = openChar(tx, rx, hz, bits, slots, mclk, out, step, desc_bytes);
    if (!opened && bits == 32 && slots == 2) {
        closeChar(tx, rx, out);
        step.err_name[0] = 0;
        mclk = 512;
        step.mclk_multiple = mclk;
        opened = openChar(tx, rx, hz, bits, slots, mclk, out, step, desc_bytes);
    }
    if (!opened) {
        closeChar(tx, rx, out);
        step.accepted = false;
        step.error_count = 1;
        return kCharReject;
    }
    step.accepted = true;
    if (out.step_count == 1) {
        out.init_ok = true;
    }

    const uint32_t sample_bytes = bits / 8;
    const uint32_t frame = sample_bytes * slots;
    uint32_t chunk = desc_bytes;
    if (frame != 0 && chunk > frame) {
        chunk -= chunk % frame;
    }
    if (chunk < frame) {
        chunk = frame * 240;
    }
    if (chunk > 4096) {
        chunk = (4096 / frame) * frame;
    }
    uint32_t target = chunk * 3;
    if (target > 8192) {
        target = (8192 / chunk) * chunk;
    }
    fillCharPattern(pattern, target, sample_bytes, slots);
    memset(got, 0, target);

    size_t loaded = 0;
    const esp_err_t pre = i2s_channel_preload_data(tx, pattern, chunk, &loaded);
    if (pre != ESP_OK || loaded != chunk) {
        noteErr(step, out, pre == ESP_OK ? ESP_FAIL : pre);
        step.error_count = 1;
        closeChar(tx, rx, out);
        return kCharFail;
    }

    clearRxIsr();
    const esp_err_t en_rx = i2s_channel_enable(rx);
    const esp_err_t en_tx = i2s_channel_enable(tx);
    if (en_rx != ESP_OK || en_tx != ESP_OK) {
        noteErr(step, out, en_rx != ESP_OK ? en_rx : en_tx);
        step.error_count = 1;
        closeChar(tx, rx, out);
        return kCharFail;
    }

    uint32_t sent = static_cast<uint32_t>(loaded);
    uint32_t recvd = 0;
    bool transfer_ok = true;
    const int64_t t0 = esp_timer_get_time();
    const int64_t deadline = t0 + 500000;
    while ((sent < target || recvd < target) && esp_timer_get_time() < deadline) {
        if (sent < target) {
            size_t wrote = 0;
            const esp_err_t wr = i2s_channel_write(tx, pattern + sent, chunk, &wrote, 80);
            if (wr != ESP_OK || wrote != chunk) {
                transfer_ok = false;
                if (wr == ESP_ERR_TIMEOUT || wr == ESP_OK) {
                    step.timeout_count += 1;
                } else {
                    step.error_count += 1;
                    noteErr(step, out, wr);
                }
                if (wr == ESP_OK) {
                    sent += static_cast<uint32_t>(wrote);
                }
                break;
            }
            sent += chunk;
        }
        if (recvd < target) {
            size_t nread = 0;
            const esp_err_t rd = i2s_channel_read(rx, got + recvd, chunk, &nread, 80);
            if (rd != ESP_OK || nread != chunk) {
                transfer_ok = false;
                if (rd == ESP_ERR_TIMEOUT || rd == ESP_OK) {
                    step.timeout_count += 1;
                } else {
                    step.error_count += 1;
                    noteErr(step, out, rd);
                }
                recvd += static_cast<uint32_t>(nread);
                break;
            }
            recvd += chunk;
        }
    }
    const int64_t t1 = esp_timer_get_time();
    if (transfer_ok && (sent != target || recvd != target)) {
        transfer_ok = false;
        step.timeout_count += 1;
    }
    i2s_channel_disable(tx);
    i2s_channel_disable(rx);

    step.duration_us = t1 - t0;
    step.sent_samples = sample_bytes ? sent / sample_bytes : 0;
    step.recv_samples = sample_bytes ? recvd / sample_bytes : 0;
    step.dma_events = gRxIsr.events;
    step.dma_ovf = gRxIsr.ovf;
    step.desc_bytes = chunk;
    if (recvd >= frame && sent >= frame) {
        if (bits == 16 && slots == 2) {
            cap::I2sLoopStep tmp = {};
            comparePad(pattern, sent, got, recvd, chunk, tmp);
            step.marker_found = tmp.marker_found;
            step.slot_swapped = tmp.slot_swapped;
            step.compared_samples = tmp.compared_samples;
            step.mismatch_count = tmp.mismatch_count;
            step.first_sample = tmp.first_sample;
            step.expected = tmp.expected;
            step.actual = tmp.actual;
            step.align_bytes = tmp.align_bytes;
        } else {
            compareWidth(pattern, sent, got, recvd, sample_bytes, slots, chunk * 2, step);
        }
    }
    closeChar(tx, rx, out);
    return cap::i2sCharStepOk(step) ? kCharOk : kCharFail;
}

void charHeap(cap::I2sCharSample& out, bool before) {
    const uint32_t internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if (before) {
        out.heap_internal_before = internal;
        out.psram_before = psram;
    } else {
        out.heap_internal_after = internal;
        out.psram_after = psram;
    }
}

bool prepareChar(cap::I2sCharSample& out, uint8_t*& pattern, uint8_t*& got) {
    memset(&out, 0, sizeof(out));
    out.pin_tx = static_cast<uint32_t>(kLoopPin);
    out.pin_rx = static_cast<uint32_t>(kLoopPin);
    out.dma_desc_num = 6;
    out.dma_frame_num = 240;
    out.stop_ok = true;
    charHeap(out, true);
    pattern = static_cast<uint8_t*>(malloc(8192));
    got = static_cast<uint8_t*>(malloc(8192));
    if (pattern == nullptr || got == nullptr) {
        const char* msg = "no_mem";
        for (unsigned i = 0; msg[i] != 0 && i + 1 < sizeof(out.api_error); ++i) {
            out.api_error[i] = msg[i];
        }
        free(pattern);
        free(got);
        pattern = nullptr;
        got = nullptr;
        charHeap(out, false);
        return false;
    }
    return true;
}

void probeBetween(cap::I2sCharSample& out, uint32_t last_pass, uint32_t problem, uint8_t* pattern,
                  uint8_t* got) {
    uint32_t mid = (last_pass + problem) / 2;
    mid = (mid / 1000) * 1000;
    if (mid <= last_pass || mid >= problem || out.step_count >= kCharCap) {
        return;
    }
    const int mid_st = runChar(out, mid, 16, 2, pattern, got);
    if (mid_st != kCharOk || out.step_count >= kCharCap) {
        return;
    }
    uint32_t above = mid + (problem - mid) / 2;
    above = (above / 1000) * 1000;
    if (above <= mid || above >= problem) {
        return;
    }
    runChar(out, above, 16, 2, pattern, got);
}

void measureI2sWidth(cap::I2sCharSample& out) {
    uint8_t* pattern = nullptr;
    uint8_t* got = nullptr;
    if (!prepareChar(out, pattern, got)) {
        return;
    }
    const int ref = runChar(out, 48000, 16, 2, pattern, got);
    if (ref == kCharOk) {
        runChar(out, 48000, 24, 2, pattern, got);
        runChar(out, 48000, 32, 2, pattern, got);
        runChar(out, 48000, 16, 1, pattern, got);
        runChar(out, 48000, 16, 2, pattern, got);
    }
    free(pattern);
    free(got);
    charHeap(out, false);
}

void measureI2sRate(cap::I2sCharSample& out) {
    uint8_t* pattern = nullptr;
    uint8_t* got = nullptr;
    if (!prepareChar(out, pattern, got)) {
        return;
    }
    const int ref = runChar(out, 48000, 16, 2, pattern, got);
    if (ref == kCharOk) {
        const uint32_t ladder[] = {96000, 192000, 384000, 768000, 1536000, 3072000, 6144000};
        uint32_t last_pass = 48000;
        for (unsigned i = 0; i < 7; ++i) {
            if (out.step_count >= kCharCap) {
                break;
            }
            const int st = runChar(out, ladder[i], 16, 2, pattern, got);
            if (st != kCharOk) {
                probeBetween(out, last_pass, ladder[i], pattern, got);
                break;
            }
            last_pass = ladder[i];
        }
    }
    free(pattern);
    free(got);
    charHeap(out, false);
}

}  // namespace caphw
