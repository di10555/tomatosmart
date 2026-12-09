#include "lan.h"
#include "lan_portal.h"
#include "settings.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <atomic>
#include "esp32-hal-hosted.h"
#include "esp_random.h"

namespace {

struct Packet { char data[512]; };
constexpr uint32_t setupTimeout = 30000, stationRetry = 15000, setupRetry = 5000;
static QueueHandle_t samples;
static QueueHandle_t actions;
static std::atomic<uint32_t> lastReply{0};
static std::atomic<bool> setupActive{false};
NetworkConfig network;
LanSetupInfo setupInfo;
bool configured;
constexpr size_t serverOriginLength = sizeof("http://") - 1 + sizeof(network.host) - 1 + sizeof(":65535") - 1;
char deviceUrl[serverOriginLength + sizeof(RACK_DEVICE_PATH)];
char cameraUrl[serverOriginLength + sizeof(RACK_CAMERA_PATH)];

int report(const Packet &packet)
{
    WiFiClient tcp;
    HTTPClient http;
    http.setConnectTimeout(1200);
    http.setTimeout(1500);
    if (!http.begin(tcp, deviceUrl)) return -1;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("X-Device-Key", network.key);
    const int result = http.POST((uint8_t *)packet.data, strlen(packet.data));
    if (result != 200) return result;
    String reply = http.getString();
    reply.trim();
    if (reply.length() != 1 || !strchr(".ASLRXOBNF", reply[0])) return -1;
    const char action = reply[0];
    if (action != '.') xQueueOverwrite(actions, &action);
    lastReply.store(millis());
    return 200;
}

static void lanLoop(void *)
{
    if (!hostedSetPins(54, 53, 49, 50, 51, 52, 19)) {
        Serial.println("ESP-Hosted pins could not be configured.");
        vTaskDelete(nullptr);
        return;
    }
    WiFi.persistent(false);
    if (configured) {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        WiFi.begin(network.ssid, network.password);
    }
    Packet packet{};
    uint32_t reachableAt = millis(), startedStationAt = reachableAt;
    uint32_t portalAttemptAt = reachableAt - setupRetry, reportAt = reachableAt - 850;
    int result = 0;
    for (;;) {
        const uint32_t now = millis();
        const bool connected = configured && WiFi.status() == WL_CONNECTED;
        if (setupActive.load()) {
            const char *reason = !configured ? "台架还没有网络配置。" : !connected ? "台架未能连接目标 Wi‑Fi。请核对名称和密码。" :
                                 result == 403 ? "Wi‑Fi 已连接，服务器拒绝了设备密钥。" :
                                                 "Wi‑Fi 已连接，台架还未收到服务器回执。请核对电脑地址、端口和服务。";
            handleSetupPortal(reason);
        }
        if (setupSaving()) {
            lastReply.store(0);
            xQueueReset(actions);
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;
        }
        if (configured && !connected && now - startedStationAt >= stationRetry) {
            startedStationAt = now;
            WiFi.reconnect();
        }
        if (connected && now - reportAt >= 850 && xQueuePeek(samples, &packet, 0)) {
            result = report(packet);
            reportAt = millis();
            if (result == 200) {
                reachableAt = reportAt;
                if (setupActive.exchange(false)) closeSetupPortal();
            }
        }
        const uint32_t checkAt = millis();
        if (!setupActive.load() && (!configured || checkAt - reachableAt >= setupTimeout) &&
            checkAt - portalAttemptAt >= setupRetry) {
            portalAttemptAt = checkAt;
            setupActive.store(openSetupPortal(network, setupInfo));
            if (!setupActive.load()) Serial.println("Rack setup Wi-Fi could not start; will retry.");
        }
        vTaskDelay(pdMS_TO_TICKS(25));
    }
}

}  // namespace

bool lanBegin()
{
    configured = readSavedNetwork(network) || importNetworkConfig(network, WIFI_SSID, WIFI_PASSWORD, DEVICE_URL, DEVICE_KEY);
    if (configured) {
        snprintf(deviceUrl, sizeof deviceUrl, "http://%s:%u%s", network.host, static_cast<unsigned>(network.port), RACK_DEVICE_PATH);
        snprintf(cameraUrl, sizeof cameraUrl, "http://%s:%u%s", network.host, static_cast<unsigned>(network.port), RACK_CAMERA_PATH);
    }
    const unsigned suffix = static_cast<unsigned>(ESP.getEfuseMac() >> 24) & 0xffffff;
    snprintf(setupInfo.ssid, sizeof setupInfo.ssid, "AquaRack-%06X", suffix);
    constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    for (size_t i = 0; i < sizeof setupInfo.password - 1; ++i) {
        setupInfo.password[i] = alphabet[esp_random() % (sizeof alphabet - 1)];
    }
    samples = xQueueCreate(1, sizeof(Packet));
    actions = xQueueCreate(1, sizeof(char));
    if (!samples || !actions) return false;
    return xTaskCreate(lanLoop, "aqua-lan", 14336, nullptr, 1, nullptr) == pdPASS;
}

void lanSubmit(const char *telemetry)
{
    if (!samples) return;
    Packet packet{};
    snprintf(packet.data, sizeof packet.data, "%s", telemetry);
    xQueueOverwrite(samples, &packet);
}

char lanCommand()
{
    char action = '.';
    if (actions) xQueueReceive(actions, &action, 0);
    return action;
}

bool lanHealthy(uint32_t now)
{
    const auto reply = lastReply.load();
    (void)now;
    return reply != 0 && millis() - reply < 5000;
}

const LanSetupInfo *lanSetupInfo() { return setupActive.load() ? &setupInfo : nullptr; }
const char *lanCameraUrl() { return cameraUrl; }
const char *lanDeviceKey() { return network.key; }
