#include "aqua_camera.h"
#include "lan.h"
#include "settings.h"
#include "src/espressif_uvc/usb/uvc_host.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <atomic>
#include "esp_heap_caps.h"
#include "freertos/semphr.h"

extern "C" void aqua_uvc_isoc_stats(unsigned stats[6]);

namespace {

constexpr size_t FRAME_BYTES = 256 * 1024;
constexpr uint32_t CAPTURE_INTERVAL_MS = 10000;
constexpr uint32_t CAPTURE_RETRY_MS = 2000;
constexpr uint32_t USB_RESCAN_MS = 15000;
SemaphoreHandle_t captureLock;
SemaphoreHandle_t captureReady;
uint8_t *jpeg;
size_t jpegSize;
bool captureRequested;
std::atomic<bool> streamLost{false};
std::atomic<bool> usbRescanRequested{false};
std::atomic<const char *> state{"disabled"};
std::atomic<unsigned> streamFrames{0};
std::atomic<unsigned> frameOverflows{0};

void setState(const char *next) { state.store(next); }

const char *waitingForUplink(uint32_t now)
{
    if (WiFi.status() != WL_CONNECTED) return "waiting_wifi";
    return lanHealthy(now) ? nullptr : "upload_error";
}

bool onFrame(const uvc_host_frame_t *frame, void *)
{
    streamFrames.fetch_add(1);
    if (xSemaphoreTake(captureLock, 0) != pdTRUE) return true;
    const size_t size = frame->data_len;
    if (captureRequested && size >= 4 && size <= FRAME_BYTES &&
        frame->data[0] == 0xff && frame->data[1] == 0xd8) {
        // Some cameras pad the end of a frame. Send only through the JPEG EOI.
        size_t end = size;
        const size_t minEnd = size > 260 ? size - 256 : 4;
        while (end >= minEnd &&
               (frame->data[end - 2] != 0xff || frame->data[end - 1] != 0xd9)) --end;
        if (end >= minEnd) {
            memcpy(jpeg, frame->data, end);
            jpegSize = end;
            captureRequested = false;
            xSemaphoreGive(captureReady);
        }
    }
    xSemaphoreGive(captureLock);
    return true;
}

void onStreamEvent(const uvc_host_stream_event_data_t *event, void *)
{
    if (event->type == UVC_HOST_FRAME_BUFFER_OVERFLOW) frameOverflows.fetch_add(1);
    if (event->type == UVC_HOST_DEVICE_DISCONNECTED || event->type == UVC_HOST_TRANSFER_ERROR) {
        streamLost.store(true);
    }
}

void onUsbCameraEvent(const uvc_host_driver_event_data_t *event, void *)
{
    if (event->type == UVC_HOST_DRIVER_EVENT_DEVICE_CONNECTED) {
        const auto &camera = event->device_connected;
        Serial.printf("UVC device connected: address=%u function=%u frame profiles=%u\n",
                      camera.dev_addr, camera.uvc_stream_index, (unsigned)camera.frame_info_num);
    }
}

bool uploadJpeg(const String &url, size_t size)
{
    WiFiClient tcp;
    HTTPClient http;
    http.setConnectTimeout(1200);
    http.setTimeout(4000);
    http.setReuse(false);
    if (!http.begin(tcp, url)) {
        Serial.println("UVC snapshot: invalid upload URL");
        return false;
    }
    http.addHeader("Content-Type", "image/jpeg");
    http.addHeader("X-Device-Key", DEVICE_KEY);
    const int result = http.POST(jpeg, size);
    Serial.printf("UVC snapshot: %u bytes, HTTP %d\n", (unsigned)size, result);
    http.end();
    return result >= 200 && result < 300;
}

size_t captureJpeg()
{
    xSemaphoreTake(captureLock, portMAX_DELAY);
    xSemaphoreTake(captureReady, 0);
    jpegSize = 0;
    captureRequested = true;
    xSemaphoreGive(captureLock);

    xSemaphoreTake(captureReady, pdMS_TO_TICKS(2300));

    xSemaphoreTake(captureLock, portMAX_DELAY);
    captureRequested = false;
    const size_t size = jpegSize;
    xSemaphoreGive(captureLock);
    // This task alone arms the next copy, so the buffer stays stable during upload.
    return streamLost.load() ? 0 : size;
}

void cameraTask(void *)
{
    String url(DEVICE_URL);
    url.remove(url.length() - strlen("/device"));
    url += "/camera";

    const uvc_host_driver_config_t driver = {4096, 5, 0, true, onUsbCameraEvent, nullptr};
    const esp_err_t installed = uvc_host_install(&driver);
    if (installed != ESP_OK) {
        setState("usb_error");
        Serial.printf("UVC install: %s\n", esp_err_to_name(installed));
        vTaskDelete(nullptr);
        return;
    }

    const uvc_host_stream_format_t formats[] = {
        {640, 480, 0, UVC_VS_FORMAT_MJPEG},
        {640, 480, 15, UVC_VS_FORMAT_MJPEG},
        {640, 360, 15, UVC_VS_FORMAT_MJPEG},
        {320, 240, 0, UVC_VS_FORMAT_MJPEG},
        {640, 360, 0, UVC_VS_FORMAT_MJPEG},
        {800, 600, 0, UVC_VS_FORMAT_MJPEG},
        {1280, 720, 0, UVC_VS_FORMAT_MJPEG},
    };
    unsigned formatIndex = 0;
    unsigned missingStreams = 0;
    for (;;) {
        usb_host_lib_info_t host{};
        if (usb_host_lib_info(&host) == ESP_OK && host.num_devices == 0) {
            setState("waiting_camera");
            formatIndex = 0;
            missingStreams = 0;
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (const char *waiting = waitingForUplink(millis())) {
            setState(waiting);
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        uvc_host_stream_config_t config{};
        config.frame_cb = onFrame;
        config.event_cb = onStreamEvent;
        config.vs_format = formats[formatIndex];
        config.advanced.number_of_frame_buffers = 2;
        config.advanced.frame_size = FRAME_BYTES;
        config.advanced.frame_heap_caps = MALLOC_CAP_SPIRAM;
        config.advanced.number_of_urbs = 3;
        config.advanced.urb_size = 10 * 1024;
        config.advanced.allow_missing_isoc_eoh = true;

        uvc_host_stream_hdl_t stream = nullptr;
        streamLost.store(false);
        streamFrames.store(0);
        frameOverflows.store(0);
        esp_err_t err = uvc_host_stream_open(&config, pdMS_TO_TICKS(3000), &stream);
        if (err == ESP_OK) {
            missingStreams = 0;
            bool reportedFormat = false;
            unsigned missedFrames = 0;
            uint32_t lastAttempt = millis() - CAPTURE_INTERVAL_MS;
            uint32_t interval = CAPTURE_RETRY_MS;
            setState("waiting_frame");
            while (!streamLost.load()) {
                const uint32_t now = millis();
                if (const char *waiting = waitingForUplink(now)) {
                    setState(waiting);
                    interval = CAPTURE_RETRY_MS;
                } else if (now - lastAttempt >= interval) {
                    lastAttempt = now;
                    err = uvc_host_stream_start(stream);
                    if (err != ESP_OK) break;
                    if (!reportedFormat) {
                        auto actual = config.vs_format;
                        uvc_host_stream_format_get(stream, &actual);
                        Serial.printf("UVC MJPEG %ux%u @ %.2f FPS ready for snapshots\n",
                                      actual.h_res, actual.v_res, actual.fps);
                        reportedFormat = true;
                    }
                    const size_t size = captureJpeg();
                    if (streamLost.load()) break;
                    // Release the video bandwidth before using the C6 link to upload the JPEG.
                    err = uvc_host_stream_stop(stream);
                    if (err != ESP_OK) break;
                    if (size) {
                        missedFrames = 0;
                        const bool uploaded = uploadJpeg(url, size);
                        setState(uploaded ? "uploaded" : "upload_error");
                        interval = uploaded ? CAPTURE_INTERVAL_MS : CAPTURE_RETRY_MS;
                    } else {
                        setState("waiting_frame");
                        interval = CAPTURE_RETRY_MS;
                        unsigned stats[6];
                        aqua_uvc_isoc_stats(stats);
                        Serial.printf("UVC snapshot: no complete MJPEG frame (frames=%u, overflows=%u, isoc=%u, data=%u, usb_errors=%u, header_errors=%u)\n",
                                      streamFrames.load(), frameOverflows.load(), stats[0], stats[1], stats[2], stats[3]);
                        if (stats[3]) {
                            Serial.printf("UVC rejected header: len=%u flags=%02x bytes=%u missing_eoh=%u\n",
                                          (stats[5] >> 8) & 255, stats[5] & 255, stats[5] >> 16, stats[4]);
                        }
                        if (++missedFrames >= 2) break;
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            const esp_err_t closed = uvc_host_stream_close(stream);
            if (closed != ESP_OK) {
                setState("usb_error");
                Serial.printf("UVC close: %s\n", esp_err_to_name(closed));
                vTaskDelete(nullptr);
                return;
            }
        }
        if (err != ESP_OK) {
            setState("waiting_camera");
            Serial.printf("UVC stream %ux%u: %s\n", config.vs_format.h_res, config.vs_format.v_res, esp_err_to_name(err));
            if (err != ESP_ERR_NOT_FOUND) missingStreams = 0;
            else if (++missingStreams >= sizeof formats / sizeof formats[0]) {
                // An address can remain visible to the host after all UVC profiles have disappeared.
                missingStreams = 0;
                usbRescanRequested.store(true);
                usb_host_lib_unblock();
            }
        } else if (streamLost.load()) {
            setState("waiting_camera");
        }
        formatIndex = (formatIndex + 1) % (sizeof formats / sizeof formats[0]);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void usbTask(void *)
{
    usb_host_config_t config{};
    config.root_port_unpowered = true;
    const esp_err_t installed = usb_host_install(&config);
    if (installed != ESP_OK) {
        setState("usb_error");
        Serial.printf("USB host install: %s\n", esp_err_to_name(installed));
        vTaskDelete(nullptr);
        return;
    }
    if (xTaskCreatePinnedToCore(cameraTask, "aqua-cam", 8192, nullptr, 2, nullptr, 0) != pdPASS) {
        usb_host_uninstall();
        setState("usb_error");
        Serial.println("UVC camera task could not start");
        vTaskDelete(nullptr);
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(300));
    const esp_err_t started = usb_host_lib_set_root_port_power(true);
    if (started != ESP_OK) Serial.printf("USB OTG start: %s\n", esp_err_to_name(started));
    uint32_t lastDeviceOrScan = millis();
    for (;;) {
        uint32_t events = 0;
        usb_host_lib_handle_events(pdMS_TO_TICKS(500), &events);
        if (events & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
        usb_host_lib_info_t host{};
        if (usb_host_lib_info(&host) != ESP_OK) continue;
        const uint32_t now = millis();
        if (host.num_devices != 0) lastDeviceOrScan = now;
        const bool rescanRequested = usbRescanRequested.exchange(false);
        if (rescanRequested || now - lastDeviceOrScan >= USB_RESCAN_MS) {
            lastDeviceOrScan = now;
            const esp_err_t stopped = usb_host_lib_set_root_port_power(false);
            if (stopped == ESP_OK) {
                const uint32_t stoppedAt = millis();
                while (millis() - stoppedAt < 250) {
                    uint32_t offlineEvents = 0;
                    usb_host_lib_handle_events(pdMS_TO_TICKS(50), &offlineEvents);
                    if (offlineEvents & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
                }
            }
            const esp_err_t rescanned = usb_host_lib_set_root_port_power(true);
            Serial.printf("USB OTG rescan: port off=%s, port on=%s\n",
                          esp_err_to_name(stopped), esp_err_to_name(rescanned));
        }
    }
}

}  // namespace

void cameraBegin()
{
    if (!ENABLE_USB_CAMERA) return;
    if (!WIFI_SSID[0] || !DEVICE_KEY[0] || !String(DEVICE_URL).endsWith("/api/aquaponics/device")) {
        setState("config_error");
        Serial.println("UVC needs Wi-Fi, DEVICE_KEY and DEVICE_URL ending in /api/aquaponics/device");
        return;
    }
    if (!psramFound()) {
        setState("psram_error");
        Serial.println("UVC needs PSRAM. Enable PSRAM in Tools and reflash the ESP32-P4.");
        return;
    }
    jpeg = static_cast<uint8_t *>(heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    captureLock = xSemaphoreCreateMutex();
    captureReady = xSemaphoreCreateBinary();
    setState("waiting_camera");
    if (jpeg && captureLock && captureReady &&
        xTaskCreatePinnedToCore(usbTask, "aqua-usb", 4096, nullptr, 6, nullptr, 0) == pdPASS) return;
    if (captureReady) vSemaphoreDelete(captureReady);
    if (captureLock) vSemaphoreDelete(captureLock);
    heap_caps_free(jpeg);
    setState("usb_error");
    Serial.println("UVC camera disabled: PSRAM or USB task unavailable");
}

const char *cameraStatus()
{
    return state.load();
}
