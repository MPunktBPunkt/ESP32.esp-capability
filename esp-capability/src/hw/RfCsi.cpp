#include "RfCsi.h"

#include "ProjectConfig.h"
#include "../core/PanicTail.h"

#include <errno.h>
#include <fcntl.h>
#include <sdkconfig.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <atomic>

#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <lwip/sockets.h>
#include <esp_private/regi2c_ctrl.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <soc/soc.h>
#include <freertos/task.h>
#include <soc/regi2c_bbpll.h>

extern "C" unsigned rom_chip_i2c_readReg(unsigned block, unsigned host, unsigned reg);
extern "C" void phy_force_rx_gain(unsigned manual, unsigned index);
extern "C" unsigned phy_get_rx_gain(unsigned arg);
extern "C" void ram_enable_wifi_agc(void);
extern "C" void ram_disable_wifi_agc(void);

namespace caphw {
namespace {

constexpr unsigned kCopy = 512;
constexpr unsigned kDepth = 64;

struct Slot {
    uint32_t seq;
    uint32_t t_us;
    uint16_t len;
    uint16_t stored;
    uint16_t rx_seq;
    uint16_t sig_len;
    uint16_t sum;
    int8_t rssi;
    int8_t noise;
    uint8_t channel;
    uint8_t secondary;
    uint8_t sig_mode;
    uint8_t cwb;
    uint8_t rate;
    uint8_t mcs;
    uint8_t sgi;
    uint8_t stbc;
    uint8_t fec;
    uint8_t smoothing;
    uint8_t not_sounding;
    uint8_t aggregation;
    uint8_t ampdu_cnt;
    uint8_t invalid;
    uint8_t ant;
    uint8_t rx_state;
    uint8_t mac[6];
    uint8_t dmac[6];
    uint8_t buf[kCopy];
};

struct Spec {
    uint8_t block;
    uint8_t host;
    uint8_t addr;
    bool documented;
};

const Spec kSpec[] = {
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    {0x62, 1, 0, false},  {0x62, 1, 1, false},  {0x62, 1, 2, false},  {0x62, 1, 3, false},
    {0x62, 1, 4, false},  {0x62, 1, 5, false},  {0x62, 1, 6, false},  {0x62, 1, 7, false},
    {0x62, 1, 8, false},  {0x62, 1, 9, false},  {0x62, 1, 10, false}, {0x62, 1, 11, false},
    {0x62, 1, 12, false}, {0x63, 1, 0, false},  {0x63, 1, 1, false},  {0x63, 1, 2, false},
    {0x63, 1, 3, false},  {0x63, 1, 4, false},  {0x63, 1, 5, false},  {0x65, 1, 0, false},
    {0x67, 0, 4, false},  {0x67, 0, 5, false},  {0x67, 1, 4, false},  {0x67, 1, 5, false},
#endif
    {I2C_BBPLL, I2C_BBPLL_HOSTID, 2, true},
    {I2C_BBPLL, I2C_BBPLL_HOSTID, 3, true},
    {I2C_BBPLL, I2C_BBPLL_HOSTID, 4, true},
    {I2C_BBPLL, I2C_BBPLL_HOSTID, 8, true},
};

static_assert(sizeof(kSpec) / sizeof(kSpec[0]) <= cap::kRfRegMax, "RF register table");

Slot gIn[kDepth];
Slot* gPsram = nullptr;
uint32_t gPsramCap = 0;
uint32_t gPsramN = 0;
std::atomic<uint32_t> gHead{0};
std::atomic<uint32_t> gTail{0};
std::atomic<uint32_t> gAccept{0};
std::atomic<uint32_t> gSeq{0};
std::atomic<uint32_t> gCallbacks{0};
std::atomic<uint32_t> gBytes{0};
std::atomic<uint32_t> gOver{0};
std::atomic<uint32_t> gBad{0};
std::atomic<uint32_t> gTrunc{0};
std::atomic<uint32_t> gPsramFull{0};

bool gHadPs = false;
wifi_ps_type_t gPs = WIFI_PS_NONE;

void copyErr(char* dst, unsigned cap, esp_err_t err) {
    if (cap == 0) {
        return;
    }
    const char* name = esp_err_to_name(err);
    snprintf(dst, cap, "%s", name != nullptr ? name : "esp_err");
}

void csiCb(void*, wifi_csi_info_t* info) {
    if (gAccept.load(std::memory_order_acquire) == 0) {
        return;
    }
    gCallbacks.fetch_add(1, std::memory_order_relaxed);
    if (info == nullptr || info->buf == nullptr || info->len == 0) {
        gBad.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint32_t head = gHead.load(std::memory_order_relaxed);
    const uint32_t tail = gTail.load(std::memory_order_acquire);
    if (head - tail >= kDepth) {
        gOver.fetch_add(1, std::memory_order_relaxed);
        gSeq.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    Slot& slot = gIn[head % kDepth];
    const uint16_t n = info->len > kCopy ? static_cast<uint16_t>(kCopy) : info->len;
    if (info->len > kCopy) {
        gTrunc.fetch_add(1, std::memory_order_relaxed);
    }
    slot.seq = gSeq.fetch_add(1, std::memory_order_relaxed) + 1;
    slot.len = info->len;
    slot.stored = n;
    slot.t_us = info->rx_ctrl.timestamp;
    slot.rssi = static_cast<int8_t>(info->rx_ctrl.rssi);
    slot.noise = static_cast<int8_t>(info->rx_ctrl.noise_floor);
    slot.channel = static_cast<uint8_t>(info->rx_ctrl.channel);
    slot.secondary = static_cast<uint8_t>(info->rx_ctrl.secondary_channel);
    slot.sig_mode = static_cast<uint8_t>(info->rx_ctrl.sig_mode);
    slot.cwb = static_cast<uint8_t>(info->rx_ctrl.cwb);
    slot.rate = static_cast<uint8_t>(info->rx_ctrl.rate);
    slot.mcs = static_cast<uint8_t>(info->rx_ctrl.mcs);
    slot.sgi = static_cast<uint8_t>(info->rx_ctrl.sgi);
    slot.stbc = static_cast<uint8_t>(info->rx_ctrl.stbc);
    slot.fec = static_cast<uint8_t>(info->rx_ctrl.fec_coding);
    slot.smoothing = static_cast<uint8_t>(info->rx_ctrl.smoothing);
    slot.not_sounding = static_cast<uint8_t>(info->rx_ctrl.not_sounding);
    slot.aggregation = static_cast<uint8_t>(info->rx_ctrl.aggregation);
    slot.ampdu_cnt = static_cast<uint8_t>(info->rx_ctrl.ampdu_cnt);
    slot.invalid = info->first_word_invalid ? 1 : 0;
    slot.ant = static_cast<uint8_t>(info->rx_ctrl.ant);
    slot.rx_state = static_cast<uint8_t>(info->rx_ctrl.rx_state);
    slot.rx_seq = info->rx_seq;
    slot.sig_len = static_cast<uint16_t>(info->rx_ctrl.sig_len);
    memcpy(slot.mac, info->mac, 6);
    memcpy(slot.dmac, info->dmac, 6);
    memcpy(slot.buf, info->buf, n);
    uint16_t sum = 0;
    for (uint16_t i = 0; i < n; ++i) {
        sum = static_cast<uint16_t>(sum + slot.buf[i]);
    }
    slot.sum = sum;
    gBytes.fetch_add(info->len, std::memory_order_relaxed);
    gHead.store(head + 1, std::memory_order_release);
}

void drain() {
    uint32_t tail = gTail.load(std::memory_order_relaxed);
    const uint32_t head = gHead.load(std::memory_order_acquire);
    while (tail != head) {
        if (gPsram != nullptr && gPsramN < gPsramCap) {
            gPsram[gPsramN] = gIn[tail % kDepth];
            ++gPsramN;
        } else {
            gPsramFull.fetch_add(1, std::memory_order_relaxed);
        }
        ++tail;
    }
    gTail.store(tail, std::memory_order_release);
}

void resetRing() {
    gHead.store(0, std::memory_order_relaxed);
    gTail.store(0, std::memory_order_relaxed);
    gSeq.store(0, std::memory_order_relaxed);
    gCallbacks.store(0, std::memory_order_relaxed);
    gBytes.store(0, std::memory_order_relaxed);
    gOver.store(0, std::memory_order_relaxed);
    gBad.store(0, std::memory_order_relaxed);
    gTrunc.store(0, std::memory_order_relaxed);
    gPsramFull.store(0, std::memory_order_relaxed);
    gPsramN = 0;
}

void verify(cap::RfHold& hold) {
    const uint32_t assigned = gSeq.load(std::memory_order_acquire);
    uint32_t expect = 1;
    uint32_t gaps = 0;
    uint32_t sumFail = 0;
    uint32_t storedBytes = 0;
    hold.len_min = 0;
    hold.len_max = 0;
    hold.rssi_min = 0;
    hold.rssi_max = 0;
    for (uint32_t i = 0; i < gPsramN; ++i) {
        const Slot& slot = gPsram[i];
        if (slot.seq < expect) {
            ++gaps;
        } else {
            gaps += slot.seq - expect;
        }
        expect = slot.seq + 1;
        uint16_t sum = 0;
        const uint16_t n = slot.stored > kCopy ? static_cast<uint16_t>(kCopy) : slot.stored;
        for (uint16_t j = 0; j < n; ++j) {
            sum = static_cast<uint16_t>(sum + slot.buf[j]);
        }
        if (sum != slot.sum) {
            ++sumFail;
        }
        storedBytes += n;
        if (i == 0 || slot.len < hold.len_min) {
            hold.len_min = slot.len;
        }
        if (slot.len > hold.len_max) {
            hold.len_max = slot.len;
        }
        if (i == 0 || slot.rssi < hold.rssi_min) {
            hold.rssi_min = slot.rssi;
        }
        if (i == 0 || slot.rssi > hold.rssi_max) {
            hold.rssi_max = slot.rssi;
        }
        if (slot.sig_mode == 0) {
            ++hold.n_bg;
        } else if (slot.sig_mode == 1) {
            ++hold.n_ht;
        } else {
            ++hold.n_other;
        }
        if (slot.cwb == 0) {
            ++hold.n_cwb20;
        } else if (slot.cwb == 1) {
            ++hold.n_cwb40;
        }
        if (slot.invalid) {
            ++hold.invalid_n;
        }
        if (i + 1 == gPsramN) {
            hold.rssi_last = slot.rssi;
            hold.noise = slot.noise;
            hold.sig_mode = slot.sig_mode;
            hold.cwb = slot.cwb;
            hold.mcs = slot.mcs;
            hold.rate = slot.rate;
            hold.sgi = slot.sgi;
            hold.stbc = slot.stbc;
            hold.fec = slot.fec;
            hold.smoothing = slot.smoothing;
            hold.not_sounding = slot.not_sounding;
            hold.aggregation = slot.aggregation;
            hold.ampdu_cnt = slot.ampdu_cnt;
            hold.channel = slot.channel;
            hold.secondary = slot.secondary;
            hold.invalid = slot.invalid;
            hold.ant = slot.ant;
            hold.rx_state = slot.rx_state;
            hold.rx_seq = slot.rx_seq;
            hold.sig_len = slot.sig_len;
            hold.rx_time_us = slot.t_us;
            memcpy(hold.mac, slot.mac, 6);
            memcpy(hold.dmac, slot.dmac, 6);
        }
    }
    if (assigned + 1 > expect) {
        gaps += assigned + 1 - expect;
    }
    hold.gaps = gaps;
    hold.sum_fail = sumFail;
    hold.stored = gPsramN;
    hold.stored_bytes = storedBytes;
    hold.callbacks = gCallbacks.load(std::memory_order_acquire);
    hold.bytes = gBytes.load(std::memory_order_acquire);
    hold.overruns = gOver.load(std::memory_order_acquire);
    hold.bad = gBad.load(std::memory_order_acquire);
    hold.trunc = gTrunc.load(std::memory_order_acquire);
    hold.psram_full = gPsramFull.load(std::memory_order_acquire);
    hold.drops = hold.callbacks >= hold.stored ? hold.callbacks - hold.stored : hold.callbacks;
    hold.ran = true;
    hold.accepted = true;
}

void pumpGateway(uint32_t& tx, uint32_t& rx) {
    esp_netif_t* netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info = {};
    if (netif == nullptr || esp_netif_get_ip_info(netif, &info) != ESP_OK || info.gw.addr == 0) {
        return;
    }
    const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        return;
    }
    fcntl(fd, F_SETFL, O_NONBLOCK);
    sockaddr_in dest = {};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(80);
    dest.sin_addr.s_addr = info.gw.addr;
    ++tx;
    const int rc = connect(fd, reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
    if (rc == 0 || errno == EINPROGRESS) {
        fd_set wset;
        FD_ZERO(&wset);
        FD_SET(fd, &wset);
        timeval tv = {};
        tv.tv_usec = 30000;
        if (select(fd + 1, nullptr, &wset, nullptr, &tv) > 0) {
            int soerr = 0;
            socklen_t slen = sizeof(soerr);
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen);
            if (soerr == 0) {
                const char req[] = "GET / HTTP/1.0\r\nHost: gw\r\nConnection: close\r\n\r\n";
                if (send(fd, req, sizeof(req) - 1, 0) > 0) {
                    fd_set rset;
                    FD_ZERO(&rset);
                    FD_SET(fd, &rset);
                    timeval rtv = {};
                    rtv.tv_usec = 30000;
                    char buf[32];
                    if (select(fd + 1, &rset, nullptr, nullptr, &rtv) > 0 && recv(fd, buf, sizeof(buf), 0) > 0) {
                        ++rx;
                    }
                }
            }
        }
    }
    close(fd);
}

void runWindow(cap::RfHold& hold, uint32_t durationMs, bool traffic) {
    const uint32_t ask = durationMs;
    memset(&hold, 0, sizeof(hold));
    hold.ask_ms = ask;
    gAccept.store(0, std::memory_order_release);
    esp_wifi_set_csi(false);
    vTaskDelay(1);
    resetRing();
    gAccept.store(1, std::memory_order_release);
    const esp_err_t on = esp_wifi_set_csi(true);
    if (on != ESP_OK) {
        gAccept.store(0, std::memory_order_release);
        hold.ran = true;
        snprintf(hold.why, sizeof(hold.why), "csi_on");
        return;
    }
    const int64_t t0 = esp_timer_get_time();
    const int64_t limit = t0 + static_cast<int64_t>(ask) * 1000;
    int64_t nextPump = t0;
    while (esp_timer_get_time() < limit) {
        drain();
        if (traffic && esp_timer_get_time() >= nextPump) {
            pumpGateway(hold.traffic_tx, hold.traffic_rx);
            nextPump = esp_timer_get_time() + 100000;
        }
        esp_task_wdt_reset();
        vTaskDelay(1);
    }
    gAccept.store(0, std::memory_order_release);
    esp_wifi_set_csi(false);
    vTaskDelay(1);
    drain();
    hold.duration_us = esp_timer_get_time() - t0;
    hold.ask_ms = ask;
    verify(hold);
}

bool ensurePsram(char* err, unsigned cap) {
    if (gPsram != nullptr) {
        return true;
    }
    const size_t freeBytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t reserve = 256 * 1024;
    if (freeBytes <= reserve) {
        snprintf(err, cap, "psram_small");
        return false;
    }
    uint32_t slots = static_cast<uint32_t>((freeBytes - reserve) / sizeof(Slot));
    if (slots > 3072) {
        slots = 3072;
    }
    if (slots < 64) {
        snprintf(err, cap, "psram_small");
        return false;
    }
    gPsram = static_cast<Slot*>(heap_caps_malloc(static_cast<size_t>(slots) * sizeof(Slot), MALLOC_CAP_SPIRAM));
    if (gPsram == nullptr) {
        snprintf(err, cap, "psram_alloc");
        return false;
    }
    gPsramCap = slots;
    return true;
}

bool arm(char* err, unsigned cap) {
    wifi_ps_type_t ps = WIFI_PS_NONE;
    if (esp_wifi_get_ps(&ps) == ESP_OK) {
        gHadPs = true;
        gPs = ps;
        esp_wifi_set_ps(WIFI_PS_NONE);
    }
    wifi_csi_config_t cfg = {};
    cfg.lltf_en = true;
    cfg.htltf_en = true;
    cfg.stbc_htltf2_en = true;
    cfg.ltf_merge_en = true;
    cfg.channel_filter_en = true;
    cfg.manu_scale = false;
    cfg.shift = 0;
    cfg.dump_ack_en = false;
    esp_err_t errc = esp_wifi_set_csi_config(&cfg);
    if (errc != ESP_OK) {
        copyErr(err, cap, errc);
        return false;
    }
    errc = esp_wifi_set_csi_rx_cb(&csiCb, nullptr);
    if (errc != ESP_OK) {
        copyErr(err, cap, errc);
        return false;
    }
    return true;
}

void disarm() {
    gAccept.store(0, std::memory_order_release);
    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
    if (gHadPs) {
        esp_wifi_set_ps(gPs);
        gHadPs = false;
    }
}

void copySsid(char* dst, unsigned cap, const uint8_t* src) {
    unsigned n = 0;
    if (cap == 0) {
        return;
    }
    for (; src != nullptr && n + 1 < cap && n < 32 && src[n] != 0; ++n) {
        char c = static_cast<char>(src[n]);
        if (c < 0x20 || c > 0x7e || c == '"' || c == '\\') {
            c = '?';
        }
        dst[n] = c;
    }
    dst[n] = 0;
}

uint8_t bwCode(wifi_bandwidth_t bw) {
    if (bw == WIFI_BW_HT40) {
        return 40;
    }
    if (bw == WIFI_BW_HT20) {
        return 20;
    }
    return 0;
}

void readConfig(cap::RfConfig& cfg) {
    memset(&cfg, 0, sizeof(cfg));
    uint8_t primary = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&primary, &second) == ESP_OK) {
        cfg.read = true;
        cfg.primary = primary;
        cfg.second = static_cast<uint8_t>(second);
    }
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    if (esp_wifi_get_bandwidth(WIFI_IF_STA, &bw) == ESP_OK) {
        cfg.bw = bwCode(bw);
    }
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) == ESP_OK) {
        cfg.mode = static_cast<uint8_t>(mode);
    }
    uint8_t protocol = 0;
    if (esp_wifi_get_protocol(WIFI_IF_STA, &protocol) == ESP_OK) {
        cfg.protocol = protocol;
    }
    wifi_country_t country = {};
    if (esp_wifi_get_country(&country) == ESP_OK) {
        cfg.country[0] = country.cc[0];
        cfg.country[1] = country.cc[1];
        cfg.country[2] = 0;
    }
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        cfg.assoc = true;
        cfg.rssi = ap.rssi;
        cfg.ap_primary = ap.primary;
        cfg.ap_second = static_cast<uint8_t>(ap.second);
        cfg.ap_bw = bwCode(ap.bandwidth);
        cfg.phy_b = static_cast<uint8_t>(ap.phy_11b);
        cfg.phy_g = static_cast<uint8_t>(ap.phy_11g);
        cfg.phy_n = static_cast<uint8_t>(ap.phy_11n);
        cfg.phy_lr = static_cast<uint8_t>(ap.phy_lr);
        snprintf(cfg.bssid, sizeof(cfg.bssid), "%02x:%02x:%02x:%02x:%02x:%02x", ap.bssid[0], ap.bssid[1], ap.bssid[2],
                 ap.bssid[3], ap.bssid[4], ap.bssid[5]);
        copySsid(cfg.ssid, sizeof(cfg.ssid), ap.ssid);
    }
}

void readRegs(cap::RfReg* regs, int& n) {
    n = 0;
    const int count = static_cast<int>(sizeof(kSpec) / sizeof(kSpec[0]));
    for (int i = 0; i < count && n < cap::kRfRegMax; ++i) {
        cap::RfReg& reg = regs[n];
        memset(&reg, 0, sizeof(reg));
        reg.block = kSpec[i].block;
        reg.host = kSpec[i].host;
        reg.addr = kSpec[i].addr;
        reg.documented = kSpec[i].documented;
        if (kSpec[i].documented) {
            reg.value = regi2c_ctrl_read_reg(kSpec[i].block, kSpec[i].host, kSpec[i].addr);
        } else {
            reg.value = static_cast<uint8_t>(rom_chip_i2c_readReg(kSpec[i].block, kSpec[i].host, kSpec[i].addr));
        }
        reg.read = true;
        ++n;
    }
}

uint8_t reread(cap::RfReg* regs, int& n) {
    cap::RfReg first[cap::kRfRegMax];
    int firstN = 0;
    readRegs(first, firstN);
    vTaskDelay(1);
    readRegs(regs, n);
    uint8_t diff = 0;
    const int both = firstN < n ? firstN : n;
    for (int i = 0; i < both; ++i) {
        if (first[i].read && regs[i].read && first[i].value != regs[i].value) {
            ++diff;
        }
    }
    return diff;
}

void fillId(cap::RfSample& out) {
    snprintf(out.engine, sizeof(out.engine), "rf");
    snprintf(out.api, sizeof(out.api), "esp_wifi_csi");
    snprintf(out.firmware, sizeof(out.firmware), "%s", FW_VERSION);
    snprintf(out.git, sizeof(out.git), "%s", FW_GIT);
    snprintf(out.build_utc, sizeof(out.build_utc), "%s", FW_BUILD_UTC);
    snprintf(out.idf, sizeof(out.idf), "%s", esp_get_idf_version());
    snprintf(out.chip, sizeof(out.chip), "ESP32-S3");
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(out.mac, sizeof(out.mac), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4],
                 mac[5]);
    }
}

bool prepare(cap::RfSample& out) {
    memset(&out, 0, sizeof(out));
    fillId(out);
    if (!ensurePsram(out.api_error, sizeof(out.api_error))) {
        return false;
    }
    out.psram_slots = gPsramCap;
    if (!arm(out.api_error, sizeof(out.api_error))) {
        disarm();
        return false;
    }
    out.csi_on = true;
    return true;
}

void finishHome(cap::RfSample& out, cap::RfState& state, uint32_t durationMs, bool traffic) {
    state.timestamp_ms = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    snprintf(state.kind, sizeof(state.kind), "%s", traffic ? "snap" : "home");
    state.change_status = -1;
    readConfig(state.cfg);
    state.req_primary = state.cfg.primary;
    state.req_bw = state.cfg.bw;
    state.applied = state.cfg.read;
    runWindow(state.hold, durationMs, traffic);
    state.reg_reread_diff = reread(state.regs, state.reg_n);
    state.ran = true;
    out.cfg = state.cfg;
    out.hold = state.hold;
    out.reg_n = state.reg_n;
    out.reg_reread_diff = state.reg_reread_diff;
    memcpy(out.regs, state.regs, sizeof(state.regs));
}

void pickAlts(uint8_t home, wifi_second_chan_t second, uint8_t& a, uint8_t& b) {
    const uint8_t cands[3] = {1, 6, 11};
    a = 0;
    b = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const uint8_t c = cands[i];
        if (c == home) {
            continue;
        }
        if (second == WIFI_SECOND_CHAN_ABOVE && c > 9) {
            continue;
        }
        if (second == WIFI_SECOND_CHAN_BELOW && c < 5) {
            continue;
        }
        if (a == 0) {
            a = c;
        } else if (b == 0) {
            b = c;
        }
    }
    if (a == 0) {
        a = home == 1 ? 6 : 1;
    }
    if (b == 0) {
        b = a == 6 ? 1 : 6;
        if (b == home) {
            b = 3;
        }
    }
}

void waitAssoc() {
    const int64_t t0 = esp_timer_get_time();
    while (esp_timer_get_time() - t0 < 8000000) {
        wifi_ap_record_t ap = {};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            return;
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void oneChannel(cap::RfState& state, uint8_t channel, wifi_second_chan_t second) {
    state.timestamp_ms = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    snprintf(state.kind, sizeof(state.kind), "chan");
    state.req_primary = channel;
    const esp_err_t err = esp_wifi_set_channel(channel, second);
    state.change_status = static_cast<int>(err);
    vTaskDelay(pdMS_TO_TICKS(200));
    readConfig(state.cfg);
    state.req_bw = state.cfg.bw;
    state.applied = err == ESP_OK && state.cfg.primary == channel;
    runWindow(state.hold, 1500, false);
    state.reg_reread_diff = reread(state.regs, state.reg_n);
    state.ran = true;
}

}  // namespace

void readSta(cap::RfConfig& cfg) {
    readConfig(cfg);
}

void measureRfSnap(cap::RfSample& out, uint32_t durationMs) {
    if (!prepare(out)) {
        cap::writeRfSnapshot(out);
        return;
    }
    out.states = 1;
    finishHome(out, out.state[0], durationMs, true);
    disarm();
    cap::writeRfSnapshot(out);
}

void measureRfCsi(cap::RfSample& out, uint32_t durationMs) {
    if (!prepare(out)) {
        cap::writeRfSnapshot(out);
        return;
    }
    out.states = 1;
    finishHome(out, out.state[0], durationMs, false);
    disarm();
    cap::writeRfSnapshot(out);
}

void measureRfMatrix(cap::RfSample& out) {
    if (!prepare(out)) {
        cap::writeRfSnapshot(out);
        return;
    }
    cap::RfConfig home = {};
    readConfig(home);
    uint8_t homePrimary = home.primary;
    wifi_second_chan_t homeSecond = static_cast<wifi_second_chan_t>(home.second);
    wifi_bandwidth_t homeBw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_STA, &homeBw);
    bool moved = false;

    out.states = 1;
    finishHome(out, out.state[0], 1500, false);

    if (out.states < cap::kRfStateMax && home.read && (home.bw == 20 || home.bw == 40)) {
        cap::RfState& state = out.state[out.states];
        state.timestamp_ms = static_cast<uint32_t>(esp_timer_get_time() / 1000);
        snprintf(state.kind, sizeof(state.kind), "bw");
        const uint8_t want = home.bw == 40 ? 20 : 40;
        state.req_primary = homePrimary;
        state.req_bw = want;
        wifi_bandwidth_t wantBw = want == 40 ? WIFI_BW_HT40 : WIFI_BW_HT20;
        esp_err_t err = esp_wifi_set_bandwidth(WIFI_IF_STA, wantBw);
        if (want == 40) {
            wifi_second_chan_t sec = homePrimary >= 8 ? WIFI_SECOND_CHAN_BELOW : WIFI_SECOND_CHAN_ABOVE;
            const esp_err_t err2 = esp_wifi_set_channel(homePrimary, sec);
            if (err != ESP_OK) {
                err = err2;
            }
            moved = true;
        } else {
            const esp_err_t err2 = esp_wifi_set_channel(homePrimary, WIFI_SECOND_CHAN_NONE);
            if (err != ESP_OK) {
                err = err2;
            }
            moved = true;
        }
        state.change_status = static_cast<int>(err);
        vTaskDelay(pdMS_TO_TICKS(200));
        readConfig(state.cfg);
        state.applied = state.cfg.primary == homePrimary && state.cfg.bw == want;
        runWindow(state.hold, 1500, false);
        state.reg_reread_diff = reread(state.regs, state.reg_n);
        state.ran = true;
        ++out.states;
        esp_wifi_set_channel(homePrimary, homeSecond);
        esp_wifi_set_bandwidth(WIFI_IF_STA, homeBw);
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    uint8_t altA = 0;
    uint8_t altB = 0;
    pickAlts(homePrimary, homeSecond, altA, altB);
    if (home.read && out.states < cap::kRfStateMax) {
        oneChannel(out.state[out.states], altA, homeSecond);
        ++out.states;
        moved = true;
    }
    if (home.read && out.states < cap::kRfStateMax && altB != altA) {
        oneChannel(out.state[out.states], altB, homeSecond);
        ++out.states;
        moved = true;
    }

    if (moved) {
        esp_wifi_set_channel(homePrimary, homeSecond);
        esp_wifi_set_bandwidth(WIFI_IF_STA, homeBw);
    }
    disarm();
    if (moved || home.read) {
        waitAssoc();
    }
    readConfig(out.cfg);
    int n = 0;
    readRegs(out.regs, n);
    out.reg_n = n;
    uint8_t diff = 0;
    if (out.states > 0) {
        const int both = n < out.state[0].reg_n ? n : out.state[0].reg_n;
        for (int i = 0; i < both; ++i) {
            if (out.regs[i].read && out.state[0].regs[i].read && out.regs[i].value != out.state[0].regs[i].value) {
                ++diff;
            }
        }
    }
    out.reg_reread_diff = diff;
    cap::writeRfSnapshot(out);
}

void printCsiHold(uint32_t durationMs) {
    if (durationMs < 500) {
        durationMs = 500;
    }
    if (durationMs > 4000) {
        durationMs = 4000;
    }
    char err[32] = "";
    if (!ensurePsram(err, sizeof(err)) || !arm(err, sizeof(err))) {
        disarm();
        Serial.printf("{\"cmd\":\"csih\",\"ok\":0,\"err\":\"%s\"}\n", err);
        return;
    }
    cap::RfHold hold = {};
    runWindow(hold, durationMs, false);

    int32_t rssiMin = 0;
    int32_t rssiMax = 0;
    int32_t rssiSum = 0;
    int noiseMin = 0;
    int noiseMax = 0;
    uint16_t lenMin = 0;
    uint16_t lenMax = 0;
    uint32_t inv = 0;
    uint32_t sig[4] = {};
    uint32_t cwb[2] = {};
    uint32_t chanMis = 0;
    uint8_t chan = 0;
    uint32_t macMis = 0;
    uint8_t mac[6] = {};
    int64_t sum = 0;
    uint64_t sumsq = 0;
    int bmin = 0;
    int bmax = 0;
    int64_t headSum = 0;
    uint32_t headN = 0;
    int64_t bodySum = 0;
    uint32_t bodyN = 0;
    bool saw = false;
    for (uint32_t i = 0; i < gPsramN; ++i) {
        const Slot& slot = gPsram[i];
        if (!saw) {
            saw = true;
            rssiMin = rssiMax = slot.rssi;
            noiseMin = noiseMax = slot.noise;
            lenMin = lenMax = slot.len;
            chan = slot.channel;
            memcpy(mac, slot.mac, 6);
            bmin = 127;
            bmax = -128;
        }
        if (slot.rssi < rssiMin) {
            rssiMin = slot.rssi;
        }
        if (slot.rssi > rssiMax) {
            rssiMax = slot.rssi;
        }
        rssiSum += slot.rssi;
        if (slot.noise < noiseMin) {
            noiseMin = slot.noise;
        }
        if (slot.noise > noiseMax) {
            noiseMax = slot.noise;
        }
        if (slot.len < lenMin) {
            lenMin = slot.len;
        }
        if (slot.len > lenMax) {
            lenMax = slot.len;
        }
        if (slot.invalid != 0) {
            ++inv;
        }
        if (slot.sig_mode < 4) {
            ++sig[slot.sig_mode];
        }
        if (slot.cwb < 2) {
            ++cwb[slot.cwb];
        }
        if (slot.channel != chan) {
            ++chanMis;
        }
        if (memcmp(slot.mac, mac, 6) != 0) {
            ++macMis;
        }
        const uint16_t n = slot.stored;
        for (uint16_t b = 0; b < n; ++b) {
            const int s = static_cast<int8_t>(slot.buf[b]);
            sum += s;
            sumsq += static_cast<uint64_t>(static_cast<int64_t>(s) * s);
            if (s < bmin) {
                bmin = s;
            }
            if (s > bmax) {
                bmax = s;
            }
            if (b < 4) {
                headSum += s;
                ++headN;
            } else {
                bodySum += s;
                ++bodyN;
            }
        }
    }
    cap::RfReg regs[cap::kRfRegMax];
    int regN = 0;
    const uint8_t unst = reread(regs, regN);
    auto pick = [&](uint8_t block, uint8_t addr) -> int {
        for (int i = 0; i < regN; ++i) {
            if (regs[i].read && regs[i].block == block && regs[i].addr == addr && regs[i].host == 1) {
                return regs[i].value;
            }
        }
        return -1;
    };
    char regText[40];
    snprintf(regText, sizeof(regText), "%02x,%02x,%02x,%02x,%02x,%02x,%02x,%02x,%02x", pick(0x62, 1) & 0xff,
             pick(0x62, 5) & 0xff, pick(0x63, 3) & 0xff, pick(0x63, 4) & 0xff, pick(0x63, 5) & 0xff,
             pick(0x66, 2) & 0xff, pick(0x66, 3) & 0xff, pick(0x66, 4) & 0xff, pick(0x66, 8) & 0xff);
    char macText[18] = "";
    if (saw) {
        snprintf(macText, sizeof(macText), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4],
                 mac[5]);
    }
    Serial.printf(
        "{\"cmd\":\"csih\",\"ok\":1,\"ms\":%lu,\"us\":%lld,\"cb\":%lu,\"drop\":%lu,\"bad\":%lu,\"trunc\":%lu,"
        "\"n\":%lu,\"len_min\":%u,\"len_max\":%u,\"rssi_min\":%ld,\"rssi_max\":%ld,\"rssi_sum\":%ld,"
        "\"noise_min\":%d,\"noise_max\":%d,\"inv\":%lu,\"sig0\":%lu,\"sig1\":%lu,\"sig3\":%lu,"
        "\"cwb0\":%lu,\"cwb1\":%lu,\"chan\":%u,\"chan_mis\":%lu,\"mac\":\"%s\",\"mac_mis\":%lu,"
        "\"bmin\":%d,\"bmax\":%d,\"sum\":%lld,\"sumsq\":%llu,\"hsum\":%lld,\"hn\":%lu,\"bsum\":%lld,\"bn\":%lu,"
        "\"unst\":%u,\"r\":\"%s\"}\n",
        static_cast<unsigned long>(durationMs), static_cast<long long>(hold.duration_us),
        static_cast<unsigned long>(hold.callbacks), static_cast<unsigned long>(hold.drops),
        static_cast<unsigned long>(hold.bad), static_cast<unsigned long>(hold.trunc),
        static_cast<unsigned long>(gPsramN), lenMin, lenMax, static_cast<long>(rssiMin), static_cast<long>(rssiMax),
        static_cast<long>(rssiSum), noiseMin, noiseMax, static_cast<unsigned long>(inv),
        static_cast<unsigned long>(sig[0]), static_cast<unsigned long>(sig[1]), static_cast<unsigned long>(sig[3]),
        static_cast<unsigned long>(cwb[0]), static_cast<unsigned long>(cwb[1]), chan,
        static_cast<unsigned long>(chanMis), macText, static_cast<unsigned long>(macMis), saw ? bmin : 0,
        saw ? bmax : 0, static_cast<long long>(sum), static_cast<unsigned long long>(sumsq),
        static_cast<long long>(headSum), static_cast<unsigned long>(headN), static_cast<long long>(bodySum),
        static_cast<unsigned long>(bodyN), unst, regText);
    disarm();
}

namespace {

/* ROM rom_rx_gain_force RMWs only these fields of this word. */
constexpr uint32_t kRxGainReg = 0x6001c02cu;
constexpr uint32_t kAgc01c = 0x6001c01cu;
constexpr uint32_t kAgc034 = 0x6001c034u;
constexpr uint32_t kAgc080 = 0x6001c080u;

bool gGainSaved = false;
bool gAgcOff = false;
bool gGainAborted = false;
bool gPsRemembered = false;
wifi_ps_type_t gPsOriginal = WIFI_PS_MIN_MODEM;
uint8_t gSavedManual = 0;
uint8_t gSavedIndex = 0;

uint32_t mmioRead(uint32_t addr) {
    __asm__ __volatile__("memw" ::: "memory");
    const uint32_t value = *reinterpret_cast<volatile uint32_t*>(addr);
    __asm__ __volatile__("memw" ::: "memory");
    return value;
}

bool staAssoc(wifi_ap_record_t& ap) {
    memset(&ap, 0, sizeof(ap));
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
}

void captureGainFields() {
    if (gGainSaved) {
        return;
    }
    const uint32_t word = mmioRead(kRxGainReg);
    gSavedManual = static_cast<uint8_t>((word >> 23) & 1u);
    gSavedIndex = static_cast<uint8_t>((word >> 24) & 0xffu);
    gGainSaved = true;
}

void restoreGainFields() {
    if (gGainSaved) {
        phy_force_rx_gain(gSavedManual, gSavedIndex);
    }
    if (gAgcOff) {
        ram_enable_wifi_agc();
        gAgcOff = false;
    }
}

struct GainOut {
    char* buf;
    unsigned cap;
    unsigned n;
    bool bad;

    explicit GainOut(char* dst, unsigned dstCap) : buf(dst), cap(dstCap), n(0), bad(dst == nullptr || dstCap < 2) {
        if (!bad) {
            buf[0] = 0;
        }
    }

    void add(const char* text) {
        if (bad || text == nullptr) {
            return;
        }
        while (*text != 0) {
            if (n + 1 >= cap) {
                bad = true;
                buf[cap - 1] = 0;
                return;
            }
            buf[n++] = *text++;
            buf[n] = 0;
        }
    }

    void u32(unsigned long value) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%lu", value);
        add(tmp);
    }

    void i32(long value) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%ld", value);
        add(tmp);
    }

    void i64(long long value) {
        char tmp[24];
        snprintf(tmp, sizeof(tmp), "%lld", value);
        add(tmp);
    }

    void u64(unsigned long long value) {
        char tmp[24];
        snprintf(tmp, sizeof(tmp), "%llu", value);
        add(tmp);
    }

    void hex32(uint32_t value) {
        char tmp[12];
        snprintf(tmp, sizeof(tmp), "%08lx", static_cast<unsigned long>(value));
        add(tmp);
    }
};

void appendSta(GainOut& out, const wifi_ap_record_t& ap, bool assoc) {
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    uint8_t primary = 0;
    esp_wifi_get_channel(&primary, &second);
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_STA, &bw);
    out.add(",\"assoc\":");
    out.u32(assoc ? 1u : 0u);
    out.add(",\"channel\":");
    out.u32(primary);
    out.add(",\"second\":");
    out.u32(static_cast<unsigned>(second));
    out.add(",\"bw\":");
    out.u32(static_cast<unsigned>(bw));
    out.add(",\"ap_rssi\":");
    out.i32(assoc ? ap.rssi : 0);
    char mac[20];
    if (assoc) {
        snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", ap.bssid[0], ap.bssid[1], ap.bssid[2], ap.bssid[3],
                 ap.bssid[4], ap.bssid[5]);
    } else {
        mac[0] = 0;
    }
    out.add(",\"bssid\":\"");
    out.add(mac);
    out.add("\"");
    uint8_t self[6] = {};
    esp_wifi_get_mac(WIFI_IF_STA, self);
    char selfText[20];
    snprintf(selfText, sizeof(selfText), "%02x:%02x:%02x:%02x:%02x:%02x", self[0], self[1], self[2], self[3], self[4],
             self[5]);
    out.add(",\"mac\":\"");
    out.add(selfText);
    out.add("\",\"boot\":");
    out.u32(PanicTail::bootGeneration());
}

void appendGainWord(GainOut& out, const char* name, uint32_t word) {
    out.add(",\"");
    out.add(name);
    out.add("\":\"");
    out.hex32(word);
    out.add("\",\"bit23_");
    out.add(name);
    out.add("\":");
    out.u32((word >> 23) & 1u);
    out.add(",\"idx_");
    out.add(name);
    out.add("\":");
    out.u32((word >> 24) & 0xffu);
}

void appendTail(GainOut& out) {
    out.add(",\"saved\":");
    out.u32(gGainSaved ? 1u : 0u);
    out.add(",\"saved_manual\":");
    out.u32(gSavedManual);
    out.add(",\"saved_index\":");
    out.u32(gSavedIndex);
    out.add(",\"agc_off\":");
    out.u32(gAgcOff ? 1u : 0u);
    out.add(",\"aborted\":");
    out.u32(gGainAborted ? 1u : 0u);
    out.add(",\"cap16\":\"not_executed\",\"fw\":\"");
    out.add(FW_VERSION);
    out.add("\",\"git\":\"");
    out.add(FW_GIT);
    out.add("\"}");
}

struct MmSnap {
    uint32_t word;
    uint32_t a01c;
    uint32_t a034;
    uint32_t a080;
};

void takeSnap(MmSnap& snap) {
    snap.word = mmioRead(kRxGainReg);
    snap.a01c = mmioRead(kAgc01c);
    snap.a034 = mmioRead(kAgc034);
    snap.a080 = mmioRead(kAgc080);
}

void appendLo(GainOut& out, const char* name, uint32_t word) {
    char tmp[12];
    snprintf(tmp, sizeof(tmp), "%06lx", static_cast<unsigned long>(word & 0x7fffffu));
    out.add(",\"lo_");
    out.add(name);
    out.add("\":\"");
    out.add(tmp);
    out.add("\"");
}

void appendSnap(GainOut& out, const char* name, const MmSnap& snap) {
    appendGainWord(out, name, snap.word);
    appendLo(out, name, snap.word);
    out.add(",\"agc01c_");
    out.add(name);
    out.add("\":\"");
    out.hex32(snap.a01c);
    out.add("\",\"agc034_");
    out.add(name);
    out.add("\":\"");
    out.hex32(snap.a034);
    out.add("\",\"agc080_");
    out.add(name);
    out.add("\":\"");
    out.hex32(snap.a080);
    out.add("\"");
}

void appendRegs(GainOut& out) {
    cap::RfReg regs[cap::kRfRegMax];
    int regN = 0;
    const uint8_t unst = reread(regs, regN);
    out.add(",\"unst\":");
    out.u32(unst);
    out.add(",\"regs\":\"");
    for (int i = 0; i < regN; ++i) {
        char piece[24];
        snprintf(piece, sizeof(piece), "%s%02x.%u.%u=%02x", i ? "," : "", regs[i].block, regs[i].host, regs[i].addr,
                 regs[i].value);
        out.add(piece);
    }
    out.add("\"");
}

void sampleFour(MmSnap snap[4]) {
    takeSnap(snap[0]);
    for (int i = 1; i < 4; ++i) {
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        takeSnap(snap[i]);
    }
}

void rememberPs() {
    if (gPsRemembered) {
        return;
    }
    wifi_ps_type_t ps = WIFI_PS_NONE;
    if (esp_wifi_get_ps(&ps) == ESP_OK) {
        gPsOriginal = ps;
        gPsRemembered = true;
    }
}

void waitUntil(int64_t deadline) {
    int64_t marked = esp_timer_get_time();
    while (esp_timer_get_time() < deadline) {
        const int64_t now = esp_timer_get_time();
        if (now - marked >= 50000) {
            esp_task_wdt_reset();
            marked = now;
        }
    }
}

struct PsHit {
    int64_t us;
    uint32_t word;
};

void appendHits(GainOut& out, const char* tag, const PsHit* hit, int n) {
    out.add(",\"");
    out.add(tag);
    out.add("_us\":[");
    for (int i = 0; i < n; ++i) {
        if (i) {
            out.add(",");
        }
        out.i64(hit[i].us);
    }
    out.add("],\"");
    out.add(tag);
    out.add("_w\":[");
    for (int i = 0; i < n; ++i) {
        if (i) {
            out.add(",");
        }
        out.add("\"");
        out.hex32(hit[i].word);
        out.add("\"");
    }
    out.add("]");
}

/* Busy-waits on this task. Does not call Wi-Fi, PHY, or regi2c between reads. */
void sampleMarks(PsHit* hit, int n, const int64_t* marks, int64_t origin) {
    for (int i = 0; i < n; ++i) {
        waitUntil(origin + marks[i]);
        hit[i].us = esp_timer_get_time() - origin;
        hit[i].word = mmioRead(kRxGainReg);
    }
}

const char* finishShort(GainOut& out, const char* op, int ok, const char* err, const wifi_ap_record_t& ap, bool assoc) {
    const uint32_t word = mmioRead(kRxGainReg);
    const uint32_t a01c = mmioRead(kAgc01c);
    const uint32_t a034 = mmioRead(kAgc034);
    const uint32_t a080 = mmioRead(kAgc080);
    out.add("{\"cmd\":\"rgain\",\"op\":\"");
    out.add(op);
    out.add("\",\"ok\":");
    out.u32(ok ? 1u : 0u);
    out.add(",\"err\":\"");
    out.add(err);
    out.add("\"");
    appendSta(out, ap, assoc);
    appendGainWord(out, "w", word);
    out.add(",\"agc01c\":\"");
    out.hex32(a01c);
    out.add("\",\"agc034\":\"");
    out.hex32(a034);
    out.add("\",\"agc080\":\"");
    out.hex32(a080);
    out.add("\"");
    appendTail(out);
    return out.buf;
}

const char* runPs(GainOut& out, const char* op, int action, wifi_ap_record_t& ap, bool& assoc) {
    rememberPs();
    if (action == 4 && !gPsRemembered) {
        return finishShort(out, op, 0, "ps_unsaved", ap, assoc);
    }
    wifi_ps_type_t drvBefore = WIFI_PS_NONE;
    const esp_err_t gotBefore = esp_wifi_get_ps(&drvBefore);
    const int sleepBefore = static_cast<int>(WiFi.getSleep());
    int setOk = 0;
    esp_err_t setErr = ESP_OK;
    if (action == 1 || action == 2 || action == 4) {
        const wifi_ps_type_t mode = action == 1 ? WIFI_PS_MIN_MODEM : action == 2 ? WIFI_PS_NONE : gPsOriginal;
        setOk = WiFi.setSleep(mode) ? 1 : 0;
        if (!setOk) {
            setErr = ESP_FAIL;
        }
    }
    wifi_ps_type_t drvAfter = WIFI_PS_NONE;
    const esp_err_t gotAfter = esp_wifi_get_ps(&drvAfter);
    const int sleepAfter = static_cast<int>(WiFi.getSleep());

    int32_t rssi0 = assoc ? ap.rssi : 0;
    int32_t rssi1 = rssi0;
    int settleAssoc = assoc ? 1 : 0;
    int settleDrops = 0;
    if ((action == 1 || action == 2 || action == 4) && setOk) {
        for (int i = 0; i < 5; ++i) {
            vTaskDelay(pdMS_TO_TICKS(200));
            esp_task_wdt_reset();
            wifi_ap_record_t mid = {};
            if (!staAssoc(mid)) {
                ++settleDrops;
            } else if (i == 4) {
                ap = mid;
            }
        }
        assoc = staAssoc(ap);
        settleAssoc = assoc ? 1 : 0;
        rssi1 = assoc ? ap.rssi : 0;
    }
    if ((action == 1 || action == 2) && !setOk) {
        out.add("{\"cmd\":\"rgain\",\"op\":\"");
        out.add(op);
        out.add("\",\"ok\":0,\"err\":\"ps_set\"");
        appendSta(out, ap, assoc);
        appendTail(out);
        return out.buf;
    }
    if ((action == 1 || action == 2 || action == 3) && !assoc) {
        out.add("{\"cmd\":\"rgain\",\"op\":\"");
        out.add(op);
        out.add("\",\"ok\":0,\"err\":\"assoc\"");
        appendSta(out, ap, assoc);
        out.add(",\"drv_before\":");
        out.i32(static_cast<long>(drvBefore));
        out.add(",\"drv_after\":");
        out.i32(static_cast<long>(drvAfter));
        out.add(",\"sleep_before\":");
        out.i32(sleepBefore);
        out.add(",\"sleep_after\":");
        out.i32(sleepAfter);
        out.add(",\"set_ok\":");
        out.u32(static_cast<unsigned>(setOk));
        appendTail(out);
        return out.buf;
    }

    MmSnap pre;
    takeSnap(pre);
    PsHit hit[11];
    int hitN = 0;
    PsHit clr[7];
    int clrN = 0;
    int didForce = 0;
    int didClear = 0;
    if (action == 1 || action == 2 || action == 3) {
        didForce = 1;
        phy_force_rx_gain(1, 0);
        const int64_t origin = esp_timer_get_time();
        static const int64_t marks[11] = {0, 1000, 2000, 5000, 10000, 20000, 40000, 60000, 100000, 150000, 200000};
        hitN = 11;
        sampleMarks(hit, hitN, marks, origin);
        if (((hit[hitN - 1].word >> 23) & 1u) != 0) {
            didClear = 1;
            phy_force_rx_gain(0, 0);
            const int64_t corigin = esp_timer_get_time();
            static const int64_t cmarks[7] = {0, 20000, 40000, 60000, 100000, 150000, 200000};
            clrN = 7;
            sampleMarks(clr, clrN, cmarks, corigin);
        }
        assoc = staAssoc(ap);
    }

    out.add("{\"cmd\":\"rgain\",\"op\":\"");
    out.add(op);
    out.add("\",\"ok\":");
    out.u32(assoc || action == 0 ? 1u : 0u);
    out.add(",\"err\":\"");
    out.add(assoc || action == 0 ? "" : "assoc_lost");
    out.add("\"");
    appendSta(out, ap, assoc);
    out.add(",\"drv_before\":");
    out.i32(gotBefore == ESP_OK ? static_cast<long>(drvBefore) : -1);
    out.add(",\"drv_after\":");
    out.i32(gotAfter == ESP_OK ? static_cast<long>(drvAfter) : -1);
    out.add(",\"sleep_before\":");
    out.i32(sleepBefore);
    out.add(",\"sleep_after\":");
    out.i32(sleepAfter);
    out.add(",\"set_ok\":");
    out.u32(static_cast<unsigned>(setOk));
    out.add(",\"set_err\":");
    out.i32(static_cast<long>(setErr));
    out.add(",\"ps_saved\":");
    out.u32(gPsRemembered ? 1u : 0u);
    out.add(",\"ps_original\":");
    out.i32(static_cast<long>(gPsOriginal));
    out.add(",\"rssi0\":");
    out.i32(rssi0);
    out.add(",\"rssi1\":");
    out.i32(rssi1);
    out.add(",\"settle_assoc\":");
    out.u32(static_cast<unsigned>(settleAssoc));
    out.add(",\"settle_drops\":");
    out.u32(static_cast<unsigned>(settleDrops));
    out.add(",\"wl\":");
    out.i32(static_cast<long>(WiFi.status()));
    appendSnap(out, "pre", pre);
    out.add(",\"forced\":");
    out.u32(static_cast<unsigned>(didForce));
    appendHits(out, "s", hit, hitN);
    out.add(",\"cleared\":");
    out.u32(static_cast<unsigned>(didClear));
    appendHits(out, "c", clr, clrN);
    if (action == 0 || action == 4 || didForce) {
        appendRegs(out);
    }
    appendTail(out);
    return out.buf;
}

/* One force under WIFI_PS_NONE, then only reads of 0x6001c02c for 2 s. */
const char* runPsLong(GainOut& out, wifi_ap_record_t& ap, bool& assoc) {
    rememberPs();
    wifi_ps_type_t drvBefore = WIFI_PS_NONE;
    const esp_err_t gotBefore = esp_wifi_get_ps(&drvBefore);
    const int setOk = WiFi.setSleep(WIFI_PS_NONE) ? 1 : 0;
    int settleDrops = 0;
    int32_t rssi0 = assoc ? ap.rssi : 0;
    if (setOk) {
        for (int i = 0; i < 5; ++i) {
            vTaskDelay(pdMS_TO_TICKS(200));
            esp_task_wdt_reset();
            wifi_ap_record_t mid = {};
            if (!staAssoc(mid)) {
                ++settleDrops;
            }
        }
        assoc = staAssoc(ap);
    }
    wifi_ps_type_t drvAfter = WIFI_PS_NONE;
    const esp_err_t gotAfter = esp_wifi_get_ps(&drvAfter);
    if (!setOk || !assoc) {
        out.add("{\"cmd\":\"rgain\",\"op\":\"psl\",\"ok\":0,\"err\":\"");
        out.add(!setOk ? "ps_set" : "assoc");
        out.add("\"");
        appendSta(out, ap, assoc);
        out.add(",\"set_ok\":");
        out.u32(static_cast<unsigned>(setOk));
        out.add(",\"settle_drops\":");
        out.u32(static_cast<unsigned>(settleDrops));
        appendTail(out);
        return out.buf;
    }

    const uint32_t pre = mmioRead(kRxGainReg);
    phy_force_rx_gain(1, 0);
    const int64_t origin = esp_timer_get_time();
    static const int64_t marks[13] = {0, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000,
                                      1500000, 2000000};
    PsHit hit[13];
    PsHit extra[48];
    int extraN = 0;
    uint32_t last = 0;
    bool haveLast = false;
    auto noteChange = [&](uint32_t word, int64_t at) {
        if (haveLast && word == last) {
            return;
        }
        if (extraN < 48) {
            extra[extraN].us = at;
            extra[extraN].word = word;
            ++extraN;
        }
        last = word;
        haveLast = true;
        const int64_t denseOrigin = esp_timer_get_time();
        for (int k = 1; k <= 30 && extraN < 48; ++k) {
            waitUntil(denseOrigin + static_cast<int64_t>(k) * 1000);
            const uint32_t w = mmioRead(kRxGainReg);
            extra[extraN].us = esp_timer_get_time() - origin;
            extra[extraN].word = w;
            ++extraN;
            last = w;
        }
    };

    for (int i = 0; i < 13; ++i) {
        const int64_t deadline = origin + marks[i];
        while (esp_timer_get_time() + 5000 < deadline) {
            const int64_t next = esp_timer_get_time() + 5000;
            waitUntil(next);
            const uint32_t w = mmioRead(kRxGainReg);
            if (haveLast && w != last) {
                noteChange(w, esp_timer_get_time() - origin);
            }
        }
        waitUntil(deadline);
        hit[i].us = esp_timer_get_time() - origin;
        hit[i].word = mmioRead(kRxGainReg);
        if (!haveLast) {
            last = hit[i].word;
            haveLast = true;
        } else if (hit[i].word != last) {
            noteChange(hit[i].word, hit[i].us);
        }
    }

    const uint32_t manual = (pre >> 23) & 1u;
    const uint32_t index = (pre >> 24) & 0xffu;
    phy_force_rx_gain(manual, index);
    const uint32_t restored = mmioRead(kRxGainReg);
    const int psBack = gPsRemembered && WiFi.setSleep(gPsOriginal) ? 1 : 0;
    wifi_ps_type_t drvEnd = WIFI_PS_NONE;
    const esp_err_t gotEnd = esp_wifi_get_ps(&drvEnd);
    assoc = staAssoc(ap);

    out.add("{\"cmd\":\"rgain\",\"op\":\"psl\",\"ok\":");
    out.u32(assoc ? 1u : 0u);
    out.add(",\"err\":\"");
    out.add(assoc ? "" : "assoc_lost");
    out.add("\"");
    appendSta(out, ap, assoc);
    out.add(",\"drv_before\":");
    out.i32(gotBefore == ESP_OK ? static_cast<long>(drvBefore) : -1);
    out.add(",\"drv_after\":");
    out.i32(gotAfter == ESP_OK ? static_cast<long>(drvAfter) : -1);
    out.add(",\"drv_end\":");
    out.i32(gotEnd == ESP_OK ? static_cast<long>(drvEnd) : -1);
    out.add(",\"set_ok\":1,\"ps_back\":");
    out.u32(static_cast<unsigned>(psBack));
    out.add(",\"settle_drops\":");
    out.u32(static_cast<unsigned>(settleDrops));
    out.add(",\"rssi0\":");
    out.i32(rssi0);
    out.add(",\"rssi1\":");
    out.i32(assoc ? ap.rssi : 0);
    appendGainWord(out, "pre", pre);
    appendLo(out, "pre", pre);
    appendHits(out, "s", hit, 13);
    out.add(",\"changes\":");
    out.u32(static_cast<unsigned>(extraN));
    appendHits(out, "x", extra, extraN);
    appendGainWord(out, "restored", restored);
    appendLo(out, "restored", restored);
    out.add(",\"restore_manual\":");
    out.u32(manual);
    out.add(",\"restore_index\":");
    out.u32(index);
    appendTail(out);
    return out.buf;
}

struct AgcHit {
    int64_t us;
    uint32_t word;
    uint32_t word2;
    uint32_t a01c;
    uint32_t a034;
    uint32_t a080;
    uint32_t a01c2;
    uint32_t a0342;
    uint32_t a0802;
    unsigned gain;
    int32_t rssi;
};

void readAgcHit(AgcHit& hit, int64_t origin) {
    hit.word = mmioRead(kRxGainReg);
    hit.a01c = mmioRead(kAgc01c);
    hit.a034 = mmioRead(kAgc034);
    hit.a080 = mmioRead(kAgc080);
    hit.us = esp_timer_get_time() - origin;
    hit.gain = phy_get_rx_gain(0);
    hit.word2 = mmioRead(kRxGainReg);
    hit.a01c2 = mmioRead(kAgc01c);
    hit.a0342 = mmioRead(kAgc034);
    hit.a0802 = mmioRead(kAgc080);
    wifi_ap_record_t ap = {};
    if (staAssoc(ap)) {
        hit.rssi = ap.rssi;
    } else {
        hit.rssi = 0;
    }
}

int fillAgcGrid(AgcHit* hit, AgcHit* extra, int extraCap, int64_t origin) {
    static const int64_t marks[12] = {0, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000,
                                      2000000};
    int extraN = 0;
    uint32_t lastWord = 0;
    uint32_t lastA = 0;
    uint32_t lastB = 0;
    uint32_t lastC = 0;
    bool haveLast = false;
    auto note = [&](uint32_t word, uint32_t a01c, uint32_t a034, uint32_t a080) {
        if (extraN < extraCap) {
            readAgcHit(extra[extraN], origin);
            ++extraN;
        }
        lastWord = word;
        lastA = a01c;
        lastB = a034;
        lastC = a080;
        const int64_t denseOrigin = esp_timer_get_time();
        for (int k = 1; k <= 20 && extraN < extraCap; ++k) {
            waitUntil(denseOrigin + static_cast<int64_t>(k) * 1000);
            readAgcHit(extra[extraN], origin);
            lastWord = extra[extraN].word;
            lastA = extra[extraN].a01c;
            lastB = extra[extraN].a034;
            lastC = extra[extraN].a080;
            ++extraN;
        }
    };
    for (int i = 0; i < 12; ++i) {
        const int64_t deadline = origin + marks[i];
        while (esp_timer_get_time() + 5000 < deadline) {
            waitUntil(esp_timer_get_time() + 5000);
            const uint32_t word = mmioRead(kRxGainReg);
            const uint32_t a01c = mmioRead(kAgc01c);
            const uint32_t a034 = mmioRead(kAgc034);
            const uint32_t a080 = mmioRead(kAgc080);
            if (haveLast && (word != lastWord || a01c != lastA || a034 != lastB || a080 != lastC)) {
                note(word, a01c, a034, a080);
            }
        }
        waitUntil(deadline);
        readAgcHit(hit[i], origin);
        if (!haveLast) {
            lastWord = hit[i].word;
            lastA = hit[i].a01c;
            lastB = hit[i].a034;
            lastC = hit[i].a080;
            haveLast = true;
        } else if (hit[i].word != lastWord || hit[i].a01c != lastA || hit[i].a034 != lastB || hit[i].a080 != lastC) {
            note(hit[i].word, hit[i].a01c, hit[i].a034, hit[i].a080);
        }
    }
    return extraN;
}

void appendAgcPhase(GainOut& out, const char* tag, const AgcHit* hit, int n, const AgcHit* extra, int extraN) {
    auto listUs = [&](const char* key, const AgcHit* row, int count) {
        out.add(",\"");
        out.add(tag);
        out.add(key);
        out.add("\":[");
        for (int i = 0; i < count; ++i) {
            if (i) {
                out.add(",");
            }
            out.i64(row[i].us);
        }
        out.add("]");
    };
    auto listHex = [&](const char* key, const AgcHit* row, int count, uint32_t AgcHit::* field) {
        out.add(",\"");
        out.add(tag);
        out.add(key);
        out.add("\":[");
        for (int i = 0; i < count; ++i) {
            if (i) {
                out.add(",");
            }
            out.add("\"");
            out.hex32(row[i].*field);
            out.add("\"");
        }
        out.add("]");
    };
    auto listU = [&](const char* key, const AgcHit* row, int count) {
        out.add(",\"");
        out.add(tag);
        out.add(key);
        out.add("\":[");
        for (int i = 0; i < count; ++i) {
            if (i) {
                out.add(",");
            }
            out.u32(row[i].gain);
        }
        out.add("]");
    };
    auto listRssi = [&](const char* key, const AgcHit* row, int count) {
        out.add(",\"");
        out.add(tag);
        out.add(key);
        out.add("\":[");
        for (int i = 0; i < count; ++i) {
            if (i) {
                out.add(",");
            }
            out.i32(row[i].rssi);
        }
        out.add("]");
    };
    listUs("_us", hit, n);
    listHex("_w", hit, n, &AgcHit::word);
    listHex("_w2", hit, n, &AgcHit::word2);
    listHex("_01c", hit, n, &AgcHit::a01c);
    listHex("_034", hit, n, &AgcHit::a034);
    listHex("_080", hit, n, &AgcHit::a080);
    listHex("_01c2", hit, n, &AgcHit::a01c2);
    listHex("_0342", hit, n, &AgcHit::a0342);
    listHex("_0802", hit, n, &AgcHit::a0802);
    listU("_g", hit, n);
    listRssi("_rssi", hit, n);
    out.add(",\"");
    out.add(tag);
    out.add("_xn\":");
    out.u32(static_cast<unsigned>(extraN));
    listUs("_xus", extra, extraN);
    listHex("_xw", extra, extraN, &AgcHit::word);
    listHex("_x01c", extra, extraN, &AgcHit::a01c);
    listHex("_x034", extra, extraN, &AgcHit::a034);
    listHex("_x080", extra, extraN, &AgcHit::a080);
    listU("_xg", extra, extraN);
}

bool linkOk(wifi_ap_record_t& ap) {
    if (!staAssoc(ap) || ap.primary != 11) {
        return false;
    }
    static const uint8_t kBssid[6] = {0x5c, 0x49, 0x79, 0xd1, 0x8e, 0xa6};
    return memcmp(ap.bssid, kBssid, 6) == 0;
}

/* PS_NONE, one force, read-only watch, commanded field restore, then the saved PS. */
const char* runAgcRead(GainOut& out, wifi_ap_record_t& ap, bool& assoc) {
    rememberPs();
    wifi_ps_type_t drvBefore = WIFI_PS_NONE;
    const esp_err_t gotBefore = esp_wifi_get_ps(&drvBefore);
    const int setOk = WiFi.setSleep(WIFI_PS_NONE) ? 1 : 0;
    int settleDrops = 0;
    if (setOk) {
        for (int i = 0; i < 5; ++i) {
            vTaskDelay(pdMS_TO_TICKS(200));
            esp_task_wdt_reset();
            wifi_ap_record_t mid = {};
            if (!staAssoc(mid)) {
                ++settleDrops;
            }
        }
    }
    assoc = linkOk(ap);
    auto restorePs = [&]() {
        if (gPsRemembered) {
            WiFi.setSleep(gPsOriginal);
        }
    };
    if (!setOk || !assoc) {
        restorePs();
        out.add("{\"cmd\":\"rgain\",\"op\":\"agcr\",\"ok\":0,\"err\":\"");
        out.add(!setOk ? "ps_set" : (staAssoc(ap) ? "link" : "assoc"));
        out.add("\"");
        appendSta(out, ap, staAssoc(ap));
        out.add(",\"settle_drops\":");
        out.u32(static_cast<unsigned>(settleDrops));
        out.add(",\"csi\":\"not_executed\"");
        appendTail(out);
        return out.buf;
    }

    AgcHit base;
    readAgcHit(base, esp_timer_get_time());
    if (base.word != 0x364052edu) {
        restorePs();
        out.add("{\"cmd\":\"rgain\",\"op\":\"agcr\",\"ok\":0,\"err\":\"baseline\"");
        appendSta(out, ap, true);
        appendGainWord(out, "base", base.word);
        out.add(",\"base_01c\":\"");
        out.hex32(base.a01c);
        out.add("\",\"base_034\":\"");
        out.hex32(base.a034);
        out.add("\",\"base_080\":\"");
        out.hex32(base.a080);
        out.add("\",\"csi\":\"not_executed\"");
        appendTail(out);
        return out.buf;
    }

    phy_force_rx_gain(1, 0);
    const int64_t aOrigin = esp_timer_get_time();
    waitUntil(aOrigin);
    const uint32_t a0 = mmioRead(kRxGainReg);
    waitUntil(aOrigin + 1000);
    const uint32_t a1 = mmioRead(kRxGainReg);
    static AgcHit aHit[12];
    static AgcHit aExtra[24];
    int aExtraN = 0;
    int aRan = 0;
    if (a0 == 0x00c052edu && a1 == 0x00c052edu) {
        const int64_t grid = esp_timer_get_time();
        aExtraN = fillAgcGrid(aHit, aExtra, 24, grid);
        aRan = 1;
    }

    const bool aStable = aRan && aHit[11].word == 0x00c052edu && aHit[11].word2 == 0x00c052edu;
    phy_force_rx_gain(0, 54);
    const int64_t bOrigin = esp_timer_get_time();
    waitUntil(bOrigin);
    const uint32_t b0 = mmioRead(kRxGainReg);
    waitUntil(bOrigin + 1000);
    const uint32_t b1 = mmioRead(kRxGainReg);
    static AgcHit bHit[12];
    static AgcHit bExtra[24];
    int bExtraN = 0;
    int bRan = 0;
    if (b0 == 0x364052edu && b1 == 0x364052edu) {
        const int64_t grid = esp_timer_get_time();
        bExtraN = fillAgcGrid(bHit, bExtra, 24, grid);
        bRan = 1;
    }
    const bool bStable = bRan && bHit[11].word == 0x364052edu && bHit[11].word2 == 0x364052edu;

    static AgcHit cHit[12];
    static AgcHit cExtra[24];
    int cExtraN = 0;
    int cRan = 0;
    wifi_ps_type_t drvEnd = WIFI_PS_NONE;
    if (aStable && bStable && gPsRemembered && WiFi.setSleep(gPsOriginal)) {
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_task_wdt_reset();
        const int64_t grid = esp_timer_get_time();
        cExtraN = fillAgcGrid(cHit, cExtra, 24, grid);
        cRan = 1;
    } else {
        restorePs();
    }
    const esp_err_t gotEnd = esp_wifi_get_ps(&drvEnd);
    assoc = linkOk(ap);
    const uint32_t endWord = mmioRead(kRxGainReg);

    out.add("{\"cmd\":\"rgain\",\"op\":\"agcr\",\"ok\":");
    out.u32(aRan && bRan && assoc ? 1u : 0u);
    out.add(",\"err\":\"");
    out.add(assoc ? "" : "assoc_lost");
    out.add("\"");
    appendSta(out, ap, assoc);
    out.add(",\"drv_before\":");
    out.i32(gotBefore == ESP_OK ? static_cast<long>(drvBefore) : -1);
    out.add(",\"drv_end\":");
    out.i32(gotEnd == ESP_OK ? static_cast<long>(drvEnd) : -1);
    out.add(",\"settle_drops\":");
    out.u32(static_cast<unsigned>(settleDrops));
    out.add(",\"ps_original\":");
    out.i32(static_cast<long>(gPsOriginal));
    appendGainWord(out, "base", base.word);
    out.add(",\"base_01c\":\"");
    out.hex32(base.a01c);
    out.add("\",\"base_034\":\"");
    out.hex32(base.a034);
    out.add("\",\"base_080\":\"");
    out.hex32(base.a080);
    out.add("\",\"base_g\":");
    out.u32(base.gain);
    out.add(",\"base_rssi\":");
    out.i32(base.rssi);
    out.add(",\"a0\":\"");
    out.hex32(a0);
    out.add("\",\"a1\":\"");
    out.hex32(a1);
    out.add("\",\"a_ran\":");
    out.u32(aRan ? 1u : 0u);
    out.add(",\"a_stable\":");
    out.u32(aStable ? 1u : 0u);
    appendAgcPhase(out, "a", aHit, aRan ? 12 : 0, aExtra, aRan ? aExtraN : 0);
    out.add(",\"b0\":\"");
    out.hex32(b0);
    out.add("\",\"b1\":\"");
    out.hex32(b1);
    out.add("\",\"b_ran\":");
    out.u32(bRan ? 1u : 0u);
    out.add(",\"b_stable\":");
    out.u32(bStable ? 1u : 0u);
    appendAgcPhase(out, "b", bHit, bRan ? 12 : 0, bExtra, bRan ? bExtraN : 0);
    out.add(",\"c_ran\":");
    out.u32(cRan ? 1u : 0u);
    appendAgcPhase(out, "c", cHit, cRan ? 12 : 0, cExtra, cRan ? cExtraN : 0);
    out.add(",\"end_w\":\"");
    out.hex32(endWord);
    out.add("\",\"csi\":\"not_executed\",\"agc_fn\":\"not_called\"");
    appendTail(out);
    return out.buf;
}

}  // namespace

const char* handleRxGain(const char* args) {
    static char body[16384];
    GainOut out(body, sizeof(body));
    while (args != nullptr && *args == ' ') {
        ++args;
    }
    if (args == nullptr) {
        args = "";
    }
    esp_task_wdt_reset();

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
    out.add("{\"cmd\":\"rgain\",\"ok\":0,\"err\":\"not_s3\"}");
    return out.buf;
#else
    wifi_ap_record_t ap = {};
    bool assoc = staAssoc(ap);

    if (strcmp(args, "READ") == 0) {
        if (!assoc && (gGainSaved || gAgcOff)) {
            restoreGainFields();
            gGainAborted = true;
            assoc = staAssoc(ap);
            return finishShort(out, "read", 0, "assoc_lost", ap, assoc);
        }
        const uint32_t w0 = mmioRead(kRxGainReg);
        const uint32_t a01c0 = mmioRead(kAgc01c);
        const uint32_t a0340 = mmioRead(kAgc034);
        const uint32_t a0800 = mmioRead(kAgc080);
        const unsigned g0 = phy_get_rx_gain(0);
        const unsigned g1 = phy_get_rx_gain(0);
        const uint32_t w1 = mmioRead(kRxGainReg);
        char err[32] = "";
        bool armed = false;
        if (ensurePsram(err, sizeof(err)) && arm(err, sizeof(err))) {
            armed = true;
        } else {
            disarm();
        }
        cap::RfHold hold = {};
        if (armed) {
            runWindow(hold, 2000, false);
        }
        const uint32_t w2 = mmioRead(kRxGainReg);
        const uint32_t a01c2 = mmioRead(kAgc01c);
        const uint32_t a0342 = mmioRead(kAgc034);
        const uint32_t a0802 = mmioRead(kAgc080);
        cap::RfReg regs[cap::kRfRegMax];
        int regN = 0;
        const uint8_t unst = reread(regs, regN);
        assoc = staAssoc(ap);

        int32_t rssiMin = 0;
        int32_t rssiMax = 0;
        int32_t rssiSum = 0;
        int noiseMin = 0;
        int noiseMax = 0;
        uint16_t lenMin = 0;
        uint16_t lenMax = 0;
        int64_t sum = 0;
        uint64_t sumsq = 0;
        int bmin = 0;
        int bmax = 0;
        bool saw = false;
        if (armed) {
            for (uint32_t i = 0; i < gPsramN; ++i) {
                const Slot& slot = gPsram[i];
                if (!saw) {
                    saw = true;
                    rssiMin = rssiMax = slot.rssi;
                    noiseMin = noiseMax = slot.noise;
                    lenMin = lenMax = slot.len;
                    bmin = 127;
                    bmax = -128;
                }
                if (slot.rssi < rssiMin) rssiMin = slot.rssi;
                if (slot.rssi > rssiMax) rssiMax = slot.rssi;
                rssiSum += slot.rssi;
                if (slot.noise < noiseMin) noiseMin = slot.noise;
                if (slot.noise > noiseMax) noiseMax = slot.noise;
                if (slot.len < lenMin) lenMin = slot.len;
                if (slot.len > lenMax) lenMax = slot.len;
                for (uint16_t b = 0; b < slot.stored; ++b) {
                    const int s = static_cast<int8_t>(slot.buf[b]);
                    sum += s;
                    sumsq += static_cast<uint64_t>(static_cast<int64_t>(s) * s);
                    if (s < bmin) bmin = s;
                    if (s > bmax) bmax = s;
                }
            }
        }
        if (armed) {
            disarm();
        }
        if (!assoc && (gGainSaved || gAgcOff)) {
            restoreGainFields();
            gGainAborted = true;
        }

        out.add("{\"cmd\":\"rgain\",\"op\":\"read\",\"ok\":");
        out.u32(assoc && armed ? 1u : 0u);
        out.add(",\"err\":\"");
        if (!assoc) {
            out.add("assoc");
        } else if (!armed) {
            out.add(err[0] ? err : "csi");
        }
        out.add("\"");
        appendSta(out, ap, assoc);
        out.add(",\"gain0\":");
        out.u32(g0 & 0xffu);
        out.add(",\"gain1\":");
        out.u32(g1 & 0xffu);
        appendGainWord(out, "w0", w0);
        appendGainWord(out, "w1", w1);
        appendGainWord(out, "w2", w2);
        out.add(",\"agc01c_0\":\"");
        out.hex32(a01c0);
        out.add("\",\"agc034_0\":\"");
        out.hex32(a0340);
        out.add("\",\"agc080_0\":\"");
        out.hex32(a0800);
        out.add("\",\"agc01c_2\":\"");
        out.hex32(a01c2);
        out.add("\",\"agc034_2\":\"");
        out.hex32(a0342);
        out.add("\",\"agc080_2\":\"");
        out.hex32(a0802);
        out.add("\",\"cb\":");
        out.u32(armed ? hold.callbacks : 0);
        out.add(",\"len_min\":");
        out.u32(saw ? lenMin : 0);
        out.add(",\"len_max\":");
        out.u32(saw ? lenMax : 0);
        out.add(",\"rssi_min\":");
        out.i32(saw ? rssiMin : 0);
        out.add(",\"rssi_max\":");
        out.i32(saw ? rssiMax : 0);
        out.add(",\"rssi_sum\":");
        out.i32(saw ? rssiSum : 0);
        out.add(",\"noise_min\":");
        out.i32(saw ? noiseMin : 0);
        out.add(",\"noise_max\":");
        out.i32(saw ? noiseMax : 0);
        out.add(",\"sum\":");
        out.i64(sum);
        out.add(",\"sumsq\":");
        out.u64(sumsq);
        out.add(",\"bmin\":");
        out.i32(saw ? bmin : 0);
        out.add(",\"bmax\":");
        out.i32(saw ? bmax : 0);
        out.add(",\"unst\":");
        out.u32(unst);
        out.add(",\"regs\":\"");
        for (int i = 0; i < regN; ++i) {
            char piece[24];
            snprintf(piece, sizeof(piece), "%s%02x.%u.%u=%02x", i ? "," : "", regs[i].block, regs[i].host, regs[i].addr,
                     regs[i].value);
            out.add(piece);
        }
        out.add("\"");
        appendTail(out);
        return out.buf;
    }

    if (strcmp(args, "PEEK") == 0) {
        MmSnap snap[4];
        sampleFour(snap);
        assoc = staAssoc(ap);
        out.add("{\"cmd\":\"rgain\",\"op\":\"peek\",\"ok\":1,\"err\":\"");
        out.add(assoc ? "" : "assoc");
        out.add("\"");
        appendSta(out, ap, assoc);
        appendSnap(out, "p0", snap[0]);
        appendSnap(out, "p1", snap[1]);
        appendSnap(out, "p2", snap[2]);
        appendSnap(out, "p3", snap[3]);
        appendRegs(out);
        appendTail(out);
        return out.buf;
    }

    if (strncmp(args, "STEP ", 5) == 0) {
        unsigned manual = 99;
        unsigned index = 99;
        if (sscanf(args + 5, "%u %u", &manual, &index) != 2 ||
            !((manual == 0 && index == 0) || (manual == 1 && index == 0))) {
            return finishShort(out, "step", 0, "rejected", ap, assoc);
        }
        if (gGainAborted) {
            return finishShort(out, "step", 0, "aborted", ap, assoc);
        }
        captureGainFields();
        MmSnap pre;
        takeSnap(pre);
        phy_force_rx_gain(manual, index);
        MmSnap snap[4];
        sampleFour(snap);
        assoc = staAssoc(ap);
        out.add("{\"cmd\":\"rgain\",\"op\":\"step\",\"ok\":1,\"err\":\"");
        out.add(assoc ? "" : "assoc_lost");
        out.add("\",\"manual\":");
        out.u32(manual);
        out.add(",\"index\":");
        out.u32(index);
        appendSta(out, ap, assoc);
        appendSnap(out, "pre", pre);
        appendSnap(out, "s0", snap[0]);
        appendSnap(out, "s1", snap[1]);
        appendSnap(out, "s2", snap[2]);
        appendSnap(out, "s3", snap[3]);
        appendRegs(out);
        appendTail(out);
        return out.buf;
    }

    if (strncmp(args, "FORCE ", 6) == 0) {
        unsigned manual = 99;
        unsigned index = 99;
        if (sscanf(args + 6, "%u %u", &manual, &index) != 2 ||
            !((manual == 0 && index == 0) || (manual == 1 && index == 0))) {
            return finishShort(out, "force", 0, "rejected", ap, assoc);
        }
        if (gGainAborted) {
            return finishShort(out, "force", 0, "aborted", ap, assoc);
        }
        if (!assoc) {
            return finishShort(out, "force", 0, "assoc", ap, assoc);
        }
        captureGainFields();
        phy_force_rx_gain(manual, index);
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_task_wdt_reset();
        assoc = staAssoc(ap);
        if (!assoc) {
            restoreGainFields();
            gGainAborted = true;
            assoc = staAssoc(ap);
            return finishShort(out, "force", 0, "assoc_lost", ap, assoc);
        }
        return finishShort(out, "force", 1, "", ap, assoc);
    }

    if (strcmp(args, "AGCOFF") == 0) {
        if (gGainAborted) {
            return finishShort(out, "agcoff", 0, "aborted", ap, assoc);
        }
        if (!assoc) {
            return finishShort(out, "agcoff", 0, "assoc", ap, assoc);
        }
        captureGainFields();
        ram_disable_wifi_agc();
        gAgcOff = true;
        MmSnap snap[3];
        takeSnap(snap[0]);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        takeSnap(snap[1]);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        takeSnap(snap[2]);
        assoc = staAssoc(ap);
        const bool lost = !assoc;
        if (lost) {
            restoreGainFields();
            gGainAborted = true;
            assoc = staAssoc(ap);
        }
        out.add("{\"cmd\":\"rgain\",\"op\":\"agcoff\",\"ok\":");
        out.u32(lost ? 0u : 1u);
        out.add(",\"err\":\"");
        out.add(lost ? "assoc_lost" : "");
        out.add("\"");
        appendSta(out, ap, assoc);
        appendSnap(out, "d0", snap[0]);
        appendSnap(out, "d1", snap[1]);
        appendSnap(out, "d2", snap[2]);
        appendRegs(out);
        appendTail(out);
        return out.buf;
    }

    if (strcmp(args, "AGCON") == 0) {
        ram_enable_wifi_agc();
        gAgcOff = false;
        MmSnap snap[3];
        takeSnap(snap[0]);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        takeSnap(snap[1]);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        takeSnap(snap[2]);
        assoc = staAssoc(ap);
        out.add("{\"cmd\":\"rgain\",\"op\":\"agcon\",\"ok\":");
        out.u32(assoc ? 1u : 0u);
        out.add(",\"err\":\"");
        out.add(assoc ? "" : "assoc");
        out.add("\"");
        appendSta(out, ap, assoc);
        appendSnap(out, "e0", snap[0]);
        appendSnap(out, "e1", snap[1]);
        appendSnap(out, "e2", snap[2]);
        appendRegs(out);
        appendTail(out);
        return out.buf;
    }

    if (strcmp(args, "EDGE") == 0) {
        if (gGainAborted) {
            return finishShort(out, "edge", 0, "aborted", ap, assoc);
        }
        captureGainFields();
        phy_force_rx_gain(0, 0);
        MmSnap a0;
        takeSnap(a0);
        phy_force_rx_gain(1, 0);
        MmSnap b0;
        takeSnap(b0);
        vTaskDelay(pdMS_TO_TICKS(5));
        MmSnap b1;
        takeSnap(b1);
        vTaskDelay(pdMS_TO_TICKS(5));
        MmSnap b2;
        takeSnap(b2);
        vTaskDelay(pdMS_TO_TICKS(10));
        MmSnap b3;
        takeSnap(b3);
        phy_force_rx_gain(0, 0);
        MmSnap c0;
        takeSnap(c0);
        vTaskDelay(pdMS_TO_TICKS(20));
        esp_task_wdt_reset();
        MmSnap c1;
        takeSnap(c1);
        phy_force_rx_gain(gSavedManual, gSavedIndex);
        MmSnap r0;
        takeSnap(r0);
        vTaskDelay(pdMS_TO_TICKS(20));
        MmSnap r1;
        takeSnap(r1);
        vTaskDelay(pdMS_TO_TICKS(30));
        esp_task_wdt_reset();
        MmSnap r2;
        takeSnap(r2);
        vTaskDelay(pdMS_TO_TICKS(150));
        esp_task_wdt_reset();
        MmSnap r3;
        takeSnap(r3);
        assoc = staAssoc(ap);
        out.add("{\"cmd\":\"rgain\",\"op\":\"edge\",\"ok\":1,\"err\":\"");
        out.add(assoc ? "" : "assoc_lost");
        out.add("\"");
        appendSta(out, ap, assoc);
        appendSnap(out, "a0", a0);
        appendSnap(out, "b0", b0);
        appendSnap(out, "b1", b1);
        appendSnap(out, "b2", b2);
        appendSnap(out, "b3", b3);
        appendSnap(out, "c0", c0);
        appendSnap(out, "c1", c1);
        appendSnap(out, "r0", r0);
        appendSnap(out, "r1", r1);
        appendSnap(out, "r2", r2);
        appendSnap(out, "r3", r3);
        appendRegs(out);
        appendTail(out);
        return out.buf;
    }

    if (strcmp(args, "RESTORE") == 0) {
        restoreGainFields();
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_task_wdt_reset();
        assoc = staAssoc(ap);
        return finishShort(out, "restore", assoc ? 1 : 0, assoc ? "" : "assoc", ap, assoc);
    }

    if (strcmp(args, "PSQ") == 0) {
        return runPs(out, "psq", 0, ap, assoc);
    }
    if (strcmp(args, "PSM") == 0) {
        return runPs(out, "psm", 1, ap, assoc);
    }
    if (strcmp(args, "PSN") == 0) {
        return runPs(out, "psn", 2, ap, assoc);
    }
    if (strcmp(args, "PSW") == 0) {
        return runPs(out, "psw", 3, ap, assoc);
    }
    if (strcmp(args, "PSR") == 0) {
        return runPs(out, "psr", 4, ap, assoc);
    }
    if (strcmp(args, "PSL") == 0) {
        return runPsLong(out, ap, assoc);
    }
    if (strcmp(args, "AGCR") == 0) {
        return runAgcRead(out, ap, assoc);
    }

    return finishShort(out, "?", 0, "op", ap, assoc);
#endif
}

}  // namespace caphw
