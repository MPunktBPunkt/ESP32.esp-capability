#include "capability/Clock.h"
#include "capability/Identity.h"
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

    cap::TimerSample timerNone = {};
    expect(cap::classifyTimer(timerNone, evidence) == cap::Result::Unknown, "timer not run");
    expect(strcmp(evidence.classification, "UNKNOWN") == 0, "timer absence is unknown");
    expect(json[0] == '{' && json[strlen(json) - 1] == '}', "json object");

    snprintf(full.chip, sizeof(full.chip), "ESP\"32");
    registry.run("SYSTEM.INFO", full, evidence);
    expect(cap::writeEvidenceJson(evidence, full, json, sizeof(json)) > 0, "escaped json");
    expect(strstr(json, "ESP\\\"32") != 0, "quote escaped");

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("engine tests ok\n");
    return 0;
}
