#ifndef ServerManager_h
#define ServerManager_h

#include <time.h>

#include <memory>

#include "platform/WebServer.h"
#include "utilities/Common.h"

class ServerManager_ {
private:
    std::unique_ptr<WebServer> web;
    ServerManager_() = default;
    unsigned long lastTimeSync = 0;

    void setupWebServer();
    void addAuthRoutes();
    void addSettingsRoutes();
    void addDisplayRoutes();
    void addStatusRoutes();
    void addEmbeddedFileRoutes();
    bool initTimeIfNeeded();
    bool waitForTime(tm& timeinfo);
    void setTimezone();
    bool isWebAuthEnabled() const;
    bool isRequestAuthenticated(const WebRequest& request) const;
    string generateAuthToken();
    string webAuthToken;
    uint32_t webAuthTokenIssuedMs = 0;

    void handleLogin(WebRequest& request, JsonVariant json);
    void handleLogout(WebRequest& request);
    void handleAlarmPost(WebRequest& request, JsonVariant json);
    void handleDisplayPowerPost(WebRequest& request, JsonVariant json);
    void handleStatusGet(WebRequest& request);
    void handleWifiScanGet(WebRequest& request);
    void handleFacesGet(WebRequest& request);
    // For the routes that change what the display shows: whether the request may. Answers it if not.
    bool mayControlDisplay(WebRequest& request);
    void handleFacePost(WebRequest& request, JsonVariant json);
    void handleBrightnessGet(WebRequest& request);
    void handleBrightnessPost(WebRequest& request, JsonVariant json);

public:
    static ServerManager_& getInstance();
    void setup();
    void tick();
    void stop();
    unsigned long getUtcEpoch();
    tm getTimezonedTime();
    bool tryGetTimezonedTime(tm& timeinfo);
    // For the routes a data source adds. Only after setup().
    WebServer& webServer() { return *web; }
    bool enforceAuthentication(WebRequest& request);
    // Whether the request may change settings: no web password, or a valid login. Unlike
    // enforceAuthentication() it sends no answer, for handlers that answer later.
    bool isAuthorized(const WebRequest& request) const;
};

extern ServerManager_& ServerManager;

#endif
