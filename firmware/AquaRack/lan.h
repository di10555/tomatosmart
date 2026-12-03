#pragma once
#include <Arduino.h>

bool lanBegin();
void lanSubmit(const char *telemetry);
char lanCommand();
bool lanHealthy(uint32_t now);
