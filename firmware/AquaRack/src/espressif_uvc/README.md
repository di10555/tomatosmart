# Espressif USB Host UVC

This folder contains the runtime C sources of Espressif `usb_host_uvc` 2.6.1, licensed under Apache-2.0. Source revision [28c61a8](https://github.com/espressif/esp-usb/tree/28c61a854077503e0f851612a71f540247ad83b7/host/class/uvc/usb_host_uvc). Private headers are colocated for Arduino's compiler include paths. The public header supplies the upstream Kconfig defaults for Arduino. The USB Host library comes from Arduino-ESP32.

The rack enables missing-EOH compatibility for its isochronous camera stream. The tested webcam reports 12-byte UVC headers with EOH clear, so strict EOH checking discarded those payloads. Header length checks, USB error handling and the complete-JPEG check before upload are still applied.
