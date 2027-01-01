#ifndef BGSOURCEDEXCOM_H
#define BGSOURCEDEXCOM_H

#include "sources/BGSource.h"
#include "utilities/Common.h"

#define DEXCOM_APPLICATION_ID "d89443d2-327c-4a6f-89e5-496bbb0317db"
#define DEXCOM_APPLICATION_ID_JAPAN "d8665ade-9673-4e27-9ff6-92db4ce13d13"
#define DEXCOM_GET_ACCOUNT_ID_PATH "/ShareWebServices/Services/General/AuthenticatePublisherAccount"
#define DEXCOM_GET_SESSION_ID_PATH "/ShareWebServices/Services/General/LoginPublisherAccountById"
#define DEXCOM_GET_GLUCOSE_READINGS_PATH \
    "/ShareWebServices/Services/Publisher/ReadPublisherLatestGlucoseValues"
#define DEXCOM_NON_US_SERVER "https://shareous1.dexcom.com"
#define DEXCOM_US_SERVER "https://share1.dexcom.com"
#define DEXCOM_JAPAN_SERVER "https://share.dexcom.jp"

class BGSourceDexcom : public BGSource {
public:
private:
    void updateReadings(GlucoseReadings& readings) override;
    void updateReadings(
        DEXCOM_SERVER dexcomServer, const string& dexcomUsername, const string& dexcomPassword,
        GlucoseReadings& readings);
    list<GlucoseReading> retrieveReadings(
        DEXCOM_SERVER dexcomServer, const string& dexcomUsername, const string& dexcomPassword,
        int forMinutes, int readingsCount, bool isRetry = false);
    string accountId;
    string sessionId;
    string getAccountId(
        DEXCOM_SERVER dexcomServer, const string& dexcomUsername, const string& dexcomPassword);
    string getSessionId(
        DEXCOM_SERVER dexcomServer, const string& accountId, const string& dexcomPassword);
};

#endif  // BGSOURCEDEXCOM_H
