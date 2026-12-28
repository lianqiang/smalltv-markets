#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <atomic>
#include <esp_https_server.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <lwip/sockets.h>
#include <mbedtls/sha256.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include "identity.h"
#include "lan.h"
#include "page.h"
#include "screen.h"

namespace {
Preferences store;
const Settings *settings;
String hostname;
char fingerprint[65];
std::atomic<bool> updating{false};
std::atomic<uint32_t> code{0}, issued{0};
constexpr uint32_t Lifetime = 90;
constexpr char Cookie[] = "__Host-markets=";

void hex(char *out, const uint8_t *bytes, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        snprintf(out + i * 2, 3, "%02x", bytes[i]);
    }
}

String header(httpd_req_t *r, const char *name) {
    char value[192];
    return httpd_req_get_hdr_value_str(r, name, value, sizeof(value)) == ESP_OK ? String(value) : String();
}

uint32_t localPeer(httpd_req_t *r) {
    sockaddr_storage address{};
    socklen_t len = sizeof(address);
    if (getpeername(httpd_req_to_sockfd(r), (sockaddr *)&address, &len)) return 0;
    uint32_t peer;
    if (address.ss_family == AF_INET) {
        peer = ((sockaddr_in *)&address)->sin_addr.s_addr;
    } else if (address.ss_family == AF_INET6) {
        const uint8_t *bytes = ((sockaddr_in6 *)&address)->sin6_addr.s6_addr;
        static const uint8_t mapped[12] = {0,0,0,0,0,0,0,0,0,0,255,255};
        if (memcmp(bytes, mapped, sizeof(mapped))) return 0;
        memcpy(&peer, bytes + 12, 4);
    } else {
        return 0;
    }
    uint32_t mask = WiFi.subnetMask(), ip = WiFi.localIP();
    return ip && mask && (ip & mask) == (peer & mask) ? peer : 0;
}

esp_err_t reply(httpd_req_t *r, const char *status, const char *body, const char *type = "text/plain") {
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, type);
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(r, "Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'");
    httpd_resp_set_hdr(r, "Connection", "close");
    httpd_resp_sendstr(r, body);
    // Close even if the request body was rejected before it was read.
    return ESP_FAIL;
}

bool readBody(httpd_req_t *r, char *buf, size_t size) {
    while (size) {
        int n = httpd_req_recv(r, buf, size);
        if (n <= 0) return false;
        buf += n;
        size -= n;
    }
    return true;
}

bool authorized(httpd_req_t *r) {
    String cookies = header(r, "Cookie");
    int pos = cookies.indexOf(Cookie);
    if (pos < 0 || (pos && cookies[pos - 1] != ' ')) return false;
    pos += sizeof(Cookie) - 1;
    int end = cookies.indexOf(';', pos);
    if ((end < 0 ? int(cookies.length()) : end) - pos != 48) return false;
    uint8_t actual[32], expected[32];
    return store.getBytes("browser", expected, sizeof(expected)) == sizeof(expected) &&
           mbedtls_sha256_ret((const uint8_t *)cookies.c_str() + pos, 48, actual, 0) == 0 &&
           !mbedtls_ct_memcmp(actual, expected, sizeof(expected));
}

uint32_t uptimeSeconds() {
    return esp_timer_get_time() / 1000000;
}

uint32_t activeCode() {
    uint32_t pin = code;
    return pin && uptimeSeconds() - issued.load() < Lifetime ? pin : 0;
}

esp_err_t pairBrowser(httpd_req_t *r, uint32_t peer) {
    static uint32_t owner;
    static unsigned attempts;
    if (!r->content_len) {
        if (activeCode() && owner == peer) return reply(r, "202 Accepted", "Check the display.");
        if (owner && uptimeSeconds() - issued.load() < 120) {
            return reply(r, "429 Too Many Requests", "Please wait two minutes before trying again.");
        }
        code = 0;
        attempts = 3;
        owner = peer;
        issued = uptimeSeconds();
        code = 100000 + esp_random() % 900000;
        return reply(r, "202 Accepted", "Check the display.");
    }
    char input[6], expected[7];
    if (r->content_len != sizeof(input) || owner != peer || !attempts ||
        !readBody(r, input, sizeof(input)) || !activeCode()) {
        return reply(r, "403 Forbidden", "Code expired. Request a new code.");
    }
    snprintf(expected, sizeof(expected), "%06u", unsigned(code.load()));
    if (mbedtls_ct_memcmp(input, expected, 6)) {
        if (!--attempts) code = 0;
        return reply(r, "403 Forbidden", attempts ? "Invalid code." : "Too many attempts. Try again later.");
    }
    code = 0;
    attempts = 0;
    owner = 0;
    uint8_t bytes[24], digest[32];
    char token[49];
    esp_fill_random(bytes, sizeof(bytes));
    hex(token, bytes, sizeof(bytes));
    if (mbedtls_sha256_ret((const uint8_t *)token, 48, digest, 0) ||
        store.putBytes("browser", digest, sizeof(digest)) != sizeof(digest)) {
        return reply(r, "500 Internal Server Error", "Could not save pairing.");
    }
    String cookie = String(Cookie) + token + "; Secure; HttpOnly; SameSite=Strict; Path=/; Max-Age=31536000";
    httpd_resp_set_hdr(r, "Set-Cookie", cookie.c_str());
    return reply(r, "200 OK", "Paired.");
}

esp_err_t restart(httpd_req_t *r) {
    reply(r, "200 OK", "Saved. Restarting the display.");
    delay(500);
    ESP.restart();
    return ESP_FAIL;
}

esp_err_t update(httpd_req_t *r) {
    const auto *slot = updateSlot(header(r, "X-Replace-Slot"));
    if (!slot || r->content_len < sizeof(esp_image_header_t) || r->content_len > slot->size ||
        header(r, "Content-Type") != "application/octet-stream") {
        return reply(r, "400 Bad Request", "Check the app and target slot.");
    }
    updating = true;
    esp_ota_handle_t handle;
    char buf[1460];
    size_t left = r->content_len;
    if (esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &handle) == ESP_OK) {
        uint32_t start = millis();
        while (left && millis() - start < 180000) {
            size_t n = left < sizeof(buf) ? left : sizeof(buf);
            if (!readBody(r, buf, n) || esp_ota_write(handle, buf, n) != ESP_OK) break;
            left -= n;
        }
        if (left) {
            esp_ota_abort(handle);
        } else if (esp_ota_end(handle) == ESP_OK && esp_ota_set_boot_partition(slot) == ESP_OK) {
            return restart(r);
        }
    }
    updating = false;
    return reply(r, "400 Bad Request", "Update failed. Recheck the other slot before retrying.");
}

esp_err_t handle(httpd_req_t *r) {
    uint32_t peer = localPeer(r);
    String host = header(r, "Host");
    String origin = header(r, "Origin");
    if (origin.length() && origin != "https://" + host) return reply(r, "403 Forbidden", "Wrong origin.");
    if (host.endsWith(":443")) host.remove(host.length() - 4);
    if (!peer || (host != hostname && host != WiFi.localIP().toString())) {
        return reply(r, "403 Forbidden", "Open the display on its local network.");
    }
    if (!strcmp(r->uri, "/")) return reply(r, "200 OK", settingsPage, "text/html; charset=utf-8");
    if (header(r, "X-Setup") != "1") return reply(r, "403 Forbidden", "Open the setup page.");
    if (!strcmp(r->uri, "/pair")) return pairBrowser(r, peer);
    if (!authorized(r)) return reply(r, "401 Unauthorized", "Pair this browser first.");
    if (!strcmp(r->uri, "/settings")) {
        return reply(r, "200 OK", settingsJson(*settings, true).c_str(), "application/json");
    }
    if (!strcmp(r->uri, "/logout")) {
        if (!store.remove("browser")) return reply(r, "500 Internal Server Error", "Could not unpair.");
        httpd_resp_set_hdr(r, "Set-Cookie", "__Host-markets=; Secure; HttpOnly; SameSite=Strict; Path=/; Max-Age=0");
        return reply(r, "200 OK", "Browser unpaired.");
    }
    if (!strcmp(r->uri, "/update")) return update(r);
    if (!strcmp(r->uri, "/save")) {
        char body[1024];
        StaticJsonDocument<768> fields;
        if (!r->content_len || r->content_len > sizeof(body) || header(r, "Content-Type") != "application/json" ||
            !readBody(r, body, r->content_len) || deserializeJson(fields, body, r->content_len)) {
            return reply(r, "400 Bad Request", "Invalid settings.");
        }
        if (const char *err = saveSettings(*settings, fields.as<JsonObjectConst>())) {
            return reply(r, "400 Bad Request", err);
        }
        return restart(r);
    }
    return reply(r, "404 Not Found", "Unknown operation.");
}
}

void startLan(const Settings &cfg) {
    char name[20];
    snprintf(name, sizeof(name), "markets-%04x", unsigned(ESP.getEfuseMac() >> 32));
    hostname = String(name) + ".local";
    static Identity id{};
    if (!store.begin("markets-lan", false) || !id.load(store, hostname.c_str())) return;
    uint8_t digest[32];
    if (mbedtls_sha256_ret(id.cert, id.certSize, digest, 0)) return;
    hex(fingerprint, digest, sizeof(digest));
    settings = &cfg;
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
    // One TLS session at a time leaves RAM for the quote client and framebuffer.
    config.httpd.max_open_sockets = 1;
    config.httpd.lru_purge_enable = false;
    config.httpd.stack_size = 12288;
    config.cacert_pem = id.cert;
    config.cacert_len = id.certSize;
    config.prvtkey_pem = id.key;
    config.prvtkey_len = id.keySize;
    httpd_handle_t server;
    if (httpd_ssl_start(&server, &config) != ESP_OK) return;
    for (const char *path : {"/", "/settings", "/pair", "/save", "/update", "/logout"}) {
        httpd_uri_t route{};
        route.uri = path;
        route.method = (!strcmp(path, "/") || !strcmp(path, "/settings")) ? HTTP_GET : HTTP_POST;
        route.handler = handle;
        if (httpd_register_uri_handler(server, &route) != ESP_OK) {
            httpd_ssl_stop(server);
            return;
        }
    }
    if (MDNS.begin(name)) MDNS.addService("https", "tcp", 443);
}

bool lanUpdating() {
    return updating;
}

bool showLanCode() {
    static uint32_t shown;
    uint32_t pin = activeCode();
    if (pin && pin != shown) {
        screen::pairPage(hostname.c_str(), fingerprint, pin);
    }
    shown = pin;
    return pin;
}
