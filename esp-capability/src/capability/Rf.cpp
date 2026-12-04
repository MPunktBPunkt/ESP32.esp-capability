#include "Rf.h"

#include <stdio.h>
#include <string.h>

namespace cap {
namespace {

char gSnap[32768];

void copyMeas(Evidence& ev, const char* json) {
    unsigned i = 0;
    for (; json != 0 && json[i] != 0 && i + 1 < sizeof(ev.measurement_json); ++i) {
        ev.measurement_json[i] = json[i];
    }
    ev.measurement_json[i] = 0;
}

bool holdClean(const RfHold& hold) {
    return hold.ran && hold.accepted && hold.callbacks > 0 && hold.stored == hold.callbacks &&
           hold.stored_bytes > 0 && hold.bytes == hold.stored_bytes && hold.drops == 0 && hold.overruns == 0 &&
           hold.gaps == 0 && hold.bad == 0 && hold.trunc == 0 && hold.sum_fail == 0 && hold.psram_full == 0 &&
           hold.duration_us + 20000 >= static_cast<int64_t>(hold.ask_ms) * 1000 &&
           hold.duration_us < static_cast<int64_t>(hold.ask_ms) * 1000 + 1500000;
}

bool priorMatch(const RfReg& reg) {
    if (reg.block == 0x62 && reg.host == 1 && reg.addr == 0 && reg.value == 0xa8) return true;
    if (reg.block == 0x62 && reg.host == 1 && reg.addr == 1 && (reg.value == 0xdc || reg.value == 0xe0)) return true;
    if (reg.block == 0x62 && reg.host == 1 && reg.addr == 2 && reg.value == 0x88) return true;
    if (reg.block == 0x62 && reg.host == 1 && reg.addr == 7 && reg.value == 0x03) return true;
    if (reg.block == 0x62 && reg.host == 1 && reg.addr == 12 && reg.value == 0x00) return true;
    if (reg.block == 0x67 && (reg.host == 0 || reg.host == 1) && (reg.addr == 4 || reg.addr == 5) &&
        reg.value == 0x20) {
        return true;
    }
    return false;
}

bool priorKnown(const RfReg& reg) {
    if (reg.block == 0x62 && reg.host == 1 &&
        (reg.addr == 0 || reg.addr == 1 || reg.addr == 2 || reg.addr == 7 || reg.addr == 12)) {
        return true;
    }
    if (reg.block == 0x67 && (reg.host == 0 || reg.host == 1) && (reg.addr == 4 || reg.addr == 5)) {
        return true;
    }
    return false;
}

class Out {
public:
    explicit Out(char* buf, unsigned cap) : buf_(buf), cap_(cap), n_(0), bad_(false) {
        if (buf_ == 0 || cap_ == 0) {
            bad_ = true;
            return;
        }
        buf_[0] = 0;
    }

    bool ok() const { return !bad_; }

    void raw(const char* text) {
        if (bad_ || text == 0) {
            return;
        }
        for (unsigned i = 0; text[i] != 0; ++i) {
            put(text[i]);
        }
    }

    void ch(char c) { put(c); }

    void u32(unsigned long value) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%lu", value);
        raw(tmp);
    }

    void i32(long value) {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%ld", value);
        raw(tmp);
    }

    void str(const char* text) {
        ch('"');
        if (text != 0) {
            for (unsigned i = 0; text[i] != 0; ++i) {
                const char c = text[i];
                if (c == '"' || c == '\\') {
                    put('\\');
                }
                put(c);
            }
        }
        ch('"');
    }

private:
    void put(char c) {
        if (bad_) {
            return;
        }
        if (n_ + 1 >= cap_) {
            bad_ = true;
            buf_[cap_ - 1] = 0;
            return;
        }
        buf_[n_++] = c;
        buf_[n_] = 0;
    }

    char* buf_;
    unsigned cap_;
    unsigned n_;
    bool bad_;
};

void writePhy(Out& out, const RfConfig& cfg) {
    bool any = false;
    out.ch('"');
    if (cfg.phy_b) {
        out.raw("11b");
        any = true;
    }
    if (cfg.phy_g) {
        if (any) out.ch('+');
        out.raw("11g");
        any = true;
    }
    if (cfg.phy_n) {
        if (any) out.ch('+');
        out.raw("11n");
        any = true;
    }
    if (cfg.phy_lr) {
        if (any) out.ch('+');
        out.raw("lr");
        any = true;
    }
    if (!any) {
        out.raw("UNKNOWN");
    }
    out.ch('"');
}

void writeHold(Out& out, const RfHold& hold) {
    const uint32_t cbs =
        hold.duration_us > 0 ? static_cast<uint32_t>(static_cast<uint64_t>(hold.callbacks) * 1000000ull /
                                                      static_cast<uint64_t>(hold.duration_us))
                             : 0;
    out.raw("{\"callbacks\":");
    out.u32(hold.callbacks);
    out.raw(",\"callbacks_s\":");
    out.u32(cbs);
    out.raw(",\"bytes\":");
    out.u32(hold.bytes);
    out.raw(",\"stored\":");
    out.u32(hold.stored);
    out.raw(",\"stored_bytes\":");
    out.u32(hold.stored_bytes);
    out.raw(",\"drops\":");
    out.u32(hold.drops);
    out.raw(",\"overruns\":");
    out.u32(hold.overruns);
    out.raw(",\"gaps\":");
    out.u32(hold.gaps);
    out.raw(",\"bad\":");
    out.u32(hold.bad);
    out.raw(",\"trunc\":");
    out.u32(hold.trunc);
    out.raw(",\"sum_fail\":");
    out.u32(hold.sum_fail);
    out.raw(",\"psram_full\":");
    out.u32(hold.psram_full);
    out.raw(",\"duration_us\":");
    out.u32(static_cast<unsigned long>(hold.duration_us > 0 ? hold.duration_us : 0));
    out.raw(",\"traffic_tx\":");
    out.u32(hold.traffic_tx);
    out.raw(",\"traffic_rx\":");
    out.u32(hold.traffic_rx);
    out.raw(",\"ask_ms\":");
    out.u32(hold.ask_ms);
    out.ch('}');
}

void writeMeta(Out& out, const RfHold& hold) {
    out.raw("{\"len_min\":");
    out.u32(hold.stored ? hold.len_min : 0);
    out.raw(",\"len_max\":");
    out.u32(hold.stored ? hold.len_max : 0);
    out.raw(",\"rssi_last\":");
    out.i32(hold.rssi_last);
    out.raw(",\"rssi_min\":");
    out.i32(hold.stored ? hold.rssi_min : 0);
    out.raw(",\"rssi_max\":");
    out.i32(hold.stored ? hold.rssi_max : 0);
    out.raw(",\"noise\":");
    out.i32(hold.noise);
    out.raw(",\"sig_mode\":");
    out.u32(hold.sig_mode);
    out.raw(",\"cwb\":");
    out.u32(hold.cwb);
    out.raw(",\"mcs\":");
    out.u32(hold.mcs);
    out.raw(",\"rate\":");
    out.u32(hold.rate);
    out.raw(",\"sgi\":");
    out.u32(hold.sgi);
    out.raw(",\"stbc\":");
    out.u32(hold.stbc);
    out.raw(",\"fec\":");
    out.u32(hold.fec);
    out.raw(",\"smoothing\":");
    out.u32(hold.smoothing);
    out.raw(",\"not_sounding\":");
    out.u32(hold.not_sounding);
    out.raw(",\"aggregation\":");
    out.u32(hold.aggregation);
    out.raw(",\"ampdu_cnt\":");
    out.u32(hold.ampdu_cnt);
    out.raw(",\"channel\":");
    out.u32(hold.channel);
    out.raw(",\"secondary\":");
    out.u32(hold.secondary);
    out.raw(",\"first_word_invalid\":");
    out.u32(hold.invalid);
    out.raw(",\"invalid_n\":");
    out.u32(hold.invalid_n);
    out.raw(",\"ant\":");
    out.u32(hold.ant);
    out.raw(",\"rx_state\":");
    out.u32(hold.rx_state);
    out.raw(",\"rx_seq\":");
    out.u32(hold.rx_seq);
    out.raw(",\"sig_len\":");
    out.u32(hold.sig_len);
    out.raw(",\"rx_time_us\":");
    out.u32(hold.rx_time_us);
    out.raw(",\"n_bg\":");
    out.u32(hold.n_bg);
    out.raw(",\"n_ht\":");
    out.u32(hold.n_ht);
    out.raw(",\"n_other\":");
    out.u32(hold.n_other);
    out.raw(",\"n_cwb20\":");
    out.u32(hold.n_cwb20);
    out.raw(",\"n_cwb40\":");
    out.u32(hold.n_cwb40);
    char mac[18];
    snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", hold.mac[0], hold.mac[1], hold.mac[2], hold.mac[3],
             hold.mac[4], hold.mac[5]);
    out.raw(",\"csi_mac\":");
    out.str(hold.stored ? mac : "");
    snprintf(mac, sizeof(mac), "%02x:%02x:%02x:%02x:%02x:%02x", hold.dmac[0], hold.dmac[1], hold.dmac[2], hold.dmac[3],
             hold.dmac[4], hold.dmac[5]);
    out.raw(",\"csi_dmac\":");
    out.str(hold.stored ? mac : "");
    out.ch('}');
}

void writeRegs(Out& out, const RfReg* regs, int n) {
    out.ch('[');
    bool first = true;
    for (int i = 0; i < n && i < kRfRegMax; ++i) {
        const RfReg& reg = regs[i];
        if (!reg.read) {
            continue;
        }
        if (!first) {
            out.ch(',');
        }
        first = false;
        char block[8];
        char addr[8];
        char value[8];
        snprintf(block, sizeof(block), "0x%02x", reg.block);
        snprintf(addr, sizeof(addr), "0x%02x", reg.addr);
        snprintf(value, sizeof(value), "0x%02x", reg.value);
        out.raw("{\"block\":");
        out.str(block);
        out.raw(",\"block_name\":");
        out.str(reg.documented ? "BBPLL" : "UNKNOWN");
        out.raw(",\"host\":");
        out.u32(reg.host);
        out.raw(",\"address\":");
        out.str(addr);
        out.raw(",\"value\":");
        out.str(value);
        out.raw(",\"read_method\":");
        out.str(reg.documented ? "regi2c_ctrl_read_reg" : "rom_chip_i2c_readReg");
        out.raw(",\"state\":\"read\",\"meaning\":\"UNKNOWN\",\"source\":");
        out.str(reg.documented ? "regi2c_bbpll.h" : "previous audit");
        out.raw(",\"provenance\":");
        out.str(reg.documented ? "ESP-IDF" : "UNDOCUMENTED");
        if (priorKnown(reg)) {
            out.raw(",\"prior\":");
            out.str(priorMatch(reg) ? "match" : "differs");
        }
        out.ch('}');
    }
    out.ch(']');
}

const char* linkName(RfLink link) {
    switch (link) {
    case RfLink::Same:
        return "unchanged";
    case RfLink::Channel:
        return "channel";
    case RfLink::Bandwidth:
        return "bandwidth";
    case RfLink::RfState:
        return "rf-state";
    case RfLink::NotTested:
        return "NOT_TESTED";
    }
    return "NOT_TESTED";
}

void writeRegList(char* dst, unsigned cap, const RfReg* regs, int n) {
    unsigned used = 0;
    if (cap == 0) {
        return;
    }
    dst[0] = 0;
    for (int i = 0; i < n && i < kRfRegMax; ++i) {
        if (!regs[i].read) {
            continue;
        }
        char piece[16];
        snprintf(piece, sizeof(piece), "%02x.%u.%02x=%02x", regs[i].block, regs[i].host, regs[i].addr, regs[i].value);
        const unsigned len = static_cast<unsigned>(strlen(piece));
        if (used != 0) {
            if (used + 1 >= cap) {
                return;
            }
            dst[used++] = ',';
            dst[used] = 0;
        }
        if (used + len >= cap) {
            return;
        }
        memcpy(dst + used, piece, len + 1);
        used += len;
    }
}

bool anyHoldDamage(const RfSample& sample) {
    for (int i = 0; i < sample.states && i < kRfStateMax; ++i) {
        const RfHold& hold = sample.state[i].hold;
        if (!hold.ran) {
            continue;
        }
        if (hold.sum_fail != 0 || hold.gaps != 0 || hold.trunc != 0 || hold.drops != 0 || hold.overruns != 0 ||
            hold.psram_full != 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

RfLink regLink(const RfSample& sample, int index) {
    const RfState* used[kRfStateMax];
    int n = 0;
    if (index < 0 || index >= kRfRegMax) {
        return RfLink::NotTested;
    }
    for (int i = 0; i < sample.states && i < kRfStateMax; ++i) {
        const RfState& state = sample.state[i];
        if (!state.ran || !state.cfg.read || index >= state.reg_n || !state.regs[index].read) {
            continue;
        }
        used[n++] = &state;
    }
    if (n < 2) {
        return RfLink::NotTested;
    }
    const uint8_t first = used[0]->regs[index].value;
    bool same = true;
    bool channelOk = true;
    bool bandwidthOk = true;
    bool channelVaries = false;
    bool bandwidthVaries = false;
    for (int i = 0; i < n; ++i) {
        if (used[i]->regs[index].value != first) {
            same = false;
        }
        for (int j = i + 1; j < n; ++j) {
            const bool sameChannel = used[i]->cfg.primary == used[j]->cfg.primary;
            const bool sameBw = used[i]->cfg.bw == used[j]->cfg.bw;
            const bool sameValue = used[i]->regs[index].value == used[j]->regs[index].value;
            if (sameChannel && !sameValue) {
                channelOk = false;
            }
            if (!sameChannel) {
                channelVaries = true;
            }
            if (sameBw && !sameValue) {
                bandwidthOk = false;
            }
            if (!sameBw) {
                bandwidthVaries = true;
            }
        }
    }
    if (same) {
        return RfLink::Same;
    }
    const bool channel = channelOk && channelVaries;
    const bool bandwidth = bandwidthOk && bandwidthVaries;
    if (channel && bandwidth) {
        return RfLink::RfState;
    }
    if (channel) {
        return RfLink::Channel;
    }
    if (bandwidth) {
        return RfLink::Bandwidth;
    }
    return RfLink::RfState;
}

void writeRfSnapshot(const RfSample& sample) {
    Out out(gSnap, sizeof(gSnap));
    out.raw("{\"schema\":\"esp-capability.rf-state.v1\",\"writes\":\"NOT_EXECUTED\",\"pll_writes\":\"NOT_EXECUTED\","
            "\"activity\":\"NOT_TESTED\",\"bbpll_note\":\"block 0x66 is the digital BBPLL named by regi2c_bbpll.h; "
            "this is not a 2.4 GHz LO measurement\","
            "\"prior_context\":\"published bytes are from earlier tune captures, not this STA state\","
            "\"firmware\":");
    out.str(sample.firmware);
    out.raw(",\"git\":");
    out.str(sample.git);
    out.raw(",\"build_utc\":");
    out.str(sample.build_utc);
    out.raw(",\"idf_version\":");
    out.str(sample.idf);
    out.raw(",\"chip\":");
    out.str(sample.chip);
    out.raw(",\"mac\":");
    out.str(sample.mac);
    out.raw(",\"psram_slots\":");
    out.u32(sample.psram_slots);
    out.raw(",\"reg_reread_diff\":");
    out.u32(sample.reg_reread_diff);
    out.raw(",\"states\":[");
    for (int i = 0; i < sample.states && i < kRfStateMax; ++i) {
        const RfState& state = sample.state[i];
        if (i != 0) {
            out.ch(',');
        }
        char id[16];
        snprintf(id, sizeof(id), "rf-state-%03d", i + 1);
        out.raw("{\"id\":");
        out.str(id);
        out.raw(",\"kind\":");
        out.str(state.kind);
        out.raw(",\"timestamp_ms\":");
        out.u32(state.timestamp_ms);
        out.raw(",\"applied\":");
        out.raw(state.applied ? "true" : "false");
        out.raw(",\"change_status\":");
        out.i32(state.change_status);
        out.raw(",\"wifi_channel\":");
        out.u32(state.cfg.primary);
        out.raw(",\"second\":");
        out.u32(state.cfg.second);
        out.raw(",\"bandwidth\":");
        out.u32(state.cfg.bw);
        out.raw(",\"phy_mode\":");
        writePhy(out, state.cfg);
        out.raw(",\"sta_state\":");
        out.str(state.cfg.assoc ? "assoc" : "not_assoc");
        out.raw(",\"rssi\":");
        out.i32(state.cfg.assoc ? state.cfg.rssi : state.hold.rssi_last);
        out.raw(",\"protocol\":");
        out.u32(state.cfg.protocol);
        out.raw(",\"mode\":");
        out.u32(state.cfg.mode);
        out.raw(",\"country\":");
        out.str(state.cfg.country);
        out.raw(",\"bssid\":");
        out.str(state.cfg.bssid);
        out.raw(",\"ssid\":");
        out.str(state.cfg.ssid);
        out.raw(",\"ap_channel\":");
        out.u32(state.cfg.ap_primary);
        out.raw(",\"ap_second\":");
        out.u32(state.cfg.ap_second);
        out.raw(",\"ap_bandwidth\":");
        out.u32(state.cfg.ap_bw);
        out.raw(",\"req_channel\":");
        out.u32(state.req_primary);
        out.raw(",\"req_bandwidth\":");
        out.u32(state.req_bw);
        out.raw(",\"reg_reread_diff\":");
        out.u32(state.reg_reread_diff);
        out.raw(",\"csi_metadata\":");
        writeMeta(out, state.hold);
        out.raw(",\"csi_statistics\":");
        writeHold(out, state.hold);
        out.raw(",\"registers\":");
        writeRegs(out, state.regs, state.reg_n);
        out.ch('}');
    }
    out.raw("],\"correlation\":[");
    bool first = true;
    const int nregs = sample.states > 0 ? sample.state[0].reg_n : 0;
    for (int i = 0; i < nregs && i < kRfRegMax; ++i) {
        const RfLink link = regLink(sample, i);
        const RfReg& reg = sample.state[0].regs[i];
        if (!first) {
            out.ch(',');
        }
        first = false;
        char block[8];
        char addr[8];
        snprintf(block, sizeof(block), "0x%02x", reg.block);
        snprintf(addr, sizeof(addr), "0x%02x", reg.addr);
        out.raw("{\"block\":");
        out.str(block);
        out.raw(",\"host\":");
        out.u32(reg.host);
        out.raw(",\"address\":");
        out.str(addr);
        out.raw(",\"class\":");
        out.str(linkName(link));
        out.raw(",\"inference\":");
        if (link == RfLink::Channel) {
            out.str("REGISTER correlates with channel configuration");
        } else if (link == RfLink::Bandwidth) {
            out.str("REGISTER correlates with bandwidth configuration");
        } else if (link == RfLink::RfState) {
            out.str("REGISTER correlates with RF state");
        } else if (link == RfLink::Same) {
            out.str("REGISTER unchanged across measured states");
        } else {
            out.str("NOT_TESTED");
        }
        out.ch('}');
    }
    out.raw("]}");
    if (!out.ok()) {
        snprintf(gSnap, sizeof(gSnap), "{\"schema\":\"esp-capability.rf-state.v1\",\"truncated\":true}");
    }
}

const char* rfSnapshotJson() {
    if (gSnap[0] != '{') {
        return "{\"states\":[]}";
    }
    return gSnap;
}

Result classifyRfCsi(const RfSample& sample, Evidence& evidence, const char* testId) {
    char measurement[1400];
    char regs[800];
    writeRegList(regs, sizeof(regs), sample.regs, sample.reg_n);
    const uint32_t cbs = sample.hold.duration_us > 0
                             ? static_cast<uint32_t>(static_cast<uint64_t>(sample.hold.callbacks) * 1000000ull /
                                                     static_cast<uint64_t>(sample.hold.duration_us))
                             : 0;
    snprintf(measurement, sizeof(measurement),
             "{\"eng\":\"%s\",\"api\":\"%s\",\"ask\":%lu,\"us\":%lld,\"ch\":%u,\"sec\":%u,\"bw\":%u,\"mode\":%u,"
             "\"proto\":%u,\"rssi\":%d,\"assoc\":%u,\"cb\":%lu,\"cbs\":%lu,\"bytes\":%lu,\"stored\":%lu,\"sb\":%lu,"
             "\"drop\":%lu,\"ov\":%lu,\"gap\":%lu,\"bad\":%lu,\"trunc\":%lu,\"sum\":%lu,\"full\":%lu,\"len\":%u,"
             "\"sig\":%u,\"cwb\":%u,\"mcs\":%u,\"inv\":%u,\"ninv\":%lu,\"slots\":%lu,\"unst\":%u,\"tx\":%lu,\"rx\":%lu,"
             "\"reg\":\"%s\"}",
             sample.engine, sample.api, static_cast<unsigned long>(sample.hold.ask_ms),
             static_cast<long long>(sample.hold.duration_us), sample.cfg.primary, sample.cfg.second, sample.cfg.bw,
             sample.cfg.mode, sample.cfg.protocol, sample.cfg.assoc ? sample.cfg.rssi : sample.hold.rssi_last,
             sample.cfg.assoc ? 1u : 0u, static_cast<unsigned long>(sample.hold.callbacks),
             static_cast<unsigned long>(cbs), static_cast<unsigned long>(sample.hold.bytes),
             static_cast<unsigned long>(sample.hold.stored), static_cast<unsigned long>(sample.hold.stored_bytes),
             static_cast<unsigned long>(sample.hold.drops), static_cast<unsigned long>(sample.hold.overruns),
             static_cast<unsigned long>(sample.hold.gaps), static_cast<unsigned long>(sample.hold.bad),
             static_cast<unsigned long>(sample.hold.trunc), static_cast<unsigned long>(sample.hold.sum_fail),
             static_cast<unsigned long>(sample.hold.psram_full), sample.hold.len_max, sample.hold.sig_mode,
             sample.hold.cwb, sample.hold.mcs, sample.hold.invalid, static_cast<unsigned long>(sample.hold.invalid_n),
             static_cast<unsigned long>(sample.psram_slots), sample.reg_reread_diff,
             static_cast<unsigned long>(sample.hold.traffic_tx), static_cast<unsigned long>(sample.hold.traffic_rx),
             regs);

    Result result = Result::NotTested;
    const char* reason = "csi_api";
    const char* note = "The CSI API was not started.";
    if (sample.api_error[0] != 0) {
        reason = "csi_api";
        note = sample.api_error;
    } else if (!sample.csi_on || !sample.hold.ran) {
        reason = "csi_api";
        note = "The CSI API was not started.";
    } else if (sample.psram_slots == 0) {
        result = Result::Fail;
        reason = "psram";
        note = "The PSRAM CSI buffer was not allocated.";
    } else if (holdClean(sample.hold)) {
        result = Result::Pass;
        reason = "csi";
        note = "CSI bytes were copied to PSRAM with no gap and no checksum miss.";
    } else if (sample.hold.callbacks == 0) {
        result = Result::Fail;
        reason = "no_csi";
        note = "CSI was enabled and no callback arrived.";
    } else {
        result = Result::Fail;
        reason = "drops";
        note = "A CSI callback was not stored, or the checksum failed.";
    }
    const char* classification = "UNKNOWN";
    if (result == Result::Pass || result == Result::Fail) {
        classification = "MEASURED";
    }
    fillEvidence(evidence, testId, "RF", result, classification, result == Result::Pass ? "MEDIUM" : "LOW", reason, "",
                 note);
    copyMeas(evidence, measurement);
    return result;
}

Result classifyRfMatrix(const RfSample& sample, Evidence& evidence) {
    int same = 0;
    int channel = 0;
    int bandwidth = 0;
    int rfState = 0;
    int unread = 0;
    int appliedChannel = 0;
    int appliedBw = 0;
    const int nregs = sample.states > 0 ? sample.state[0].reg_n : 0;
    for (int i = 0; i < nregs && i < kRfRegMax; ++i) {
        switch (regLink(sample, i)) {
        case RfLink::Same:
            ++same;
            break;
        case RfLink::Channel:
            ++channel;
            break;
        case RfLink::Bandwidth:
            ++bandwidth;
            break;
        case RfLink::RfState:
            ++rfState;
            break;
        case RfLink::NotTested:
            ++unread;
            break;
        }
    }
    for (int i = 0; i < sample.states && i < kRfStateMax; ++i) {
        if (!sample.state[i].applied) {
            continue;
        }
        if (strcmp(sample.state[i].kind, "chan") == 0) {
            ++appliedChannel;
        } else if (strcmp(sample.state[i].kind, "bw") == 0) {
            ++appliedBw;
        }
    }
    const RfState* home = sample.states > 0 ? &sample.state[0] : 0;
    char measurement[700];
    snprintf(measurement, sizeof(measurement),
             "{\"eng\":\"%s\",\"api\":\"matrix\",\"n\":%d,\"ch\":%u,\"bw\":%u,\"rssi\":%d,\"cb\":%lu,\"drop\":%lu,"
             "\"sum\":%lu,\"chan_ok\":%d,\"bw_ok\":%d,\"same\":%d,\"chcorr\":%d,\"bwcorr\":%d,\"rst\":%d,\"nt\":%d,"
             "\"unst\":%u}",
             sample.engine, sample.states, home ? home->cfg.primary : 0, home ? home->cfg.bw : 0,
             home && home->cfg.assoc ? home->cfg.rssi : 0, home ? static_cast<unsigned long>(home->hold.callbacks) : 0ul,
             home ? static_cast<unsigned long>(home->hold.drops) : 0ul,
             home ? static_cast<unsigned long>(home->hold.sum_fail) : 0ul, appliedChannel, appliedBw, same, channel,
             bandwidth, rfState, unread, sample.reg_reread_diff);

    Result result = Result::NotTested;
    const char* reason = "csi_api";
    const char* note = "The RF snapshot was not started.";
    if (sample.api_error[0] != 0 || home == 0 || !home->ran) {
        reason = "csi_api";
        note = sample.api_error[0] != 0 ? sample.api_error : "The RF snapshot was not started.";
    } else if (home->hold.callbacks == 0) {
        result = Result::Fail;
        reason = "no_csi";
        note = "The home channel produced no CSI callback.";
    } else if (!holdClean(home->hold) || anyHoldDamage(sample)) {
        result = Result::Partial;
        reason = "drops";
        note = "A CSI window stored fewer callbacks than it received.";
    } else if (sample.states < 3 || appliedChannel < 1) {
        result = Result::Partial;
        reason = "channel";
        note = "Fewer than three RF states, or the channel change did not stick.";
    } else {
        result = Result::Pass;
        reason = "states";
        note = "Home CSI was stored. A register correlation is not a register function.";
    }
    const char* classification = "UNKNOWN";
    if (result == Result::Pass || result == Result::Fail || result == Result::Partial) {
        classification = "MEASURED";
    }
    fillEvidence(evidence, "RF.MATRIX", "RF", result, classification, result == Result::Pass ? "MEDIUM" : "LOW", reason,
                 "", note);
    copyMeas(evidence, measurement);
    return result;
}

}  // namespace cap
