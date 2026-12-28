#ifndef BGDisplayManager_h
#define BGDisplayManager_h

#include <Arduino.h>

#include <atomic>
#include <vector>

#include "BGDisplayFace.h"
#include "BGDisplayFaceBatteryUptime.h"
#include "BGDisplayFaceBigText.h"
#include "BGDisplayFaceBigTextDark.h"
#include "BGDisplayFaceBigTextRainbow.h"
#include "BGDisplayFaceClock.h"
#include "BGDisplayFaceDragon.h"
#include "BGDisplayFaceGraph.h"
#include "BGDisplayFaceGraphAndBG.h"
#include "BGDisplayFaceIobCob.h"
#include "BGDisplayFaceNyanUnicorn.h"
#include "BGDisplayFacePump.h"
#include "BGDisplayFaceRaceCar.h"
#include "BGDisplayFaceRainbowClock.h"
#include "BGDisplayFaceRainbowMood.h"
#include "BGDisplayFaceSensor.h"
#include "BGDisplayFaceSimple.h"
#include "BGDisplayFaceSimpleDark.h"
#include "BGDisplayFaceTimeOnly.h"
#include "BGDisplayFaceUnicorn.h"
#include "BGDisplayFaceValueAndDiff.h"
#include "BGSource.h"
#include "SettingsSchedule.h"

struct RegisteredClockFace {
    String id;
    String name;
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
    unsigned long lastFaceCycleMillis = 0;
    std::vector<int> activeFaces;
    unsigned long lastAnimationFrame = 0;
    unsigned long lastFrequentRefreshMillis = 0;
    std::vector<FaceScheduleEntry> faceSchedule;  // sorted by start time
    bool faceScheduleActive = false;
    int appliedScheduleEntry = -1;
    int appliedScheduleBrightness = 0;
    int lastScheduleMinuteOfDay = -1;
    bool brightnessOverlayWasActive = false;
    // Surprise mode: when enabled and a new reading is shown as exactly 100 or 5.6, the Nyan unicorn
    // runs across once, then the selected face returns. It cannot be selected, so it is not in `faces`.
    BGDisplayFaceNyanUnicorn nyanUnicornFace;
    bool surpriseModeActive = false;
    unsigned long surpriseStartMs = 0;
    // Face asked for by the web server task, applied by tick() on the main loop; -1 means none.
    std::atomic<int> pendingFaceIndex{-1};
    std::atomic<int> pendingFaceSteps{0};

    bool drawAnimationFrame(bool dataIsOld, bool redraw);
    int findFaceIndex(const String& id) const;
    void setFaceByIndex(int index);
    void configureActiveFaces();
    void updateFaceCycle();
    void updateSurpriseMode();
    void configureFaceSchedule();
    void updateFaceSchedule();
    void applyScheduleEntry(const FaceScheduleEntry& entry);
    void applyScheduleBrightness(int brightness);
    bool isDisplayedDataOld() const;
    BG_LEVEL getDisplayedLevel() const;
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
    String getCurrentFaceId() const;
    bool suppressesNewAlarms() const;
    // Whether an active face, or the one on the display, shows the data source's DeviceValues.
    bool usesDeviceValues() const;

    void setFace(const String& id);
    bool requestFace(const String& id);
    void requestNextFace();
    void requestPreviousFace();
    void showNextFace();
    void showPreviousFace();

private:
    unsigned long long lastRefreshEpoch = 0;
};

extern BGDisplayManager_& bgDisplayManager;

#endif
