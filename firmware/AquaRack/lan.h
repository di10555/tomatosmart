#pragma once
#include <Arduino.h>

bool lanBegin();
void lanSubmit(const char *telemetry);
char lanCommand();
bool lanHealthy(uint32_t now);

struct LanSetupInfo {
    char ssid[19];
    char password[11];
};

const LanSetupInfo *lanSetupInfo();
const char *lanCameraUrl();
const char *lanDeviceKey();
