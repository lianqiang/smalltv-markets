#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_wifi.h>
#include <algorithm>
#include "diagnostics.h"
#include "setup.h"
#include "lan.h"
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

void restart(const char *message = "Done. Reconnecting to Wi-Fi.") {
    server.send(200, "text/plain", message);
    delay(500);
    ESP.restart();
}

const esp_partition_t *otherSlot() {
    const auto *running = esp_ota_get_running_partition();
    const auto *other = esp_ota_get_next_update_partition(nullptr);
    auto valid = [](const esp_partition_t *p) {
        return p && p->type == ESP_PARTITION_TYPE_APP && p->size == 0x220000 &&
               ((p->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 && p->address == 0x10000) ||
                (p->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 && p->address == 0x230000));
    };
    return valid(running) && valid(other) && running->address != other->address ? other : nullptr;
}

struct StockImage {
    const char *version;
    size_t bytes;
    const char *digest;
};

const StockImage *stockImage(const esp_partition_t *slot) {
    // ESP-IDF verifies the embedded app digest, which excludes the 32-byte trailer.
    static constexpr StockImage releases[] = {
        {"V3.4.88EN", 2057888, "42caaac0b4ea27eebd15f93bd447945b92d1f598f750109d597ee6702875ba7b"},
        {"V3.4.82EN", 1961328, "082e0c8efa8eaf0547953c85784fec89c108e662fc6acbadd8fe2f9ea4ffe7f0"},
        {"V3.4.80EN", 1936192, "10cd6a1f02f5e6f43e3b21d15d6ab1ce2d42e0193b74c73d3c7ccb2ec9d7ecc7"},
    };
    uint8_t digest[32];
    if (!slot || esp_partition_get_sha256(slot, digest) != ESP_OK) {
        return nullptr;
    }
    char hex[65];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    }
    for (const auto &release : releases) {
        if (release.bytes <= slot->size && !strcmp(hex, release.digest)) {
            return &release;
        }
    }
    return nullptr;
}

const StockImage *requestedStock(const esp_partition_t *slot) {
    const auto *stock = allowed() && !upload ? stockImage(slot) : nullptr;
    return stock && server.arg("version") == stock->version ? stock : nullptr;
}

void backupStock() {
    const auto *slot = otherSlot();
    const auto *stock = requestedStock(slot);
    if (!stock) {
        return error("No matching stock image. Reload setup.");
    }
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Disposition", String("attachment; filename=FW_SmallTV-PRO_") + stock->version + ".bin");
    server.setContentLength(stock->bytes);
    server.send(200, "application/octet-stream", "");
    WiFiClient client = server.client();
    uint8_t buf[1460];
    for (size_t offset = 0; offset < stock->bytes;) {
        size_t n = std::min(sizeof(buf), stock->bytes - offset);
        if (esp_partition_read(slot, offset, buf, n) != ESP_OK || client.write(buf, n) != n) {
            client.stop();
            return;
        }
        offset += n;
    }
    started = millis();
}

void restoreStock() {
    const auto *slot = otherSlot();
    if (!requestedStock(slot)) {
        return error("No matching stock image. Reload setup.");
    }
    if (esp_ota_set_boot_partition(slot) != ESP_OK) {
        return error("Could not select stock firmware. The display has not restarted.");
    }
    restart("Restarting into GeekMagic firmware.");
}

}

String settingsJson(const Settings &cfg, bool lan) {
    StaticJsonDocument<1280> json;
    String symbols;
    for (int i = 0; i < cfg.count; i++) {
        if (i) {
            symbols += ", ";
        }
        symbols += cfg.symbols[i];
    }
    json["saved"] = bool(cfg.ssid[0]);
    json["symbols"] = symbols;
    json["bridge"] = cfg.bridge;
    json["interval"] = cfg.interval;
    json["alert"] = cfg.alert;
    json["brightness"] = cfg.brightness;
    json["rotate"] = cfg.rotate;
    if (lan) addDiagnostics(json.createNestedObject("diag"));
    wifi_ap_record_t ap{};
    if (lan && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        const auto *mac = ap.bssid;
        char bssid[18];
        snprintf(bssid, sizeof(bssid), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        auto wifi = json.createNestedObject("wifi");
        wifi["rssi"] = ap.rssi;
        wifi["channel"] = ap.primary;
        wifi["bssid"] = bssid;
    }
    if (const auto *stock = stockImage(otherSlot())) {
        json["stock"] = stock->version;
        json["stockBytes"] = stock->bytes;
    }
    String body;
    serializeJson(json, body);
    return body;
}

namespace {
void settings() {
    String body = settingsJson(*saved);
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

}

const char *saveSettings(const Settings &current, JsonObjectConst fields) {
    auto field = [&](const char *name) { return String(fields[name] | ""); };
    for (const char *name : {"symbols", "interval", "brightness", "rotate", "alert"}) {
        if (!fields[name].is<const char *>() || !fields[name].as<const char *>()[0]) {
            return "Incomplete settings.";
        }
    }
    for (const char *name : {"interval", "brightness", "rotate", "alert"}) {
        const char *text = fields[name];
        char *end;
        double value = strtod(text, &end);
        if (*end || !isfinite(value) || value < 0 || value > 100 ||
            (strcmp(name, "alert") && strspn(text, "0123456789") != strlen(text))) {
            return "Check the display and alert settings.";
        }
    }
    Settings cfg = current;
    String ssid = field("ssid");
    String password = field("password");
    if (ssid.length() || password.length() || !cfg.ssid[0]) {
        if (!ssid.length() || ssid.length() > 32 || password.length() > 64 ||
            (password.length() && password.length() < 8)) {
            return "Check the Wi-Fi name and password.";
        }
        memset(cfg.password, 0, sizeof(cfg.password));
        ssid.toCharArray(cfg.ssid, sizeof(cfg.ssid));
        password.toCharArray(cfg.password, sizeof(cfg.password));
    }
    if (!parseList(field("symbols"), cfg)) {
        return "Use 1 to 8 distinct symbols of 1 to 10 letters or digits.";
    }
    String bridge = field("bridge");
    if (bridge.length() && !privateAddress(bridge)) {
        return "Use a private IPv4 address for the bridge.";
    }
    bridge.toCharArray(cfg.bridge, sizeof(cfg.bridge));
    int interval = field("interval").toInt();
    int brightness = field("brightness").toInt();
    int rotate = field("rotate").toInt();
    float alert = field("alert").toFloat();
    if (interval < 0 || interval > 2 || brightness < 5 || brightness > 100 ||
        !(rotate == 0 || rotate == 10 || rotate == 30 || rotate == 60) ||
        !isfinite(alert) || alert < 0 || alert > 100) {
        return "Check the display and alert settings.";
    }
    cfg.interval = interval;
    cfg.brightness = brightness;
    cfg.rotate = rotate;
    cfg.alert = alert;
    if (storage.putBytes("settings-v1", &cfg, sizeof(cfg)) != sizeof(cfg)) {
        return "Could not write settings.";
    }
    return nullptr;
}

const esp_partition_t *updateSlot(const String &expected) {
    const auto *slot = otherSlot();
    const auto *stock = stockImage(slot);
    return expected == (stock ? stock->version : "unverified") ? slot : nullptr;
}

namespace {
void save() {
    if (!allowed()) {
        return error("Reopen the setup page.");
    }
    StaticJsonDocument<768> fields;
    for (const char *name : {"ssid", "password", "symbols", "bridge", "interval", "brightness", "rotate", "alert"}) {
        fields[name] = server.arg(name);
    }
    if (fields.overflowed()) {
        return error("Settings too long.");
    }
    if (const char *message = saveSettings(*saved, fields.as<JsonObjectConst>())) {
        return error(message);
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
        target = updateSlot(server.header("X-Replace-Slot"));
        if (file.name != "firmware" || !file.filename.endsWith(".bin") ||
            file.filename.endsWith(".factory.bin") || !target) {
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
        return error("Update failed. Recheck the other slot before retrying.");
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
    char name[20], pass[9];
    snprintf(name, sizeof(name), "Markets-%04X", unsigned(ESP.getEfuseMac() >> 32));
    constexpr uint32_t codes = 100000000;
    uint32_t value;
    do {
        value = esp_random();
    } while (value >= UINT32_MAX - UINT32_MAX % codes);
    snprintf(pass, sizeof(pass), "%08u", unsigned(value % codes));
    if (!WiFi.softAP(name, pass, 1, false, 1)) {
        delay(2000);
        ESP.restart();
    }
    screen::setupPage(name, pass, cfg.ssid[0]);
    const char *headers[] = {"X-Setup", "X-Replace-Slot"};
    server.collectHeaders(headers, 2);
    server.on("/", HTTP_GET, []() {
        server.sendHeader("X-Frame-Options", "DENY");
        server.send_P(200, "text/html; charset=utf-8", settingsPage);
    });
    server.on("/settings", HTTP_GET, settings);
    server.on("/stock.bin", HTTP_GET, backupStock);
    server.on("/restore", HTTP_POST, restoreStock);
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
