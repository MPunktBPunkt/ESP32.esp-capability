#pragma once

/**
 * ESP-Hub adapter. The capability engine does not include this header.
 */

#include "../capability/Registry.h"
#include "../capability/SystemInfo.h"
#include "../core/BaseModule.h"
#include "../core/WebSend.h"

class CapabilityModule : public BaseModule {
public:
    CapabilityModule();

    const char* name() const override { return "capability"; }

    void begin() override;
    void loop() override;

    bool uiTab(UiTab& out) const override {
        out.id = "capability";
        out.title = "Capability";
        out.order = 40;
        return true;
    }

    void appendStatusJson(String& json) override;
    void registerRoutes(WebServer& server) override;

private:
    void fillIdentity(cap::Identity& identity) const;
    void handlePanel();
    void handleScript();
    void handleTests();
    void handleRun();
    void handleRf();
    void handleWifi();
    void handleRxGain();
    void handleSerialLine(char* line);

    cap::Registry registry_;
    cap::SystemInfoTest systemInfo_;
    WebServer* server_ = nullptr;
    char line_[96];
    unsigned lineLen_ = 0;
    bool lineOverflow_ = false;
    bool begun_ = false;
};
