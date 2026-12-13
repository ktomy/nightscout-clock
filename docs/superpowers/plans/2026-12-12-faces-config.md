# Faces Config and Settings Migration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Keep each face's active flag and settings in one `faces` object keyed by face ID, and convert existing settings through a versioned migration, so that new faces can ship switched off.

**Architecture:** `src/SettingsMigration.h` (Arduino-free) upgrades saved settings step by step; `SettingsManager` runs it before the factory overlay and before every save. `web/src/js/schema.js` has the same steps for settings files. The settings page reads and writes nested settings by dotted path, such as `faces.unicorn.speed`.

**Tech Stack:** C++17 with ArduinoJson 7, plain JavaScript without packages, `g++` and `node --test` for host tests.

**Spec:** `docs/superpowers/specs/2026-12-12-faces-config-design.md`

## Global Constraints

- `CONFIG_VERSION` is `1`, in C++ and JavaScript. No `config_version` in `data/config_initial.json`. Missing means 0.
- A migration step may add keys. It never removes a key or changes the meaning of one.
- Factory values do not change: `big_text`, `value_and_diff`, `clock` and `unicorn` active, the other 12 not, `default_face` `"big_text"`.
- A face with no entry, or whose `active` is not `true`, is inactive.
- `default_face`, `face_schedule*` and `face_cycle_*` stay at the top level.
- The 16 faces of version 0, in this order: `simple`, `graph`, `graph_and_bg`, `big_text`, `value_and_diff`, `clock`, `unicorn`, `time_only`, `simple_dark`, `race_car`, `dragon`, `big_text_dark`, `rainbow_clock`, `big_text_rainbow`, `rainbow_mood`, `battery_uptime`. The first 12 are also 1.0.0's numeric IDs 0 to 11.
- Follow `AGENTS.md` and `CONTRIBUTING.md`: change only the lines a change needs; run `scripts/check_format.sh` after C++ changes and `scripts/check_whitespace.py` before each commit. Commits need an imperative title and a body saying what changed and why, without testing details.
- Work on a branch, `faces-config`. `src/BGSource.cpp` has an unrelated uncommitted change by the owner: never stage, stash or revert it. Stage files by name.
- Do not flash a clock or run Wokwi unless the owner asks.
- Tasks 2 and 3 must ship together: between them, the page writes `faces` and the firmware does not read it.

## Review Focus

1. A settings page left open during the update saves the old format to the new firmware: the face selection must survive (Task 3).
2. A converted config still holds the old keys: loading or previewing it again must not undo later edits to `faces` (Tasks 1 and 2).
3. A backup from a newer version names unknown faces, or unknown settings of a known face: those are ignored and the rest loads (Task 2).
4. Old keys of the wrong type, such as `inactive_faces: "graph"` or `face_unicorn: 3`: skipped, and factory values apply (Tasks 1 and 2).
5. A clock with every face active, `inactive_faces: []`: all 16 stay active although the factory settings switch 12 off (Task 1).

## Files

| File | Responsibility |
|---|---|
| `src/SettingsMigration.h` (new) | `CONFIG_VERSION`, the version 0 face list, migration steps |
| `test/test_settings_migration.cpp` (new) | Tests of the above, together with `src/SettingsOverlay.h` |
| `src/SettingsManager.cpp`, `src/Settings.h`, `src/SettingsSchedule.cpp` | Migrate on load and save, read `faces` |
| `src/BGDisplayManager.cpp`, `src/BGDisplayFaceSimpleDark.*`, `src/BGDisplayFaceBigTextDark.cpp` | Use the active faces and each dark face's color |
| `data/config_initial.json` | Factory `faces` |
| `web/src/js/{util,form,schema,cards}.js` | Dotted paths, migration, validation, import, controls |
| `web/simulator/simulator.js`, `scripts/render_faces.mjs`, `www/index.html` | Show every face |

---

### Task 1: Firmware migration function

**Files:**
- Create: `src/SettingsMigration.h`, `test/test_settings_migration.cpp`
- Modify: `test/run_tests.sh`, `.github/workflows/tests.yaml`, `AGENTS.md` (Testing Guidelines: the tests also use ArduinoJson)

**Interfaces:**
- Consumes: `overlaySettings(JsonVariant base, JsonVariantConst over)` from `src/SettingsOverlay.h`.
- Produces, in `src/SettingsMigration.h`, all `inline`:
  - `constexpr int CONFIG_VERSION = 1;`
  - `const char* const VERSION_0_FACES[]` (16 IDs)
  - `const char* numberedFaceId(int number)`: the ID for 0 to 11, otherwise `nullptr`
  - `void migrateSettings(JsonObject saved, int version)`

- [ ] **Step 1: Let host tests use ArduinoJson**

In `test/run_tests.sh`, take the ArduinoJson `src` folder from `ARDUINOJSON_SRC`, otherwise the first that exists of `.pio/libdeps/ulanzi_debug/ArduinoJson/src` and `.pio/libdeps/ulanzi/ArduinoJson/src`. Pass it as `-isystem`, so `-Werror` does not cover the library. A test file that contains `#include <ArduinoJson.h>` without the folder found prints `SKIP: <name> (ArduinoJson not found; build the firmware once)`, or counts as a failure when `CI` is set. In the `test` job of `tests.yaml`, after the repository checkout, check out `bblanchon/ArduinoJson` at `v7.4.3` with `path: ArduinoJson`, and set `ARDUINOJSON_SRC: ${{ github.workspace }}/ArduinoJson/src`.

- [ ] **Step 2: Write the failing test**

`test/test_settings_migration.cpp`, in the style of `test/test_alert_window.cpp` (static functions called from `main`, then a `puts`). Helpers: `JsonDocument parse(const char* json)`, and `JsonDocument boot(const char* saved)`, which migrates `saved` from its own `config_version` and overlays it on `FACTORY`:

```cpp
// "new_face" stands for a face added after version 0.
static const char* FACTORY = R"({"default_face": "big_text", "faces": {
    "simple": {"active": false}, "graph": {"active": false}, "big_text": {"active": true, "age_dots": "on"},
    "unicorn": {"active": true, "mane": "moving", "speed": "normal"},
    "simple_dark": {"active": false, "value_color": "white"},
    "big_text_dark": {"active": false, "value_color": "white", "age_dots": "off"},
    "new_face": {"active": false}}})";

static void selectionIsKeptAndNewFacesTakeTheFactoryValue() {
    JsonDocument doc = boot(R"({"inactive_faces": ["big_text", "graph"]})");
    assert(doc["faces"]["big_text"]["active"] == false);
    assert(doc["faces"]["graph"]["active"] == false);
    assert(doc["faces"]["simple"]["active"] == true);
    assert(doc["faces"]["new_face"]["active"] == false);
    assert(doc["config_version"] == CONFIG_VERSION);
    assert(doc["inactive_faces"].size() == 2);  // kept for an older firmware
}

static void everyFaceActiveStaysSo() {
    JsonDocument doc = boot(R"({"inactive_faces": []})");
    for (const char* id : VERSION_0_FACES) assert(doc["faces"][id]["active"] == true);
    assert(doc["faces"]["new_face"]["active"] == false);
}

static void numericIdsFrom100() {
    JsonDocument doc = boot(R"({"inactive_faces": [3, 11, 99]})");
    assert(doc["faces"]["big_text"]["active"] == false);
    assert(doc["faces"]["big_text_dark"]["active"] == false);
    assert(doc["faces"]["simple"]["active"] == true);
}

static void faceSettingsMoveAndTheDarkColorIsCopiedToBoth() {
    JsonDocument doc = boot(R"({"face_unicorn": {"mane": "still"}, "face_big_text_dark": {"age_dots": "on"},
        "face_simple_dark": {"value_color": "cyan"}})");
    assert(doc["faces"]["unicorn"]["mane"] == "still");
    assert(doc["faces"]["unicorn"]["speed"] == "normal");
    assert(doc["faces"]["simple_dark"]["value_color"] == "cyan");
    assert(doc["faces"]["big_text_dark"]["value_color"] == "cyan");
    assert(doc["faces"]["big_text_dark"]["age_dots"] == "on");
    // No inactive_faces: the factory selection applies.
    assert(doc["faces"]["unicorn"]["active"] == true);
    assert(doc["faces"]["simple"]["active"] == false);
}

static void oldKeysOfTheWrongTypeAreSkipped() {
    JsonDocument doc = boot(R"({"inactive_faces": "graph", "face_unicorn": 3, "face_simple_dark": []})");
    assert(doc["faces"]["big_text"]["active"] == true);
    assert(doc["faces"]["simple"]["active"] == false);
    assert(doc["faces"]["unicorn"]["mane"] == "moving");
    assert(doc["faces"]["big_text_dark"]["value_color"] == "white");
}

static void currentAndNewerSettingsAreLeftAlone() {
    for (const char* json : {R"({"config_version":1,"inactive_faces":[],"faces":{"simple":{"active":false}}})",
                             R"({"config_version":9,"inactive_faces":[],"faces":{"simple":{"active":false}}})"}) {
        JsonDocument doc = parse(json);
        migrateSettings(doc.as<JsonObject>(), doc["config_version"] | 0);
        assert(doc == parse(json));
    }
}

static void runningTheStepAgainGivesTheSameResult() {
    JsonDocument once = parse(R"({"inactive_faces": [0], "face_dragon": {"speed": "calm"}})");
    migrateSettings(once.as<JsonObject>(), 0);
    JsonDocument twice = once;
    migrateSettings(twice.as<JsonObject>(), 0);
    assert(once == twice);
}
```

- [ ] **Step 3: Run it and see it fail**

Run: `test/run_tests.sh`
Expected: `FAIL: test_settings_migration`, because `SettingsMigration.h` does not exist. The other tests pass.

- [ ] **Step 4: Implement `src/SettingsMigration.h`**

`migrateSettings` runs `if (version < 1) migrateToVersion1(saved);` and then, if `version < CONFIG_VERSION`, sets `saved["config_version"]`. Step 1:
- `inactive_faces` is an array: write `active` for each of `VERSION_0_FACES`; an entry is a string ID or a number read with `numberedFaceId`.
- `face_big_text`, `face_unicorn`, `face_race_car`, `face_simple_dark`, `face_big_text_dark` and `face_dragon`, each only if it is an object: copy its members into `faces[<id>]`.
- `face_simple_dark.value_color`, if it is a string, also goes to `faces.big_text_dark`.
- With none of the old keys, add nothing but the version.

Keep an existing `faces` object and write into it. Hold a `saved[...]` value in a named `JsonObjectConst` before iterating over it: newer GCC rejects the temporary under `-Werror`.

- [ ] **Step 5: Run the tests and the format check**

Run: `test/run_tests.sh && scripts/check_format.sh`
Expected: `PASS: test_settings_migration`, `All tests passed.`, no format errors.

- [ ] **Step 6: Commit** — title `Add a versioned migration for saved settings`

### Task 2: Settings page on `faces`

**Files:**
- Modify: `web/src/js/util.js`, `web/src/js/form.js` (`get`, `set`), `web/src/js/schema.js`, `web/src/js/cards.js` (`segmented`, `swatches`, `facesCard`, `faceDrawers`, the face settings functions, `faceScheduleCard`), `web/simulator/simulator.js:12`, `scripts/render_faces.mjs:173`
- Test: `test/test_schema.mjs`

**Interfaces:**
- Consumes: the list and rules of Task 1's migration.
- Produces:
  - `util.js`: `getPath(obj, path)`, `undefined` when a part is missing; `setPath(obj, path, value)`, in place, creating missing blocks. A path without dots is a plain key.
  - `form.get(path)` and `form.set(path, value)`, which emits `change` with that exact path.
  - `schema.js`: `CONFIG_VERSION = 1`, `VERSION_0_FACES`, `migrateSettings(c)` returning a migrated copy, `activeFaceIds(faces)`, `withActiveFaces(faces, ids)` returning a copy of `faces` with `active` set for every face in `FACES`.

- [ ] **Step 1: Write the failing tests**

Add the new functions to the list that `test_schema.mjs` loads. Tests, with `merge = (file, clock) => mergeSettingsFile(file, clock, { network: false, tzNames: TZ_NAMES })`:

```js
test("old face settings become faces, with each dark face getting the shared color", () => {
    const c = migrateSettings({ inactive_faces: [3, "graph"], face_unicorn: { mane: "still" }, face_simple_dark: { value_color: "cyan" } })
    assert.equal(c.config_version, CONFIG_VERSION)
    assert.deepEqual(c.faces.big_text, { active: false })
    assert.deepEqual(c.faces.graph, { active: false })
    assert.deepEqual(c.faces.unicorn, { active: true, mane: "still" })
    assert.deepEqual(c.faces.simple_dark, { active: true, value_color: "cyan" })
    assert.deepEqual(c.faces.big_text_dark, { active: true, value_color: "cyan" })
    assert.deepEqual(c.inactive_faces, [3, "graph"])
})

test("settings without old face keys, or with malformed ones, get no faces", () => {
    assert.ok(!("faces" in migrateSettings({ units: "mgdl" })))
    assert.ok(!("faces" in migrateSettings({ inactive_faces: "graph", face_unicorn: 3, face_simple_dark: [] })))
})

test("converted settings are not converted again, so later edits stay", () => {
    const c = normalizeLoaded({ ...validConfig(), config_version: undefined, inactive_faces: [] })
    c.faces = withActiveFaces(c.faces, ["clock"])
    assert.deepEqual(activeFaceIds(normalizeLoaded(buildSaveJson(c)).faces), ["clock"])
})

test("an old settings file sets faces, and leaves a face it does not know as the clock has it", () => {
    const clock = validConfig()
    clock.faces.new_face = { active: false }
    const { config, kept } = merge({ inactive_faces: ["big_text"], face_dragon: { speed: "calm" } }, clock)
    assert.deepEqual(kept, [])
    assert.equal(config.faces.big_text.active, false)
    assert.equal(config.faces.simple.active, true)
    assert.equal(config.faces.dragon.speed, "calm")
    assert.equal(config.faces.unicorn.mane, clock.faces.unicorn.mane)
    assert.deepEqual(config.faces.new_face, { active: false })
})

test("a settings file's faces load one by one", () => {
    const clock = validConfig()
    const { config, kept } = merge({ config_version: 9, faces: {
        later_face: { active: true },
        dragon: { active: true, speed: "lively", later_setting: 1 },
        unicorn: { active: false, speed: "warp" },
        simple: { active: "yes" },
    } }, clock)
    assert.deepEqual(kept.sort(), ["faces.simple", "faces.unicorn"])
    assert.ok(!("later_face" in config.faces))
    assert.deepEqual(config.faces.dragon, { active: true, speed: "lively" })
    assert.deepEqual(config.faces.unicorn, clock.faces.unicorn)
    assert.equal(config.config_version, clock.config_version)
})

test("each active dark face needs its own number color", () => {
    const c = validConfig()
    c.faces = withActiveFaces(c.faces, ["big_text", "big_text_dark"])
    c.faces.simple_dark.value_color = "green"
    assert.deepEqual(errorsOf(c), {})
    c.faces.big_text_dark.value_color = "green"
    assert.deepEqual(Object.keys(errorsOf(c)).sort(), ["bg_color_normal", "faces.big_text_dark.value_color"])
    assert.match(errorsOf(c)["faces.big_text_dark.value_color"], /Big text \(dark\)/)
})

test("at least one face stays active, and cycling needs two", () => {
    const c = validConfig()
    c.faces = withActiveFaces(c.faces, [])
    assert.ok(errorsOf(c).faces)
    c.faces = withActiveFaces(c.faces, ["big_text"])
    assert.deepEqual(errorsOf(c), {})
    assert.ok(errorsOf({ ...c, face_cycle_enabled: true }).faces)
})

test("the firmware and the page migrate the same faces to the same version", () => {
    const header = read("src/SettingsMigration.h")
    const list = header.slice(header.indexOf("VERSION_0_FACES"), header.indexOf("};"))
    assert.deepEqual([...list.matchAll(/"(\w+)"/g)].map(m => m[1]), VERSION_0_FACES)
    assert.match(header, new RegExp(`CONFIG_VERSION = ${CONFIG_VERSION};`))
})
```

- [ ] **Step 2: Run them and see them fail**

Run: `node --test test/test_schema.mjs`
Expected: FAIL, `migrateSettings is not defined`.

- [ ] **Step 3: Implement the paths and `schema.js`**

- `VERSION_0_FACES` is a literal list, and `NUMBERED_FACE_IDS` its first 12, so `FACES` can be reordered later. Update the comment that names `SettingsSchedule.cpp`.
- `normalizeLoaded` starts with `migrateSettings`, gives every face in `FACES` an entry (`{ active: false }` if missing), keeps entries of unknown faces, and repairs `default_face` as now. `readFaceIds` no longer handles `inactive_faces`.
- Validation: `inactive_faces` errors move to key `faces`, and `face_big_text_*` errors to `faces.big_text.*`. The dark color checks run for each of `simple_dark` and `big_text_dark` that is active, with keys `faces.<id>.value_color` and the face's name in place of "The dark faces'" in the messages.
- `KEY_OPTIONS` gets entries for every face setting: `faces.big_text.{early_stale_color,early_stale_minutes,age_dots}`, `faces.unicorn.{mane,speed,flow}`, `faces.race_car.speed`, `faces.dragon.speed`, `faces.simple_dark.value_color`, `faces.big_text_dark.{value_color,age_dots}`. Remove `inactive_faces` there and in `fitsSetting`.
- `mergeSettingsFile`: migrate the file first. Handle each face of the clock as its own key, `faces.<id>`: drop the settings the clock's face does not have, check the rest with `fitsSetting`, and lay it over the clock's face. An error on `faces` rejects every face taken; one on `faces.<id>.*` rejects that face. Add `config_version` to `NEVER_FROM_FILE`.
- `ClockConfig` typedef: `faces` replaces `inactive_faces`.

- [ ] **Step 4: Run the tests**

Run: `node --test test/test_schema.mjs`
Expected: PASS, with the factory settings still in the old format.

- [ ] **Step 5: Move the controls**

- `segmented` and `swatches`: drop `prop`; callers pass paths such as `"faces.unicorn.speed"`, and `field` gets the same string.
- Adding or removing a face is one `form.set("faces", withActiveFaces(...))`. Blocks that depend on the selection use the dependency `"faces"`, and the unicorn block uses `"faces.unicorn.mane"`. Dependencies match exactly, so a face's setting does not redraw the gallery.
- Replace `darkFaceSettings` with `simpleDarkSettings` (number color) and `bigTextDarkSettings` (number color and age dots). Help text under each color: "Urgent readings and the trend arrow keep the glucose colors, and old data uses the old data color." No face shares a drawer any more, so `faceDrawers` makes one per active face, titled with its name.
- The simulator and `render_faces.mjs` drop `inactive_faces: []` and instead set `faces` to `withActiveFaces(config.faces, FACES.map(f => f.id))` after `normalizeLoaded`.

- [ ] **Step 6: Check nothing uses the old keys**

Run: `grep -rnE "inactive_faces|face_(big_text|unicorn|race_car|simple_dark|big_text_dark|dragon)\b|prop:" web/src web/simulator scripts/render_faces.mjs`
Expected: only the migration in `web/src/js/schema.js`.

- [ ] **Step 7: Commit** — title `Edit face settings as one faces object`

### Task 3: Firmware and factory settings on `faces`

**Files:**
- Modify: `data/config_initial.json`, `src/Settings.h`, `src/SettingsManager.cpp`, `src/SettingsSchedule.cpp`, `src/BGDisplayManager.cpp` (`configureActiveFaces`), `src/BGDisplayFaceSimpleDark.h`, `src/BGDisplayFaceSimpleDark.cpp`, `src/BGDisplayFaceBigTextDark.cpp`, `openapi.yaml`
- Test: `test/test_schema.mjs`

**Interfaces:**
- Consumes: `CONFIG_VERSION`, `numberedFaceId`, `migrateSettings` (Task 1); `VERSION_0_FACES`, `activeFaceIds` (Task 2).
- Produces: `Settings::active_faces` (`std::vector<String>`) in place of `inactive_faces`; `BigTextDarkFaceSettings::value_color` (`DISPLAY_COLOR`, default `WHITE`); `showDarkReading(..., FONT_TYPE font, DISPLAY_COLOR numberColor) const`.

- [ ] **Step 1: Write the failing tests**

```js
test("the factory settings have every face, with four of them active", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    assert.deepEqual(Object.keys(factory.faces).sort(), FACES.map(f => f.id).sort())
    assert.ok(Object.values(factory.faces).every(f => typeof f.active === "boolean"))
    assert.deepEqual(activeFaceIds(factory.faces), ["big_text", "value_and_diff", "clock", "unicorn"])
    assert.ok(!("config_version" in factory))
    assert.ok(!Object.keys(factory).some(k => k === "inactive_faces" || /^face_(?!cycle_|schedule)/.test(k)))
})

test("the firmware migrates settings when it loads and before it saves them", () => {
    const manager = read("src/SettingsManager.cpp")
    const body = name => manager.slice(manager.indexOf(`SettingsManager_::${name}(`)).split("\n}\n")[0]
    const load = body("readConfigJsonFile"), save = body("trySaveJsonAsSettings")
    assert.ok(load.indexOf("migrateSettings(") > 0 && load.indexOf("migrateSettings(") < load.indexOf("overlaySettings("))
    assert.ok(save.indexOf("migrateSettings(") > 0 && save.indexOf("migrateSettings(") < save.indexOf('["config_version"] = CONFIG_VERSION'))
    assert.ok(save.indexOf('["config_version"] = CONFIG_VERSION') < save.indexOf("serializeJson("))
})
```

- [ ] **Step 2: Run them and see them fail**

Run: `node --test test/test_schema.mjs`
Expected: the two new tests FAIL.

- [ ] **Step 3: Change the factory settings**

Replace `inactive_faces` and the six `face_*` blocks with `faces`, one line per face, in the order of the global list. Use the values in the spec's example; the nine faces it leaves out have only `active`.

- [ ] **Step 4: Change the firmware**

- `readConfigJsonFile`: after parsing, `migrateSettings(savedDoc.as<JsonObject>(), savedDoc["config_version"] | 0)`. If `savedDoc.overflowed()`, fail as the overlay's overflow check does, or a clock short of memory would lose its faces.
- `trySaveJsonAsSettings`: migrate `doc` the same way, then set `config_version` to `CONFIG_VERSION`.
- Loading: fill `active_faces` from the entries of `faces` whose `active` is `true`, and read each face's settings from `faces.<id>` with today's fallbacks.
- `saveSettingsToFile`: remove the writes of `inactive_faces` and the face blocks. The firmware never changes them, so leaving `faces` as read keeps entries of a newer version. Say so in a comment.
- `configureActiveFaces`: a face is active if `active_faces` has its ID.
- The dark faces each pass their own `value_color` to `showDarkReading`.
- `readFaceId` uses `numberedFaceId`; delete `NUMBERED_FACE_IDS` from `SettingsSchedule.cpp`.

- [ ] **Step 5: Update `openapi.yaml`**

In `ClockConfig`, replace `inactive_faces` and the `face_*` blocks with `faces`: an object with a property for each of the six faces that have settings, keeping today's enums and adding `active: { type: boolean }` (and `value_color` for `big_text_dark`), and `additionalProperties` describing an object with `active`. Add `config_version: { type: integer, minimum: 0 }`, described as set by the firmware on every save.

- [ ] **Step 6: Test and build**

Run: `test/run_tests.sh && scripts/check_format.sh && scripts/build.sh`
Expected: `All tests passed.`, no format errors, and a successful build, which also compiles the preview.

Run: `node scripts/render_faces.mjs --out <temporary folder>`, and compare with pictures rendered the same way from `main`, not with `docs/images/faces/`, whose `dragon.png` is already out of date.
Expected: 16 pictures, identical to those from `main`.

- [ ] **Step 7: Check the page in a browser**

With the built `data/index.html.gz` and the mocked requests of `scripts/screenshot_web_ui.py`, serve a 1.5.0 config run through `migrateSettings`. Check: the gallery shows its selection; adding and removing faces moves the default face when needed; each dark face has its own drawer and color; changing the unicorn's mane shows or hides its speed; Discard restores everything; the saved JSON has the edits in `faces` and the old keys unchanged.

- [ ] **Step 8: Commit** — title `Keep each face's settings and active flag in faces`

### Task 4: Home page and documentation

**Files:**
- Modify: `www/index.html:530`, `CONTRIBUTING.md` ("Adding a clock face"), `AGENTS.md` ("Compatibility and Validation Scope"), `README.md` (the Simple (dark) and Big text (dark) sections)

**Interfaces:**
- Consumes: the factory `faces` (Task 3). The page gets its firmware and factory settings from the latest release, so it meets both formats.

- [ ] **Step 1: Home page**

In `boot()`, keep `inactive_faces: []` for a release with the old format, and when `factory.faces` exists add a copy of it with every `active` set to `true`. Say in a comment that the first part can go once a release has `faces`.

- [ ] **Step 2: Check both formats**

Build the simulator with `node web/build.mjs --simulator` into a temporary copy of `www/`, and serve it twice: with the new factory settings and preview, and with those of release `v-1.5.0` (`gh release download v-1.5.0`).
Expected: the live clock's arrows reach all 16 faces both times.

- [ ] **Step 3: Documentation**

- `CONTRIBUTING.md`: a new face also needs an entry in `faces` in `data/config_initial.json`, with `active` (normally `false`) and the factory values of its settings. Existing clocks get that entry at the update. The IDs are stored in `default_face`, `faces` and schedule rows.
- `AGENTS.md`: replace "A renamed or reinterpreted setting needs explicit handling; otherwise, do not add migration code…" with these rules. A set the firmware defines is an object keyed by ID, never a list, because a saved list replaces the factory one. A renamed or reinterpreted setting gets a new key and a step in `src/SettingsMigration.h` and in `migrateSettings` in `web/src/js/schema.js`, with `CONFIG_VERSION` raised in both; the old key stays for going back. Keep the rest: no legacy fallbacks or downgrade code beyond this unless requested.
- `README.md`: each dark face has its own number color, set in its own drawer.

- [ ] **Step 4: Run the checks**

Run: `test/run_tests.sh && python3 scripts/check_whitespace.py`
Expected: `All tests passed.` and `No whitespace problems.`

- [ ] **Step 5: Commit** — title `Document the faces settings and migration rules`

### Task 5: On a clock, when the owner says so

- [ ] **Step 1:** Put a clock on 1.5.0, change its active faces, the unicorn's speed and the dark color, and download its settings.
- [ ] **Step 2:** Install the new firmware with `scripts/ota.sh`. Expected: the same active faces and colors, also after a restart without saving.
- [ ] **Step 3:** Change the faces and save, then go back to 1.5.0 from the Firmware card. Expected: the selection from Step 1.
- [ ] **Step 4:** Install the new firmware again. Expected: the selection from Step 3.
- [ ] **Step 5:** Load the file from Step 1. Expected: no settings listed as kept, and the selection from Step 1.
