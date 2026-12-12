# Sensor, Pump, and IoB/CoB Faces Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add three clock faces, off by default, that show sensor age and uploader battery, pump age and battery, and IoB with CoB, from values Nightscout calculates.

**Architecture:** `BGSourceNightscout` makes one extra request for `/api/v2/properties`, at most every 5 minutes and only while one of the faces is in use, and fills a small fixed-size `DeviceValues` in the base `BGSource`. Faces read it through `BGSourceManager` and never ask which source is active. Text, bar, and parsing logic live in Arduino-free headers with host tests.

**Tech Stack:** C++11 on ESP32 Arduino (PlatformIO), ArduinoJson 7, the Emscripten preview, the plain-JavaScript settings page, `node:test`.

**Spec:** `docs/superpowers/specs/2026-12-12-nightscout-faces-design.md`

## Global Constraints

- Work only in `/home/ktomy/projects/NSClock-nightscout-faces`, branch `nightscout-faces`. The other worktree has uncommitted work: do not touch it.
- `AGENTS.md` and `CONTRIBUTING.md` apply: 4 spaces, 105 columns, change only the lines a change needs. Run `bash scripts/check_format.sh` (the file is not executable) and `python3 scripts/check_whitespace.py` before each commit.
- Commits: imperative title, a body saying what and why, no testing details, ending with the session's attribution line. Never a session link.
- Never flash or update a clock, push, or run Wokwi without the owner asking.
- No site address, credentials, or personal readings in code, tests, or commits.
- Face IDs, in this order after `battery_uptime`: `sensor`, `pump`, `iob_cob`.
- A failed properties request never changes `status`, shows an error, calls `handleFailedAttempt()`, or affects readings.
- The properties response is never read into a `String`.
- The firmware compiles as `gnu++11`, the host tests as C++17. Headers in `src/` must build as both: no `inline` variables, `if constexpr`, or `auto` return types, and no brace initialization with values of the Task 1 structs outside tests, since their default member values rule it out in C++11.
- No new npm packages, frameworks, or HTTP routes.

## Review Focus

1. Nightscout answers `{}` or leaves properties out (plugins off): every value becomes missing, with no leftovers from before. (Task 2)
2. Values are `null` or incomplete, such as `cob: null` or `upbat` without `min`: that value is missing and the others still show. (Task 2)
3. A web page or a cut-off answer arrives with status 200: the previous values stay. (Task 2)
4. Looping apps send deeply nested predictions inside `pump`: the fields are still found, without a "too deep" error. (Task 2)
5. A change is logged slightly in the future because the phone's clock is ahead: the age is `0h`, not a huge number. (Task 1)

## Files

| File | Responsibility |
|---|---|
| `src/DeviceValues.h` (new) | The values, and turning them into text, bar length, and level. No Arduino. |
| `src/NightscoutProperties.h` (new) | Reads a properties answer into `DeviceValues`. ArduinoJson only. |
| `src/BGDisplayFaceDeviceBase.{h,cpp}` (new) | What the three faces share. |
| `src/BGDisplayFaceSensor.{h,cpp}`, `BGDisplayFacePump.{h,cpp}`, `BGDisplayFaceIobCob.{h,cpp}` (new) | One face each. |
| `src/SettingsOverlay.h` | Also keeps the new faces off on existing clocks. |
| `src/BGSource.h`, `src/BGSourceManager.{h,cpp}` | Hold and pass on `DeviceValues`. |
| `src/BGSourceNightscout.{h,cpp}` | The request. |
| `src/BGDisplayManager.{h,cpp}`, `src/BGDisplayFace.h` | Register the faces; say whether one is in use. |
| `web/emulator/override/BGSourceManager.h`, `web/emulator/platform.cpp` | Sample values for the preview. |
| `web/src/js/schema.js`, `web/src/js/cards.js` | Face list, settings files, the note. |

---

### Task 1: Device values and their text

**Files:**
- Create: `src/DeviceValues.h`
- Test: `test/test_device_values.cpp` (picked up by `test/run_tests.sh`)

**Interfaces:**
- Produces:

```cpp
enum class DeviceLevel : uint8_t { OK, WARNING, URGENT };
enum class BatteryKind : uint8_t { NONE, PERCENT, VOLTS };
struct DeviceAge { bool known = false; DeviceLevel level = DeviceLevel::OK; unsigned long long changedEpoch = 0; };
struct DeviceBattery { BatteryKind kind = BatteryKind::NONE; DeviceLevel level = DeviceLevel::OK; uint8_t percent = 0; };
struct DeviceValues {
    DeviceAge sensor, cannula, insulin;
    DeviceBattery uploader, pump;
    float iob = NAN, cob = NAN;            // NAN when missing
    unsigned long long updatedEpoch = 0;   // last successful request; 0 for none
};
DeviceLevel deviceLevel(int nightscoutLevel);
const DeviceAge& pumpAge(const DeviceValues& values);
std::string ageText(const DeviceAge& age, unsigned long long nowEpoch);
std::string iobText(float iob);
std::string cobText(float cob);
int batteryBarLength(const DeviceBattery& battery, int width);
bool areDeviceValuesOld(const DeviceValues& values, unsigned long long nowEpoch, int limitMinutes);
```

All functions are `inline`. Epochs are in seconds.

- [ ] **Step 1: Write the failing tests**, in the style of `test/test_low_battery_alert.cpp`, with `H = 3600` and `NOW = 1800000000ULL`:

```cpp
static std::string age(unsigned long long seconds) {
    return ageText({true, DeviceLevel::OK, NOW - seconds}, NOW);
}

static void agesUseHoursThenDaysAndHoursThenDays() {
    assert(age(0) == "0h");
    assert(age(H - 1) == "0h");
    assert(age(14 * H) == "14h");
    assert(age(24 * H - 1) == "23h");
    assert(age(24 * H) == "1d0h");
    assert(age(97 * H) == "4d1h");
    assert(age(240 * H - 1) == "9d23h");
    assert(age(240 * H) == "10d");
    assert(age(14 * 24 * H + 5 * H) == "14d");
}
static void aMissingAgeIsADash() { assert(ageText(DeviceAge{}, NOW) == "-"); }
static void aChangeInTheFutureIsZeroHours() {
    assert(ageText({true, DeviceLevel::OK, NOW + 600}, NOW) == "0h");
}
static void insulinOnBoardHasOneDecimalBelowTen() {
    assert(iobText(2.064f) == "2.1");
    assert(iobText(0.0f) == "0.0");
    assert(iobText(-0.04f) == "0.0");
    assert(iobText(-0.4f) == "-0.4");
    assert(iobText(9.94f) == "9.9");
    assert(iobText(9.95f) == "10");
    assert(iobText(12.4f) == "12");
    assert(iobText(-12.6f) == "-13");
    assert(iobText(NAN) == "-");
}
static void carbsAreWholeGrams() {
    assert(cobText(29.53f) == "30");
    assert(cobText(0.0f) == "0");
    assert(cobText(-0.3f) == "0");
    assert(cobText(120.0f) == "120");
    assert(cobText(NAN) == "-");
}
static void theBarFollowsThePercentage() {
    auto bar = [](int percent) {
        return batteryBarLength({BatteryKind::PERCENT, DeviceLevel::OK, (uint8_t)percent}, 24);
    };
    assert(bar(100) == 24 && bar(80) == 19 && bar(50) == 12 && bar(1) == 1);
    assert(batteryBarLength(DeviceBattery{}, 24) == 0);
    assert(batteryBarLength({BatteryKind::VOLTS, DeviceLevel::OK, 0}, 24) == 24);
}
static void levelsComeFromNightscout() {
    assert(deviceLevel(-3) == DeviceLevel::OK && deviceLevel(0) == DeviceLevel::OK);
    assert(deviceLevel(1) == DeviceLevel::WARNING && deviceLevel(2) == DeviceLevel::URGENT);
}
static void theCannulaGoesBeforeInsulin() {
    DeviceValues values;
    assert(!pumpAge(values).known);
    values.insulin = {true, DeviceLevel::OK, 100};
    assert(pumpAge(values).changedEpoch == 100);
    values.cannula = {true, DeviceLevel::OK, 200};
    assert(pumpAge(values).changedEpoch == 200);
}
static void valuesAreOldAfterTheLimit() {
    DeviceValues values;
    values.updatedEpoch = NOW - 20 * 60;
    assert(!areDeviceValuesOld(values, NOW, 20));
    assert(areDeviceValuesOld(values, NOW + 1, 20));
}
```

- [ ] **Step 2: Run** `test/run_tests.sh`. Expected: `FAIL: test_device_values`, the header does not exist.
- [ ] **Step 3: Implement `src/DeviceValues.h`.** Round IoB once with `lroundf(iob * 10)`; from 100 tenths up, either way, print `lroundf(iob)`. Bar length is the rounded share of `width`, between 1 and `width`.
- [ ] **Step 4: Run** `test/run_tests.sh`. Expected: `PASS: test_device_values` and `All tests passed.`
- [ ] **Step 5: Commit** the header and test: "Add sensor, pump, and insulin values for clock faces".

---

### Task 2: Read Nightscout's properties

**Files:**
- Create: `src/NightscoutProperties.h`
- Modify: `test/run_tests.sh`
- Test: `test/test_nightscout_properties.cpp`

**Interfaces:**
- Consumes: Task 1's types and `deviceLevel`.
- Produces: `const char* const NIGHTSCOUT_PROPERTIES_PATH = "api/v2/properties/iob,cob,upbat,pump,sage,cage,iage";` and

```cpp
// Reads a properties answer from text or a stream. On success replaces all of `values`, with
// updatedEpoch = nowEpoch, and returns true. On unreadable JSON returns false and leaves `values` alone.
template <typename TInput>
bool readNightscoutProperties(TInput&& input, unsigned long long nowEpoch, DeviceValues& values);
```

- [ ] **Step 1: Let host tests use ArduinoJson when it is there.** In `test/run_tests.sh`, add `-isystem` with the first existing `.pio/libdeps/{ulanzi_debug,ulanzi}/ArduinoJson/src` of the project, or `$ARDUINOJSON_INCLUDE` when set. The test file wraps its content in `#if __has_include(<ArduinoJson.h>)`; otherwise its `main` prints `SKIP: ArduinoJson is not installed` and returns 0, so CI still needs only g++ and Node.js.
- [ ] **Step 2: Write the failing tests.** `FULL` is made-up data in the real answer's shape:

```cpp
static const char* FULL = R"({
 "iob":{"iob":2.064,"source":"Loop","mills":1799999900000},
 "cob":{"cob":29.53,"mills":1799999900000},
 "upbat":{"level":25,"display":"18%","status":"urgent","devices":{"a":{"statuses":[{"uploader":{"battery":99}}]}},
          "min":{"battery":18,"notification":2}},
 "pump":{"pump":{"battery":{"percent":64}},"data":{"level":-3,"battery":{"value":64,"unit":"percent","level":1}}},
 "sage":{"Sensor Start":{"found":true,"treatmentDate":1799650800000,"level":-3},
         "Sensor Change":{"found":false},"min":"Sensor Start"},
 "cage":{"found":true,"treatmentDate":1799809200000,"level":1},
 "iage":{"found":false,"treatmentDate":null,"level":-3}})";

static void readsEveryValue() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(v.updatedEpoch == NOW);
    assert(std::fabs(v.iob - 2.064f) < 0.001f && std::fabs(v.cob - 29.53f) < 0.001f);
    assert(v.uploader.kind == BatteryKind::PERCENT && v.uploader.percent == 18);
    assert(v.uploader.level == DeviceLevel::URGENT);
    assert(v.pump.kind == BatteryKind::PERCENT && v.pump.percent == 64);
    assert(v.pump.level == DeviceLevel::WARNING);
    assert(v.sensor.known && v.sensor.changedEpoch == 1799650800ULL && v.sensor.level == DeviceLevel::OK);
    assert(v.cannula.known && v.cannula.level == DeviceLevel::WARNING);
    assert(!v.insulin.known);
}
static void anEmptyAnswerClearsTheValues() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(readNightscoutProperties("{}", NOW + 300, v));
    assert(std::isnan(v.iob) && std::isnan(v.cob) && !v.sensor.known && !v.cannula.known);
    assert(v.uploader.kind == BatteryKind::NONE && v.pump.kind == BatteryKind::NONE);
    assert(v.updatedEpoch == NOW + 300);
}
static void missingPartsLeaveTheOthers() {
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"iob":{"iob":1.5},"cob":{"cob":null},"upbat":{"display":"?%","devices":{}},)"
        R"("pump":{"data":{"battery":{"value":1.36,"unit":"volts","level":-3}}},)"
        R"("sage":{"Sensor Start":{"found":false},"min":"Sensor Start"}})", NOW, v));
    assert(v.iob == 1.5f && std::isnan(v.cob) && !v.sensor.known);
    assert(v.uploader.kind == BatteryKind::NONE && v.pump.kind == BatteryKind::VOLTS);
}
static void aSensorChangeIsUsedWhenItIsTheLatest() {
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"sage":{"Sensor Start":{"found":true,"treatmentDate":1000000,"level":2},)"
        R"("Sensor Change":{"found":true,"treatmentDate":2000000,"level":0},"min":"Sensor Change"}})", NOW, v));
    assert(v.sensor.changedEpoch == 2000 && v.sensor.level == DeviceLevel::OK);
}
static void anUnreadableAnswerKeepsTheValues() {
    DeviceValues v;
    assert(readNightscoutProperties(FULL, NOW, v));
    assert(!readNightscoutProperties("<!DOCTYPE html><html></html>", NOW + 300, v));
    assert(!readNightscoutProperties(std::string(FULL).substr(0, 300), NOW + 300, v));
    assert(v.updatedEpoch == NOW && v.sensor.known);
}
static void deeplyNestedPredictionsAreSkipped() {
    std::string deep = std::string(14, '[') + "1" + std::string(14, ']');
    DeviceValues v;
    assert(readNightscoutProperties(
        R"({"pump":{"openaps":{"suggested":)" + deep +
            R"(},"data":{"battery":{"value":50,"unit":"percent","level":-3}}}})", NOW, v));
    assert(v.pump.percent == 50);
}
```

- [ ] **Step 3: Run** `ARDUINOJSON_INCLUDE=/home/ktomy/projects/NSClock/.pio/libdeps/ulanzi_debug/ArduinoJson/src test/run_tests.sh` (reads the other worktree's libraries, changes nothing there). Expected: `FAIL: test_nightscout_properties`.
- [ ] **Step 4: Implement `src/NightscoutProperties.h`** with `DeserializationOption::Filter` naming only the spec's fields and `DeserializationOption::NestingLimit(20)`. Fill a new `DeviceValues` and assign it at the end. Read `treatmentDate` as `unsigned long long` and divide by 1000. Clamp percentages to 0–100. An uploader without a numeric `battery` is `NONE`.
- [ ] **Step 5: Run** the Step 3 command: all pass. Then run plain `test/run_tests.sh`: the test prints `SKIP: ...` and everything passes.
- [ ] **Step 6: Commit:** "Read sensor, pump, and insulin values from Nightscout".

---

### Task 3: The three faces

**Files:**
- Create: the four `BGDisplayFace*` pairs from the file table
- Modify: `src/BGSource.h`, `src/BGSourceManager.{h,cpp}`, `src/BGDisplayFace.h`, `src/BGDisplayManager.{h,cpp}`, `web/emulator/override/BGSourceManager.h`, `web/emulator/platform.cpp`, `web/src/js/schema.js` (`FACES`)

**Interfaces:**
- Consumes: Task 1.
- Produces:
  - `BGSource`: protected member `DeviceValues deviceValues;`, public `const DeviceValues& getDeviceValues() const`
  - `BGSourceManager_::getDeviceValues()` returning `const DeviceValues&`, in the firmware and the preview's replacement
  - `virtual bool BGDisplayFace::showsDeviceValues() const { return false; }`
  - `bool BGDisplayManager_::usesDeviceValues() const`: true when any active face, or the current face, shows device values

```cpp
class BGDisplayFaceDeviceBase : public BGDisplayFace {
public:
    void showReadings(const GlucoseReadings& readings, bool dataIsOld = false) const override;
    void showNoData() const override;
    RenderDecision getRenderDecision(const RenderContext& ctx) const override;  // FULL on TIME_TICK
    bool showsDeviceValues() const override { return true; }

protected:
    virtual void showValues(const DeviceValues& values, bool old) const = 0;
    // The sensor and pump layout: icon, age and battery bar.
    void showDevice(
        const uint8_t icon[], int iconHeight, const DeviceAge& age, const DeviceBattery& battery,
        bool old) const;
    uint16_t getValueColor(DeviceLevel level, uint16_t okColor, bool old) const;
};
```

- [ ] **Step 1: Add the accessors and `usesDeviceValues()`.** In the preview, `getDeviceValues()` returns values worked out from its clock at each call: sensor 97 h ago, cannula 53 h ago, uploader 80%, pump 64%, all levels `OK`, IoB 2.1, CoB 30, `updatedEpoch` now.
- [ ] **Step 2: Implement the base class.** `showReadings` and `showNoData` both clear the matrix, select `FONT_TYPE::MEDIUM`, and call `showValues`, with `old` from `areDeviceValuesOld` and `SettingsManager.settings.bg_data_too_old_threshold_minutes`. Glucose and its `dataIsOld` are ignored. Print with text case 2, as `BGDisplayFaceBatteryUptime` does. Fixed values:
  - Icon at (0, 0), drawn with `drawIndexedSprite` from the spec's pixel art.
  - Age at x 10, baseline 6, left-aligned.
  - Bar in row 7 from x 8, 24 wide, the rest `COLOR_GRAY`; nothing in that row for `BatteryKind::NONE`.
  - Colors: old, or a dash: `getDataOldColor()`. `WARNING`: `getBandColor(BG_LEVEL::WARNING_LOW)`. `URGENT`: `getBandColor(BG_LEVEL::URGENT_LOW)`. `OK`: white for text, `getBandColor(BG_LEVEL::NORMAL)` for the bar.
- [ ] **Step 3: Implement the faces.** Sensor: `sensor` with `uploader`. Pump: `pumpAge(values)` with `pump`. IoB and CoB: insulin icon at (0, 1) and its text at x 4; carbs text with `TEXT_ALIGNMENT::RIGHT` at x 33, which ends at x 31, and its icon at x `33 - getTextWidth(text, 2) - 4`, row 1. Icons keep their colors when the values are old.
- [ ] **Step 4: Register them** in `BGDisplayManager_::setup()` after `battery_uptime`, as "Sensor age and uploader battery", "Pump age and battery", "IoB and CoB", and in `FACES` in the same order and with the same names, with these `about` texts:
  - `sensor`: "Sensor age and the phone's battery, from Nightscout"
  - `pump`: "Cannula or insulin age and the pump's battery, from Nightscout"
  - `iob_cob`: "Active insulin and carbs, from Nightscout"
- [ ] **Step 5: Build the preview and render.** Run `node web/emulator/build.mjs --libs /home/ktomy/projects/NSClock/.pio/libdeps/ulanzi_debug`, then `node scripts/render_faces.mjs --out <scratch dir>` for `--face sensor`, `pump`, and `iob_cob`. Expected: three PNGs matching mockup C: `4d1h` with 19 green pixels, `2d5h` with 15, `2.1` and `30`.
- [ ] **Step 6: Check the hard cases** by changing the preview's sample values temporarily and rendering to the scratch directory. Expected, with no pixels overlapping or cut off:
  - `9d23h` with 100%; `10d` with a warning level (yellow); 8% urgent (red)
  - IoB 12 with CoB 120; IoB -0.4 with CoB 12
  - a pump battery of `NONE` (row 7 empty) and of `VOLTS` (full bar)
  - everything missing (dashes); `updatedEpoch` an hour ago (old-data color, icons unchanged)

  Restore the sample values; `git diff web/emulator` then shows only Step 1.
- [ ] **Step 7: Run** `test/run_tests.sh` and `scripts/build.sh`. Expected: tests pass; the firmware builds.
- [ ] **Step 8: Commit:** "Add sensor, pump, and IoB and CoB clock faces".

---

### Task 4: Off by default, on existing clocks too

**Files:**
- Modify: `data/config_initial.json`, `src/SettingsOverlay.h`, `src/SettingsManager.cpp` (`readConfigJsonFile`), `web/src/js/schema.js` (`mergeSettingsFile`, the `ClockConfig` typedef, the comment above `activeFaceIds`), `openapi.yaml`
- Test: `test/test_settings_overlay.cpp` (new, skipped without ArduinoJson as in Task 2), `test/test_schema.mjs`

**Interfaces:**
- Produces: the boolean setting `device_faces_added`, `true` in the factory settings, and

```cpp
// After overlaySettings: a clock whose saved settings predate the sensor, pump, and IoB/CoB faces
// saved a list of inactive faces without them, so they would come up switched on. Adds them to it.
inline void keepNewFacesOff(JsonVariant settings, JsonVariantConst saved);
```

- [ ] **Step 1: Write the failing C++ tests**, each running `overlaySettings` and then `keepNewFacesOff` on factory settings `{"inactive_faces":["graph","sensor","pump","iob_cob"],"device_faces_added":true}`:

| Test | Saved settings | `inactive_faces` afterwards |
|---|---|---|
| `addsTheFacesForAnEarlierVersion` | `{"inactive_faces":["dragon"]}` | `dragon, sensor, pump, iob_cob` |
| `keepsAFaceTurnedOnLater` | `{"inactive_faces":["pump"],"device_faces_added":true}` | `pump` |
| `usesTheFactoryListWhenNoneIsSaved` | `{}` | `graph, sensor, pump, iob_cob` |
| `addsNoDuplicates` | `{"inactive_faces":["sensor"]}` | `sensor, pump, iob_cob` |
| `doesNothingWithoutFactorySettings` (factory `{}`, as in the preview) | `{"inactive_faces":[]}` | empty |

  In the first case, also assert that `device_faces_added` is `true` afterwards, so the next save stores it.

- [ ] **Step 2: Write the failing schema tests:**

```js
const DEVICE_FACES = ["sensor", "pump", "iob_cob"]

test("the sensor, pump and IoB faces start switched off", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    for (const id of DEVICE_FACES) assert.ok(factory.inactive_faces.includes(id))
    assert.equal(factory.device_faces_added, true)
})

test("a settings file from before the sensor, pump and IoB faces leaves them as they are on the clock", () => {
    const clock = validConfig({ inactive_faces: ["graph", "pump", "iob_cob"] })
    const merged = mergeSettingsFile({ inactive_faces: ["dragon"] }, clock, { network: false, tzNames: TZ_NAMES })
    assert.deepEqual([...merged.config.inactive_faces].sort(), ["dragon", "iob_cob", "pump"])
})

test("a settings file that knows the sensor, pump and IoB faces decides about them", () => {
    const clock = validConfig({ inactive_faces: ["graph", ...DEVICE_FACES] })
    const file = { inactive_faces: ["dragon"], device_faces_added: true }
    const merged = mergeSettingsFile(file, clock, { network: false, tzNames: TZ_NAMES })
    assert.deepEqual(merged.config.inactive_faces, ["dragon"])
})
```

- [ ] **Step 3: Run** the tests with `ARDUINOJSON_INCLUDE` as in Task 2. Expected: the new tests fail.
- [ ] **Step 4: Implement.**
  - `keepNewFacesOff` acts only when `settings["device_faces_added"]` is true, `saved` lacks that key, and `saved["inactive_faces"]` is an array. Call it in `readConfigJsonFile` right after `overlaySettings`, before the `overflowed()` check.
  - `mergeSettingsFile` applies its rule to `file.inactive_faces` before its loop.
  - Add the setting to the config schema in `openapi.yaml`: `device_faces_added: { type: boolean, description: 'Set once the inactive faces account for the sensor, pump, and IoB and CoB faces.' }`
  - Note this exception in the comment that a face added later starts active.
- [ ] **Step 5: Run** the tests (all pass) and `scripts/build.sh` (builds).
- [ ] **Step 6: Commit:** "Keep the new faces off until someone turns them on".

---

### Task 5: Request the values

**Files:**
- Modify: `src/BGSourceNightscout.h`, `src/BGSourceNightscout.cpp`

**Interfaces:**
- Consumes: `readNightscoutProperties`, `NIGHTSCOUT_PROPERTIES_PATH`, `BGDisplayManager_::usesDeviceValues()`, `BGSource::deviceValues`, the existing `initiateCall(LCBUrl, bool, String)`.
- Produces: private `void updateDeviceValues(const String& baseUrl, const String& apiKey);`, `bool requestFailed = false;`, `unsigned long long lastDeviceValuesEpoch = 0;`

- [ ] **Step 1: Record whether the readings request worked:** in `retrieveReadings`, after `initiateCall`, add `requestFailed = responseCode != HTTP_CODE_OK;`. This is the exact line and name the owner's uncommitted work uses, so the two merge easily. Change nothing else there.
- [ ] **Step 2: Implement `updateDeviceValues`,** called at the end of `updateReadings(GlucoseReadings&)`. It runs only when all of these hold: `!requestFailed`, not the simplified API, `bgDisplayManager.usesDeviceValues()`, and 300 seconds have passed since `lastDeviceValuesEpoch`. It sets `lastDeviceValuesEpoch` before the request, so failures wait 5 minutes too.
  - URL: `baseUrl + NIGHTSCOUT_PROPERTIES_PATH`. Return if `setUrl` fails.
  - `client->useHTTP10(true)` before `initiateCall`, so the body is never chunked. After `client->end()`, `client->useHTTP10(false)`, as `BGSourceMedtronic::getDisplayMessage` does, on every path.
  - On 200, `readNightscoutProperties(client->getStream(), ServerManager.getUtcEpoch(), deviceValues)`.
  - Otherwise, or when it returns false, one `DEBUG_PRINTF` with the response code and nothing else.
- [ ] **Step 3: Check the isolation.** `git diff src/BGSourceNightscout.cpp` shows no `status`, `handleFailedAttempt`, `failedAttempts`, `showFatalError`, `firstConnectionSuccess`, or `getString` in added lines.
- [ ] **Step 4: Run** `test/run_tests.sh`, `scripts/build.sh`, and `bash scripts/check_format.sh`. Expected: all succeed.
- [ ] **Step 5: Commit:** "Request sensor, pump, and insulin values for the faces that show them".

---

### Task 6: Settings page note and documentation

**Files:**
- Modify: `web/src/js/cards.js` (`facesCard`), `README.md`
- Create: `docs/images/faces/sensor.png`, `pump.png`, `iob_cob.png`
- Regenerate: `docs/images/web-ui.png`

- [ ] **Step 1: Add the note** to the Clock faces card, below `faceDrawers()`: a `reactive(["inactive_faces"], ...)` that gives a `p.help` while any of the three faces is active, and a hidden `span` otherwise, as `faceDrawers` does. Exact text:

> The sensor, pump, and IoB and CoB faces need Nightscout as the data source. Add their plugins to the ENABLE setting of your Nightscout site: sage for the sensor, cage or iage and pump for the pump, iob and cob. Ages and batteries change color at the limits set in Nightscout. Its sensor limits fit a 7-day sensor unless you change SAGE_WARN and SAGE_URGENT.

- [ ] **Step 2: Check it in a browser.** Run `node web/build.mjs` and open the settings page the way `scripts/screenshot_web_ui.py` does. Expected: the three faces are under "More faces" with pictures; adding one shows the note; removing it hides the note; nothing overflows at phone width.
- [ ] **Step 3: Render the README pictures:** `node scripts/render_faces.mjs`. Expected: three new files; `git status` shows no existing face picture changed.
- [ ] **Step 4: Update `README.md`:** "16 clock faces" becomes "19 clock faces"; a section for each face after "Battery and uptime", in the style of its neighbors, with its picture, what it shows, the Nightscout plugins it needs, and "Off by default"; the three faces in the feature list; and the sentence in "Active clock faces" that names Battery and uptime as the only face off out of the box, corrected to match `inactive_faces` in the factory settings.
  Leave "Try all 16 faces" in `www/index.html`: the site deploys as soon as `www/` changes on `main`, while its simulator has 16 faces until the next release. Tell the owner, so it changes with the release.
- [ ] **Step 5: Regenerate `docs/images/web-ui.png`** with `python3 scripts/screenshot_web_ui.py`, since the card shows the number of faces.
- [ ] **Step 6: Final checks.** `test/run_tests.sh` (now with the libraries `scripts/build.sh` installed, so nothing is skipped), `bash scripts/check_format.sh`, `python3 scripts/check_whitespace.py`, `scripts/build.sh`. Expected: all pass.
- [ ] **Step 7: Commit:** "Document the sensor, pump, and IoB and CoB faces".

---

## On a real clock

The owner decides when a clock is flashed. Until then, report these as not done:

- With the faces on, their values match the Nightscout page. A patch pump shows an age and no bar.
- With the faces off, the log shows no properties request.
- With `DEBUG_MEMORY`, compare free heap before and after the request, and its lowest point.
- With the properties address failing, readings keep arriving and no error shows.
- After updating a clock that has saved settings, the three faces are off and its rotation is unchanged.
