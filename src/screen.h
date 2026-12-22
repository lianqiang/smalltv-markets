#pragma once

#include <Adafruit_GFX.h>
#include "market.h"

namespace screen {
enum Ink { Base, White, Muted, Line, Up, Down, UpDim, DownDim, Accent, Warning };
constexpr uint16_t palette[] = {
    0x0862, 0xf7bf, 0x94d5, 0x21a8, 0x3f34, 0xfbad, 0x1269, 0x6188, 0x85ff, 0xfda6
};

extern GFXcanvas8 canvas;
void setupPage(const char *network, const char *password, bool saved);
void pairPage(const char *hostname, const char *fingerprint, uint32_t code);
void market(const Settings &cfg, int index, const Chart &chart, const char *status, bool alert);
}
