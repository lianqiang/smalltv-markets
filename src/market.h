#pragma once

#include <ArduinoJson.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>

constexpr int MaxSymbols = 8;
constexpr int BarCount = 32;
constexpr const char *Intervals[] = {"15m", "1h", "4h"};
constexpr uint32_t Seconds[] = {900, 3600, 14400};

struct Settings {
    char ssid[33] = "";
    char password[65] = "";
    char symbols[MaxSymbols][11] = {"BTC", "ETH", "TSLA", "XAU"};
    char bridge[16] = "";
    uint8_t count = 4;
    uint8_t interval = 1;
    uint8_t brightness = 70;
    uint8_t rotate = 0;
    float alert = 2;
};

struct Candle {
    float open, high, low, close, volume;
};

struct Chart {
    Candle bars[BarCount];
    uint32_t start;
    uint8_t count;

    const Candle &last() const {
        return bars[count - 1];
    }

    float movement() const {
        return 100 * (last().close / last().open - 1);
    }

    bool expired(uint32_t now, uint32_t period) const {
        return !count || now >= start + period + 120;
    }
};

inline bool validSymbol(const char *symbol) {
    size_t n = strlen(symbol);
    if (!n || n > 10) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = symbol[i];
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) {
            return false;
        }
    }
    return true;
}

inline bool readNumber(JsonVariantConst field, float &value) {
    if (const char *text = field.as<const char *>()) {
        char *end;
        value = strtof(text, &end);
        if (end == text || *end) {
            return false;
        }
    } else if (field.is<float>()) {
        value = field.as<float>();
    } else {
        return false;
    }
    return std::isfinite(value);
}

// Binance sends quote volume at index 7. The bridge returns it at index 5.
inline bool parseBars(JsonArrayConst rows, bool bridge, uint32_t now, uint32_t period, Chart &out) {
    out.count = 0;
    if (rows.size() < 2 || rows.size() > BarCount) {
        return false;
    }
    Chart next{};
    for (JsonArrayConst row : rows) {
        const int volumeIndex = bridge ? 5 : 7;
        if (row.size() <= size_t(volumeIndex) || !row[0].is<uint64_t>()) {
            return false;
        }
        const uint64_t ms = row[0].as<uint64_t>();
        if (!ms || ms > uint64_t(now + 60) * 1000 || ms % 1000) {
            return false;
        }
        const uint32_t start = ms / 1000;
        if (next.count && start != next.start + period) {
            return false;
        }
        Candle b;
        if (!readNumber(row[1], b.open) || !readNumber(row[2], b.high) || !readNumber(row[3], b.low) ||
            !readNumber(row[4], b.close) || !readNumber(row[volumeIndex], b.volume)) {
            return false;
        }
        if (b.low <= 0 || b.low > b.open || b.low > b.close ||
            b.high < b.open || b.high < b.close || b.volume < 0) {
            return false;
        }
        next.bars[next.count++] = b;
        next.start = start;
    }
    if (next.expired(now, period)) {
        return false;
    }
    out = next;
    return true;
}
