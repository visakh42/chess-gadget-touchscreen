#ifdef ARDUINO

#include "wifi_portal.h"
#include "config.h"
#include <WiFi.h>
#include <Preferences.h>

static constexpr const char* NVS_NS = "chesstv";

WifiPortal::WifiPortal()
    : active_(false), saved_(false), server_(nullptr), dns_(nullptr) {}

WifiPortal::~WifiPortal() {
    stopPortal();
}

bool WifiPortal::loadCredentials(WifiCredentials& out) {
    out.ssid.clear();
    out.password.clear();
    out.lichessToken.clear();

    Preferences prefs;
    if (prefs.begin(NVS_NS, true)) {
        String s = prefs.getString("ssid", "");
        String p = prefs.getString("pass", "");
        String t = prefs.getString("token", "");
        prefs.end();
        if (s.length() > 0) {
            out.ssid = s.c_str();
            out.password = p.c_str();
            out.lichessToken = t.c_str();
            return true;
        }
    }

    // Fallback to compile-time config.h
    if (WIFI_SSID[0] != '\0') {
        out.ssid = WIFI_SSID;
        out.password = WIFI_PASS;
        out.lichessToken = LICHESS_TOKEN;
        return true;
    }

    return false;
}

bool WifiPortal::saveCredentials(const WifiCredentials& creds) {
    Preferences prefs;
    if (!prefs.begin(NVS_NS, false)) return false;
    prefs.putString("ssid", creds.ssid.c_str());
    prefs.putString("pass", creds.password.c_str());
    prefs.putString("token", creds.lichessToken.c_str());
    prefs.end();
    return true;
}

bool WifiPortal::startPortal() {
    if (active_) return true;
    saved_ = false;

    WiFi.mode(WIFI_AP);
    WiFi.softAP(apSsid());
    delay(150);

    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));

    dns_ = new DNSServer();
    dns_->start(53, "*", apIP);

    server_ = new WebServer(80);
    server_->on("/", HTTP_GET, [this]() { handleRoot(); });
    server_->on("/save", HTTP_POST, [this]() { handleSave(); });
    server_->onNotFound([this]() { handleRoot(); });
    server_->begin();

    active_ = true;
    Serial.printf("[Portal] Started AP '%s' at %s\n", apSsid(), apIp());
    return true;
}

void WifiPortal::handleRoot() {
    if (!server_) return;
    static const char* HTML_FORM = R"HTML(<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>ESP32 Chess TV Setup</title>
  <style>
    body { font-family: system-ui, sans-serif; background: #121418; color: #f3f4f6; margin: 0; padding: 20px; }
    .card { max-width: 420px; margin: 20px auto; background: #1a1e26; border: 1px solid #32363e; border-radius: 12px; padding: 20px; }
    h1 { font-size: 1.25rem; color: #34c894; margin-top: 0; }
    label { display: block; margin-top: 12px; font-size: 0.9rem; color: #9ca3af; }
    input { width: 100%; box-sizing: border-box; margin-top: 4px; padding: 10px; border-radius: 8px; border: 1px solid #32363e; background: #121418; color: #fff; font-size: 1rem; }
    button { width: 100%; margin-top: 18px; padding: 12px; border: 0; border-radius: 8px; background: #2563eb; color: #fff; font-size: 1rem; font-weight: 600; cursor: pointer; }
    p.hint { font-size: 0.8rem; color: #9ca3af; margin-top: 12px; line-height: 1.4; }
  </style>
</head>
<body>
  <div class="card">
    <h1>ESP32 Classical Chess TV</h1>
    <form method="POST" action="/save">
      <label>Wi-Fi Network Name (2.4 GHz SSID)</label>
      <input name="ssid" required maxlength="64" placeholder="MyHomeWiFi">
      <label>Wi-Fi Password</label>
      <input name="pass" type="password" maxlength="64" placeholder="Password (leave blank if open)">
      <label>Lichess API Token (optional)</label>
      <input name="token" maxlength="96" placeholder="lip_... (optional, faster sync)">
      <button type="submit">Save & Sync Classical Games</button>
    </form>
    <p class="hint">After saving, the display connects briefly to fetch the last 24h top-rated analyzed classical games, then turns Wi-Fi OFF to conserve battery.</p>
  </div>
</body>
</html>)HTML";
    server_->send(200, "text/html", HTML_FORM);
}

void WifiPortal::handleSave() {
    if (!server_) return;
    String ssid = server_->arg("ssid");
    String pass = server_->arg("pass");
    String tok  = server_->arg("token");
    ssid.trim();
    tok.trim();

    if (ssid.length() == 0) {
        server_->send(400, "text/plain", "SSID is required");
        return;
    }

    WifiCredentials creds;
    creds.ssid = ssid.c_str();
    creds.password = pass.c_str();
    creds.lichessToken = tok.c_str();
    saveCredentials(creds);

    server_->send(200, "text/html",
        "<html><body style='background:#121418;color:#f3f4f6;font-family:sans-serif;padding:30px'>"
        "<h2 style='color:#34c894'>Saved!</h2>"
        "<p>Connecting to Wi-Fi and syncing Lichess classical games...</p>"
        "</body></html>");
    saved_ = true;
}

bool WifiPortal::pollPortal() {
    if (!active_) return false;
    if (dns_) dns_->processNextRequest();
    if (server_) server_->handleClient();
    return saved_;
}

void WifiPortal::stopPortal() {
    if (!active_) return;
    if (server_) {
        server_->stop();
        delete server_;
        server_ = nullptr;
    }
    if (dns_) {
        dns_->stop();
        delete dns_;
        dns_ = nullptr;
    }
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    active_ = false;
    Serial.println("[Portal] Stopped SoftAP, Wi-Fi OFF");
}

#endif // ARDUINO
