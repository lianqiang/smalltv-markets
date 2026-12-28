#include <Arduino.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509.h>
#include "diagnostics.h"
#include "lan.h"
#include "screen.h"
#include "setup.h"

const char *fetchChart(const Settings &cfg, uint8_t index, Chart &out, int &tls);

namespace {
constexpr int Touch = 32;
constexpr int Backlight = 25;
Adafruit_ST7789 display(-1, 2, 4);
Settings cfg;
bool setupMode;
bool dirty = true;
uint8_t current;
uint32_t shownAt;
uint32_t lastReconnect;
float baseline;

struct Quote {
    Chart chart;
    const char *error;
    uint32_t updated;
    uint32_t alerted;
};
Quote quotes[MaxSymbols];

struct Result {
    uint8_t index;
    Chart chart;
    const char *error;
    int tls;
};
QueueHandle_t requests, results;

void flushScreen() {
    uint16_t row[240];
    display.startWrite();
    display.setAddrWindow(0, 0, 240, 240);
    for (int y = 0; y < 240; ++y) {
        screen::readRow(y, row);
        display.writePixels(row, 240);
    }
    display.endWrite();
}

void fetchTask(void *) {
    while (WiFi.status() != WL_CONNECTED) {
        delay(100);
    }
    startLan(cfg);
    uint8_t index;
    while (true) {
        if (xQueueReceive(requests, &index, portMAX_DELAY)) {
            Result result{};
            result.index = index;
            result.error = fetchChart(cfg, index, result.chart, result.tls);
            recordFeed(result.error, result.tls);
            xQueueSend(results, &result, portMAX_DELAY);
        }
    }
}

void selectSymbol(int index, uint32_t now) {
    current = index % cfg.count;
    shownAt = now;
    dirty = true;
}

void touch(uint32_t now) {
    static uint32_t pressed;
    static int samples;
    int value = touchRead(Touch);
    if (value < baseline * 0.82f) {
        if (samples < 3 && ++samples == 3) {
            pressed = now;
        }
        if (pressed && now - pressed >= 3000) {
            requestSetup();
        }
    } else {
        if (pressed && now - pressed >= 50) {
            selectSymbol(current + 1, now);
        }
        samples = 0;
        pressed = 0;
        baseline += (value - baseline) * 0.01f;
    }
}

bool alarm(const Chart &chart) {
    return cfg.alert > 0 && chart.count && fabsf(chart.movement()) >= cfg.alert;
}

void poll(uint32_t now, bool ready) {
    static bool busy;
    static bool retrying;
    static uint8_t next;
    static uint8_t timeouts;
    static uint32_t lastRequest, pause;
    Result result;
    if (xQueueReceive(results, &result, 0)) {
        busy = false;
        bool timeout = ready && result.error &&
            (!strcmp(result.error, "Connect timeout") || !strcmp(result.error, "Read timeout"));
        timeouts = timeout ? timeouts + 1 : 0;
        bool allocationFailed = result.tls == MBEDTLS_ERR_SSL_ALLOC_FAILED ||
                                result.tls == MBEDTLS_ERR_X509_ALLOC_FAILED;
        if (!retrying && (timeouts == 1 || (ready && allocationFailed))) {
            // Retry this symbol once without changing its last successful update time.
            retrying = true;
            next = result.index;
            return;
        }
        retrying = false;
        Quote &q = quotes[result.index];
        q.error = result.error;
        if (!q.error) {
            q.chart = result.chart;
            q.updated = now;
            if (alarm(q.chart) && q.alerted != q.chart.start) {
                q.alerted = q.chart.start;
                selectSymbol(result.index, now);
            }
        } else if (!strcmp(q.error, "Rate limited")) {
            pause = 120000;
            lastRequest = now;
        }
        dirty |= result.index == current;
        // A station can stay associated even when replies no longer get through.
        if (timeouts == 3) {
            timeouts = 0;
            lastReconnect = lastRequest = now;
            WiFi.reconnect();
            return;
        }
    }
    if (!ready || busy || now - lastRequest < pause) {
        return;
    }
    uint8_t index = next;
    next = (next + 1) % cfg.count;
    busy = xQueueSend(requests, &index, 0);
    lastRequest = now;
    pause = cfg.bridge[0] ? 30000 : 5000;
}

const char *connection(uint32_t now) {
    static bool joined;
    if (WiFi.status() != WL_CONNECTED) {
        if (!joined && now > 90000) {
            requestSetup();
        }
        if (now - lastReconnect > 15000) {
            WiFi.reconnect();
            lastReconnect = now;
        }
        return joined ? "Wi-Fi offline" : "Joining Wi-Fi";
    }
    joined = true;
    if (time(nullptr) < 1700000000) {
        return "Syncing time";
    }
    return nullptr;
}
}

void setup() {
    WiFi.persistent(false);
    setupMode = !loadSettings(cfg);
    pinMode(Backlight, OUTPUT);
    digitalWrite(Backlight, HIGH);
    display.init(240, 240, SPI_MODE3);
    display.setRotation(2);
    display.setSPISpeed(40000000);
    ledcSetup(0, 5000, 8);
    ledcAttachPin(Backlight, 0);
    ledcWrite(0, 255 - (setupMode ? 180 : cfg.brightness * 255 / 100));
    if (setupMode) {
        startSetup(cfg);
        flushScreen();
        return;
    }
    for (int i = 0; i < 24; ++i) {
        baseline += touchRead(Touch) / 24.0f;
        delay(10);
    }
    startDiagnostics();
    // Keep the radio awake for replies during TLS handshakes.
    WiFi.setSleep(false);
    WiFi.mode(WIFI_STA);
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setAutoReconnect(true);
    WiFi.begin(cfg.ssid, cfg.password);
    configTime(0, 0, "time.cloudflare.com", "pool.ntp.org", "time.google.com");
    requests = xQueueCreate(1, sizeof(uint8_t));
    results = xQueueCreate(1, sizeof(Result));
    if (!requests || !results || xTaskCreate(fetchTask, "market", 12288, nullptr, 1, nullptr) != pdPASS) {
        requestSetup();
    }
}

void loop() {
    if (setupMode) {
        serveSetup();
        delay(2);
        return;
    }
    if (lanUpdating()) {
        delay(20);
        return;
    }
    uint32_t now = millis();
    touch(now);
    if (cfg.rotate && now - shownAt >= cfg.rotate * 1000U) {
        selectSymbol(current + 1, now);
    }
    const char *state = connection(now);
    poll(now, !state);
    static bool pairing;
    if (showLanCode()) {
        if (!pairing) flushScreen();
        pairing = true;
        delay(20);
        return;
    }
    if (pairing) {
        pairing = false;
        dirty = true;
    }
    const Quote &q = quotes[current];
    if (!state) {
        state = q.error;
    }
    if (q.chart.count && (q.chart.expired(time(nullptr), Seconds[cfg.interval]) ||
        now - q.updated > (cfg.bridge[0] ? 300000U : 90000U))) {
        state = "STALE";
    }
    static const char *previous;
    if (dirty || previous != state) {
        screen::market(cfg, current, q.chart, state, alarm(q.chart));
        flushScreen();
        previous = state;
        dirty = false;
    }
    delay(20);
}
