#pragma once

#include <Arduino.h>
#include <esp_partition.h>
#include "market.h"

void startLan(const Settings &cfg);
bool showLanCode();
bool lanUpdating();

String settingsJson(const Settings &cfg, bool lan = false);
const char *saveSettings(const Settings &current, JsonObjectConst fields);
const esp_partition_t *updateSlot(const String &expected);
