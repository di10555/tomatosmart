#pragma once

// Copy local_settings.sample.h to local_settings.h and fill it in before building.
#if __has_include("local_settings.h")
#include "local_settings.h"
#else
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char DEVICE_URL[] = "";
constexpr char DEVICE_KEY[] = "";
#endif

// Leave false for first boot with the pumps physically unplugged.
constexpr bool ENABLE_LOADS = false;
constexpr bool LEVELS_CALIBRATED = false;
constexpr bool ENABLE_LED = false;  // 5 V WS2812-compatible individually-addressed GRB
constexpr bool ENABLE_TDS_AO = false;
constexpr bool RELAY_ACTIVE_LOW = true;
constexpr bool UPPER_DO_ACTIVE_LOW = true;
constexpr bool LOWER_DO_ACTIVE_LOW = true;
constexpr uint16_t UP_DRY = 500, UP_WET = 2500;
constexpr uint16_t DN_DRY = 500, DN_WET = 2500;
constexpr uint32_t LIFT_LIMIT_MS = 60000, RETURN_LIMIT_MS = 90000;
