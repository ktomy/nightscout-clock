#ifndef BGSOURCEMEDTRONIC_H
#define BGSOURCEMEDTRONIC_H

#include <ArduinoJson.h>

#include <mutex>

#include "sources/BGSource.h"
#include "utilities/Common.h"

// Medtronic CareLink, the way the CareLink Connect app (care partners) reads it.
//
// CareLink signs in through Auth0 with a reCAPTCHA, which only a person can solve, and in a
// browser: the clock cannot sign in by itself. The settings page asks the clock for a sign-in
// address, with a PKCE challenge whose verifier stays on the clock, and opens it in a browser that
// can deliver the sign-in's end, com.medtronic.carepartner:/sso?code=..., back to the clock: the
// sign-in helper, which streams a browser on a server, or the user pasting that address from the
// developer tools of their own. The clock exchanges the code for a refresh token, keeps that token
// out of the settings (ConfigStore secrets), and from then on refreshes it by itself: the access
// token lasts 3 hours, and every refresh brings a new refresh token, valid for a week.
class BGSourceMedtronic : public BGSource {
public:
    void setup() override;
    void addRoutes(WebServer& web) override;
    void tick() override;
    void updateReadings(GlucoseReadings& readings) override;

private:
    struct Region {
        const char* name;
        const char* loginHost;
        const char* clientId;
        const char* audience;
        const char* carelinkBase;
        const char* cloudBase;
    };
    struct Patient {
        string username;
        string name;
    };
    static const Region regions[];
    const Region& region();

    // The sign-in, shared with the web server task.
    std::mutex signInMutex;
    string pendingVerifier;
    string pendingState;
    unsigned long long pendingSince = 0;
    string pendingCode;
    bool signOutRequested = false;
    string signInError;
    string accountJson = "null";

    // Kept by the main loop.
    string refreshToken;
    string accessToken;
    unsigned long long accessTokenExpires = 0;
    string username;
    string role;
    list<Patient> patients;
    string patientUsername;

    void handleSignIn(WebRequest& request);
    void handleCallback(WebRequest& request);
    void handleCodePost(WebRequest& request, JsonVariant json);
    void handleStatusGet(WebRequest& request);
    void handleSignOut(WebRequest& request);
    string startSignIn();
    bool acceptRedirect(string code, string state, string& error);
    void handleSignInRequests();
    // A care partner who follows several patients and has chosen none.
    bool waitingForPatient();
    void setSignInError(string error);
    void forgetSignIn(string reason);
    bool exchangeCode(string code, string verifier);
    bool refreshAccessToken();
    bool requestToken(const string& body, bool isRefresh);
    bool loadAccount();
    void updateAccountJson();
    bool getJson(string url, JsonDocument& doc, const char* what);
    bool getDisplayMessage(JsonDocument& doc);
    BG_TREND parseTrend(const char* trend);
};

#endif  // BGSOURCEMEDTRONIC_H
