#pragma once
#include <Arduino.h>

void hmiBegin();
void hmiDraw(bool levelsValid, float upper, float lower, int pump, int fault, bool online);
