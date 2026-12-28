#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include "diagnostics.h"

namespace {
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct Events {
    int64_t allocAt, disconnectedAt, errorAt, okAt;
    uint32_t failed, bytes, disconnects;
    int reason, rssi;
    uint32_t ok, errors;
    const char *error;
    int tls, errorRssi;
} events{};

// This hook can run in an ISR. Never allocate or log from it.
void IRAM_ATTR allocationFailed(size_t size, uint32_t, const char *) {
    portENTER_CRITICAL_SAFE(&mux);
    ++events.failed;
    events.bytes = size;
    events.allocAt = esp_timer_get_time();
    portEXIT_CRITICAL_SAFE(&mux);
}

void disconnected(arduino_event_t *event) {
    const auto &link = event->event_info.wifi_sta_disconnected;
    portENTER_CRITICAL_SAFE(&mux);
    ++events.disconnects;
    events.reason = link.reason;
    events.rssi = link.rssi;
    events.disconnectedAt = esp_timer_get_time();
    portEXIT_CRITICAL_SAFE(&mux);
}
}

void startDiagnostics() {
    heap_caps_register_failed_alloc_callback(allocationFailed);
    WiFi.onEvent(disconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
}

void recordFeed(const char *error, int tls) {
    int rssi = error ? WiFi.RSSI() : 0;
    portENTER_CRITICAL_SAFE(&mux);
    if (error) {
        ++events.errors;
        events.error = error;  // fetchChart returns string literals.
        events.tls = tls;
        events.errorRssi = rssi;
        events.errorAt = esp_timer_get_time();
    } else {
        ++events.ok;
        events.okAt = esp_timer_get_time();
    }
    portEXIT_CRITICAL_SAFE(&mux);
}

void addDiagnostics(JsonObject out) {
    portENTER_CRITICAL_SAFE(&mux);
    Events e = events;
    portEXIT_CRITICAL_SAFE(&mux);
    const int64_t now = esp_timer_get_time();
    auto age = [now](int64_t timestamp) { return uint32_t((now - timestamp) / 1000000); };
    out["uptime"] = age(0);
    out["min"] = ESP.getMinFreeHeap();
    out["largest"] = ESP.getMaxAllocHeap();
    out["failed"] = e.failed;
    if (e.failed) {
        out["bytes"] = e.bytes;
        out["allocAge"] = age(e.allocAt);
    }
    out["disconnects"] = e.disconnects;
    if (e.disconnects) {
        out["reason"] = e.reason;
        out["rssi"] = e.rssi;
        out["disconnectAge"] = age(e.disconnectedAt);
    }
    out["ok"] = e.ok;
    if (e.ok) out["okAge"] = age(e.okAt);
    out["errors"] = e.errors;
    if (e.errors) {
        out["error"] = e.error;
        out["tls"] = e.tls;
        out["errorRssi"] = e.errorRssi;
        out["errorAge"] = age(e.errorAt);
    }
}
