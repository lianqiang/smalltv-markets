#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "market.h"
#include "root.h"

const char *fetchChart(const Settings &cfg, uint8_t index, Chart &out) {
    const bool bridge = cfg.bridge[0];
    String symbol(cfg.symbols[index]);
    String period(Intervals[cfg.interval]);
    WiFiClientSecure secure;
    WiFiClient local;
    HTTPClient http;
    http.useHTTP10(true);
    http.setConnectTimeout(5000);
    http.setTimeout(6000);
    if (bridge) {
        String url = "http://" + String(cfg.bridge) + ":8787/bars?symbol=" + symbol + "&interval=" + period;
        if (!http.begin(local, url)) {
            return "Bridge error";
        }
    } else {
        secure.setCACert(rootCA);
        secure.setHandshakeTimeout(8);
        String url = "https://fapi.binance.com/fapi/v1/klines?symbol=" + symbol +
                     "USDT&interval=" + period + "&limit=" + String(BarCount);
        if (!http.begin(secure, url)) {
            return "TLS error";
        }
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        if (code == 400 || code == 404) {
            return "Check symbol";
        }
        if (code == 429 || code == 418) {
            return "Rate limited";
        }
        return bridge ? "Bridge offline" : "Feed unavailable";
    }
    DynamicJsonDocument json(18432);
    if (deserializeJson(json, http.getStream())) {
        return "Invalid response";
    }
    if (!parseBars(json.as<JsonArrayConst>(), bridge, time(nullptr), Seconds[cfg.interval], out)) {
        return "Stale or bad data";
    }
    return nullptr;
}
