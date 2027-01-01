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
    bool initTimeIfNeeded();
    bool waitForTime(tm& timeinfo);
    void setTimezone();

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
    bool isAuthorized(WebRequest& request);
};

extern ServerManager_& ServerManager;

#endif
