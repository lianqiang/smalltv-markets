#include "screen.h"
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <algorithm>
#include <cstdio>

namespace screen {
// Two palette indices per byte leave room for simultaneous HTTPS connections.
static_assert(sizeof(palette) / sizeof(palette[0]) <= 16, "Palette exceeds 4 bits");
class Canvas : public Adafruit_GFX {
public:
    Canvas() : Adafruit_GFX(240, 240) {}
    uint8_t pixels[240][120];

    void drawPixel(int16_t x, int16_t y, uint16_t color) override {
        if (x < 0 || x >= 240 || y < 0 || y >= 240) return;
        uint8_t &pair = pixels[y][x / 2];
        pair = (x & 1) ? (pair & 0xf0) | color : (pair & 0x0f) | (color << 4);
    }

    void fillScreen(uint16_t color) override {
        memset(pixels, (color << 4) | color, sizeof(pixels));
    }
};
static Canvas canvas;

void readRow(int y, uint16_t *row) {
    for (uint8_t pair : canvas.pixels[y]) {
        *row++ = palette[pair >> 4];
        *row++ = palette[pair & 0x0f];
    }
}

static int width(const char *s, const GFXfont *font) {
    canvas.setFont(font);
    int16_t x, y;
    uint16_t w, h;
    canvas.getTextBounds(s, 0, 0, &x, &y, &w, &h);
    return w;
}

static void label(int x, int y, const char *s, Ink ink, const GFXfont *font = nullptr) {
    canvas.setFont(font);
    canvas.setTextColor(ink);
    canvas.setCursor(x, y);
    canvas.print(s);
}

static void clear() {
    canvas.setTextWrap(false);
    canvas.fillScreen(Base);
}

void setupPage(const char *network, const char *password, bool saved) {
    clear();
    label(12, 17, "SMALLTV   /   MARKETS", Accent);
    label(11, 57, "Wi-Fi setup", White, &FreeSansBold12pt7b);
    label(12, 78, "1   JOIN THIS NETWORK", Muted);
    label(11, 108, network, White, &FreeSansBold9pt7b);
    label(12, 128, "2   PASSWORD", Muted);
    label(11, 156, password, Accent, &FreeSansBold9pt7b);
    label(12, 176, "3   OPEN IN YOUR BROWSER", Muted);
    label(11, 204, "http://192.168.4.1", White, &FreeSansBold9pt7b);
    if (saved) {
        label(12, 223, "Returns to markets after 5 min", Muted);
    }
}

void pairPage(const char *hostname, const char *fingerprint, uint32_t code) {
    clear();
    label(12, 15, "SMALLTV   /   PAIR BROWSER", Accent);
    label(12, 38, hostname, White);
    char text[33];
    snprintf(text, sizeof(text), "%06u", unsigned(code));
    label(11, 96, text, White, &FreeSansBold24pt7b);
    label(12, 112, "One-time code   /   90 seconds", Accent);
    canvas.drawFastHLine(12, 139, 216, Line);
    label(12, 155, "CERTIFICATE SHA-256", Muted);
    snprintf(text, sizeof(text), "%.32s", fingerprint);
    label(12, 177, text, White);
    label(12, 191, fingerprint + 32, White);
    label(12, 218, "Only enter on your own device.", Muted);
}

static void price(char *s, float p) {
    int precision = p >= 10000 ? 1 : p >= 1 ? 2 : p >= 0.01 ? 4 : 6;
    if (p >= 10000000 || p < 0.00001f) {
        snprintf(s, 24, "%.3g", p);
    } else {
        int len = snprintf(s, 24, "%.*f", precision, p);
        int decimal = len - precision - 1;
        for (int i = decimal - 3; i > 0; i -= 3) {
            memmove(s + i + 1, s + i, strlen(s + i) + 1);
            s[i] = ',';
        }
    }
}

static int changeBadge(const Chart &chart) {
    float change = 100 * (chart.last().close / chart.bars[0].open - 1);
    char text[24];
    snprintf(text, sizeof(text), fabsf(change) < 10000 ? "%.2f%%" : "%.2g%%", fabsf(change));
    bool flat = !strcmp(text, "0.00%");
    bool up = change > 0;
    Ink ink = flat ? White : up ? Up : Down;
    int x = 230 - width(text, &FreeSansBold12pt7b) - 39;
    canvas.fillRoundRect(x, 9, 230 - x, 33, 7, flat ? Line : up ? UpTint : DownTint);
    if (flat) {
        canvas.fillRect(x + 9, 22, 13, 3, ink);
        canvas.fillRect(x + 9, 28, 13, 3, ink);
    } else {
        int start = up ? 31 : 19;
        int end = up ? 19 : 31;
        for (int i = 0; i < 3; ++i) {
            canvas.drawLine(x + 9 + i, start, x + 21 + i, end, ink);
        }
        canvas.fillRect(x + 12, up ? 19 : 29, 12, 3, ink);
        canvas.fillRect(x + 21, 19, 3, 13, ink);
    }
    label(x + 29, 34, text, ink, &FreeSansBold12pt7b);
    return x;
}

static void heading(const char *symbol, const Chart &chart) {
    int room = chart.count ? changeBadge(chart) - 16 : 218;
    if (width(symbol, &FreeSansBold18pt7b) <= room) {
        label(8, 38, symbol, White, &FreeSansBold18pt7b);
    } else if (width(symbol, &FreeSansBold12pt7b) <= room) {
        label(9, 34, symbol, White, &FreeSansBold12pt7b);
    } else if (width(symbol, &FreeSansBold9pt7b) <= room) {
        label(9, 31, symbol, White, &FreeSansBold9pt7b);
    } else {
        label(10, 22, symbol, White);
    }
}

static void plot(const Chart &chart) {
    float hi = chart.bars[0].high, lo = chart.bars[0].low, peak = 0;
    for (int i = 0; i < chart.count; ++i) {
        const Candle &b = chart.bars[i];
        hi = std::max(hi, b.high);
        lo = std::min(lo, b.low);
        peak = std::max(peak, b.volume);
    }
    auto y = [hi, lo](float p) {
        return hi == lo ? 138 : 178 - int(80 * ((p - lo) / (hi - lo)) + 0.5f);
    };
    for (int row : {98, 138, 178}) {
        canvas.drawFastHLine(9, row, 222, Grid);
    }
    for (int col : {64, 120, 176}) {
        canvas.drawFastVLine(col, 98, 81, Grid);
    }
    int last = y(chart.last().close);
    for (int col = 9; col < 230; col += 6) {
        canvas.drawFastHLine(col, last, 3, Guide);
    }
    for (int i = 0; i < chart.count; ++i) {
        const Candle &b = chart.bars[i];
        const bool up = b.close >= b.open;
        const Ink ink = b.open == b.close ? Muted : up ? Up : Down;
        int top = y(std::max(b.open, b.close));
        int height = 1 + abs(y(b.open) - y(b.close));
        int col = 8 + (2 * i + 1) * 112 / chart.count;
        canvas.drawFastVLine(col, y(b.high), 1 + y(b.low) - y(b.high), ink);
        canvas.fillRect(col - 2, top, 5, height, ink);
        if (peak > 0 && b.volume > 0) {
            int h = 1 + int(19 * (b.volume / peak));
            canvas.fillRect(col - 2, 205 - h, 5, h, b.open == b.close ? Guide : up ? UpDim : DownDim);
        }
    }
}

static void footer(const Settings &cfg, int index, const Chart &chart, const char *status, bool alert) {
    if (chart.count && (status || alert)) {
        char text[32];
        if (!status) {
            float move = chart.movement();
            snprintf(text, sizeof(text), fabsf(move) < 10000 ? "MOVE %s %+.2f%%" : "MOVE %s %+.3g%%",
                     Intervals[cfg.interval], move);
            status = text;
        }
        canvas.fillRoundRect(9, 211, 222, 24, 5, Warning);
        label((240 - width(status, &FreeSansBold9pt7b)) / 2, 229, status, Base, &FreeSansBold9pt7b);
        return;
    }

    if (chart.count) {
        char text[16];
        snprintf(text, sizeof(text), "%u x %s", chart.count, Intervals[cfg.interval]);
        label(9, 229, text, Accent, &FreeSansBold9pt7b);
    }
    if (cfg.count > 1) {
        for (int i = 0; i < cfg.count; ++i) {
            int x = 234 - (cfg.count - i) * 16;
            canvas.fillRoundRect(x, 220, 12, 6, 2, i == index ? White : Line);
        }
    }
}

void market(const Settings &cfg, int index, const Chart &chart, const char *status, bool alert) {
    clear();
    heading(cfg.symbols[index], chart);
    if (chart.count) {
        char s[24];
        price(s, chart.last().close);
        const GFXfont *digits = &FreeSansBold24pt7b;
        if (width(s, digits) > 216) {
            digits = width(s, &FreeSansBold18pt7b) > 216 ? &FreeSansBold12pt7b : &FreeSansBold18pt7b;
        }
        label(8, 84, s, status ? Muted : White, digits);
        plot(chart);
    } else {
        const char *message = status ? status : "Loading...";
        int x = 108;
        Ink ink = status ? Warning : Accent;
        for (int y : {75, 68, 71}) {
            canvas.drawFastVLine(x, y - 6, 26, ink);
            canvas.fillRect(x - 3, y, 7, 14, ink);
            x += 12;
        }
        int left = (240 - width(message, &FreeSansBold9pt7b)) / 2;
        label(left, 126, message, status ? Warning : White, &FreeSansBold9pt7b);
        if (status) {
            const char *hint = "Hold top 3s for setup";
            label((240 - width(hint, &FreeSansBold9pt7b)) / 2, 156, hint, Muted, &FreeSansBold9pt7b);
        }
    }
    footer(cfg, index, chart, status, alert);
}
}
