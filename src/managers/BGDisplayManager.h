#ifndef BGDisplayManager_h
#define BGDisplayManager_h

#include <atomic>

#include "faces/FaceSet.h"
#include "settings/SettingsSchedule.h"
#include "sources/BGSource.h"
#include "utilities/Common.h"

class BGDisplayManager_ {
private:
    GlucoseReadings displayedReadings;
    vector<RegisteredClockFace> faces;
    BGDisplayFace* currentFace;
    int currentFaceIndex;
    GlucoseBands glucoseBands;
    bool lastRenderedDataWasOld = false;
    bool faceCycleActive = false;
    bool faceCycleTimerStarted = false;
    uint32_t lastFaceCycleMillis = 0;
    vector<int> activeFaces;
    unsigned long lastAnimationFrame = 0;
    uint32_t lastFrequentRefreshMillis = 0;
    vector<FaceScheduleEntry> faceSchedule;  // sorted by start time
    bool faceScheduleActive = false;
    int appliedScheduleEntry = -1;
    int lastScheduleMinuteOfDay = -1;
    bool brightnessOverlayWasActive = false;
    // Surprise mode: when enabled and a new reading is shown as exactly 100 or 5.6, the Nyan unicorn
    // (FaceSet::surprise) runs across once, then the selected face returns.
    bool surpriseModeActive = false;
    uint32_t surpriseStartMs = 0;
    // Face asked for by the web server task, applied by tick() on the main loop; -1 means none.
    std::atomic<int> pendingFaceIndex{-1};
    std::atomic<int> pendingFaceSteps{0};

    bool drawAnimationFrame(bool dataIsOld, bool redraw);
    int findFaceIndex(string id);
    int placeAmongActive(int index);
    void setFaceByIndex(int index);
    void configureActiveFaces();
    void updateFaceCycle();
    void updateSurpriseMode();
    void configureFaceSchedule();
    void updateFaceSchedule();
    void applyScheduleEntry(FaceScheduleEntry entry);
    void resetFaceCycleTimer();
    void runRenderCycle(RenderReason reason, tm timeInfo);
    void commitRenderedState(bool dataIsOld);

public:
    static BGDisplayManager_& getInstance();
    void setup();
    void tick();
    void maybeRrefreshScreen(bool force = false);
    void showData(const GlucoseReadings& glucoseReadings);
    // An empty reading when there is none.
    GlucoseReading getLastDisplayedGlucoseReading();
    GlucoseBands getGlucoseBands();

    const vector<RegisteredClockFace>& getFaces();
    // Whether the buttons and cycling include the face at this index of getFaces().
    bool isFaceActive(int index);
    string getCurrentFaceId();
    bool suppressesNewAlarms();
    // Whether an active face, or the one on the display, shows the data source's DeviceValues.
    bool usesDeviceValues();

    void setFace(string id);
    bool requestFace(string id);
    void requestNextFace();
    void requestPreviousFace();
    void showNextFace();
    void showPreviousFace();

private:
    unsigned long long lastRefreshEpoch = 0;
};

extern BGDisplayManager_& bgDisplayManager;

#endif
