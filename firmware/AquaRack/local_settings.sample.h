#pragma once

// Optional legacy defaults. The setup webpage can configure all four fields.
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASSWORD[] = "";
constexpr char DEVICE_URL[] = "http://COMPUTER_LAN_IP:5176/api/aquaponics/device";
constexpr char DEVICE_KEY[] = "";

// Enable after checking that the TDS module's analog output is wired to GPIO18.
// #define AQUA_TDS_ENABLED true

// After identifying both probes, fill in their 16 hexadecimal ROM digits from the boot log.
// #define AQUA_UPPER_TEMP_ROM ""
// #define AQUA_LOWER_TEMP_ROM ""

// The rack has three active-high relays. Enable an override only for a verified active-low replacement.
// #define AQUA_LIFT_ACTIVE_LOW true
// #define AQUA_RETURN_ACTIVE_LOW true
// #define AQUA_AIR_ACTIVE_LOW true
