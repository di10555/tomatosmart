#pragma once
#include <Arduino.h>

void hmiBegin();
void hmiUpdate();
void hmiDraw(bool levelsValid, float upper, float lower, int pump, bool air, int mode, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1);
