#pragma once
#include <Arduino.h>

void hmiBegin();
void hmiDraw(bool levelsValid, float upper, float lower, int pump, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1);
