#pragma once

#include <ArduinoJson.h>

void startDiagnostics();
void recordFeed(const char *error, int tls);
void addDiagnostics(JsonObject out);
