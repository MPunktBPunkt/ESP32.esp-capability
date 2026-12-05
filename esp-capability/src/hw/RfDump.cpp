#include "RfDump.h"

#include <atomic>
#include <stdio.h>
#include <string.h>

#include <Arduino.h>
#include <esp_private/phy.h>
#include <esp_private/regi2c_ctrl.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <heap_memory_layout.h>
#include <soc/regi2c_bbpll.h>
#include <soc/soc.h>
#include <sys/lock.h>

extern "C" {
void set_chanfreq(unsigned mhz, unsigned);
void stop_tx_tone(unsigned);
void rom_pbus_workmode(void);
void rom_pbus_xpd_rx_on(unsigned);
void rom_pbus_xpd_tx_off(void);
void rom_set_rxclk_en(unsigned);
void rom_rx_gain_force(unsigned manual, unsigned index);
unsigned rom_chip_i2c_readReg(unsigned block, unsigned host, unsigned reg);
}

/* Dump pointer stays 0x3fcd0000. esp-iq guards 0x3fcb0000..0x3fce0000.
 * This image's static DRAM already ends at 0x3fcb9d08, so that start
 * overlaps and the boot layout aborts. The guard starts at 0x3fcc0000. */
SOC_RESERVE_MEMORY_REGION(0x3fcc0000, 0x3fce0000, cap_s3_rf_dump);

namespace caphw {
namespace {

constexpr unsigned kN = 256;
constexpr unsigned kRateCode = 0;
constexpr uint32_t kMarker = 0xa5a0055au;
constexpr uint32_t kDump = 0x60033d5cu;
constexpr uint32_t kLane = 0x60033d90u;
constexpr uint32_t kOwner = 0x600c101cu;
uint32_t* const kRam = reinterpret_cast<uint32_t*>(0x3fcd0000);

uint32_t gPre[kN];
uint32_t gPost[kN];

std::atomic<uint32_t> gCsiN{0};
std::atomic<int> gCsiRssi{-128};
std::atomic<int> gCsiLen{0};
std::atomic<int> gCsiChan{0};
uint8_t gCsiHead[32];

void csiCb(void*, wifi_csi_info_t* info) {
    gCsiN.fetch_add(1, std::memory_order_relaxed);
    if (info == nullptr) {
        return;
    }
    gCsiRssi.store(info->rx_ctrl.rssi, std::memory_order_relaxed);
    gCsiLen.store(info->len, std::memory_order_relaxed);
    gCsiChan.store(info->rx_ctrl.channel, std::memory_order_relaxed);
    if (info->buf != nullptr && info->len > 0) {
        const unsigned n = info->len < 32 ? info->len : 32;
        memcpy(gCsiHead, info->buf, n);
        if (n < 32) {
            memset(gCsiHead + n, 0, 32 - n);
        }
    }
}

uint8_t i2c(unsigned block, unsigned addr) {
    return static_cast<uint8_t>(rom_chip_i2c_readReg(block, 1, addr) & 0xffu);
}

uint8_t bbpll(uint8_t addr) {
    return regi2c_ctrl_read_reg(I2C_BBPLL, I2C_BBPLL_HOSTID, addr);
}

void printRegs(const char* phase, uint32_t dump, uint32_t lane, uint32_t owner) {
    Serial.printf(
        "{\"cmd\":\"cap1\",\"phase\":\"%s\",\"dump\":\"%08lx\",\"lane\":\"%08lx\",\"owner\":\"%08lx\","
        "\"r62\":\"%02x,%02x\",\"r63\":\"%02x,%02x,%02x\",\"bb\":\"%02x,%02x,%02x,%02x\"}\n",
        phase, static_cast<unsigned long>(dump), static_cast<unsigned long>(lane),
        static_cast<unsigned long>(owner), i2c(0x62, 1), i2c(0x62, 5), i2c(0x63, 3), i2c(0x63, 4), i2c(0x63, 5),
        bbpll(2), bbpll(3), bbpll(4), bbpll(8));
}

void printWords(const char* phase, const uint32_t* words) {
    char line[240];
    for (unsigned row = 0; row < kN / 16; ++row) {
        int pos = snprintf(line, sizeof(line), "{\"cmd\":\"cap1\",\"phase\":\"%s\",\"row\":%u,\"w\":\"", phase, row);
        for (unsigned col = 0; col < 16; ++col) {
            pos += snprintf(line + pos, sizeof(line) - static_cast<size_t>(pos), "%s%08lx", col ? "," : "",
                            static_cast<unsigned long>(words[row * 16 + col]));
        }
        snprintf(line + pos, sizeof(line) - static_cast<size_t>(pos), "\"}");
        Serial.println(line);
    }
}

bool associated(uint8_t* pri, wifi_second_chan_t* sec) {
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return false;
    }
    return esp_wifi_get_channel(pri, sec) == ESP_OK && *pri >= 1 && *pri <= 14;
}

uint16_t channelMhz(uint8_t pri) {
    return pri == 14 ? 2484 : static_cast<uint16_t>(2412 + (pri - 1) * 5);
}

/** Path 0 of tune_rx / prepare_rx. No offset call and no CKGEN write. */
bool prepare_rx(uint16_t freqMhz) {
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        return false;
    }
    uint16_t use = freqMhz;
    if (freqMhz < 2400 || freqMhz > 2484) {
        use = 2412;
    }
    set_chanfreq(use, 0);
    stop_tx_tone(1);
    rom_pbus_workmode();
    rom_pbus_xpd_tx_off();
    rom_pbus_xpd_rx_on(1);
    rom_set_rxclk_en(1);
    esp_rom_delay_us(3000);
    rom_rx_gain_force(0, 0);
    return true;
}

/**
 * dump_once from EspSdrCaptureAdapter.cpp. n and rate are the fixed arguments
 * of this command, already checked by the caller.
 */
int dump_once(uint32_t* elapsedUs, uint32_t* ownerAtArm, uint32_t* ctrlAtDone, uint32_t* markerLeft) {
    for (unsigned j = 0; j < kN; ++j) {
        kRam[j] = kMarker;
    }
    const uint32_t owner = REG_READ(kOwner);
    *ownerAtArm = owner;
    const int64_t start = esp_timer_get_time();
    REG_WRITE(kDump, 0);
    REG_WRITE(kLane, 0u | (1u << 6) | (2u << 12) | (3u << 18));
    REG_WRITE(kOwner, (owner & ~15u) | 4u);
    const uint32_t ctrl = 0x80000000u | kN;
    REG_WRITE(kDump, ctrl);
    REG_WRITE(kDump, ctrl | (1u << 19));
    REG_WRITE(kDump, ctrl);
    while (!(REG_READ(kDump) & (1u << 18)) && esp_timer_get_time() - start < 20000) {
    }
    const uint32_t seen = REG_READ(kDump);
    *ctrlAtDone = seen;
    const bool done = (seen & (1u << 18)) != 0;
    *elapsedUs = static_cast<uint32_t>(esp_timer_get_time() - start);
    REG_WRITE(kDump, 0);
    REG_WRITE(kOwner, owner);
    uint32_t left = 0;
    for (unsigned j = 0; j < kN; ++j) {
        if (kRam[j] == kMarker) {
            ++left;
        }
    }
    *markerLeft = left;
    if (!done) {
        return 2;
    }
    if (left != 0) {
        return 3;
    }
    return 0;
}

void armCsi() {
    gCsiN.store(0, std::memory_order_relaxed);
    gCsiRssi.store(-128, std::memory_order_relaxed);
    gCsiLen.store(0, std::memory_order_relaxed);
    gCsiChan.store(0, std::memory_order_relaxed);
    memset(gCsiHead, 0, sizeof(gCsiHead));
    wifi_csi_config_t cfg = {};
    cfg.lltf_en = true;
    cfg.htltf_en = true;
    cfg.stbc_htltf2_en = true;
    cfg.ltf_merge_en = true;
    cfg.channel_filter_en = true;
    cfg.manu_scale = false;
    cfg.shift = 0;
    cfg.dump_ack_en = false;
    esp_wifi_set_csi_config(&cfg);
    esp_wifi_set_csi_rx_cb(&csiCb, nullptr);
    esp_wifi_set_csi(true);
}

void disarmCsi() {
    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
}

void wifi_cycle_restore(uint8_t pri, wifi_second_chan_t sec) {
    (void)esp_wifi_disconnect();
    (void)esp_wifi_stop();
    (void)esp_wifi_start();
    (void)esp_wifi_set_channel(pri, sec);
    (void)esp_wifi_connect();
}

}  // namespace

void labCap1() {
    uint8_t pri = 0;
    wifi_second_chan_t sec = WIFI_SECOND_CHAN_NONE;
    if (!associated(&pri, &sec)) {
        Serial.println("{\"cmd\":\"cap1\",\"ok\":0,\"err\":4}");
        return;
    }
    const uint16_t mhz = channelMhz(pri);
    const uint32_t dump0 = REG_READ(kDump);
    const uint32_t lane0 = REG_READ(kLane);
    const uint32_t owner0 = REG_READ(kOwner);
    for (unsigned j = 0; j < kN; ++j) {
        gPre[j] = kRam[j];
    }
    printRegs("pre", dump0, lane0, owner0);
    printWords("pre", gPre);

    armCsi();
    _lock_t phyLock = phy_get_lock();
    _lock_acquire(&phyLock);
    const bool prep = prepare_rx(mhz);
    uint32_t elapsed = 0;
    uint32_t ownerAtArm = 0;
    uint32_t ctrlAtDone = 0;
    uint32_t markerLeft = kN;
    int err = 5;
    if (prep) {
        err = dump_once(&elapsed, &ownerAtArm, &ctrlAtDone, &markerLeft);
    }
    for (unsigned j = 0; j < kN; ++j) {
        gPost[j] = kRam[j];
    }
    REG_WRITE(kLane, lane0);
    if (REG_READ(kDump) != dump0) {
        REG_WRITE(kDump, dump0);
    }
    if (REG_READ(kOwner) != owner0) {
        REG_WRITE(kOwner, owner0);
    }
    const uint32_t dump1 = REG_READ(kDump);
    const uint32_t lane1 = REG_READ(kLane);
    const uint32_t owner1 = REG_READ(kOwner);
    const uint8_t r6201 = i2c(0x62, 1);
    const uint8_t r6205 = i2c(0x62, 5);
    const uint8_t r6303 = i2c(0x63, 3);
    const uint8_t r6304 = i2c(0x63, 4);
    const uint8_t r6305 = i2c(0x63, 5);
    const uint8_t b2 = bbpll(2);
    const uint8_t b3 = bbpll(3);
    const uint8_t b4 = bbpll(4);
    const uint8_t b8 = bbpll(8);
    _lock_release(&phyLock);

    const int rollback = dump1 == dump0 && lane1 == lane0 && owner1 == owner0;
    uint32_t changed = 0;
    for (unsigned j = 0; j < kN; ++j) {
        if (gPost[j] != gPre[j]) {
            ++changed;
        }
    }
    disarmCsi();
    vTaskDelay(1);
    const uint32_t csiN = gCsiN.load(std::memory_order_relaxed);
    const int csiRssi = gCsiRssi.load(std::memory_order_relaxed);
    const int csiLen = gCsiLen.load(std::memory_order_relaxed);
    const int csiChan = gCsiChan.load(std::memory_order_relaxed);
    char head[80];
    int hpos = 0;
    for (unsigned i = 0; i < 32; ++i) {
        hpos += snprintf(head + hpos, sizeof(head) - static_cast<size_t>(hpos), "%02x", gCsiHead[i]);
    }
    if (prep) {
        wifi_cycle_restore(pri, sec);
    }
    Serial.printf(
        "{\"cmd\":\"cap1\",\"phase\":\"post\",\"dump\":\"%08lx\",\"lane\":\"%08lx\",\"owner\":\"%08lx\","
        "\"r62\":\"%02x,%02x\",\"r63\":\"%02x,%02x,%02x\",\"bb\":\"%02x,%02x,%02x,%02x\"}\n",
        static_cast<unsigned long>(dump1), static_cast<unsigned long>(lane1), static_cast<unsigned long>(owner1),
        r6201, r6205, r6303, r6304, r6305, b2, b3, b4, b8);
    printWords("post", gPost);
    Serial.printf(
        "{\"cmd\":\"cap1\",\"ok\":%d,\"err\":%d,\"n\":%u,\"rate\":%u,\"mhz\":%u,\"ch\":%u,\"sec\":%u,"
        "\"elapsed_us\":%lu,\"owner_arm\":\"%08lx\",\"ctrl_done\":\"%08lx\",\"marker_left\":%lu,"
        "\"changed\":%lu,\"rollback\":%d,\"csi\":%lu,\"csi_rssi\":%d,\"csi_len\":%d,\"csi_ch\":%d,"
        "\"csi_head\":\"%s\"}\n",
        err == 0 && rollback ? 1 : 0, err, kN, kRateCode, mhz, pri, static_cast<unsigned>(sec),
        static_cast<unsigned long>(elapsed), static_cast<unsigned long>(ownerAtArm),
        static_cast<unsigned long>(ctrlAtDone), static_cast<unsigned long>(markerLeft),
        static_cast<unsigned long>(changed), rollback, static_cast<unsigned long>(csiN), csiRssi, csiLen, csiChan,
        head);
}

}  // namespace caphw
