#ifndef BGDisplayManager_h
#define BGDisplayManager_h

#include <atomic>
#include <vector>

#include "faces/BGDisplayFace.h"
#include "faces/BGDisplayFaceBatteryUptime.h"
#include "faces/BGDisplayFaceBigText.h"
#include "faces/BGDisplayFaceBigTextDark.h"
#include "faces/BGDisplayFaceBigTextRainbow.h"
#include "faces/BGDisplayFaceClock.h"
#include "faces/BGDisplayFaceDragon.h"
#include "faces/BGDisplayFaceGraph.h"
#include "faces/BGDisplayFaceGraphAndBG.h"
#include "faces/BGDisplayFaceIobCob.h"
#include "faces/BGDisplayFaceNyanUnicorn.h"
#include "faces/BGDisplayFacePump.h"
#include "faces/BGDisplayFaceRaceCar.h"
#include "faces/BGDisplayFaceRainbowClock.h"
#include "faces/BGDisplayFaceRainbowMood.h"
#include "faces/BGDisplayFaceSensor.h"
#include "faces/BGDisplayFaceSimple.h"
#include "faces/BGDisplayFaceSimpleDark.h"
#include "faces/BGDisplayFaceTimeOnly.h"
#include "faces/BGDisplayFaceUnicorn.h"
#include "faces/BGDisplayFaceValueAndDiff.h"
#include "settings/SettingsSchedule.h"
#include "sources/BGSource.h"

struct RegisteredClockFace {
    std::string id;
    std::string name;
    BGDisplayFace* instance;
};

class BGDisplayManager_ {
private:
    GlucoseReadings displayedReadings;
    std::vector<RegisteredClockFace> faces;
    BGDisplayFace* currentFace;
    int currentFaceIndex;
    GlucoseBands glucoseBands;
    bool lastRenderedDataWasOld = false;
    bool faceCycleActive = false;
    bool faceCycleTimerStarted = false;
    uint32_t lastFaceCycleMillis = 0;
    std::vector<int> activeFaces;
    unsigned long lastAnimationFrame = 0;
    uint32_t lastFrequentRefreshMillis = 0;
    std::vector<FaceScheduleEntry> faceSchedule;  // sorted by start time
    bool faceScheduleActive = false;
    int appliedScheduleEntry = -1;
    int lastScheduleMinuteOfDay = -1;
    bool brightnessOverlayWasActive = false;
    // Surprise mode: when enabled and a new reading is shown as exactly 100 or 5.6, the Nyan unicorn
    // runs across once, then the selected face returns. It cannot be selected, so it is not in `faces`.
    BGDisplayFaceNyanUnicorn nyanUnicornFace;
    bool surpriseModeActive = false;
    uint32_t surpriseStartMs = 0;
    // Face asked for by the web server task, applied by tick() on the main loop; -1 means none.
    std::atomic<int> pendingFaceIndex{-1};
    std::atomic<int> pendingFaceSteps{0};

    bool drawAnimationFrame(bool dataIsOld, bool redraw);
    int findFaceIndex(const std::string& id) const;
    void setFaceByIndex(int index);
    void configureActiveFaces();
    void updateFaceCycle();
    void updateSurpriseMode();
    void configureFaceSchedule();
    void updateFaceSchedule();
    void applyScheduleEntry(const FaceScheduleEntry& entry);
    void resetFaceCycleTimer();
    void runRenderCycle(RenderReason reason, const tm& timeInfo);
    void commitRenderedState(bool dataIsOld);

public:
    static BGDisplayManager_& getInstance();
    void setup();
    void tick();
    void maybeRrefreshScreen(bool force = false);
    void showData(const GlucoseReadings& glucoseReadings);
    const GlucoseReading* getLastDisplayedGlucoseReading();
    const GlucoseBands& getGlucoseBands() const;

    const std::vector<RegisteredClockFace>& getFaces() const;
    // Whether the buttons and cycling include the face at this index of getFaces().
    bool isFaceActive(int index) const;
    std::string getCurrentFaceId() const;
    bool suppressesNewAlarms() const;
    // Whether an active face, or the one on the display, shows the data source's DeviceValues.
    bool usesDeviceValues() const;

    void setFace(const std::string& id);
    bool requestFace(const std::string& id);
    void requestNextFace();
    void requestPreviousFace();
    void showNextFace();
    void showPreviousFace();

private:
    unsigned long long lastRefreshEpoch = 0;
};

extern BGDisplayManager_& bgDisplayManager;

#endif
