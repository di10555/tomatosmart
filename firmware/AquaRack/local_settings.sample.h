#pragma once

constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char DEVICE_URL[] = "http://COMPUTER_LAN_IP:5176/api/aquaponics/device";
constexpr char DEVICE_KEY[] = "";

// Enable after checking that the TDS module's analog output is wired to GPIO18.
// #define AQUA_TDS_ENABLED true

// The rack has three active-high relays. Enable an override only for a verified active-low replacement.
// #define AQUA_LIFT_ACTIVE_LOW true
// #define AQUA_RETURN_ACTIVE_LOW true
// #define AQUA_AIR_ACTIVE_LOW true
