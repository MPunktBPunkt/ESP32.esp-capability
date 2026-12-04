#include "capability/Clock.h"
#include "capability/I2s.h"
#include "capability/Identity.h"
#include "capability/Mem.h"
#include "capability/Rf.h"
#include "capability/Route.h"
#include "capability/Stream.h"
#include "capability/Registry.h"
#include "capability/SystemInfo.h"
#include "capability/Timer.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(bool cond, const char* name) {
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}

static void fillComplete(cap::Identity& id) {
    cap::identityClear(id);
    snprintf(id.project_version, sizeof(id.project_version), "0.1.0");
    snprintf(id.git, sizeof(id.git), "abc");
    snprintf(id.build_utc, sizeof(id.build_utc), "2026-12-04T00:00:00Z");
    snprintf(id.hub_base, sizeof(id.hub_base), "1.12.0");
    snprintf(id.chip, sizeof(id.chip), "ESP32-S3");
    snprintf(id.mac, sizeof(id.mac), "68:B6:B3:29:33:9C");
    id.cores = 2;
    id.flash_bytes = 8 * 1024 * 1024;
    id.uptime_ms = 10;
}

int main() {
    cap::Registry registry;
    cap::SystemInfoTest systemInfo;
    expect(registry.add(&systemInfo), "register system info");
    expect(!registry.add(&systemInfo), "duplicate register rejected");

    cap::Identity empty;
    cap::identityClear(empty);
    cap::Evidence evidence;
    char json[3072];

    cap::Result missing = registry.run("", empty, evidence);
    expect(missing == cap::Result::Unknown, "empty id is unknown");
    expect(strcmp(evidence.reason, "test_id_missing") == 0, "empty id reason");
    expect(strcmp(evidence.result, "REJECTED") != 0, "empty id is not rejected");

    cap::Result absent = registry.run("NO.SUCH", empty, evidence);
    expect(absent == cap::Result::Unknown, "unregistered is unknown");
    expect(strcmp(evidence.reason, "test_not_registered") == 0, "unregistered reason");
    expect(strcmp(evidence.result, "REJECTED") != 0, "unregistered is not rejected");
    expect(cap::writeEvidenceJson(evidence, empty, json, sizeof(json)) > 0, "unregistered json");
    expect(strstr(json, "\"result\":\"UNKNOWN\"") != 0, "unregistered json result");
    expect(strstr(json, "\"result\":\"REJECTED\"") == 0, "unregistered result is not rejected");

    cap::Result unread = registry.run("SYSTEM.INFO", empty, evidence);
    expect(unread == cap::Result::Fail, "missing version fails closed");
    expect(strcmp(evidence.reason, "version_missing") == 0, "version reason");

    cap::Identity chipOnly;
    cap::identityClear(chipOnly);
    snprintf(chipOnly.project_version, sizeof(chipOnly.project_version), "0.1.0");
    cap::Result noChip = registry.run("SYSTEM.INFO", chipOnly, evidence);
    expect(noChip == cap::Result::Unknown, "unread chip is unknown");
    expect(strcmp(evidence.reason, "chip_unread") == 0, "chip reason");

    snprintf(chipOnly.chip, sizeof(chipOnly.chip), "ESP32-S3");
    cap::Result partial = registry.run("SYSTEM.INFO", chipOnly, evidence);
    expect(partial == cap::Result::Partial, "missing mac is partial");
    expect(strcmp(evidence.reason, "identity_incomplete") == 0, "partial reason");

    cap::Identity full;
    fillComplete(full);
    cap::Result pass = registry.run("SYSTEM.INFO", full, evidence);
    expect(pass == cap::Result::Pass, "complete identity passes");
    expect(strcmp(evidence.confidence, "MEDIUM") == 0, "pass confidence is medium");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "pass classification");
    expect(strcmp(evidence.audit_refs, "A-2026-137") == 0, "audit ref");
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "pass json");
    expect(strstr(json, "\"test\":\"SYSTEM.INFO\"") != 0, "json test");
    expect(strstr(json, "\"result\":\"PASS\"") != 0, "json pass");
    expect(strstr(json, "\"classification\":\"MEASURED\"") != 0, "json classification");
    expect(strstr(json, "\"original_firmware\":null") != 0, "original firmware is not invented");
    expect(strstr(json, "\"schema\":\"esp-capability.evidence.v2\"") != 0, "json schema");

    cap::ClockSample clock = {};
    clock.xtal_ok = clock.apb_ok = clock.cpu_ok = true;
    clock.xtal_hz = 40000000;
    clock.apb_hz = 80000000;
    clock.cpu_hz = 240000000;
    expect(cap::classifyClock(clock, evidence) == cap::Result::Pass, "clock pass");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "clock measured");

    cap::ClockSample clockBad = {};
    expect(cap::classifyClock(clockBad, evidence) == cap::Result::Unknown, "clock unread");

    cap::TimerSample timer = {};
    timer.completed = true;
    timer.resolution_hz = 1000000;
    timer.elapsed_us = 100000;
    timer.expected_counts = 100000;
    timer.count_delta = 100100;
    timer.error_counts = 100;
    expect(cap::classifyTimer(timer, evidence) == cap::Result::Pass, "timer within tolerance");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "timer measured");

    timer.error_counts = 5000;
    timer.count_delta = 105000;
    expect(cap::classifyTimer(timer, evidence) == cap::Result::Fail, "timer disagreement fails");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "timer fail is still measured");

    cap::I2sSample i2s = {};
    snprintf(i2s.api_error, sizeof(i2s.api_error), "ESP_ERR_NOT_FOUND");
    expect(cap::classifyI2s(i2s, evidence) == cap::Result::Unknown, "i2s init failure is unknown");
    expect(strcmp(evidence.classification, "UNKNOWN") == 0, "i2s init classification");
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "i2s init json");
    expect(strstr(json, "\"integrity\":\"NOT_TESTED\"") != 0, "i2s integrity not tested");
    expect(strstr(json, "\"loopback\":\"NOT_TESTED\"") != 0, "i2s loopback not tested");

    i2s = {};
    i2s.init_ok = true;
    i2s.stop_ok = true;
    i2s.dma_desc_num = 6;
    i2s.dma_frame_num = 240;
    i2s.dma_buf_bytes = 5760;
    i2s.step_count = 1;
    i2s.steps[0].ran = true;
    i2s.steps[0].write_ok = true;
    i2s.steps[0].configured_hz = 8000;
    i2s.steps[0].configured_Bps = 32000;
    i2s.steps[0].bytes_written = 15360;
    i2s.steps[0].dma_bytes_sent = 9600;
    i2s.steps[0].duration_us = 480000;
    expect(cap::i2sStepStable(i2s.steps[0], i2s.dma_buf_bytes), "8 kHz step stable");
    expect(cap::classifyI2s(i2s, evidence) == cap::Result::Pass, "i2s paced pass");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "i2s paced measured");
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "i2s pass json");
    expect(strstr(json, "\"meas_Bps\":32000") != 0, "measured byte rate");
    expect(strstr(json, "\"cfg_Bps\":32000") != 0, "configured byte rate");
    expect(strstr(json, "\"integrity\":\"NOT_TESTED\"") != 0, "pass still has no integrity");
    expect(strstr(json, "\"dma_isr\":\"not_hooked\"") != 0, "dma isr not hooked");

    i2s.steps[0].duration_us = 100000;
    expect(cap::classifyI2s(i2s, evidence) == cap::Result::Fail, "fast write is not a pass");
    expect(strcmp(evidence.reason, "rate_mismatch") == 0, "rate mismatch reason");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "mismatch was measured");

    i2s.steps[0].duration_us = 480000;
    i2s.step_count = 2;
    i2s.steps[1].ran = true;
    i2s.steps[1].write_ok = false;
    i2s.steps[1].error_count = 1;
    i2s.steps[1].configured_hz = 16000;
    i2s.steps[1].configured_Bps = 64000;
    expect(cap::classifyI2s(i2s, evidence) == cap::Result::Partial, "later rate stops the ladder");
    expect(strcmp(evidence.reason, "later_rate_unstable") == 0, "later rate reason");

    i2s.step_count = 1;
    i2s.callback_used = true;
    i2s.steps[0].dma_bytes_sent = 0;
    expect(cap::classifyI2s(i2s, evidence) == cap::Result::Unknown, "silent dma callback is unknown");
    expect(strcmp(evidence.reason, "dma_callback_silent") == 0, "silent dma reason");

    cap::I2sRxSample rx = {};
    snprintf(rx.api_error, sizeof(rx.api_error), "ESP_ERR_NOT_FOUND");
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Unknown, "i2s rx init failure is unknown");
    expect(strcmp(evidence.test_id, "PERIPHERAL.I2S.RX") == 0, "i2s rx test id");
    expect(strcmp(evidence.classification, "UNKNOWN") == 0, "i2s rx init classification");
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "i2s rx init json");
    expect(strstr(json, "\"integrity\":\"NOT_TESTED\"") != 0, "i2s rx integrity not tested");
    expect(strstr(json, "\"loopback\":\"NOT_TESTED\"") != 0, "i2s rx loopback not tested");

    rx = {};
    rx.init_ok = true;
    rx.stop_ok = true;
    rx.callback_used = true;
    rx.dma_desc_num = 6;
    rx.dma_frame_num = 240;
    rx.step_count = 1;
    rx.steps[0].ran = true;
    rx.steps[0].read_ok = true;
    rx.steps[0].configured_hz = 48000;
    rx.steps[0].data_bits = 16;
    rx.steps[0].slots = 2;
    rx.steps[0].configured_Bps = 192000;
    rx.steps[0].bytes_read = 38400;
    rx.steps[0].dma_bytes = 38400;
    rx.steps[0].dma_events = 40;
    rx.steps[0].desc_bytes = 960;
    rx.steps[0].duration_us = 200000;
    expect(cap::i2sRxStepStable(rx.steps[0]), "48 kHz rx step stable");
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Pass, "i2s rx paced pass");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "i2s rx paced measured");
    expect(strstr(evidence.measurement_json, "\"dma_isr\":\"hooked\"") != 0, "dma isr hooked");
    expect(strstr(evidence.measurement_json, "\"meas_Bps\":192000") != 0, "rx measured byte rate");
    expect(strstr(evidence.measurement_json, "\"integrity\":\"NOT_TESTED\"") != 0, "rx pass has no integrity");

    rx.steps[0].dma_events = 0;
    rx.steps[0].dma_bytes = 0;
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Unknown, "silent rx callback is unknown");
    expect(strcmp(evidence.reason, "dma_callback_silent") == 0, "silent rx dma reason");

    rx.callback_used = false;
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Unknown, "unhooked rx dma is unknown");
    expect(strcmp(evidence.reason, "dma_not_hooked") == 0, "unhooked rx dma reason");

    rx.callback_used = true;
    rx.steps[0].dma_events = 40;
    rx.steps[0].dma_bytes = 38400;
    rx.steps[0].duration_us = 50000;
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Fail, "fast rx read is not a pass");
    expect(strcmp(evidence.reason, "rate_mismatch") == 0, "rx rate mismatch reason");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "rx mismatch was measured");

    rx.steps[0].duration_us = 200000;
    rx.step_count = 2;
    rx.steps[1].ran = true;
    rx.steps[1].read_ok = false;
    rx.steps[1].error_count = 1;
    rx.steps[1].configured_hz = 96000;
    rx.steps[1].data_bits = 16;
    rx.steps[1].slots = 2;
    rx.steps[1].configured_Bps = 384000;
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Partial, "later rx rate stops the ladder");
    expect(strcmp(evidence.reason, "later_rate_unstable") == 0, "later rx rate reason");

    rx.steps[1].data_bits = 24;
    rx.steps[1].configured_hz = 48000;
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Partial, "failed width is partial");
    expect(strcmp(evidence.reason, "format_step_failed") == 0, "format step reason");

    rx.step_count = 6;
    for (unsigned i = 0; i < 6; ++i) {
        rx.steps[i] = rx.steps[0];
        rx.steps[i].configured_hz = 48000;
        rx.steps[i].data_bits = 16;
        rx.steps[i].slots = i == 5 ? 1 : 2;
    }
    expect(cap::classifyI2sRx(rx, evidence) == cap::Result::Pass, "six rx steps still pass");
    expect(strstr(evidence.measurement_json, "\"slots\":1") != 0, "mono step is in the measurement");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "rx measurement closed");

    cap::I2sLoopSample loop = {};
    snprintf(loop.api_error, sizeof(loop.api_error), "ESP_ERR_INVALID_ARG");
    expect(cap::classifyI2sLoop(loop, evidence) == cap::Result::Unknown, "loop init failure is unknown");
    expect(strcmp(evidence.test_id, "PERIPHERAL.I2S.LOOPBACK") == 0, "loop test id");

    loop = {};
    loop.init_ok = true;
    loop.stop_ok = true;
    loop.callback_used = true;
    loop.pin_tx = 4;
    loop.pin_rx = 4;
    loop.step_count = 1;
    loop.steps[0].ran = true;
    loop.steps[0].marker_found = true;
    loop.steps[0].configured_hz = 8000;
    loop.steps[0].sent_samples = 1440;
    loop.steps[0].recv_samples = 1440;
    loop.steps[0].compared_samples = 1400;
    loop.steps[0].dma_events = 3;
    expect(cap::i2sLoopStepOk(loop.steps[0]), "clean pad compare is ok");
    expect(cap::classifyI2sLoop(loop, evidence) == cap::Result::Pass, "loopback compare passes");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "loopback pass is measured");
    expect(strstr(evidence.measurement_json, "\"mis\":0") != 0, "loopback mismatch is zero");
    expect(strstr(evidence.measurement_json, "\"pin_tx\":4") != 0, "loopback pin recorded");

    loop.steps[0].mismatch_count = 2;
    loop.steps[0].first_sample = 9;
    loop.steps[0].expected = 0x000A;
    loop.steps[0].actual = 0x0000;
    expect(cap::classifyI2sLoop(loop, evidence) == cap::Result::Fail, "mismatch fails");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "mismatch was measured");
    expect(strcmp(evidence.reason, "mismatch") == 0, "mismatch reason");

    loop.steps[0].mismatch_count = 0;
    loop.steps[0].marker_found = false;
    expect(cap::classifyI2sLoop(loop, evidence) == cap::Result::Fail, "missing pattern fails");
    expect(strcmp(evidence.reason, "pattern_not_found") == 0, "missing pattern reason");

    loop.steps[0].marker_found = true;
    loop.steps[0].slot_swapped = true;
    loop.steps[0].mismatch_count = 4;
    expect(cap::classifyI2sLoop(loop, evidence) == cap::Result::Fail, "swapped slots fail");
    expect(strcmp(evidence.reason, "slot_swapped") == 0, "swapped slot reason");

    auto passStep = [](cap::I2sCharStep& step, uint32_t bits, uint32_t slots, uint32_t hz) {
        step = {};
        step.ran = true;
        step.accepted = true;
        step.marker_found = true;
        step.data_bits = bits;
        step.slots = slots;
        step.configured_hz = hz;
        step.mclk_multiple = bits == 24 ? 384 : 256;
        step.sent_samples = 1440;
        step.recv_samples = 1440;
        step.compared_samples = 1438;
        step.dma_events = 3;
        step.duration_us = 15016;
        step.bclk_hz = 1536000;
    };

    cap::I2sCharSample width = {};
    width.pin_tx = 4;
    width.step_count = 1;
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Unknown, "width without a run is unknown");

    passStep(width.steps[0], 16, 2, 48000);
    width.steps[0].mismatch_count = 2;
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Fail, "width reference mismatch fails");
    expect(strcmp(evidence.reason, "ref_failed") == 0, "width reference fail reason");

    width.steps[0].mismatch_count = 0;
    expect(cap::i2sCharStepOk(width.steps[0]), "width reference step is ok");
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Pass, "width reference alone passes");

    width.step_count = 5;
    passStep(width.steps[1], 24, 2, 48000);
    passStep(width.steps[2], 32, 2, 48000);
    width.steps[2].accepted = false;
    snprintf(width.steps[2].err_name, sizeof(width.steps[2].err_name), "ESP_ERR_INVALID_ARG");
    passStep(width.steps[3], 16, 1, 48000);
    passStep(width.steps[4], 16, 2, 48000);
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Pass, "rejected width is not a data fail");
    expect(strstr(evidence.measurement_json, "\"z\":\"r\"") != 0, "rejected width is marked");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "width json closed");

    width.steps[1].mismatch_count = 4;
    width.steps[1].first_sample = 2;
    width.steps[1].expected = 0xFFFFFF;
    width.steps[1].actual = 0;
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Partial, "width mismatch is partial");
    expect(strcmp(evidence.reason, "format_integrity_fail") == 0, "width mismatch reason");
    expect(strstr(evidence.measurement_json, "\"exp\":16777215") != 0, "width first expected value");

    width.steps[1].mismatch_count = 0;
    width.steps[4].mismatch_count = 1;
    expect(cap::classifyI2sWidth(width, evidence) == cap::Result::Fail, "lost reference fails the width run");
    expect(strcmp(evidence.reason, "ref_lost") == 0, "lost reference reason");

    cap::I2sCharSample rate = {};
    rate.pin_tx = 4;
    rate.step_count = 1;
    passStep(rate.steps[0], 16, 2, 48000);
    rate.steps[0].mismatch_count = 2;
    expect(cap::classifyI2sRate(rate, evidence) == cap::Result::Fail, "rate reference failure stops the ladder");

    rate.steps[0].mismatch_count = 0;
    rate.step_count = 3;
    passStep(rate.steps[1], 16, 2, 96000);
    passStep(rate.steps[2], 16, 2, 192000);
    rate.steps[2].mismatch_count = 9;
    rate.steps[2].first_sample = 1;
    rate.steps[2].expected = 2;
    rate.steps[2].actual = 0;
    expect(cap::classifyI2sRate(rate, evidence) == cap::Result::Partial, "first rate mismatch is partial");
    expect(strcmp(evidence.reason, "first_integrity_fail") == 0, "rate mismatch reason");
    expect(strcmp(evidence.classification, "PARTIAL") == 0, "rate mismatch classification");

    rate.steps[2].mismatch_count = 0;
    rate.steps[2].accepted = false;
    expect(cap::classifyI2sRate(rate, evidence) == cap::Result::Pass, "a rejected higher rate is not a data fail");
    expect(strstr(evidence.measurement_json, "\"z\":\"r\"") != 0, "rejected rate is marked");

    rate.step_count = 8;
    for (unsigned i = 0; i < 8; ++i) {
        passStep(rate.steps[i], 16, 2, 48000u << i);
    }
    expect(cap::classifyI2sRate(rate, evidence) == cap::Result::Pass, "eight rate steps still pass");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "rate json closed");
    expect(strstr(evidence.measurement_json, "\"hz\":6144000") != 0, "highest ladder step kept");

    cap::MemSample mem = {};
    expect(cap::classifyMemBurst(mem, evidence) == cap::Result::Unknown, "memory burst not run");
    snprintf(mem.api_error, sizeof(mem.api_error), "ESP_ERR_NO_MEM");
    expect(cap::classifyMemDma(mem, evidence) == cap::Result::Unknown, "dma install failure is unknown");
    expect(strcmp(evidence.reason, "ESP_ERR_NO_MEM") == 0, "dma install error kept");

    memset(&mem, 0, sizeof(mem));
    snprintf(mem.engine, sizeof(mem.engine), "cpu");
    snprintf(mem.api, sizeof(mem.api), "memcpy");
    mem.core = 1;
    mem.psram_total = 2097152;
    mem.heap_internal_before = 235000;
    mem.heap_internal_after = 235000;
    mem.psram_before = 2084932;
    mem.psram_after = 2084932;
    mem.step_count = 1;
    mem.steps[0].ran = true;
    expect(cap::classifyMemBurst(mem, evidence) == cap::Result::Unknown, "unallocated memory is unknown");
    expect(strcmp(evidence.reason, "no_mem") == 0, "no memory reason");
    expect(strstr(evidence.measurement_json, "\"z\":\"s\"") != 0, "skip is marked");

    mem.steps[0].rejected = true;
    snprintf(mem.steps[0].path, sizeof(mem.steps[0].path), "pp");
    mem.steps[0].block = 16384;
    snprintf(mem.steps[0].why, sizeof(mem.steps[0].why), "ESP_ERR_INVALID_ARG");
    expect(cap::classifyMemDma(mem, evidence) == cap::Result::Rejected, "rejected dma is not a data fail");
    expect(strcmp(evidence.classification, "NOT_SUPPORTED") == 0, "rejected dma classification");
    expect(strstr(evidence.measurement_json, "\"z\":\"r\"") != 0, "rejected dma mark");

    mem.steps[0].rejected = false;
    mem.steps[0].accepted = true;
    mem.steps[0].copies = 19531;
    mem.steps[0].duration_us = 50123;
    mem.steps[0].why[0] = 0;
    mem.steps[0].mismatches = 3;
    mem.steps[0].drops = 3;
    expect(cap::classifyMemBurst(mem, evidence) == cap::Result::Fail, "memory mismatch fails");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "mismatch was measured");
    expect(strcmp(evidence.reason, "integrity") == 0, "integrity reason");
    expect(strstr(evidence.measurement_json, "\"drop\":3") != 0, "drop count kept");

    mem.steps[0].mismatches = 0;
    mem.steps[0].drops = 0;
    mem.step_count = 20;
    const char* paths[4] = {"rr", "pp", "rp", "pr"};
    for (unsigned i = 0; i < 20; ++i) {
        cap::MemStep& step = mem.steps[i];
        memset(&step, 0, sizeof(step));
        step.ran = true;
        step.accepted = true;
        step.path[0] = paths[i / 5][0];
        step.path[1] = paths[i / 5][1];
        step.block = (i % 5 == 4) ? 262144u : (1024u << (i % 5));
        step.copies = 19531;
        step.duration_us = 50123;
    }
    expect(cap::classifyMemBurst(mem, evidence) == cap::Result::Pass, "twenty memory steps pass");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "memory json closed");
    expect(strstr(evidence.measurement_json, "\"p\":\"pr\"") != 0, "last path kept");
    expect(strstr(evidence.measurement_json, "\"b\":262144") != 0, "largest block kept");

    mem.steps[19].rejected = true;
    mem.steps[19].accepted = false;
    mem.steps[19].copies = 0;
    snprintf(mem.steps[19].why, sizeof(mem.steps[19].why), "ESP_ERR_INVALID_ARG");
    expect(cap::classifyMemDma(mem, evidence) == cap::Result::Pass, "one rejected path does not fail a clean copy");

    mem.steps[19].rejected = false;
    mem.steps[19].accepted = true;
    mem.steps[19].copies = 19531;
    mem.steps[19].why[0] = 0;
    mem.steps[0].sustain = true;
    expect(cap::classifyMemHold(mem, evidence) == cap::Result::Pass, "hold steps pass");
    expect(strstr(evidence.measurement_json, "\"h\":1") != 0, "sustain flag kept");

    cap::StreamSample stream = {};
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Unknown, "stream not run");
    snprintf(stream.api_error, sizeof(stream.api_error), "ESP_ERR_NO_MEM");
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Unknown, "stream install failure");
    expect(strcmp(evidence.reason, "ESP_ERR_NO_MEM") == 0, "stream install reason");

    memset(&stream, 0, sizeof(stream));
    snprintf(stream.engine, sizeof(stream.engine), "dma");
    snprintf(stream.api, sizeof(stream.api), "gdma_ahb");
    stream.core = 1;
    stream.buffers = 2;
    stream.psram_total = 2097152;
    stream.step_count = 1;
    stream.steps[0].ran = true;
    stream.steps[0].accepted = true;
    stream.steps[0].sustain = true;
    stream.steps[0].block = 16384;
    stream.steps[0].psram_bytes = 32768;
    stream.steps[0].copies = 10000;
    stream.steps[0].duration_us = 5000000;
    stream.steps[0].last_seq = 10000;
    stream.steps[0].full_check = true;
    stream.steps[0].late80 = 10000;
    stream.steps[0].late160 = 10000;
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Pass, "32 MB/s stream passes");
    expect(strcmp(evidence.reason, "r32") == 0, "32 MB/s reason");
    expect(strcmp(evidence.classification, "MEASURED") == 0, "stream pass measured");
    expect(strstr(evidence.measurement_json, "\"r32\":\"p\"") != 0, "r32 pass mark");
    expect(strstr(evidence.measurement_json, "\"r80\":\"f\"") != 0, "80 stays closed");
    expect(strstr(evidence.measurement_json, "\"r160\":\"f\"") != 0, "160 stays closed");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "stream json closed");

    stream.steps[0].late32 = 4;
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Fail, "late blocks miss 32 MB/s");
    expect(strcmp(evidence.reason, "below_32") == 0, "late 32 reason");

    stream.steps[0].late32 = 0;
    stream.steps[0].mismatches = 2;
    stream.steps[0].first_off = 40;
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Fail, "stream mismatch fails");
    expect(strcmp(evidence.reason, "integrity") == 0, "stream integrity reason");
    expect(strstr(evidence.measurement_json, "\"at\":40") != 0, "first mismatch kept");

    stream.steps[0].mismatches = 0;
    stream.steps[0].copies = 4000;
    stream.steps[0].late32 = 4000;
    stream.steps[0].late80 = 4000;
    stream.steps[0].late160 = 4000;
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Fail, "slow stream misses 32");
    expect(strstr(evidence.measurement_json, "\"up\":12") != 0, "fine ladder stays below 32");
    expect(strstr(evidence.measurement_json, "\"dn\":16") != 0, "first missed fine step");

    stream.step_count = 10;
    for (unsigned i = 0; i < 10; ++i) {
        cap::StreamStep& step = stream.steps[i];
        memset(&step, 0, sizeof(step));
        step.ran = true;
        step.accepted = true;
        step.sustain = (i % 2) == 1;
        step.block = (i >= 8) ? 131072u : 65536u;
        step.psram_bytes = step.block * 2;
        step.copies = step.sustain ? 4000 : 8;
        step.duration_us = step.sustain ? 5000000 : 2000;
        step.last_seq = step.copies;
        step.dma_wait_us = 1000000;
        step.verify_us = 2000000;
        step.late32 = step.sustain ? 4000 : 0;
        step.late80 = step.late32;
        step.late160 = step.late32;
    }
    expect(cap::classifyMemStream(stream, evidence) == cap::Result::Fail, "full stream table still classifies");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "full stream json closed");
    expect(strstr(evidence.measurement_json, "\"b\":131072") != 0, "largest stream block kept");

    cap::TimerSample timerNone = {};
    expect(cap::classifyTimer(timerNone, evidence) == cap::Result::Unknown, "timer not run");
    expect(strcmp(evidence.classification, "UNKNOWN") == 0, "timer absence is unknown");
    expect(json[0] == '{' && json[strlen(json) - 1] == '}', "json object");

    snprintf(full.chip, sizeof(full.chip), "ESP\"32");
    registry.run("SYSTEM.INFO", full, evidence);
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "escaped json");
    expect(strstr(json, "ESP\\\"32") != 0, "quote escaped");

    cap::RfSample rf = {};
    snprintf(rf.engine, sizeof(rf.engine), "rf");
    snprintf(rf.api, sizeof(rf.api), "esp_wifi_csi");
    snprintf(rf.firmware, sizeof(rf.firmware), "0.9.0");
    snprintf(rf.chip, sizeof(rf.chip), "ESP32-S3");
    snprintf(rf.mac, sizeof(rf.mac), "68:B6:B3:29:33:9C");
    rf.csi_on = true;
    rf.psram_slots = 1024;
    rf.cfg.read = true;
    rf.cfg.assoc = true;
    rf.cfg.primary = 6;
    rf.cfg.bw = 20;
    rf.cfg.rssi = -40;
    rf.hold.ran = true;
    rf.hold.accepted = true;
    rf.hold.ask_ms = 5000;
    rf.hold.duration_us = 5001000;
    rf.hold.callbacks = 100;
    rf.hold.stored = 100;
    rf.hold.bytes = 12800;
    rf.hold.stored_bytes = 12800;
    rf.hold.len_max = 128;
    rf.reg_n = 1;
    rf.regs[0].block = 0x62;
    rf.regs[0].host = 1;
    rf.regs[0].addr = 0;
    rf.regs[0].value = 0xa8;
    rf.regs[0].read = true;
    expect(cap::classifyRfCsi(rf, evidence, "RF.CSI.5") == cap::Result::Pass, "clean csi passes");
    expect(strcmp(evidence.reason, "csi") == 0, "csi reason");
    expect(strstr(evidence.measurement_json, "\"drop\":0") != 0, "csi drops recorded");
    expect(evidence.measurement_json[strlen(evidence.measurement_json) - 1] == '}', "csi json closed");

    rf.hold.drops = 2;
    rf.hold.stored = 98;
    expect(cap::classifyRfCsi(rf, evidence, "RF.CSI.5") == cap::Result::Fail, "csi drops fail");
    expect(strcmp(evidence.reason, "drops") == 0, "csi drop reason");
    rf.hold.drops = 0;
    rf.hold.stored = 100;
    rf.hold.callbacks = 0;
    rf.hold.stored = 0;
    rf.hold.bytes = 0;
    rf.hold.stored_bytes = 0;
    expect(cap::classifyRfCsi(rf, evidence, "RF.CSI.10") == cap::Result::Fail, "no csi fails");
    expect(strcmp(evidence.reason, "no_csi") == 0, "no csi reason");

    cap::RfSample matrix = {};
    snprintf(matrix.engine, sizeof(matrix.engine), "rf");
    matrix.csi_on = true;
    matrix.psram_slots = 1024;
    matrix.states = 3;
    const uint8_t channels[3] = {6, 6, 1};
    const uint8_t bws[3] = {20, 40, 20};
    const uint8_t values[3] = {0x11, 0x11, 0x22};
    const char* kinds[3] = {"home", "bw", "chan"};
    for (int i = 0; i < 3; ++i) {
        cap::RfState& state = matrix.state[i];
        state.ran = true;
        state.applied = true;
        snprintf(state.kind, sizeof(state.kind), "%s", kinds[i]);
        state.cfg.read = true;
        state.cfg.assoc = i == 0;
        state.cfg.primary = channels[i];
        state.cfg.bw = bws[i];
        state.cfg.rssi = -40;
        state.hold.ran = true;
        state.hold.accepted = true;
        state.hold.ask_ms = 1500;
        state.hold.duration_us = 1501000;
        state.hold.callbacks = 10;
        state.hold.stored = 10;
        state.hold.bytes = 1280;
        state.hold.stored_bytes = 1280;
        state.reg_n = 1;
        state.regs[0].block = 0x62;
        state.regs[0].host = 1;
        state.regs[0].addr = 7;
        state.regs[0].value = values[i];
        state.regs[0].read = true;
    }
    expect(cap::regLink(matrix, 0) == cap::RfLink::Channel, "register follows channel");
    expect(cap::classifyRfMatrix(matrix, evidence) == cap::Result::Pass, "three states pass");
    expect(strstr(evidence.measurement_json, "\"chcorr\":1") != 0, "channel correlation counted");
    cap::writeRfSnapshot(matrix);
    expect(cap::rfSnapshotJson()[0] == '{', "snapshot starts");
    expect(strstr(cap::rfSnapshotJson(), "\"writes\":\"NOT_EXECUTED\"") != 0, "writes not executed");
    expect(strstr(cap::rfSnapshotJson(), "\"meaning\":\"UNKNOWN\"") != 0, "meaning unknown");
    expect(strstr(cap::rfSnapshotJson(), "correlates with channel configuration") != 0, "correlation is labeled");
    expect(cap::rfSnapshotJson()[strlen(cap::rfSnapshotJson()) - 1] == '}', "snapshot closed");

    matrix.state[1].regs[0].value = 0x33;
    matrix.state[2].regs[0].value = 0x11;
    expect(cap::regLink(matrix, 0) == cap::RfLink::Bandwidth, "register follows bandwidth");
    matrix.state[1].regs[0].value = 0x11;
    matrix.state[2].regs[0].value = 0x11;
    expect(cap::regLink(matrix, 0) == cap::RfLink::Same, "unchanged register");
    matrix.states = 1;
    expect(cap::regLink(matrix, 0) == cap::RfLink::NotTested, "one state is not a correlation");

    cap::RouteSample route = {};
    route.pin = 4;
    route.released = true;
    route.count = 2;
    snprintf(route.probes[0].name, sizeof(route.probes[0].name), "low");
    route.probes[0].ran = true;
    route.probes[0].samples = 10000;
    route.probes[0].high = 0;
    route.probes[0].duration_us = 200000;
    snprintf(route.probes[1].name, sizeof(route.probes[1].name), "high");
    route.probes[1].ran = true;
    route.probes[1].samples = 10000;
    route.probes[1].high = 10000;
    route.probes[1].duration_us = 200000;
    expect(cap::classifyRoute(route, evidence) == cap::Result::Pass, "gpio high and low pass");
    expect(strstr(evidence.measurement_json, "\"rel\":1") != 0, "pin released");
    route.probes[0].high = 9000;
    expect(cap::classifyRoute(route, evidence) == cap::Result::Fail, "stuck low fails");
    route.count = 0;
    expect(cap::classifyRoute(route, evidence) == cap::Result::NotTested, "route not run");

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("engine tests ok\n");
    return 0;
}
