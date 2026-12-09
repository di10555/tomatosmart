#pragma once

#include "lan.h"
#include "network_config.h"

bool readSavedNetwork(NetworkConfig &config);
bool openSetupPortal(const NetworkConfig &config, const LanSetupInfo &info);
void closeSetupPortal();
void handleSetupPortal(const char *reason);
bool setupSaving();
