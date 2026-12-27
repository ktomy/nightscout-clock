// Tests the settings page's real conversion and validation code from web/src/js/schema.js.
import assert from "node:assert/strict"
import fs from "node:fs"
import path from "node:path"
import test from "node:test"
import vm from "node:vm"
import { fileURLToPath } from "node:url"

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..")
const read = file => fs.readFileSync(path.join(ROOT, file), "utf8")

// The page's scripts are classic scripts sharing one scope, so load them the same way.
const { CONFIG_VERSION, FACES, VERSION_0_FACES, activeFaceIds, buildSaveJson, compareVersions, firmwareFileInfo, firmwareOffer, getPath, inRangeText, isValidRtttl, mergeSettingsFile, mgdlToText, migrateSettings, normalizeLoaded, parseNightscoutUrl, readingText, setPath, snoozeCoversRepeat, stepShown, tabOfKey, textToMgdl, validateConfig, withActiveFaces } =
    vm.runInThisContext(`(function () {
        ${read("web/src/js/util.js")}
        ${read("web/src/js/schema.js")}
        return { CONFIG_VERSION, FACES, VERSION_0_FACES, activeFaceIds, buildSaveJson, compareVersions, firmwareFileInfo, firmwareOffer, getPath, inRangeText, isValidRtttl, mergeSettingsFile, mgdlToText, migrateSettings, normalizeLoaded, parseNightscoutUrl, readingText, setPath, snoozeCoversRepeat, stepShown, tabOfKey, textToMgdl, validateConfig, withActiveFaces }
    })()`)

const TZ_NAMES = new Set(["Europe/Berlin"])

/** Factory settings with the fields a user must fill in before saving. */
function validConfig(overrides = {}) {
    return normalizeLoaded({
        ...JSON.parse(read("data/config_initial.json")),
        ssid: "home",
        password: "password1",
        data_source: "nightscout",
        nightscout_url: "https://ns.example.com/",
        units: "mgdl",
        tz: "Europe/Berlin",
        tz_libc: "CET-1CEST,M3.5.0,M10.5.0/3",
        ...overrides,
    })
}
const errorsOf = config => validateConfig(config, { openNetwork: false, tzNames: TZ_NAMES })

test("factory settings are valid once the required fields are filled in", () => {
    assert.deepEqual(errorsOf(validConfig()), {})
})

test("factory settings choose no data source, so the page asks for one", () => {
    assert.equal(JSON.parse(read("data/config_initial.json")).data_source, "")
    assert.ok(errorsOf(validConfig({ data_source: "" })).data_source)
})

test("the no data timer accepts 6 to 60 minutes only when it is enabled", () => {
    const timerError = minutes => errorsOf(validConfig({ custom_nodatatimer_enable: true, custom_nodatatimer: minutes })).custom_nodatatimer
    assert.ok(timerError(5))
    assert.equal(timerError(6), undefined)
    assert.equal(timerError(60), undefined)
    assert.ok(timerError(61))
    assert.equal(errorsOf(validConfig({ custom_nodatatimer_enable: false, custom_nodatatimer: 5 })).custom_nodatatimer, undefined)
})

test("a custom MAC address must be well formed and unicast", () => {
    const macError = mac => errorsOf(validConfig({ custom_mac: mac })).custom_mac
    assert.equal(macError(""), undefined)
    assert.equal(macError("A4:83:E7:2B:10:9C"), undefined)
    assert.ok(macError("A4:83:E7:2B:10"))
    assert.ok(macError("A5:83:E7:2B:10:9C"))
})

test("a LibreLink Up password needs 8 characters and has no upper limit", () => {
    const passwordError = password =>
        errorsOf(validConfig({ data_source: "librelinkup", librelinkup_email: "me@example.com", librelinkup_password: password }))
            .librelinkup_password
    assert.ok(passwordError("1234567"))
    assert.equal(passwordError("12345678"), undefined)
    assert.equal(passwordError("x".repeat(22)), undefined)
    assert.equal(passwordError("x".repeat(64)), undefined)
})

test("textToMgdl converts both units and rejects other input", () => {
    assert.equal(textToMgdl("110", "mgdl"), 110)
    assert.equal(textToMgdl("5.5", "mmol"), 99)
    assert.ok(Number.isNaN(textToMgdl("5.5", "mgdl")))
    assert.ok(Number.isNaN(textToMgdl("abc", "mmol")))
})

test("stepShown moves a limit by one shown value, 1 mg/dl or 0.1 mmol/l", () => {
    assert.equal(stepShown(180, "mgdl", 1), 181)
    assert.equal(stepShown(70, "mgdl", -1), 69)
    assert.equal(stepShown(textToMgdl("10.0", "mmol"), "mmol", 1), textToMgdl("10.1", "mmol"))
    assert.equal(stepShown(textToMgdl("3.9", "mmol"), "mmol", -1), textToMgdl("3.8", "mmol"))
    for (let tenths = 21; tenths <= 298; tenths++) {
        const text = (tenths / 10).toFixed(1)
        assert.equal(mgdlToText(stepShown(textToMgdl(text, "mmol"), "mmol", 1), "mmol"), ((tenths + 1) / 10).toFixed(1))
        assert.equal(mgdlToText(stepShown(textToMgdl(text, "mmol"), "mmol", -1), "mmol"), ((tenths - 1) / 10).toFixed(1))
    }
})

test("inRangeText shows the readings between the low and high limits", () => {
    assert.equal(inRangeText(70, 180, "mgdl"), "71 – 179")
    assert.equal(inRangeText(textToMgdl("5.0", "mmol"), textToMgdl("10.1", "mmol"), "mmol"), "5.1 – 10.0")
    assert.equal(inRangeText("", 180, "mgdl"), " – 180")
})

test("readingText shows the sensor limits as LOW and HIGH, as the clock does", () => {
    for (const units of ["mgdl", "mmol"]) {
        assert.equal(readingText(39, units), "LOW")
        assert.equal(readingText(401, units), "HIGH")
        assert.equal(readingText(450, units), "HIGH")
    }
    assert.equal(readingText(38, "mgdl"), "38")
    assert.equal(readingText(400, "mgdl"), "400")
    assert.equal(readingText(400, "mmol"), "22.2")
    assert.equal(readingText(40, "mmol"), "2.2")
})

test("mgdlToText converts mmol/l the way Nightscout and the clock show it", () => {
    assert.equal(mgdlToText(54, "mmol"), "3.0")
    assert.equal(mgdlToText(55, "mmol"), "3.1")
    assert.equal(mgdlToText(99, "mmol"), "5.5")
    assert.equal(mgdlToText(109, "mmol"), "6.1")
    assert.equal(mgdlToText(181, "mmol"), "10.0")
    assert.equal(mgdlToText(250, "mmol"), "13.9")
    assert.equal(mgdlToText(110, "mgdl"), "110")
})

test("every mmol/l input from 2.0 to 29.9 reads back unchanged", () => {
    for (let tenths = 20; tenths <= 299; tenths++) {
        const text = (tenths / 10).toFixed(1)
        assert.equal(mgdlToText(textToMgdl(text, "mmol"), "mmol"), text)
    }
})

test("parseNightscoutUrl splits an address and falls back to empty HTTPS", () => {
    assert.deepEqual(parseNightscoutUrl("HTTP://ns.example.com:1337/"), { protocol: "http", host: "ns.example.com", port: "1337" })
    assert.deepEqual(parseNightscoutUrl("not a url"), { protocol: "https", host: "", port: "" })
})

test("isValidRtttl requires a name, defaults and notes", () => {
    assert.ok(isValidRtttl("beep:d=4,o=5,b=100:c,e,g"))
    assert.ok(!isValidRtttl("beep:d=4,o=5:c"))
    assert.ok(!isValidRtttl("just text"))
})

test("tabOfKey finds the tab that shows a setting", () => {
    assert.equal(tabOfKey("custom_hostname"), "system")
    assert.equal(tabOfKey("alarm_low_enabled"), "alarms")
    assert.equal(tabOfKey("low_mgdl"), "glucose")
    assert.equal(tabOfKey("brightness_level"), "display")
})

test("a settings file cannot change the login, and changes the network only when asked", () => {
    const clock = validConfig()
    const file = { web_auth_enable: true, web_auth_password: "password1", ssid: "other", not_a_setting: 1 }

    const merged = mergeSettingsFile(file, clock, { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.web_auth_enable, clock.web_auth_enable)
    assert.equal(merged.config.ssid, "home")
    assert.ok(!("not_a_setting" in merged.config))

    assert.equal(mergeSettingsFile(file, clock, { network: true, tzNames: TZ_NAMES }).config.ssid, "other")
})

test("a settings file value that fails validation keeps the clock's value", () => {
    const merged = mergeSettingsFile({ custom_nodatatimer: 5 }, validConfig({ custom_nodatatimer: 20 }), { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.custom_nodatatimer, 20)
    assert.deepEqual(merged.kept, ["custom_nodatatimer"])
})

test("red brightness is level 102 and saves as brightness_mode red", () => {
    const saved = buildSaveJson(validConfig({ brightness_level: 102 }))
    assert.equal(saved.brightness_level, 102)
    assert.equal(saved.brightness_mode, "red")
    assert.equal(buildSaveJson(validConfig({ brightness_level: 101 })).brightness_mode, "auto_dimmed")
    assert.equal(buildSaveJson(validConfig({ brightness_level: 10 })).brightness_mode, "manual")
})

test("a settings file takes red brightness, also in the schedule, and keeps the clock's value for 103", () => {
    const clock = validConfig()
    const row = brightness => ({ time: "22:00", face: clock.default_face, brightness })
    const merged = mergeSettingsFile({ brightness_level: 102, face_schedule: [row(102)] }, clock, { network: false, tzNames: TZ_NAMES })
    assert.deepEqual(merged.kept, [])
    assert.equal(merged.config.brightness_level, 102)
    assert.deepEqual(merged.config.face_schedule, [row(102)])
    assert.deepEqual(buildSaveJson(merged.config).face_schedule, [row(102)])

    const rejected = mergeSettingsFile({ brightness_level: 103, face_schedule: [row(103)] }, clock, { network: false, tzNames: TZ_NAMES })
    assert.deepEqual(rejected.kept, ["brightness_level", "face_schedule"])
})

const ALERTS = ["high", "low", "urgent_low"]
const OFFERED_REPEATS = [60, 120, 300, 600, 900, 1200, 1800]
const allAlertsOn = { alarm_high_enabled: true, alarm_low_enabled: true, alarm_urgent_low_enabled: true }

test("each alert repeats every 5 minutes by default, and the shared repeat setting is gone", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    for (const t of ALERTS) assert.equal(factory[`alarm_${t}_repeat_interval_seconds`], 300)
    assert.ok(!("alarm_repeat_interval_seconds" in factory))
    assert.deepEqual(errorsOf(validConfig(allAlertsOn)), {})
})

test("the page, the firmware and the API offer the same repeat intervals", () => {
    const header = read("src/BGAlarmSchedule.h")
    const validator = header.slice(header.indexOf("isValidAlarmRepeatInterval"), header.indexOf("default:"))
    assert.deepEqual([...validator.matchAll(/case (\d+):/g)].map(m => Number(m[1])), OFFERED_REPEATS)
    for (const t of ALERTS) {
        assert.match(read("openapi.yaml"), new RegExp(`alarm_${t}_repeat_interval_seconds: \\{ type: integer, enum: \\[${OFFERED_REPEATS.join(", ")}\\] \\}`))
        assert.match(read("src/SettingsManager.cpp"), new RegExp(`readAlarmRepeatInterval\\(\\(\\*doc\\)\\["alarm_${t}_repeat_interval_seconds"\\]\\)`))
    }
    const config = validConfig(allAlertsOn)
    for (const seconds of OFFERED_REPEATS) {
        assert.deepEqual(errorsOf({ ...config, alarm_high_repeat_interval_seconds: seconds, alarm_high_snooze_interval: 0 }), {})
    }
})

test("an enabled alert needs a repeat interval the page offers", () => {
    for (const t of ALERTS) {
        const key = `alarm_${t}_repeat_interval_seconds`
        // Set after loading, which would replace them with 5 minutes.
        assert.ok(errorsOf({ ...validConfig(allAlertsOn), [key]: 180 })[key])
        assert.ok(errorsOf({ ...validConfig(allAlertsOn), [key]: 2 })[key])
        assert.ok(errorsOf({ ...validConfig(allAlertsOn), [key]: "" })[key])
        assert.deepEqual(errorsOf({ ...validConfig({ [`alarm_${t}_enabled`]: false }), [key]: 180 }), {})
    }
})

test("snoozeCoversRepeat lets a snooze be no shorter than the repeat interval", () => {
    assert.ok(snoozeCoversRepeat(5, 300))
    assert.ok(snoozeCoversRepeat(30, 1800))
    assert.ok(!snoozeCoversRepeat(5, 600))
    assert.ok(!snoozeCoversRepeat(15, 1200))
    // Until the next trigger outlasts any repeat interval.
    assert.ok(snoozeCoversRepeat(0, 1800))
    assert.ok(snoozeCoversRepeat("10", "600"))
    assert.ok(!snoozeCoversRepeat("10", "900"))
})

test("an alert's repeat interval cannot be longer than its snooze time", () => {
    for (const t of ALERTS) {
        const key = `alarm_${t}_repeat_interval_seconds`, snooze = `alarm_${t}_snooze_interval`
        const errors = errorsOf(validConfig({ ...allAlertsOn, [key]: 1200, [snooze]: 15 }))
        assert.deepEqual(Object.keys(errors), [key])
        assert.match(errors[key], /snooze/)
        assert.deepEqual(errorsOf(validConfig({ ...allAlertsOn, [key]: 1200, [snooze]: 30 })), {})
        assert.deepEqual(errorsOf(validConfig({ ...allAlertsOn, [key]: 900, [snooze]: 15 })), {})
        assert.deepEqual(errorsOf(validConfig({ ...allAlertsOn, [key]: 1800, [snooze]: 0 })), {})
        // Intensive mode does not use the repeat interval, and a switched-off alert is not checked.
        assert.deepEqual(errorsOf(validConfig({ ...allAlertsOn, alarm_intensive_mode: true, [key]: 1800, [snooze]: 5 })), {})
        assert.deepEqual(errorsOf(validConfig({ [key]: 1800, [snooze]: 5 })), {})
    }
})

test("the issue's example, high every 20, low every 10 and urgent low every 5 minutes, is valid", () => {
    assert.deepEqual(errorsOf(validConfig({ ...allAlertsOn,
        alarm_high_repeat_interval_seconds: 1200, alarm_low_repeat_interval_seconds: 600, alarm_urgent_low_repeat_interval_seconds: 300 })), {})
})

test("loading reads each alert's repeat interval as a number and replaces one the page does not offer with 5 minutes", () => {
    const loaded = normalizeLoaded({ ...JSON.parse(read("data/config_initial.json")),
        alarm_high_repeat_interval_seconds: "1200", alarm_low_repeat_interval_seconds: 180, alarm_urgent_low_repeat_interval_seconds: undefined })
    assert.equal(loaded.alarm_high_repeat_interval_seconds, 1200)
    assert.equal(loaded.alarm_low_repeat_interval_seconds, 300)
    assert.equal(loaded.alarm_urgent_low_repeat_interval_seconds, 300)
})

test("settings from before per-alert repeat intervals repeat every 5 minutes, whatever their shared interval", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    const old = Object.fromEntries(Object.entries(factory).filter(([k]) => !/^alarm_\w+_repeat_interval_seconds$/.test(k)))
    const loaded = normalizeLoaded({ ...old, alarm_repeat_interval_seconds: 60 })
    for (const t of ALERTS) assert.equal(loaded[`alarm_${t}_repeat_interval_seconds`], 300)
    // A settings file from that version changes no repeat interval.
    const merged = mergeSettingsFile({ alarm_repeat_interval_seconds: 60 }, validConfig(), { network: false, tzNames: TZ_NAMES })
    assert.deepEqual(merged.kept, [])
    for (const t of ALERTS) assert.equal(merged.config[`alarm_${t}_repeat_interval_seconds`], 300)
})

test("a settings file takes offered repeat intervals and keeps the clock's value for others", () => {
    const clock = validConfig()
    const merged = mergeSettingsFile({ alarm_high_repeat_interval_seconds: 1200, alarm_low_repeat_interval_seconds: 180 }, clock, { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.alarm_high_repeat_interval_seconds, 1200)
    assert.equal(merged.config.alarm_low_repeat_interval_seconds, 300)
    assert.deepEqual(merged.kept, ["alarm_low_repeat_interval_seconds"])
})

test("a settings file's repeat interval longer than the snooze keeps the clock's value", () => {
    const clock = validConfig({ alarm_urgent_low_snooze_interval: 15 })
    const merged = mergeSettingsFile({ alarm_urgent_low_repeat_interval_seconds: 1800 }, clock, { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.alarm_urgent_low_repeat_interval_seconds, 300)
    assert.deepEqual(merged.kept, ["alarm_urgent_low_repeat_interval_seconds"])

    const withSnooze = mergeSettingsFile({ alarm_urgent_low_repeat_interval_seconds: 1800, alarm_urgent_low_snooze_interval: 30 }, clock, { network: false, tzNames: TZ_NAMES })
    assert.equal(withSnooze.config.alarm_urgent_low_repeat_interval_seconds, 1800)
    assert.deepEqual(withSnooze.kept, [])
})

test("the repeat intervals are on the alarms tab", () => {
    for (const t of ALERTS) assert.equal(tabOfKey(`alarm_${t}_repeat_interval_seconds`), "alarms")
})

test("versions compare by number, with missing parts as zero", () => {
    assert.ok(compareVersions("1.3.10", "1.3.9") > 0)
    assert.ok(compareVersions("1.3.5", "1.4.0") < 0)
    assert.equal(compareVersions("1.4", "1.4.0"), 0)
})

const BOTH = version => ({ release: version, debug: version })
// Plain objects, because the offer comes from the vm context and deepEqual compares prototypes.
const offerOf = (...args) => JSON.parse(JSON.stringify(firmwareOffer(...args)))

test("a newer version is offered as both builds, release first, whichever build the clock runs", () => {
    const update = { type: "update", version: "1.4.0", kinds: ["release", "debug"], defaultKind: "release" }
    assert.deepEqual(offerOf("1.3.5", false, BOTH("1.4.0")), update)
    assert.deepEqual(offerOf("1.3.5", true, BOTH("1.4.0")), update)
})

test("the same version is offered only as the other build, never as an update", () => {
    assert.deepEqual(offerOf("1.3.5", false, BOTH("1.3.5")), { type: "switch", version: "1.3.5", kind: "debug" })
    assert.deepEqual(offerOf("1.3.5", true, BOTH("1.3.5")), { type: "switch", version: "1.3.5", kind: "release" })
})

test("nothing is offered when the clock is ahead of nsclock.app", () => {
    assert.deepEqual(offerOf("1.4.0", false, BOTH("1.3.5")), { type: "ahead", version: "1.3.5" })
    assert.deepEqual(offerOf("1.4.0", true, BOTH("1.3.5")), { type: "ahead", version: "1.3.5" })
})

test("a build missing from nsclock.app is not offered", () => {
    assert.deepEqual(offerOf("1.3.5", false, { release: "1.4.0" }),
        { type: "update", version: "1.4.0", kinds: ["release"], defaultKind: "release" })
    assert.deepEqual(offerOf("1.3.5", false, { release: "1.3.5" }), { type: "latest", version: "1.3.5" })
    assert.deepEqual(offerOf("1.3.5", true, { debug: "1.3.5" }), { type: "latest", version: "1.3.5" })
})

test("only the newest version is offered while the two builds differ", () => {
    assert.deepEqual(offerOf("1.3.5", false, { release: "1.4.0", debug: "1.3.6" }),
        { type: "update", version: "1.4.0", kinds: ["release"], defaultKind: "release" })
    assert.deepEqual(offerOf("1.3.5", false, { release: "1.3.6", debug: "1.4.0" }),
        { type: "update", version: "1.4.0", kinds: ["debug"], defaultKind: "debug" })
})

test("unreadable versions offer nothing", () => {
    assert.deepEqual(offerOf("1.3.5", false, {}), { type: "unknown" })
    assert.deepEqual(offerOf("", false, BOTH("1.4.0")), { type: "unknown" })
})

test("a firmware file names its version and build; other files are refused", () => {
    const file = text => new TextEncoder().encode(text)
    const info = bytes => JSON.parse(JSON.stringify(firmwareFileInfo(bytes)))
    assert.deepEqual(info(file("\x00\xe9junkNSCLOCK-OTA-1:1.4.0:release\x00more")), { version: "1.4.0", debug: false })
    assert.deepEqual(info(file("NNSCLOCK-OTA-1:1.4.0:debug\x00")), { version: "1.4.0", debug: true })
    assert.equal(firmwareFileInfo(file("\x00\xe9 a firmware from before updates")), null)
    assert.equal(firmwareFileInfo(file("NSCLOCK-OTA-1:1.4.0:other\x00")), null)
    assert.deepEqual(info(file("NSCLOCK-OTA-1:1.4.0:release")), { version: "1.4.0", debug: false })
    // A local build may have any version name; ota.sh reads it the same way (scripts/ota.sh).
    assert.deepEqual(info(file("NSCLOCK-OTA-1:dev-2:debug\x00")), { version: "dev-2", debug: true })
})

test("the firmware's marker matches the one the page looks for", () => {
    const source = read("src/FirmwareUpdateManager.cpp")
    assert.match(source, /#define MARKER_PREFIX "NSCLOCK-OTA-1:"/)
    assert.match(read("web/src/js/schema.js"), /const FIRMWARE_MARKER = "NSCLOCK-OTA-1:"/)
})

test("the no-data alert is off by default, and its factory times are valid", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    assert.equal(factory.alarm_no_data_enabled, false)
    assert.equal(factory.alarm_no_data_minutes, 20)
    assert.equal(factory.alarm_no_data_repeat_interval_seconds, 600)
    assert.equal(factory.alarm_no_data_snooze_interval, 20)
    assert.ok(isValidRtttl(factory.alarm_no_data_melody))
    assert.deepEqual(errorsOf(validConfig({ alarm_no_data_enabled: true })), {})
    assert.equal(tabOfKey("alarm_no_data_minutes"), "alarms")
})

test("the no-data alert offers 10 to 60 minutes without a reading", () => {
    for (const minutes of [10, 15, 20, 30, 45, 60]) {
        assert.deepEqual(errorsOf(validConfig({ alarm_no_data_enabled: true, alarm_no_data_minutes: minutes })), {})
    }
    for (const minutes of [0, 5, 9, 25, 90, ""]) {
        assert.ok(errorsOf(validConfig({ alarm_no_data_enabled: true, alarm_no_data_minutes: minutes })).alarm_no_data_minutes)
    }
    // A switched-off alert is not checked.
    assert.deepEqual(errorsOf(validConfig({ alarm_no_data_minutes: 5 })), {})
})

test("the no-data alert snoozes for 10 minutes to 2 hours or until data returns", () => {
    const on = { alarm_no_data_enabled: true, alarm_no_data_repeat_interval_seconds: 600 }
    for (const snooze of [10, 20, 30, 60, 120, 0]) {
        assert.deepEqual(errorsOf(validConfig({ ...on, alarm_no_data_snooze_interval: snooze })), {})
    }
    for (const snooze of [5, 15]) {
        assert.ok(errorsOf(validConfig({ ...on, alarm_no_data_snooze_interval: snooze })).alarm_no_data_snooze_interval)
    }
    // Every repeat interval is offered, as long as the snooze covers it.
    for (const seconds of OFFERED_REPEATS) {
        assert.deepEqual(errorsOf(validConfig({ ...on, alarm_no_data_repeat_interval_seconds: seconds, alarm_no_data_snooze_interval: 0 })), {})
    }
    const errors = errorsOf(validConfig({ ...on, alarm_no_data_repeat_interval_seconds: 1800, alarm_no_data_snooze_interval: 20 }))
    assert.deepEqual(Object.keys(errors), ["alarm_no_data_repeat_interval_seconds"])
})

test("a settings file takes the no-data alert's offered times and keeps the clock's value for others", () => {
    const clock = validConfig()
    const merged = mergeSettingsFile({ alarm_no_data_minutes: 45, alarm_no_data_snooze_interval: 15 }, clock, { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.alarm_no_data_minutes, 45)
    assert.equal(merged.config.alarm_no_data_snooze_interval, 20)
    assert.deepEqual(merged.kept, ["alarm_no_data_snooze_interval"])
    const loaded = normalizeLoaded({ ...clock, alarm_no_data_minutes: "30" })
    assert.equal(loaded.alarm_no_data_minutes, 30)
})

test("the firmware reads the no-data alert's settings", () => {
    const manager = read("src/SettingsManager.cpp")
    for (const key of ["enabled", "minutes", "snooze_interval", "repeat_interval_seconds", "melody"]) {
        assert.match(manager, new RegExp(`\\(\\*doc\\)\\["alarm_no_data_${key}"\\]`))
    }
    assert.match(manager, /readAlertWindows\(\(\*doc\)\["alarm_no_data_alert_windows"\]\)/)
    assert.match(read("openapi.yaml"), new RegExp(`alarm_no_data_repeat_interval_seconds: \\{ type: integer, enum: \\[${OFFERED_REPEATS.join(", ")}\\] \\}`))
})

test("intensive mode leaves the no-data alert's repeat interval in force", () => {
    const on = { alarm_no_data_enabled: true, alarm_intensive_mode: true }
    // The snooze still has to cover the repeat interval, which intensive mode does not replace.
    const errors = errorsOf(validConfig({ ...on, alarm_no_data_repeat_interval_seconds: 1800, alarm_no_data_snooze_interval: 20 }))
    assert.deepEqual(Object.keys(errors), ["alarm_no_data_repeat_interval_seconds"])
    assert.deepEqual(errorsOf(validConfig({ ...on, alarm_no_data_repeat_interval_seconds: 1800, alarm_no_data_snooze_interval: 30 })), {})
    // A glucose alert's repeat interval is not used in intensive mode.
    assert.deepEqual(errorsOf(validConfig({ ...on, alarm_low_enabled: true, alarm_low_repeat_interval_seconds: 1800, alarm_low_snooze_interval: 5 })), {})
    assert.match(read("src/BGAlarmManager.cpp"), /alarm_no_data_snooze_minutes, false\)/)
})

// ---------- faces ----------
const merge = (file, clock) => mergeSettingsFile(file, clock, { network: false, tzNames: TZ_NAMES })

test("a path reads and writes a nested setting, and a plain key is a path of one part", () => {
    const c = { units: "mgdl", faces: { unicorn: { speed: "calm" } } }
    assert.equal(getPath(c, "units"), "mgdl")
    assert.equal(getPath(c, "faces.unicorn.speed"), "calm")
    assert.equal(getPath(c, "faces.dragon.speed"), undefined)
    assert.equal(getPath(c, "units.speed.x"), undefined)
    setPath(c, "units", "mmol")
    setPath(c, "faces.unicorn.speed", "lively")
    setPath(c, "faces.dragon.speed", "calm")
    assert.deepEqual(c, { units: "mmol", faces: { unicorn: { speed: "lively" }, dragon: { speed: "calm" } } })
})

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
    const c = validConfig({ bg_color_normal: "cyan" })
    c.faces = withActiveFaces(c.faces, ["big_text", "big_text_dark"])
    c.faces.simple_dark.value_color = "cyan"
    assert.deepEqual(errorsOf(c), {})
    c.faces.big_text_dark.value_color = "cyan"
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

test("a settings file does not touch the old face keys a converted clock keeps for an earlier firmware", () => {
    const clock = normalizeLoaded({ ...validConfig(), inactive_faces: [], face_unicorn: { mane: "still" } })
    const { config, kept } = merge({ inactive_faces: ["graph"], face_unicorn: { mane: "moving" } }, clock)
    assert.deepEqual(kept, [])
    assert.deepEqual(config.inactive_faces, [])
    assert.deepEqual(config.face_unicorn, { mane: "still" })
    assert.equal(config.faces.graph.active, false)
    assert.equal(config.faces.unicorn.mane, "moving")
})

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

test("each alert has a volume that is the maximum from the factory", () => {
    const factory = JSON.parse(read("data/config_initial.json"))
    const manager = read("src/SettingsManager.cpp")
    for (const t of [...ALERTS, "no_data"]) {
        const key = `alarm_${t}_volume`
        assert.equal(factory[key], 4)
        assert.equal(tabOfKey(key), "alarms")
        for (const volume of [1, 2, 3, 4]) assert.deepEqual(errorsOf(validConfig({ [`alarm_${t}_enabled`]: true, [key]: volume })), {})
        for (const volume of [0, 5, "", undefined]) assert.ok(errorsOf({ ...validConfig({ [`alarm_${t}_enabled`]: true }), [key]: volume })[key])
        assert.match(manager, new RegExp(`alarmVolumeOrMax\\(\\(\\*doc\\)\\["${key}"\\]`))
        assert.match(manager, new RegExp(`\\(\\*doc\\)\\["${key}"\\] = settings\\.${key};`))
    }
})

test("a missing or unknown volume loads as the maximum, and a settings file cannot bring one in", () => {
    const loaded = normalizeLoaded({ ...validConfig(), alarm_high_volume: undefined, alarm_low_volume: 0, alarm_urgent_low_volume: "2" })
    assert.equal(loaded.alarm_high_volume, 4)
    assert.equal(loaded.alarm_low_volume, 4)
    assert.equal(loaded.alarm_urgent_low_volume, 2)
    const merged = mergeSettingsFile({ alarm_high_volume: 1, alarm_low_volume: 9 }, validConfig(), { network: false, tzNames: TZ_NAMES })
    assert.equal(merged.config.alarm_high_volume, 1)
    assert.equal(merged.config.alarm_low_volume, 4)
    assert.deepEqual(merged.kept, ["alarm_low_volume"])
})
