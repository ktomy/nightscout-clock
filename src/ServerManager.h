#ifndef ServerManager_h
#define ServerManager_h

#include <Arduino.h>
#include <AsyncTCP.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <time.h>

class ServerManager_ {
private:
    bool apMode;
    AsyncWebServer* ws;
    AsyncStaticWebHandler* staticFilesHandler = nullptr;
    ServerManager_() = default;
    unsigned long lastTimeSync = 0;

    IPAddress startWifi(bool allowAPMode);
    void setupWebServer(IPAddress ip);
    IPAddress setAPmode(String ssid, String psk);
    void saveConfigHandler();
    bool initTimeIfNeeded();
    void setTimezone();
    String getHostname();
    bool isWebAuthEnabled() const;
    bool isRequestAuthenticated(AsyncWebServerRequest* request) const;
    String generateAuthToken();
    String webAuthToken;
    unsigned long webAuthTokenIssuedMs = 0;
    unsigned long wifiScanStartedMs = 0;

    void handleFacesGet(AsyncWebServerRequest* request);
    bool ensureDisplayControlAvailable(AsyncWebServerRequest* request);
    void handleFacePost(AsyncWebServerRequest* request, JsonVariant& json);
    void handleFaceNextPost(AsyncWebServerRequest* request);
    void handleFacePrevPost(AsyncWebServerRequest* request);
    void handleBrightnessNextPost(AsyncWebServerRequest* request);
    void handleBrightnessPrevPost(AsyncWebServerRequest* request);
    void handleBrightnessGet(AsyncWebServerRequest* request);
    void handleBrightnessPost(AsyncWebServerRequest* request, JsonVariant& json);

public:
    static ServerManager_& getInstance();
    void setup();
    void tick();
    void stop();
    bool isConnected;
    bool isInAPMode;
    IPAddress myIP;
    DNSServer dnsServer;
    unsigned long getUtcEpoch();
    tm getTimezonedTime();
    bool tryGetTimezonedTime(tm& timeinfo);
    AsyncWebHandler addHandler(AsyncWebHandler* handler);
    void removeStaticFileHandler();
    void addStaticFileHandler();
    bool enforceAuthentication(AsyncWebServerRequest* request);
    int failedAttempts = 0;
    void reconnectWifi();
};

extern ServerManager_& ServerManager;

#endif
