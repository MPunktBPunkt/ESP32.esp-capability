/**
 * @file esp-capability.ino
 * @brief Capability lab sketch on esp-hub-base 1.12.0.
 *
 * Repository: https://github.com/MPunktBPunkt/ESP32.esp-capability
 * Base: https://github.com/MPunktBPunkt/ESP32.esp-hub (1.12.0 @ 8201975)
 *
 * The capability engine is under src/capability and does not call the hub.
 * This file is the standalone runtime: it registers the hub adapter.
 */

#include "ProjectConfig.h"

#include "src/core/IoTypes.h"
#include "src/core/AppCore.h"

#if ESPHUB_ENABLE_CAPABILITY
#include "src/adapter/CapabilityModule.h"
static CapabilityModule gCapability;
#endif

static AppCore app;

IoValue ioTable[] = {
#if ESPHUB_ENABLE_CAPABILITY
    { "capability", "sensor", 1.0, "" },
#endif
};

const int IO_COUNT = sizeof(ioTable) / sizeof(ioTable[0]);

void updateIoValues() {
#if ESPHUB_ENABLE_CAPABILITY
    ioTable[0].value = 1.0f;
#endif
}

void setup() {
#if ESPHUB_ENABLE_CAPABILITY
    app.modules().add(&gCapability);
#endif
    app.begin();
}

void loop() {
    app.loop();
}
