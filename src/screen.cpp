#include "screen.h"
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <algorithm>
#include <cstdio>

namespace screen {
GFXcanvas8 canvas(240, 240);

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

static void right(int y, const char *s, Ink ink, const GFXfont *font = nullptr) {
    label(227 - width(s, font), y, s, ink, font);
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
        snprintf(s, 24, "%.*f", precision, p);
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
        return hi == lo ? 143 : 179 - int(72 * ((p - lo) / (hi - lo)) + 0.5f);
    };
    for (int row : {108, 143, 178}) {
        for (int x = 12; x < 228; x += 5) {
            canvas.drawFastHLine(x, row, 2, Line);
        }
    }
    for (int i = 0; i < chart.count; ++i) {
        const Candle &b = chart.bars[i];
        int x = 12 + (2 * i + 1) * 108 / chart.count;
        const bool up = b.close >= b.open;
        const Ink ink = up ? Up : Down;
        int top = y(std::max(b.open, b.close));
        int height = 1 + abs(y(b.open) - y(b.close));
        canvas.drawFastVLine(x, y(b.high), 1 + y(b.low) - y(b.high), ink);
        canvas.fillRect(x - 2, top, 5, height, ink);
        if (peak > 0 && b.volume > 0) {
            int h = 1 + int(16 * (b.volume / peak));
            canvas.fillRect(x - 2, 205 - h, 5, h, up ? UpDim : DownDim);
        }
    }
}

void market(const Settings &cfg, int index, const Chart &chart, const char *status, bool alert) {
    clear();
    const char *symbol = cfg.symbols[index];
    const GFXfont *title = width(symbol, &FreeSansBold12pt7b) > 140 ? &FreeSansBold9pt7b : &FreeSansBold12pt7b;
    label(11, 29, symbol, White, title);
    right(12, cfg.bridge[0] ? "TICKERS.WATCH" : "BINANCE", Accent);
    if (!cfg.bridge[0]) {
        right(24, "USDT PERP", Muted);
    }
    if (chart.count) {
        char s[24];
        price(s, chart.last().close);
        const GFXfont *digits = &FreeSansBold24pt7b;
        if (width(s, digits) > 214) {
            digits = width(s, &FreeSansBold18pt7b) > 214 ? &FreeSansBold12pt7b : &FreeSansBold18pt7b;
        }
        label(10, 72, s, White, digits);
        float change = 100 * (chart.last().close / chart.bars[0].open - 1);
        snprintf(s, sizeof(s), "%+.2f%%", change);
        label(11, 94, s, change >= 0 ? Up : Down, &FreeSansBold9pt7b);
        snprintf(s, sizeof(s), "%u x %s", chart.count, Intervals[cfg.interval]);
        right(84, s, Muted);
        plot(chart);
    } else {
        label(12, 117, status ? status : "Loading...", Muted, &FreeSansBold9pt7b);
        label(12, 144, "Hold top 3s for setup", Accent);
    }
    canvas.drawFastHLine(12, 214, 216, Line);
    if (chart.count && status) {
        label(12, 223, status, Warning);
    } else if (chart.count && alert) {
        char s[32];
        snprintf(s, sizeof(s), "MOVE  %s  %+.2f%%", Intervals[cfg.interval], chart.movement());
        label(12, 223, s, Warning);
    } else if (chart.count) {
        float volume = chart.last().volume;
        const char *units[] = {"", "K", "M", "B", "T"};
        int scale = 0;
        while (volume >= 1000 && scale < 4) {
            volume /= 1000;
            scale++;
        }
        char s[24];
        snprintf(s, sizeof(s), "VOL  %.2f%s", volume, units[scale]);
        label(12, 223, s, Muted);
    }
    for (int i = 0; i < cfg.count; ++i) {
        int x = 228 - (cfg.count - i) * 10;
        canvas.fillRoundRect(x, 225, 7, 4, 2, i == index ? Accent : Line);
    }
}
}
