#include "CapabilityModule.h"

#include "../core/EspHubConfig.h"

#include <WiFi.h>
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

}  // namespace

static const char PANEL_HTML[] PROGMEM =
    "<div class=\"card\"><h3>Capability</h3>"
    "<p>Gate 0 only. No RF test is registered.</p>"
    "<table><tr><td>Firmware</td><td id=\"cap-fw\">-</td></tr>"
    "<tr><td>Tests</td><td id=\"cap-tests\">-</td></tr></table>"
    "<div class=\"btnrow\"><button type=\"button\" class=\"btn row\" id=\"cap-run\">RUN SYSTEM.INFO</button></div>"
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
    "var b=document.getElementById('cap-run');"
    "if(b) b.onclick=function(){"
    "fetch('/api/capability/run?test=SYSTEM.INFO').then(function(r){return r.text();}).then(show).catch(function(){show('request failed');});"
    "};"
    "})();";

CapabilityModule::CapabilityModule() {
    registry_.add(&systemInfo_);
}

void CapabilityModule::begin() {
    begun_ = true;
    Serial.println("[CAP] module capability");
    Serial.println("[CAP] RUN SYSTEM.INFO");
}

void CapabilityModule::fillIdentity(cap::Identity& identity) const {
    cap::identityClear(identity);
    copyField(identity.project_version, sizeof(identity.project_version), FW_VERSION);
    copyField(identity.git, sizeof(identity.git), FW_GIT);
    copyField(identity.build_utc, sizeof(identity.build_utc), FW_BUILD_UTC);
    copyField(identity.hub_base, sizeof(identity.hub_base), HUB_BASE_VERSION);
    copyField(identity.chip, sizeof(identity.chip), ESP.getChipModel());
    copyField(identity.mac, sizeof(identity.mac), WiFi.macAddress().c_str());
    identity.uptime_ms = millis();
    identity.chip_revision_raw = ESP.getChipRevision();
    identity.flash_bytes = ESP.getFlashChipSize();
    identity.psram_bytes = ESP.getPsramSize();
    identity.cores = static_cast<unsigned char>(ESP.getChipCores());
}

void CapabilityModule::handleSerialLine(char* line) {
    while (*line == ' ') {
        ++line;
    }
    if (!(strncmp(line, "RUN", 3) == 0 && (line[3] == 0 || line[3] == ' '))) {
        return;
    }
    char* arg = line + 3;
    while (*arg == ' ') {
        ++arg;
    }
    char* end = arg + strlen(arg);
    while (end > arg && (end[-1] == ' ' || end[-1] == '\r')) {
        --end;
    }
    *end = 0;

    cap::Identity identity;
    fillIdentity(identity);
    cap::Evidence evidence;
    registry_.run(arg, identity, evidence);
    char json[1536];
    if (cap::writeEvidenceJson(evidence, identity, json, sizeof(json)) == 0) {
        Serial.println("{\"result\":\"FAIL\",\"reason\":\"evidence_buffer\"}");
        return;
    }
    Serial.println(json);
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
    char json[1536];
    if (cap::writeEvidenceJson(evidence, identity, json, sizeof(json)) == 0) {
        server_->send(500, "application/json", "{\"result\":\"FAIL\",\"reason\":\"evidence_buffer\"}");
        return;
    }
    server_->send(200, "application/json", json);
}
