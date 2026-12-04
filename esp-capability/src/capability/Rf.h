#pragma once

#include "Evidence.h"

#include <stdint.h>

namespace cap {

static const int kRfRegMax = 32;
static const int kRfStateMax = 4;

/** One read-only byte. meaning stays UNKNOWN in the snapshot. */
struct RfReg {
    uint8_t block;
    uint8_t host;
    uint8_t addr;
    uint8_t value;
    bool read;
    /** True when the block id comes from an ESP-IDF header. */
    bool documented;
};

struct RfHold {
    bool ran;
    bool accepted;
    uint32_t ask_ms;
    int64_t duration_us;
    uint32_t callbacks;
    uint32_t stored;
    uint32_t bytes;
    uint32_t stored_bytes;
    uint32_t drops;
    uint32_t overruns;
    uint32_t gaps;
    uint32_t bad;
    uint32_t trunc;
    uint32_t sum_fail;
    uint32_t psram_full;
    uint32_t traffic_tx;
    uint32_t traffic_rx;
    uint32_t n_bg;
    uint32_t n_ht;
    uint32_t n_other;
    uint32_t n_cwb20;
    uint32_t n_cwb40;
    uint32_t invalid_n;
    uint16_t len_min;
    uint16_t len_max;
    int8_t rssi_last;
    int8_t rssi_min;
    int8_t rssi_max;
    int8_t noise;
    uint8_t sig_mode;
    uint8_t cwb;
    uint8_t mcs;
    uint8_t rate;
    uint8_t sgi;
    uint8_t stbc;
    uint8_t fec;
    uint8_t smoothing;
    uint8_t not_sounding;
    uint8_t aggregation;
    uint8_t ampdu_cnt;
    uint8_t channel;
    uint8_t secondary;
    uint8_t invalid;
    uint8_t ant;
    uint8_t rx_state;
    uint16_t rx_seq;
    uint16_t sig_len;
    uint32_t rx_time_us;
    uint8_t mac[6];
    uint8_t dmac[6];
    char why[24];
};

struct RfConfig {
    bool read;
    bool assoc;
    uint8_t primary;
    uint8_t second;
    uint8_t bw;
    uint8_t mode;
    uint8_t protocol;
    int8_t rssi;
    uint8_t ap_primary;
    uint8_t ap_second;
    uint8_t ap_bw;
    uint8_t phy_b;
    uint8_t phy_g;
    uint8_t phy_n;
    uint8_t phy_lr;
    char country[4];
    char bssid[18];
    char ssid[33];
};

struct RfState {
    bool ran;
    bool applied;
    char kind[8];
    uint32_t timestamp_ms;
    int change_status;
    uint8_t req_primary;
    uint8_t req_bw;
    uint8_t reg_reread_diff;
    RfConfig cfg;
    RfHold hold;
    RfReg regs[kRfRegMax];
    int reg_n;
};

struct RfSample {
    char engine[8];
    char api[16];
    char api_error[32];
    char firmware[16];
    char git[16];
    char build_utc[24];
    char idf[32];
    char chip[16];
    char mac[18];
    bool csi_on;
    uint32_t psram_slots;
    uint8_t reg_reread_diff;
    RfHold hold;
    RfConfig cfg;
    RfReg regs[kRfRegMax];
    int reg_n;
    int states;
    RfState state[kRfStateMax];
};

enum class RfLink : unsigned char { Same, Channel, Bandwidth, RfState, NotTested };

RfLink regLink(const RfSample& sample, int index);
void writeRfSnapshot(const RfSample& sample);
const char* rfSnapshotJson();

Result classifyRfCsi(const RfSample& sample, Evidence& evidence, const char* testId);
Result classifyRfMatrix(const RfSample& sample, Evidence& evidence);

}  // namespace cap
