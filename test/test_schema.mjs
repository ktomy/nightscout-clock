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
const { buildSaveJson, compareVersions, firmwareFileInfo, firmwareOffer, inRangeText, isValidRtttl, mergeSettingsFile, mgdlToText, normalizeLoaded, parseNightscoutUrl, readingText, stepShown, tabOfKey, textToMgdl, validateConfig } =
    vm.runInThisContext(`(function () {
        ${read("web/src/js/util.js")}
        ${read("web/src/js/schema.js")}
        return { buildSaveJson, compareVersions, firmwareFileInfo, firmwareOffer, inRangeText, isValidRtttl, mergeSettingsFile, mgdlToText, normalizeLoaded, parseNightscoutUrl, readingText, stepShown, tabOfKey, textToMgdl, validateConfig }
    })()`)

const TZ_NAMES = new Set(["Europe/Berlin"])

/** Factory settings with the fields a user must fill in before saving. */
function validConfig(overrides = {}) {
    return normalizeLoaded({
        ...JSON.parse(read("data/config_initial.json")),
        ssid: "home",
        password: "password1",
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
