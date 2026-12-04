#include "RoutePin.h"

#include <stdio.h>

#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <soc/gpio_sig_map.h>
#include <string.h>

namespace caphw {
namespace {

constexpr gpio_num_t kPin = GPIO_NUM_4;

struct Spec {
    const char* name;
    uint16_t idx;
    int drive;  // -1 matrix, 0 low, 1 high, 2 input only
};

/* Indices are the ESP-IDF 5.5.5 S3 gpio_sig_map.h names. No mux select is applied. */
const Spec kSpec[] = {
    {"float", 0, 2},
    {"low", 0, 0},
    {"high", 0, 1},
    {"wlan", GPIO_WLAN_ACTIVE_IDX, -1},
    {"bbdiag0", BB_DIAG0_IDX, -1},
    {"chidx", CH_IDX_IDX, -1},
    {"rxwin", RX_WINDOW_IDX, -1},
    {"rxstat", RX_STATUS_IDX, -1},
    {"nbt", NBT_BLE_IDX, -1},
};

static_assert(sizeof(kSpec) / sizeof(kSpec[0]) == cap::kRouteProbes, "route probe count");

void releasePin() {
    esp_rom_gpio_connect_out_signal(kPin, SIG_GPIO_OUT_IDX, false, false);
    gpio_reset_pin(kPin);
}

void sampleLevel(cap::RouteProbe& probe, int64_t windowUs) {
    const int64_t t0 = esp_timer_get_time();
    int last = gpio_get_level(kPin);
    probe.first = last;
    uint32_t samples = 0;
    uint32_t edges = 0;
    uint32_t high = 0;
    while (esp_timer_get_time() - t0 < windowUs) {
        const int level = gpio_get_level(kPin);
        if (level) {
            ++high;
        }
        if (level != last) {
            ++edges;
        }
        last = level;
        ++samples;
        if ((samples & 1023u) == 0) {
            esp_task_wdt_reset();
        }
    }
    probe.last = last;
    probe.samples = samples;
    probe.edges = edges;
    probe.high = high;
    probe.duration_us = esp_timer_get_time() - t0;
    probe.ran = true;
}

}  // namespace

void measureRoute(cap::RouteSample& out) {
    memset(&out, 0, sizeof(out));
    out.pin = static_cast<int>(kPin);
    out.released = false;
    const int count = static_cast<int>(sizeof(kSpec) / sizeof(kSpec[0]));
    for (int i = 0; i < count && i < cap::kRouteProbes; ++i) {
        cap::RouteProbe& probe = out.probes[i];
        memset(&probe, 0, sizeof(probe));
        snprintf(probe.name, sizeof(probe.name), "%s", kSpec[i].name);
        probe.idx = kSpec[i].idx;
        gpio_reset_pin(kPin);
        if (kSpec[i].drive == 2) {
            gpio_set_direction(kPin, GPIO_MODE_INPUT);
            gpio_set_pull_mode(kPin, GPIO_FLOATING);
        } else if (kSpec[i].drive == 0) {
            gpio_set_direction(kPin, GPIO_MODE_INPUT_OUTPUT);
            gpio_set_level(kPin, 0);
        } else if (kSpec[i].drive == 1) {
            gpio_set_direction(kPin, GPIO_MODE_INPUT_OUTPUT);
            gpio_set_level(kPin, 1);
        } else {
            gpio_set_direction(kPin, GPIO_MODE_INPUT_OUTPUT);
            esp_rom_gpio_connect_out_signal(kPin, kSpec[i].idx, false, false);
            gpio_input_enable(kPin);
        }
        sampleLevel(probe, 200000);
        releasePin();
        out.count = i + 1;
    }
    releasePin();
    out.released = true;
}

}  // namespace caphw
