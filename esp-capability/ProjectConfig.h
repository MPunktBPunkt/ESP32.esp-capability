#pragma once

/**
 * @file ProjectConfig.h
 * @brief Device, hub, and capability-module configuration.
 *
 * Repository: https://github.com/MPunktBPunkt/ESP32.esp-capability
 * Base: esp-hub-base 1.12.0 @ 82019757887ecc982de0af0debc51fc22c78f8c9
 */

#ifndef DEVICE_NAME
#define DEVICE_NAME            "ESP32.esp-capability"
#endif
#ifndef FW_VERSION
#define FW_VERSION             "0.17.3"
#endif

/* scripts/build.sh writes BuildStamp.h. IDE builds keep the unknown defaults. */
#if defined(__has_include)
#  if __has_include("BuildStamp.h")
#    include "BuildStamp.h"
#  endif
#endif
#ifndef FW_GIT
#define FW_GIT                 "unknown"
#endif
#ifndef FW_BUILD_UTC
#define FW_BUILD_UTC           "unknown"
#endif
#ifndef HUB_BASE_VERSION
#define HUB_BASE_VERSION       "1.12.0"
#endif

/**
 * Capability module gate.
 * Product sketch defaults to on. Other sketches can compile it out of setup()
 * with -DESPHUB_ENABLE_CAPABILITY=0. The engine sources stay free of hub types.
 */
#ifndef ESPHUB_ENABLE_CAPABILITY
#define ESPHUB_ENABLE_CAPABILITY 1
#endif

#ifndef ESPHUB_ENABLE_EXAMPLE_MODULE
#define ESPHUB_ENABLE_EXAMPLE_MODULE 0
#endif
#ifndef ESPHUB_ENABLE_TEST_MODULE
#define ESPHUB_ENABLE_TEST_MODULE 0
#endif

#ifndef HUB_HOST
#define HUB_HOST               "192.168.178.113"
#endif
#ifndef HUB_PORT
#define HUB_PORT               8093
#endif
#ifndef WIFI_AP_NAME
#define WIFI_AP_NAME           "ESP-Capability-Setup"
#endif
#ifndef WIFI_PORTAL_TIMEOUT_S
#define WIFI_PORTAL_TIMEOUT_S  180
#endif
#ifndef DEFAULT_INTERVAL_S
#define DEFAULT_INTERVAL_S     30
#endif
#ifndef WATCHDOG_TIMEOUT_S
#define WATCHDOG_TIMEOUT_S     300
#endif
#ifndef PROGRESS_TIMEOUT_S
#define PROGRESS_TIMEOUT_S     WATCHDOG_TIMEOUT_S
#endif
#ifndef RESET_BUTTON_PIN
#define RESET_BUTTON_PIN       0
#endif
#ifndef RESET_HOLD_SEC
#define RESET_HOLD_SEC         3
#endif
