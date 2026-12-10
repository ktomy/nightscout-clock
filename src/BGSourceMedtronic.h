#ifndef BGSOURCEMEDTRONIC_H
#define BGSOURCEMEDTRONIC_H

#include <ArduinoJson.h>

#include <list>
#include <mutex>

#include "BGSource.h"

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
        String username;
        String name;
    };
    static const Region regions[];
    const Region& region() const;

    // The sign-in, shared with the web server task.
    std::mutex signInMutex;
    String pendingVerifier;
    String pendingState;
    unsigned long long pendingSince = 0;
    String pendingCode;
    bool signOutRequested = false;
    String signInError;
    String accountJson = "null";

    // Kept by the main loop.
    String refreshToken;
    String accessToken;
    unsigned long long accessTokenExpires = 0;
    String username;
    String role;
    std::list<Patient> patients;
    String patientUsername;
    unsigned long lastSignInHint = 0;

    void registerHandlers();
    String startSignIn();
    bool acceptRedirect(const String& code, const String& state, String& error);
    void handleSignInRequests();
    // A care partner who follows several patients and has chosen none.
    bool waitingForPatient() const;
    void setSignInError(const String& error);
    void forgetSignIn(const String& reason);
    bool exchangeCode(const String& code, const String& verifier);
    bool refreshAccessToken();
    bool requestToken(const String& body, bool isRefresh);
    bool loadAccount();
    void updateAccountJson();
    bool getJson(const String& url, JsonDocument& doc, const char* what);
    bool getDisplayMessage(JsonDocument& doc);
    BG_TREND parseTrend(const char* trend) const;
};

#endif  // BGSOURCEMEDTRONIC_H
