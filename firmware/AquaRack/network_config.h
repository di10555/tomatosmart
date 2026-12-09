#pragma once

#include <stdint.h>
#include <string_view>

constexpr uint16_t DEFAULT_SERVER_PORT = 5176;
constexpr char RACK_DEVICE_PATH[] = "/api/aquaponics/device";
constexpr char RACK_CAMERA_PATH[] = "/api/aquaponics/camera";
constexpr char SETUP_ADDRESS[] = "192.168.4.1";
constexpr char SETUP_URL[] = "http://192.168.4.1";

struct NetworkConfig {
    uint16_t port = DEFAULT_SERVER_PORT;
    char ssid[33] = {};
    char password[65] = {};
    char host[254] = {};
    char key[129] = {};
};

enum class NetworkError { None, Ssid, Password, Host, Port, Key };

NetworkError makeNetworkConfig(NetworkConfig &config, std::string_view ssid, std::string_view password,
                               std::string_view host, std::string_view port, std::string_view key);
bool validNetworkConfig(const NetworkConfig &config);
bool importNetworkConfig(NetworkConfig &config, std::string_view ssid, std::string_view password,
                         std::string_view url, std::string_view key);
