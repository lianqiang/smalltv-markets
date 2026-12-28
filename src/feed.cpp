#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/x509.h>
#include "market.h"
#include "root.h"

static char delimiter(Stream &stream) {
    char c;
    while (stream.readBytes(&c, 1)) {
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return c;
    }
    return 0;
}

const char *fetchChart(const Settings &cfg, uint8_t index, Chart &out, int &tls) {
    const bool bridge = cfg.bridge[0];
    String symbol(cfg.symbols[index]);
    String period(Intervals[cfg.interval]);
    WiFiClientSecure secure;
    WiFiClient local;
    HTTPClient http;
    http.useHTTP10(true);
    constexpr uint32_t connectMs = 10000;
    http.setConnectTimeout(connectMs);
    http.setTimeout(10000);
    if (bridge) {
        String url = "http://" + String(cfg.bridge) + ":8787/bars?symbol=" + symbol + "&interval=" + period;
        if (!http.begin(local, url)) {
            return "Bridge error";
        }
    } else {
        secure.setCACert(rootCA);
        secure.setHandshakeTimeout(15);
        String url = "https://fapi.binance.com/fapi/v1/klines?symbol=" + symbol +
                     "USDT&interval=" + period + "&limit=" + String(BarCount);
        if (!http.begin(secure, url)) {
            return "TLS error";
        }
    }
    const uint32_t started = millis();
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        if (code == 400 || code == 404) {
            return "Check symbol";
        }
        if (code == 429 || code == 418) {
            return "Rate limited";
        }
        if (bridge) {
            return "Bridge offline";
        }
        if (code == HTTPC_ERROR_CONNECTION_REFUSED) {
            // HTTPClient groups DNS, TCP and TLS failures under this one code.
            char buf[64];
            const int err = secure.lastError(buf, sizeof(buf));
            if (err < -1) tls = err;
            if (err == 0) return "DNS failed";
            if (err == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return "TLS cert failed";
            if (err < -1) return "TLS handshake failed";
            return millis() - started >= connectMs ? "Connect timeout" : "Connect failed";
        }
        if (code == HTTPC_ERROR_READ_TIMEOUT) return "Read timeout";
        if (code == 403) return "HTTP 403";
        if (code == 451) return "HTTP 451";
        if (code >= 500) return "Server error";
        return code < 0 ? "Transfer failed" : "HTTP error";
    }
    // ArduinoJson stops at each row's closing bracket and reuses the same pool.
    Stream &stream = http.getStream();
    if (delimiter(stream) != '[') return "Invalid response";
    StaticJsonDocument<768> row;
    Chart next{};
    const uint32_t periodSeconds = Seconds[cfg.interval];
    const uint32_t now = time(nullptr);
    char separator;
    do {
        if (deserializeJson(row, stream)) return "Invalid response";
        if (!appendBar(row.as<JsonArrayConst>(), bridge, now, periodSeconds, next)) {
            return "Stale or bad data";
        }
        separator = delimiter(stream);
    } while (separator == ',');
    if (separator != ']') return "Invalid response";
    if (next.count < 2 || next.expired(time(nullptr), periodSeconds)) {
        return "Stale or bad data";
    }
    out = next;
    return nullptr;
}
