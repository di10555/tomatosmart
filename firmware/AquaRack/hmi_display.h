#pragma once
#include <Arduino.h>

void hmiBegin();
void hmiUpdate();
struct LanSetupInfo;
void hmiShowSetup(const LanSetupInfo *info);
struct HmiControls {
    bool permitted;
    bool online;
    bool levelsValid;
    bool lowerWet;
    bool upperWet;
    bool air;
    int fault;
    bool timedCirculation;
};
char hmiReadAction(uint32_t now, HmiControls controls);
void hmiDraw(bool levelsValid, float upper, float lower, int pump, bool air, int mode, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1);
