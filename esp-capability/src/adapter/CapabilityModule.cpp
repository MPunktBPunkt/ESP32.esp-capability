#include "CapabilityModule.h"

#include "../core/EspHubConfig.h"
#include "../core/HardwareInfo.h"
#include "../hw/I2sDma.h"
#include "../hw/MemCopy.h"
#include "../hw/OnChip.h"
#include "../hw/LabRadio.h"
#include "../hw/RfCsi.h"
#include "../hw/RfDump.h"
#include "../hw/RoutePin.h"
#include "../hw/StreamCopy.h"

#include <WiFi.h>
#include <esp_chip_info.h>
#include <esp_idf_version.h>
#include <esp_system.h>
#include <stdlib.h>
#include <string.h>

namespace {

void copyField(char* dst, unsigned cap, const char* src) {
    if (cap == 0) {
        return;
    }
    if (src == 0) {
        dst[0] = 0;
        return;
    }
    unsigned i = 0;
    for (; src[i] != 0 && i + 1 < cap; ++i) {
        dst[i] = src[i];
    }
    dst[i] = 0;
}

const char* resetName(esp_reset_reason_t reason) {
    switch (reason) {
    case ESP_RST_UNKNOWN:
        return "unknown";
    case ESP_RST_POWERON:
        return "power_on";
    case ESP_RST_EXT:
        return "external";
    case ESP_RST_SW:
        return "software";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        return "int_wdt";
    case ESP_RST_TASK_WDT:
        return "task_wdt";
    case ESP_RST_WDT:
        return "wdt";
    case ESP_RST_DEEPSLEEP:
        return "deepsleep";
    case ESP_RST_BROWNOUT:
        return "brownout";
    case ESP_RST_SDIO:
        return "sdio";
    case ESP_RST_USB:
        return "usb";
    case ESP_RST_JTAG:
        return "jtag";
    case ESP_RST_EFUSE:
        return "efuse";
    case ESP_RST_PWR_GLITCH:
        return "power_glitch";
    case ESP_RST_CPU_LOCKUP:
        return "cpu_lockup";
    }
    return "unknown";
}

void jsonQuoted(const String& json, const char* key, char* dst, unsigned cap) {
    if (cap == 0) {
        return;
    }
    dst[0] = 0;
    String needle = String("\"") + key + "\":\"";
    const int at = json.indexOf(needle);
    if (at < 0) {
        return;
    }
    const int start = at + needle.length();
    unsigned n = 0;
    for (int i = start; i < json.length() && n + 1 < cap; ++i) {
        const char c = json.charAt(i);
        if (c == '"') {
            break;
        }
        dst[n++] = c;
    }
    dst[n] = 0;
}

class DeviceClockTest : public cap::Test {
public:
    const char* id() const override { return "SYSTEM.CLOCK"; }
    const char* capability() const override { return "SYSTEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::ClockSample sample;
        caphw::readClock(sample);
        return cap::classifyClock(sample, evidence);
    }
};

class DeviceTimerTest : public cap::Test {
public:
    const char* id() const override { return "SYSTEM.TIMER"; }
    const char* capability() const override { return "SYSTEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::TimerSample sample;
        caphw::measureTimer(sample);
        return cap::classifyTimer(sample, evidence);
    }
};

class DeviceI2sTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.I2S"; }
    const char* capability() const override { return "I2S"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::I2sSample sample;
        caphw::measureI2sDma(sample);
        return cap::classifyI2s(sample, evidence);
    }
};

class DeviceI2sRxTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.I2S.RX"; }
    const char* capability() const override { return "I2S"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::I2sRxSample sample;
        caphw::measureI2sRx(sample);
        return cap::classifyI2sRx(sample, evidence);
    }
};

class DeviceI2sLoopTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.I2S.LOOPBACK"; }
    const char* capability() const override { return "I2S"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::I2sLoopSample sample;
        caphw::measureI2sLoop(sample);
        return cap::classifyI2sLoop(sample, evidence);
    }
};

class DeviceI2sWidthTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.I2S.WIDTH"; }
    const char* capability() const override { return "I2S"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::I2sCharSample sample;
        caphw::measureI2sWidth(sample);
        return cap::classifyI2sWidth(sample, evidence);
    }
};

class DeviceI2sRateTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.I2S.RATE"; }
    const char* capability() const override { return "I2S"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        cap::I2sCharSample sample;
        caphw::measureI2sRate(sample);
        return cap::classifyI2sRate(sample, evidence);
    }
};

/* Larger than the I2S samples. Kept off the 8192-byte loop stack. */
cap::MemSample gMemSample;
cap::StreamSample gStreamSample;
cap::RfSample gRfSample;
cap::RouteSample gRouteSample;

class DeviceMemBurstTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.MEM.BURST"; }
    const char* capability() const override { return "MEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureMemBurst(gMemSample);
        return cap::classifyMemBurst(gMemSample, evidence);
    }
};

class DeviceMemHoldTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.MEM.HOLD"; }
    const char* capability() const override { return "MEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureMemHold(gMemSample);
        return cap::classifyMemHold(gMemSample, evidence);
    }
};

class DeviceMemDmaTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.MEM.DMA"; }
    const char* capability() const override { return "MEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureMemDma(gMemSample);
        return cap::classifyMemDma(gMemSample, evidence);
    }
};

class DeviceMemStreamTest : public cap::Test {
public:
    const char* id() const override { return "PERIPHERAL.MEM.STREAM"; }
    const char* capability() const override { return "MEM"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureMemStream(gStreamSample);
        return cap::classifyMemStream(gStreamSample, evidence);
    }
};

class DeviceRfSnapTest : public cap::Test {
public:
    const char* id() const override { return "RF.SNAP"; }
    const char* capability() const override { return "RF"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureRfSnap(gRfSample, 3000);
        return cap::classifyRfCsi(gRfSample, evidence, id());
    }
};

class DeviceRfCsi5Test : public cap::Test {
public:
    const char* id() const override { return "RF.CSI.5"; }
    const char* capability() const override { return "RF"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureRfCsi(gRfSample, 5000);
        return cap::classifyRfCsi(gRfSample, evidence, id());
    }
};

class DeviceRfCsi10Test : public cap::Test {
public:
    const char* id() const override { return "RF.CSI.10"; }
    const char* capability() const override { return "RF"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureRfCsi(gRfSample, 10000);
        return cap::classifyRfCsi(gRfSample, evidence, id());
    }
};

class DeviceRfRouteTest : public cap::Test {
public:
    const char* id() const override { return "RF.ROUTE"; }
    const char* capability() const override { return "RF"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureRoute(gRouteSample);
        return cap::classifyRoute(gRouteSample, evidence);
    }
};

class DeviceRfMatrixTest : public cap::Test {
public:
    const char* id() const override { return "RF.MATRIX"; }
    const char* capability() const override { return "RF"; }
    cap::Result run(const cap::Identity&, cap::Evidence& evidence) const override {
        caphw::measureRfMatrix(gRfSample);
        return cap::classifyRfMatrix(gRfSample, evidence);
    }
};

DeviceClockTest gDeviceClock;
DeviceTimerTest gDeviceTimer;
DeviceI2sTest gDeviceI2s;
DeviceI2sRxTest gDeviceI2sRx;
DeviceI2sLoopTest gDeviceI2sLoop;
DeviceI2sWidthTest gDeviceI2sWidth;
DeviceI2sRateTest gDeviceI2sRate;
DeviceMemBurstTest gDeviceMemBurst;
DeviceMemHoldTest gDeviceMemHold;
DeviceMemDmaTest gDeviceMemDma;
DeviceMemStreamTest gDeviceMemStream;
DeviceRfCsi5Test gDeviceRfCsi5;
DeviceRfCsi10Test gDeviceRfCsi10;
DeviceRfMatrixTest gDeviceRfMatrix;
DeviceRfRouteTest gDeviceRfRoute;
DeviceRfSnapTest gDeviceRfSnap;

cap::Test* deviceClock() { return &gDeviceClock; }
cap::Test* deviceTimer() { return &gDeviceTimer; }
cap::Test* deviceI2s() { return &gDeviceI2s; }
cap::Test* deviceI2sRx() { return &gDeviceI2sRx; }
cap::Test* deviceI2sLoop() { return &gDeviceI2sLoop; }
cap::Test* deviceI2sWidth() { return &gDeviceI2sWidth; }
cap::Test* deviceI2sRate() { return &gDeviceI2sRate; }

}  // namespace

/* The loop task stack is 8192 bytes. A 3072-byte response on that stack overflowed into the heap. */
static char gEvidenceJson[3072];

static const char PANEL_HTML[] PROGMEM =
    "<div class=\"card\"><h3>Capability</h3>"
    "<p>I2S pad loopback uses GPIO4. Memory copies use synthetic bytes. RF.CSI reads the associated AP. No TX.</p>"
    "<table><tr><td>Firmware</td><td id=\"cap-fw\">-</td></tr>"
    "<tr><td>Tests</td><td id=\"cap-tests\">-</td></tr></table>"
    "<div class=\"btnrow\">"
    "<button type=\"button\" class=\"btn row\" id=\"cap-info\">RUN SYSTEM.INFO</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-clock\">RUN SYSTEM.CLOCK</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-timer\">RUN SYSTEM.TIMER</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-i2s\">RUN PERIPHERAL.I2S</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-i2s-rx\">RUN PERIPHERAL.I2S.RX</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-i2s-loop\">RUN PERIPHERAL.I2S.LOOPBACK</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-i2s-width\">RUN PERIPHERAL.I2S.WIDTH</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-i2s-rate\">RUN PERIPHERAL.I2S.RATE</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-mem-burst\">RUN PERIPHERAL.MEM.BURST</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-mem-hold\">RUN PERIPHERAL.MEM.HOLD</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-mem-dma\">RUN PERIPHERAL.MEM.DMA</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-mem-stream\">RUN PERIPHERAL.MEM.STREAM</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-rf-5\">RUN RF.CSI.5</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-rf-10\">RUN RF.CSI.10</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-rf-matrix\">RUN RF.MATRIX</button>"
    "<button type=\"button\" class=\"btn row\" id=\"cap-rf-route\">RUN RF.ROUTE</button>"
    "</div>"
    "<pre id=\"cap-out\" class=\"msg\"></pre></div>";

static const char PANEL_JS[] PROGMEM =
    "(function(){"
    "function show(t){var el=document.getElementById('cap-out'); if(el) el.textContent=t;}"
    "fetch('/api/capability/tests').then(function(r){return r.json();}).then(function(j){"
    "var el=document.getElementById('cap-tests');"
    "if(!el) return;"
    "var ids=[];"
    "for(var i=0;i<(j.tests||[]).length;i++) ids.push(j.tests[i].id);"
    "el.textContent=ids.join(', ')||'-';"
    "}).catch(function(){});"
    "window.__esphubTabHooks=window.__esphubTabHooks||{};"
    "window.__esphubTabHooks.capability={"
    "onStatus:function(s){"
    "var el=document.getElementById('cap-fw');"
    "if(el && s.capability) el.textContent=s.capability.firmware||'-';"
    "}"
    "};"
    "function bind(id,test){var b=document.getElementById(id); if(!b) return;"
    "b.onclick=function(){fetch('/api/capability/run?test='+test).then(function(r){return r.text();}).then(show).catch(function(){show('request failed');});};}"
    "bind('cap-info','SYSTEM.INFO');"
    "bind('cap-clock','SYSTEM.CLOCK');"
    "bind('cap-timer','SYSTEM.TIMER');"
    "bind('cap-i2s','PERIPHERAL.I2S');"
    "bind('cap-i2s-rx','PERIPHERAL.I2S.RX');"
    "bind('cap-i2s-loop','PERIPHERAL.I2S.LOOPBACK');"
    "bind('cap-i2s-width','PERIPHERAL.I2S.WIDTH');"
    "bind('cap-i2s-rate','PERIPHERAL.I2S.RATE');"
    "bind('cap-mem-burst','PERIPHERAL.MEM.BURST');"
    "bind('cap-mem-hold','PERIPHERAL.MEM.HOLD');"
    "bind('cap-mem-dma','PERIPHERAL.MEM.DMA');"
    "bind('cap-mem-stream','PERIPHERAL.MEM.STREAM');"
    "bind('cap-rf-5','RF.CSI.5');"
    "bind('cap-rf-10','RF.CSI.10');"
    "bind('cap-rf-matrix','RF.MATRIX');"
    "bind('cap-rf-route','RF.ROUTE');"
    "})();";

CapabilityModule::CapabilityModule() {
    registry_.add(&systemInfo_);
    registry_.add(deviceClock());
    registry_.add(deviceTimer());
    registry_.add(deviceI2s());
    registry_.add(deviceI2sRx());
    registry_.add(deviceI2sLoop());
    registry_.add(deviceI2sWidth());
    registry_.add(deviceI2sRate());
    registry_.add(&gDeviceMemBurst);
    registry_.add(&gDeviceMemHold);
    registry_.add(&gDeviceMemDma);
    registry_.add(&gDeviceMemStream);
    registry_.add(&gDeviceRfCsi5);
    registry_.add(&gDeviceRfCsi10);
    registry_.add(&gDeviceRfMatrix);
    registry_.add(&gDeviceRfRoute);
    registry_.add(&gDeviceRfSnap);
}

void CapabilityModule::begin() {
    begun_ = true;
    Serial.println("[CAP] module capability");
    Serial.println("[CAP] RUN SYSTEM.INFO");
    Serial.println("[CAP] RUN SYSTEM.CLOCK");
    Serial.println("[CAP] RUN SYSTEM.TIMER");
    Serial.println("[CAP] RUN PERIPHERAL.I2S");
    Serial.println("[CAP] RUN PERIPHERAL.I2S.RX");
    Serial.println("[CAP] RUN PERIPHERAL.I2S.LOOPBACK");
    Serial.println("[CAP] RUN PERIPHERAL.I2S.WIDTH");
    Serial.println("[CAP] RUN PERIPHERAL.I2S.RATE");
    Serial.println("[CAP] RUN PERIPHERAL.MEM.BURST");
    Serial.println("[CAP] RUN PERIPHERAL.MEM.HOLD");
    Serial.println("[CAP] RUN PERIPHERAL.MEM.DMA");
    Serial.println("[CAP] RUN PERIPHERAL.MEM.STREAM");
    Serial.println("[CAP] RUN RF.CSI.5");
    Serial.println("[CAP] RUN RF.CSI.10");
    Serial.println("[CAP] RUN RF.MATRIX");
    Serial.println("[CAP] RUN RF.ROUTE");
}

void CapabilityModule::fillIdentity(cap::Identity& identity) const {
    cap::identityClear(identity);
    copyField(identity.project_version, sizeof(identity.project_version), FW_VERSION);
    copyField(identity.git, sizeof(identity.git), FW_GIT);
    copyField(identity.build_utc, sizeof(identity.build_utc), FW_BUILD_UTC);
    copyField(identity.hub_base, sizeof(identity.hub_base), HUB_BASE_VERSION);
    copyField(identity.idf_version, sizeof(identity.idf_version), esp_get_idf_version());
    copyField(identity.chip, sizeof(identity.chip), ESP.getChipModel());
    copyField(identity.mac, sizeof(identity.mac), WiFi.macAddress().c_str());
    copyField(identity.reset_reason, sizeof(identity.reset_reason), resetName(esp_reset_reason()));
    identity.uptime_ms = millis();
    identity.chip_revision_raw = ESP.getChipRevision();
    identity.flash_bytes = ESP.getFlashChipSize();
    identity.psram_bytes = static_cast<uint32_t>(ESP.getPsramSize());
    identity.heap_free = ESP.getFreeHeap();
    identity.heap_min = ESP.getMinFreeHeap();
    identity.heap_max_alloc = ESP.getMaxAllocHeap();
    identity.cores = static_cast<unsigned char>(ESP.getChipCores());

    esp_chip_info_t chip = {};
    esp_chip_info(&chip);
    identity.idf_feature_mask = chip.features;

    HardwareInfo hw;
    hw.probe();
    String extra;
    hw.appendStatusFields(extra);
    jsonQuoted(extra, "module", identity.module_name, sizeof(identity.module_name));
    jsonQuoted(extra, "flashVendor", identity.flash_vendor, sizeof(identity.flash_vendor));
    jsonQuoted(extra, "psramVendor", identity.psram_vendor, sizeof(identity.psram_vendor));
    jsonQuoted(extra, "psramBus", identity.psram_bus, sizeof(identity.psram_bus));
    if (hw.flashBytesReal() > 0) {
        identity.flash_bytes = hw.flashBytesReal();
    }
}

void CapabilityModule::handleSerialLine(char* line) {
    while (*line == ' ') {
        ++line;
    }
    char* end = line + strlen(line);
    while (end > line && (end[-1] == ' ' || end[-1] == '\r')) {
        --end;
    }
    *end = 0;
    if (strncmp(line, "APCH ", 5) == 0) {
        caphw::labSetChannel(atoi(line + 5));
        return;
    }
    if (strncmp(line, "AP ", 3) == 0) {
        caphw::labStartAp(atoi(line + 3));
        return;
    }
    if (strcmp(line, "JOIN") == 0) {
        caphw::labJoinSweep();
        return;
    }
    if (strcmp(line, "WIFI") == 0) {
        caphw::labPrintWifi();
        return;
    }
    if (strncmp(line, "CSIH", 4) == 0 && (line[4] == 0 || line[4] == ' ')) {
        caphw::printCsiHold(line[4] == 0 ? 2000u : static_cast<uint32_t>(atoi(line + 4)));
        return;
    }
    if (strncmp(line, "RGAIN", 5) == 0 && (line[5] == 0 || line[5] == ' ')) {
        Serial.println(caphw::handleRxGain(line + 5));
        return;
    }
    if (strncmp(line, "BCAST ", 6) == 0) {
        caphw::labBurst(atoi(line + 6));
        return;
    }
    if (strcmp(line, "PEEK") == 0) {
        caphw::labPeek();
        return;
    }
    if (strcmp(line, "CAP1") == 0) {
        caphw::labCap1();
        return;
    }
    if (!(strncmp(line, "RUN", 3) == 0 && (line[3] == 0 || line[3] == ' '))) {
        return;
    }
    char* arg = line + 3;
    while (*arg == ' ') {
        ++arg;
    }

    cap::Identity identity;
    fillIdentity(identity);
    cap::Evidence evidence;
    registry_.run(arg, identity, evidence);
    if (cap::writeEvidenceJson(evidence, identity, gEvidenceJson, sizeof(gEvidenceJson)) == 0) {
        Serial.println("{\"result\":\"FAIL\",\"reason\":\"evidence_buffer\"}");
        return;
    }
    Serial.println(gEvidenceJson);
}

void CapabilityModule::loop() {
    if (!begun_) {
        return;
    }
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n') {
            line_[lineLen_] = 0;
            if (!lineOverflow_) {
                handleSerialLine(line_);
            }
            lineLen_ = 0;
            lineOverflow_ = false;
            continue;
        }
        if (c == '\r' || lineOverflow_) {
            continue;
        }
        if (lineLen_ + 1 >= sizeof(line_)) {
            lineOverflow_ = true;
            continue;
        }
        line_[lineLen_++] = c;
    }
}

void CapabilityModule::appendStatusJson(String& json) {
    json += ",\"capability\":{\"firmware\":\"";
    json += FW_VERSION;
    json += "\",\"git\":\"";
    json += FW_GIT;
    json += "\",\"hub_base\":\"";
    json += HUB_BASE_VERSION;
    json += "\",\"tests\":";
    json += String(registry_.count());
    json += "}";
}

void CapabilityModule::registerRoutes(WebServer& server) {
    server_ = &server;
    server.on("/ui/tab/capability", HTTP_GET, [this]() { handlePanel(); });
    server.on("/ui/tab/capability.js", HTTP_GET, [this]() { handleScript(); });
    server.on("/api/capability/tests", HTTP_GET, [this]() { handleTests(); });
    server.on("/api/capability/run", HTTP_GET, [this]() { handleRun(); });
    server.on("/api/capability/rf", HTTP_GET, [this]() { handleRf(); });
    server.on("/api/capability/wifi", HTTP_GET, [this]() { handleWifi(); });
    server.on("/api/capability/rgain", HTTP_GET, [this]() { handleRxGain(); });
}

void CapabilityModule::handlePanel() {
    if (!server_) {
        return;
    }
    WebSend::htmlP(*server_, PANEL_HTML);
}

void CapabilityModule::handleScript() {
    if (!server_) {
        return;
    }
    WebSend::jsP(*server_, PANEL_JS);
}

void CapabilityModule::handleTests() {
    if (!server_) {
        return;
    }
    String body = "{\"tests\":[";
    for (int i = 0; i < registry_.count(); ++i) {
        const cap::Test* test = registry_.at(i);
        if (i) {
            body += ",";
        }
        body += "{\"id\":\"";
        body += test->id();
        body += "\",\"capability\":\"";
        body += test->capability();
        body += "\"}";
    }
    body += "]}";
    server_->send(200, "application/json", body);
}

void CapabilityModule::handleRun() {
    if (!server_) {
        return;
    }
    const String testId = server_->arg("test");
    cap::Identity identity;
    fillIdentity(identity);
    cap::Evidence evidence;
    registry_.run(testId.c_str(), identity, evidence);
    if (cap::writeEvidenceJson(evidence, identity, gEvidenceJson, sizeof(gEvidenceJson)) == 0) {
        server_->send(500, "application/json", "{\"result\":\"FAIL\",\"reason\":\"evidence_buffer\"}");
        return;
    }
    server_->send(200, "application/json", gEvidenceJson);
}

void CapabilityModule::handleWifi() {
    if (!server_) {
        return;
    }
    cap::RfConfig cfg = {};
    caphw::readSta(cfg);
    char body[320];
    snprintf(body, sizeof(body),
             "{\"assoc\":%u,\"channel\":%u,\"second\":%u,\"bandwidth\":%u,\"ap_channel\":%u,\"ap_bandwidth\":%u,"
             "\"rssi\":%d,\"bssid\":\"%s\",\"ssid\":\"%s\"}",
             cfg.assoc ? 1u : 0u, cfg.primary, cfg.second, cfg.bw, cfg.ap_primary, cfg.ap_bw,
             cfg.assoc ? cfg.rssi : 0, cfg.bssid, cfg.ssid);
    server_->send(200, "application/json", body);
}

void CapabilityModule::handleRxGain() {
    if (!server_) {
        return;
    }
    const String op = server_->arg("op");
    char args[32];
    args[0] = 0;
    if (op == "read" || op.length() == 0) {
        snprintf(args, sizeof(args), "READ");
    } else if (op == "restore") {
        snprintf(args, sizeof(args), "RESTORE");
    } else if (op == "agcoff") {
        snprintf(args, sizeof(args), "AGCOFF");
    } else if (op == "agcon") {
        snprintf(args, sizeof(args), "AGCON");
    } else if (op == "force") {
        const String a = server_->arg("a");
        const String b = server_->arg("b");
        if (!((a == "0" || a == "1") && b == "0")) {
            server_->send(200, "application/json",
                          "{\"cmd\":\"rgain\",\"op\":\"force\",\"ok\":0,\"err\":\"rejected\"}");
            return;
        }
        snprintf(args, sizeof(args), "FORCE %s %s", a.c_str(), b.c_str());
    } else {
        server_->send(200, "application/json", "{\"cmd\":\"rgain\",\"ok\":0,\"err\":\"op\"}");
        return;
    }
    server_->send(200, "application/json", caphw::handleRxGain(args));
}

void CapabilityModule::handleRf() {
    if (!server_) {
        return;
    }
    server_->send(200, "application/json", cap::rfSnapshotJson());
}
