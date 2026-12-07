#pragma once

#include <string>

struct WifiCredentials {
    std::string ssid;
    std::string password;
    std::string lichessToken;

    bool isConfigured() const { return !ssid.empty(); }
};

#ifdef ARDUINO
#include <WebServer.h>
#include <DNSServer.h>

class WifiPortal {
public:
    WifiPortal();
    ~WifiPortal();

    static bool loadCredentials(WifiCredentials& out);
    static bool saveCredentials(const WifiCredentials& creds);

    bool startPortal();
    bool pollPortal(); // returns true when user saved new credentials
    void stopPortal();
    bool isActive() const { return active_; }

    const char* apSsid() const { return "ChessTV-Setup"; }
    const char* apIp() const { return "192.168.4.1"; }

private:
    bool       active_;
    bool       saved_;
    WebServer* server_;
    DNSServer* dns_;

    void handleRoot();
    void handleSave();
};
#endif
