#pragma once
#include <stdint.h>

// Copy local_settings.sample.h to local_settings.h and fill it in before building.
#if __has_include("local_settings.h")
#include "local_settings.h"
#else
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char DEVICE_URL[] = "";
constexpr char DEVICE_KEY[] = "";
#endif

// Normal water circulation requires a verified installation and calibrated levels.
constexpr bool ENABLE_LOADS = false;
constexpr bool LEVELS_CALIBRATED = false;
// The competition rack uses timed circulation independent of the level estimates.
constexpr bool TIMED_CIRCULATION = true;
constexpr uint32_t CIRCULATION_RUN_MS = 4000, CIRCULATION_GAP_MS = 1000;
constexpr uint32_t AERATION_ON_MS = 4000, AERATION_OFF_MS = 4000;
constexpr uint16_t TIMED_LOWER_DRY_ADC = 1000, TIMED_LOWER_WET_ADC = 1580;
constexpr bool ENABLE_LED = true;  // 5 V WS2812, GRB. Both strips boot dark.
#ifndef AQUA_TDS_ENABLED
#define AQUA_TDS_ENABLED false
#endif
constexpr bool ENABLE_TDS_AO = AQUA_TDS_ENABLED;
constexpr bool ENABLE_USB_CAMERA = true;  // USB OTG Host + MJPEG UVC camera
#ifndef AQUA_UPPER_TEMP_ROM
#define AQUA_UPPER_TEMP_ROM ""
#endif
#ifndef AQUA_LOWER_TEMP_ROM
#define AQUA_LOWER_TEMP_ROM ""
#endif
constexpr char UPPER_TEMP_ROM[] = AQUA_UPPER_TEMP_ROM;
constexpr char LOWER_TEMP_ROM[] = AQUA_LOWER_TEMP_ROM;
constexpr bool ENABLE_SIMULATED_PH = true;
constexpr float SIMULATED_PH = 6.80f;
constexpr bool RELAY_ACTIVE_LOW = false;  // All three relay inputs on this rack are active-high.
#ifndef AQUA_LIFT_ACTIVE_LOW
#define AQUA_LIFT_ACTIVE_LOW RELAY_ACTIVE_LOW
#endif
#ifndef AQUA_RETURN_ACTIVE_LOW
#define AQUA_RETURN_ACTIVE_LOW RELAY_ACTIVE_LOW
#endif
#ifndef AQUA_AIR_ACTIVE_LOW
#define AQUA_AIR_ACTIVE_LOW RELAY_ACTIVE_LOW
#endif
constexpr bool UPPER_DO_ACTIVE_LOW = true;
constexpr bool LOWER_DO_ACTIVE_LOW = true;
constexpr uint16_t UP_DRY = 500, UP_WET = 2500;
constexpr uint16_t DN_DRY = 500, DN_WET = 2500;
constexpr uint32_t LIFT_LIMIT_MS = 60000, RETURN_LIMIT_MS = 90000;
