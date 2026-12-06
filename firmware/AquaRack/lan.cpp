#include "lan.h"
#include "settings.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <atomic>
#include "esp32-hal-hosted.h"

struct Packet { char data[512]; };
static QueueHandle_t samples;
static QueueHandle_t actions;
static std::atomic<uint32_t> lastReply{0};

static void lanLoop(void *)
{
    if (!hostedSetPins(54, 53, 49, 50, 51, 52, 19)) {
        Serial.println("ESP-Hosted pins could not be configured.");
        vTaskDelete(nullptr);
        return;
    }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Packet packet{};
    for (;;) {
        if (WiFi.status() == WL_CONNECTED && xQueuePeek(samples, &packet, 0)) {
            WiFiClient tcp;
            HTTPClient http;
            http.setConnectTimeout(1200);
            http.setTimeout(1500);
            if (http.begin(tcp, DEVICE_URL)) {
                http.addHeader("Content-Type", "application/json");
                http.addHeader("X-Device-Key", DEVICE_KEY);
                const int result = http.POST((uint8_t *)packet.data, strlen(packet.data));
                if (result == 200) {
                    String reply = http.getString();
                    reply.trim();
                    if (reply.length() == 1) {
                        const char action = reply[0];
                        if (strchr(".ASLRXOBNF", action) != nullptr) {
                            if (action != '.') xQueueOverwrite(actions, &action);
                            lastReply.store(millis());
                        }
                    }
                }
                http.end();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(850));
    }
}

bool lanBegin()
{
    if (!WIFI_SSID[0] || !DEVICE_KEY[0]) return false;
    samples = xQueueCreate(1, sizeof(Packet));
    actions = xQueueCreate(1, sizeof(char));
    if (!samples || !actions) return false;
    return xTaskCreate(lanLoop, "aqua-lan", 10240, nullptr, 1, nullptr) == pdPASS;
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
