#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include "setup.h"
#include "screen.h"
#include "page.h"

namespace {
Preferences storage;
WebServer server(80);
Settings *saved;
esp_ota_handle_t upload = 0;
const esp_partition_t *target = nullptr;
bool complete = false;
uint32_t started;

bool allowed() {
    return server.hostHeader() == "192.168.4.1" && server.header("X-Setup") == "1";
}

void error(const char *message) {
    server.send(400, "text/plain", message);
}

void restart() {
    server.send(200, "text/plain", "Done. Reconnecting to Wi-Fi.");
    delay(500);
    ESP.restart();
}

void settings() {
    StaticJsonDocument<512> json;
    String symbols;
    for (int i = 0; i < saved->count; i++) {
        if (i) {
            symbols += ", ";
        }
        symbols += saved->symbols[i];
    }
    json["saved"] = bool(saved->ssid[0]);
    json["symbols"] = symbols;
    json["bridge"] = saved->bridge;
    json["interval"] = saved->interval;
    json["alert"] = saved->alert;
    json["brightness"] = saved->brightness;
    json["rotate"] = saved->rotate;
    String body;
    serializeJson(json, body);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", body);
}

bool parseList(String list, Settings &cfg) {
    list.toUpperCase();
    cfg.count = 0;
    for (int pos = 0; cfg.count < MaxSymbols;) {
        int end = list.indexOf(',', pos);
        String item = list.substring(pos, end < 0 ? list.length() : end);
        item.trim();
        if (!validSymbol(item.c_str())) {
            return false;
        }
        for (int i = 0; i < cfg.count; i++) {
            if (item == cfg.symbols[i]) {
                return false;
            }
        }
        item.toCharArray(cfg.symbols[cfg.count++], sizeof(cfg.symbols[0]));
        if (end < 0) {
            return true;
        }
        pos = end + 1;
    }
    return false;
}

bool privateAddress(const String &s) {
    IPAddress ip;
    return ip.fromString(s) && ip.toString() == s &&
           (ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) ||
            (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31));
}

void save() {
    if (!allowed()) {
        return error("Reopen the setup page.");
    }
    Settings cfg = *saved;
    String ssid = server.arg("ssid");
    String password = server.arg("password");
    if (ssid.length() || password.length() || !cfg.ssid[0]) {
        if (!ssid.length() || ssid.length() > 32 || password.length() > 64 ||
            (password.length() && password.length() < 8)) {
            return error("Check the Wi-Fi name and password.");
        }
        memset(cfg.password, 0, sizeof(cfg.password));
        ssid.toCharArray(cfg.ssid, sizeof(cfg.ssid));
        password.toCharArray(cfg.password, sizeof(cfg.password));
    }
    if (!parseList(server.arg("symbols"), cfg)) {
        return error("Use 1 to 8 distinct symbols of 1 to 10 letters or digits.");
    }
    String bridge = server.arg("bridge");
    if (bridge.length() && !privateAddress(bridge)) {
        return error("Use a private IPv4 address for the bridge.");
    }
    bridge.toCharArray(cfg.bridge, sizeof(cfg.bridge));
    int interval = server.arg("interval").toInt();
    int brightness = server.arg("brightness").toInt();
    int rotate = server.arg("rotate").toInt();
    float alert = server.arg("alert").toFloat();
    if (interval < 0 || interval > 2 || brightness < 5 || brightness > 100 ||
        !(rotate == 0 || rotate == 10 || rotate == 30 || rotate == 60) ||
        !isfinite(alert) || alert < 0 || alert > 100) {
        return error("Check the display and alert settings.");
    }
    cfg.interval = interval;
    cfg.brightness = brightness;
    cfg.rotate = rotate;
    cfg.alert = alert;
    if (storage.putBytes("settings-v1", &cfg, sizeof(cfg)) != sizeof(cfg)) {
        return error("Could not write settings.");
    }
    restart();
}

void cancelUpload() {
    if (upload) {
        esp_ota_abort(upload);
    }
    upload = 0;
    complete = false;
}

void receiveImage() {
    if (!allowed()) {
        return;
    }
    HTTPUpload &file = server.upload();
    if (file.status == UPLOAD_FILE_START) {
        cancelUpload();
        target = esp_ota_get_next_update_partition(nullptr);
        if (file.name != "firmware" || !file.filename.endsWith(".bin") ||
            file.filename.endsWith(".factory.bin") || !target || target->size != 0x220000 ||
            (target->address != 0x10000 && target->address != 0x230000)) {
            return;
        }
        if (esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &upload) != ESP_OK) {
            upload = 0;
        }
    } else if (file.status == UPLOAD_FILE_WRITE && upload) {
        if (esp_ota_write(upload, file.buf, file.currentSize) != ESP_OK) {
            cancelUpload();
        }
    } else if (file.status == UPLOAD_FILE_END && upload) {
        complete = esp_ota_end(upload) == ESP_OK;
        upload = 0;
    } else if (file.status == UPLOAD_FILE_ABORTED) {
        cancelUpload();
    }
}

void install() {
    if (!allowed() || !complete || esp_ota_set_boot_partition(target) != ESP_OK) {
        cancelUpload();
        return error("Update rejected. Check the PRO app image and partition layout.");
    }
    restart();
}
}

bool loadSettings(Settings &cfg) {
    if (!storage.begin("markets", false)) {
        return false;
    }
    bool requested = storage.getBool("setup", false);
    if (requested) {
        storage.remove("setup");
    }
    Settings loaded;
    if (storage.getBytesLength("settings-v1") == sizeof(loaded) &&
        storage.getBytes("settings-v1", &loaded, sizeof(loaded)) == sizeof(loaded) &&
        loaded.count > 0 && loaded.count <= MaxSymbols && loaded.interval < 3) {
        cfg = loaded;
    }
    return !requested && cfg.ssid[0];
}

void requestSetup() {
    storage.putBool("setup", true);
    ESP.restart();
}

void startSetup(Settings &cfg) {
    saved = &cfg;
    WiFi.mode(WIFI_AP);
    char name[20], pass[13];
    snprintf(name, sizeof(name), "Markets-%04X", unsigned(ESP.getEfuseMac() >> 32));
    const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for (int i = 0; i < 12; i++) {
        pass[i] = alphabet[esp_random() % 32];
    }
    pass[12] = 0;
    if (!WiFi.softAP(name, pass, 1, false, 1)) {
        delay(2000);
        ESP.restart();
    }
    screen::setupPage(name, pass, cfg.ssid[0]);
    const char *headers[] = {"X-Setup"};
    server.collectHeaders(headers, 1);
    server.on("/", HTTP_GET, []() {
        server.sendHeader("X-Frame-Options", "DENY");
        server.send_P(200, "text/html; charset=utf-8", settingsPage);
    });
    server.on("/settings", HTTP_GET, settings);
    server.on("/save", HTTP_POST, save);
    server.on("/update", HTTP_POST, install, receiveImage);
    server.begin();
    started = millis();
}

void serveSetup() {
    server.handleClient();
    if (saved->ssid[0] && millis() - started > 300000 && !upload) {
        ESP.restart();
    }
}
