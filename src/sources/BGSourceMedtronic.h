#ifndef BGSOURCEMEDTRONIC_H
#define BGSOURCEMEDTRONIC_H

#include <ArduinoJson.h>

#include <list>
#include <mutex>

#include "sources/BGSource.h"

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
        std::string username;
        std::string name;
    };
    static const Region regions[];
    const Region& region() const;

    // The sign-in, shared with the web server task.
    std::mutex signInMutex;
    std::string pendingVerifier;
    std::string pendingState;
    unsigned long long pendingSince = 0;
    std::string pendingCode;
    bool signOutRequested = false;
    std::string signInError;
    std::string accountJson = "null";

    // Kept by the main loop.
    std::string refreshToken;
    std::string accessToken;
    unsigned long long accessTokenExpires = 0;
    std::string username;
    std::string role;
    std::list<Patient> patients;
    std::string patientUsername;

    std::string startSignIn();
    bool acceptRedirect(const std::string& code, const std::string& state, std::string& error);
    void handleSignInRequests();
    // A care partner who follows several patients and has chosen none.
    bool waitingForPatient() const;
    void setSignInError(const std::string& error);
    void forgetSignIn(const std::string& reason);
    bool exchangeCode(const std::string& code, const std::string& verifier);
    bool refreshAccessToken();
    bool requestToken(const std::string& body, bool isRefresh);
    bool loadAccount();
    void updateAccountJson();
    bool getJson(const std::string& url, JsonDocument& doc, const char* what);
    bool getDisplayMessage(JsonDocument& doc);
    BG_TREND parseTrend(const char* trend) const;
};

#endif  // BGSOURCEMEDTRONIC_H
