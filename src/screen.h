#pragma once

#include <Adafruit_GFX.h>
#include "market.h"

namespace screen {
enum Ink { Base, White, Muted, Line, Up, Down, UpDim, DownDim, Accent, Warning,
           UpTint, DownTint, Grid, Guide };
constexpr uint16_t palette[] = {
    0x0862, 0xf7bf, 0x94d5, 0x21a8, 0x2f35, 0xfb0d, 0x13ac, 0x89a8, 0x85ff, 0xfda6,
    0x09a5, 0x40e5, 0x1926, 0x63d2
};

void readRow(int y, uint16_t *row);
void setupPage(const char *network, const char *password, bool saved);
void pairPage(const char *hostname, const char *fingerprint, uint32_t code);
void market(const Settings &cfg, int index, const Chart &chart, const char *status, bool alert);
}
