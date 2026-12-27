// Define setting options, value conversions, and validation independently of DOM rendering.
// Normalize incoming configuration for the form and prepare its outgoing save payload.

/** @typedef {'mgdl' | 'mmol' | ''} GlucoseUnits Empty before units have been selected. */
/** @typedef {'display' | 'glucose' | 'alarms' | 'system'} SettingsTab */
/** @typedef {[string | number, string]} SelectOption A stored value and its visible label. */
/** @typedef {Record<string, string>} ValidationErrors Error messages indexed by setting key. */

/**
 * One daily change of clock face and brightness, using the clock's configured timezone.
 * @typedef {Object} FaceScheduleEntry
 * @property {string} time Start time as HH:MM; may be empty while editing.
 * @property {string} face Registered clock-face ID.
 * @property {number} brightness Manual level 1–10, automatic mode 100/101, or red mode 102.
 */
/**
 * A recurring alarm window; an end earlier than its start crosses midnight.
 * @typedef {Object} AlertWindow
 * @property {string} days Start weekdays as digits, Sunday=0 through Saturday=6.
 * @property {string} from Start time as HH:MM; may be empty while editing.
 * @property {string} to End time as HH:MM; may be empty while editing.
 */
/**
 * Settings loaded from or saved to the clock; numeric fields may hold unfinished input text in the draft.
 * Additional firmware settings pass through the page using their existing JSON keys.
 * @typedef {Record<string, JsonValue> & {
 *   units: GlucoseUnits,
 *   face_schedule_enabled?: boolean,
 *   face_schedule?: FaceScheduleEntry[],
 *   face_cycle_enabled: boolean,
 *   faces: Record<string, {active: boolean} & Record<string, JsonValue>>,
 *   brightness_level: number,
 *   default_face: string,
 *   tz: string,
 *   tz_libc: string,
 *   alarm_high_alert_windows: AlertWindow[],
 *   alarm_low_alert_windows: AlertWindow[],
 *   alarm_urgent_low_alert_windows: AlertWindow[],
 *   alarm_no_data_alert_windows: AlertWindow[]
 * }} ClockConfig
 */
/**
 * Components edited separately in the Nightscout address controls.
 * @typedef {Object} NightscoutAddress
 * @property {string} protocol URL scheme, normally http or https.
 * @property {string} host Hostname or IP address without scheme or port.
 * @property {string} port Port text, or empty to use the scheme's default.
 */
/**
 * One choice in the timezone picker, as supplied by tzdata.json.
 * @typedef {Object} TimezoneEntry
 * @property {string} name Display name, e.g. Europe/Amsterdam.
 * @property {string} value POSIX/libc timezone rule used by the firmware.
 */
/**
 * Shared metadata used to build a high, low, urgent-low, or no-data alarm card.
 * @typedef {Object} AlarmDescriptor
 * @property {'high' | 'low' | 'urgent_low' | 'no_data'} t Alarm key suffix.
 * @property {string} name Display name.
 * @property {string} compare Label describing the threshold comparison.
 * @property {SelectOption[]} snoozes Snooze choices in minutes; 0 lasts until the alert's condition ends.
 * @property {boolean} [intensive] False for an alert that keeps its repeat interval in intensive mode.
 * @property {SelectOption[]} [minutes] For the no-data alert, its choices of minutes without a reading,
 *   stored as alarm_no_data_minutes; a glucose alert has a glucose threshold, alarm_<t>_value, instead.
 * @property {string} defaultMelody Default RTTTL sound.
 */

// Stable IDs must match BGDisplayManager::setup(); array order controls UI display order.
const FACES = [
    { id: "simple", name: "Simple", about: "Value, trend arrow and age bars" },
    { id: "graph", name: "Full glucose graph", about: "Three hours of readings across the panel" },
    { id: "graph_and_bg", name: "Glucose graph and value", about: "Recent readings beside the current value" },
    { id: "big_text", name: "Big text", about: "Large value, readable across a room" },
    { id: "value_and_diff", name: "Value and delta", about: "Value and the change since the last reading" },
    { id: "clock", name: "Current time and BG value", about: "The time and the current value" },
    { id: "unicorn", name: "Unicorn", about: "A unicorn whose mane shows the glucose color" },
    { id: "time_only", name: "Time only", about: "Time without glucose; suppresses new alarms" },
    { id: "simple_dark", name: "Simple (dark)", about: "Single-color value with glucose-colored trend" },
    { id: "race_car", name: "Race car", about: "Moving race car and glucose value" },
    { id: "dragon", name: "Dragon", about: "A fire-breathing dragon and glucose value" },
    { id: "big_text_dark", name: "Big text (dark)", about: "Large single-color value for a dark room" },
    { id: "rainbow_clock", name: "Rainbow clock", about: "The time in moving rainbow colors; suppresses new alarms" },
    { id: "big_text_rainbow", name: "Rainbow big text", about: "Large value in a moving rainbow" },
    { id: "rainbow_mood", name: "Rainbow mood", about: "A smiley whose expression follows the glucose range" },
    { id: "battery_uptime", name: "Battery and uptime", about: "Battery level and time since start, no glucose" },
    { id: "sensor", name: "Sensor age and uploader battery", about: "Sensor age and the phone's battery, from Nightscout" },
    { id: "pump", name: "Pump age and battery", about: "Cannula or insulin age and the pump's battery, from Nightscout" },
    { id: "iob_cob", name: "IoB and CoB", about: "Active insulin and carbs, from Nightscout" },
    { id: "value_and_age", name: "Value and age", about: "Value, trend and how many minutes ago the sensor measured it" },
]

// The version of the settings format, and the faces version 0 knew. Must match SettingsMigration.h.
const CONFIG_VERSION = 1
const VERSION_0_FACES = ["simple", "graph", "graph_and_bg", "big_text", "value_and_diff", "clock", "unicorn", "time_only",
    "simple_dark", "race_car", "dragon", "big_text_dark", "rainbow_clock", "big_text_rainbow", "rainbow_mood", "battery_uptime"]
// The top-level blocks that held a face's settings in version 0, with their face.
const VERSION_0_FACE_BLOCKS = { face_big_text: "big_text", face_unicorn: "unicorn", face_race_car: "race_car",
    face_simple_dark: "simple_dark", face_big_text_dark: "big_text_dark", face_dragon: "dragon" }
// Clocks set up on 1.0.0 or earlier stored each face as its number, the face's index in this order.
const NUMBERED_FACE_IDS = VERSION_0_FACES.slice(0, 12)
// Any other number is left as it is, so it is refused like any unknown face.
const readFaceId = id => typeof id === "number" ? NUMBERED_FACE_IDS[id] ?? id : id

/**
 * Copy settings with every face named by its string ID, so a clock or settings file from 1.0.0 keeps its faces.
 * @param {ClockConfig} c - Settings from the clock or a settings file.
 * @returns {ClockConfig}
 */
function readFaceIds(c) {
    const out = { ...c }
    if ("default_face" in out) out.default_face = readFaceId(out.default_face)
    if (Array.isArray(out.face_schedule)) out.face_schedule = out.face_schedule.map(row => isBlock(row) ? { ...row, face: readFaceId(row.face) } : row)
    return out
}

/**
 * Bring settings saved by an earlier firmware to the current format, as migrateSettings() in SettingsMigration.h
 * does on the clock. Settings from the clock are already migrated; a settings file may not be.
 * @param {ClockConfig} c - Settings from the clock or a settings file.
 * @returns {ClockConfig} A migrated copy; the keys of earlier versions stay in it.
 */
function migrateSettings(c) {
    const out = clone(c), version = isInt(out.config_version) ? out.config_version : 0
    // Version 1 keeps each face's active flag and settings in `faces`, by face ID.
    if (version < 1) {
        if (Array.isArray(out.inactive_faces)) {
            const inactive = out.inactive_faces.map(readFaceId)
            for (const id of VERSION_0_FACES) setPath(out, `faces.${id}.active`, !inactive.includes(id))
        }
        for (const [key, id] of Object.entries(VERSION_0_FACE_BLOCKS)) {
            if (!isBlock(out[key])) continue
            for (const [setting, value] of Object.entries(out[key])) setPath(out, `faces.${id}.${setting}`, value)
        }
        // Both dark faces used this color.
        const darkColor = getPath(out, "face_simple_dark.value_color")
        if (typeof darkColor === "string") setPath(out, "faces.big_text_dark.value_color", darkColor)
    }
    if (version < CONFIG_VERSION) out.config_version = CONFIG_VERSION
    return out
}

/**
 * List the active faces, in the order the page shows them.
 * @param {ClockConfig["faces"]} faces - Faces from the settings.
 * @returns {string[]}
 */
const activeFaceIds = faces => FACES.map(f => f.id).filter(id => getPath(faces, `${id}.active`) === true)
/**
 * Copy the faces with exactly these ones active, leaving their other settings alone.
 * @param {ClockConfig["faces"]} faces - Faces from the settings.
 * @param {string[]} ids - Faces to activate; every other face of this page is switched off.
 * @returns {ClockConfig["faces"]}
 */
function withActiveFaces(faces, ids) {
    const out = clone(faces)
    for (const f of FACES) setPath(out, `${f.id}.active`, ids.includes(f.id))
    return out
}

const SOURCES = [
    ["dexcom", "Dexcom"],
    ["nightscout", "Nightscout"],
    ["librelinkup", "LibreLinkUp"],
    ["medtronic", "Medtronic CareLink"],
    ["medtrum", "Medtrum Easy Follow"],
    ["api", "API (see project documentation)"],
]
const DEXCOM_SERVERS = [["us", "US"], ["ous", "Non-US"], ["jp", "Japan"]]
const LLU_REGIONS = [
    ["AE", "United Arab Emirates"], ["AP", "Asia Pacific"], ["AU", "Australia"], ["CA", "Canada"], ["DE", "Germany"],
    ["EU", "Europe"], ["EU2", "Europe 2"], ["FR", "France"], ["JP", "Japan"], ["US", "United States"],
    ["LA", "Latin America"], ["RU", "Russia"],
]
// CareLink has one service for the US and one for everywhere else.
const CARELINK_REGIONS = [["EU", "Outside the US"], ["US", "United States"]]
// Runs the CareLink sign-in, with its reCAPTCHA, in a browser it streams to this page's user, and
// sends the end of the sign-in back to the clock (server/carelink-login/).
const CARELINK_SIGN_IN_HELPER = "https://carelink.nsromania.info"
const UNITS = [["mgdl", "mg/dl"], ["mmol", "mmol/l"]]
// Lowest range first. `color` is the key of the range's color; `limit` is the key that ends (or starts) the range.
const BANDS = [
    { name: "Urgent low", color: "bg_color_urgent_low", limit: "low_urgent_mgdl", label: "Up to" },
    { name: "Low", color: "bg_color_low", limit: "low_mgdl", label: "Up to" },
    { name: "In range", color: "bg_color_normal", limit: null, label: "" },
    { name: "High", color: "bg_color_high", limit: "high_mgdl", label: "From" },
    { name: "Urgent high", color: "bg_color_urgent_high", limit: "high_urgent_mgdl", label: "From" },
]
// No black, which never lights, and no gray, which is dark at the lowest brightness.
const BAND_COLORS = [["green", "Green"], ["yellow", "Yellow"], ["red", "Red"], ["cyan", "Cyan"], ["blue", "Blue"], ["magenta", "Magenta"], ["white", "White"]]
// Ranges that must differ, so an out-of-range reading never looks in range and an urgent one never looks milder.
const BAND_COLORS_APART = [
    ["bg_color_normal", "bg_color_urgent_low"], ["bg_color_normal", "bg_color_low"], ["bg_color_normal", "bg_color_high"],
    ["bg_color_normal", "bg_color_urgent_high"], ["bg_color_urgent_low", "bg_color_low"], ["bg_color_urgent_high", "bg_color_high"],
]
const LIMIT_KEYS = ["low_urgent_mgdl", "low_mgdl", "high_mgdl", "high_urgent_mgdl"]
const OLD_DATA_COLORS = [["gray", "Gray"], ["cyan", "Cyan"], ["magenta", "Magenta"], ["blue", "Blue"]]
// No red, yellow or green: those are glucose colors.
const EARLY_STALE_COLORS = [["off", "Off"], ["cyan", "Cyan"], ["blue", "Blue"], ["magenta", "Magenta"]]
const EARLY_STALE_MINUTES = [[6, "6 min"], [10, "10 min"], [15, "15 min"]]
const AGE_DOTS = [["on", "On"], ["off", "Off"]]
const MANE_MODES = [["still", "Still"], ["moving", "Moving"]]
const MANE_FLOWS = [["down", "Top to bottom"], ["back", "Colors scroll back"], ["run", "Light runs along the bands"]]
const ANIMATION_SPEEDS = [["calm", "Calm"], ["normal", "Normal"], ["lively", "Lively"]]
const DARK_FACES = ["simple_dark", "big_text_dark"]
// The faces with values that only Nightscout has.
const DEVICE_FACES = ["sensor", "pump", "iob_cob"]
// No glucose colors, which would read as a glucose state, and no gray, which is dark at the lowest brightness.
const DARK_VALUE_COLORS = [["white", "White"], ["cyan", "Cyan"], ["blue", "Blue"], ["magenta", "Magenta"]]
const CYCLE_INTERVALS = [[10, "10 s"], [30, "30 s"], [60, "1 min"], [120, "2 min"], [180, "3 min"], [300, "5 min"]]
const TIME_FORMATS = [["24", "24h"], ["12", "AM/PM"]]
const SNOOZES = [[5, "5 minutes"], [10, "10 minutes"], [15, "15 minutes"], [30, "30 minutes"], [60, "1 hour"], [120, "2 hours"], [0, "Until next trigger"]]
// The no-data alert's snooze choices; 0 lasts until a new reading arrives.
const NO_DATA_SNOOZES = [[10, "10 minutes"], [20, "20 minutes"], [30, "30 minutes"], [60, "1 hour"], [120, "2 hours"], [0, "Until data returns"]]
const NO_DATA_MINUTES = [[10, "10 minutes"], [15, "15 minutes"], [20, "20 minutes"], [30, "30 minutes"], [45, "45 minutes"], [60, "1 hour"]]
const REPEATS = [[60, "1 minute"], [120, "2 minutes"], [300, "5 minutes"], [600, "10 minutes"], [900, "15 minutes"], [1200, "20 minutes"], [1800, "30 minutes"]]
// Volume levels as in src/AlarmVolume.h. The maximum is the loudest the buzzer can be.
const ALARM_VOLUMES = [[4, "Maximum"], [3, "High"], [2, "Medium"], [1, "Low"]]
const WIFI_TYPES = [["wpa_psk", "WPA-PSK"], ["wpa_eap", "WPA-EAP"]]
const BRIGHTNESS_MODES = [["auto_linear", "Auto: balanced", 100], ["auto_dimmed", "Auto: for darker rooms", 101],
    ["red", "Red", 102], ["manual", "Manual", null]]
// Mon..Sun as the firmware numbers them (Sunday = 0).
const DAYS = [[1, "Mon"], [2, "Tue"], [3, "Wed"], [4, "Thu"], [5, "Fri"], [6, "Sat"], [0, "Sun"]]

const ALARMS = [
    { t: "high", name: "High", compare: "Alert at or above", snoozes: SNOOZES, defaultMelody: "high:d=4,o=5,b=125:4e7,p,4e7" },
    { t: "low", name: "Low", compare: "Alert when below", snoozes: SNOOZES, defaultMelody: "low:d=4,o=5,b=200:4e5,4p,4e5,4p,4e5" },
    { t: "urgent_low", name: "Urgent Low", compare: "Alert at or below", snoozes: SNOOZES, defaultMelody: "urgent_low:d=4,o=5,b=230:4e6,4p,4e6,4p,4e6,4p,4e6" },
    { t: "no_data", name: "No data", compare: "Alert after no new reading for", minutes: NO_DATA_MINUTES, snoozes: NO_DATA_SNOOZES, intensive: false, defaultMelody: "signal_loss:d=8,o=6,b=156:c,g,c7,c,g,c7,c,g,c7" },
]
// Whether intensive mode replaces this alert's repeat interval: not for the no-data alert.
const followsIntensive = (a, intensiveMode) => !!intensiveMode && a.intensive !== false
// The setting an alert's threshold is stored in: minutes for the no-data alert, a glucose value for the others.
const alarmValueKey = a => `alarm_${a.t}_${a.minutes ? "minutes" : "value"}`
const MELODY_PRESETS = [
    ["Double beep", "doublebeep:d=8,o=6,b=180:c,p,c"],
    ["Triple beep", "triplebeep:d=16,o=6,b=200:c,p,c,p,c"],
    ["Two tone siren", "siren:d=4,o=5,b=100:a,d6,a,d6"],
    ["Urgent pulse", "urgent:d=32,o=7,b=220:c,p,c,p,c,p,c,p,c,p,c"],
    ["Soft ping", "ping:d=4,o=6,b=140:8e,16p,8c"],
    ["Long tone", "longtone:d=1,o=5,b=90:a"],
]

/**
 * Translate firmware brightness levels into UI modes: 100/101 are automatic, 102 is red; other levels are manual.
 * @param {number} level - Firmware brightness level: manual 1–10, automatic 100 or 101, red 102.
 * @returns {'auto_dimmed' | 'auto_linear' | 'red' | 'manual'}
 */
const brightnessMode = level => (level === 102 ? "red" : level === 101 ? "auto_dimmed" : level === 100 ? "auto_linear" : "manual")

const SOURCE_STATUS_TEXT = {
    connected: "Connected", initialized: "Connecting", not_initialized: "Not started",
    login_failed: "Login failed", invalid_credentials: "Wrong login", connection_error: "Can't connect",
    invalid_url: "Bad address", not_configured: "Not set up", no_connections: "No one followed",
    multiple_patients_no_match: "Choose a patient", get_connections_failed: "Can't list patients",
    get_glucose_failed: "No readings", get_history_failed: "No history", invalid_response: "Unexpected answer",
    deserialization_error: "Unreadable data", signin_required: "Sign-in needed", token_failed: "Can't renew sign-in",
    account_failed: "Can't read account", no_patients: "No one followed",
}

/** mg/dl per mmol/l, the factor Nightscout uses. Keep it equal to MGDL_PER_MMOL in src/GlucoseUnits.h. */
const MGDL_PER_MMOL = 18.01559
/**
 * ---------- units ----------
 * Format stored mg/dl values in the selected units, rounding mmol/l to one decimal place.
 * Keep unfinished input visible instead of replacing it with a number.
 * @param {number | string | null | undefined} mgdl - Stored value or unfinished input.
 * @param {GlucoseUnits} units - Units selected for display.
 * @returns {string}
 */
const mgdlToText = (mgdl, units) => {
    if (mgdl === "" || mgdl == null || !isFinite(Number(mgdl))) return mgdl == null ? "" : String(mgdl)
    return units === "mmol" ? (Math.round(Number(mgdl) / MGDL_PER_MMOL * 10) / 10).toFixed(1) : String(Math.round(Number(mgdl)))
}
/**
 * A reading as the clock shows it: LOW at 39 mg/dl and HIGH above 400, as Nightscout does, otherwise its value.
 * @param {number} mgdl - Reading in mg/dl.
 * @param {GlucoseUnits} units - Units selected for display.
 * @returns {string}
 */
const readingText = (mgdl, units) => mgdl === 39 ? "LOW" : mgdl > 400 ? "HIGH" : mgdlToText(mgdl, units)
/**
 * Parse input in the selected glucose units into integer mg/dl; return NaN for unsupported formats.
 * @param {string} text - User-entered glucose value.
 * @param {GlucoseUnits} units - Units used by the input.
 * @returns {number} Integer mg/dl, or NaN for invalid input.
 */
function textToMgdl(text, units) {
    const s = String(text).trim()
    if (units === "mmol") return /^\d{1,2}(\.\d)?$/.test(s) ? Math.round(parseFloat(s) * MGDL_PER_MMOL) : NaN
    return /^\d{1,3}$/.test(s) ? parseInt(s, 10) : NaN
}
/**
 * Move a stored mg/dl value by whole steps of what the clock shows: 1 mg/dl, or 0.1 mmol/l.
 * The clock compares readings with the limits as shown, so this is the next value on the other side of a limit.
 * @param {number} mgdl - Stored value.
 * @param {GlucoseUnits} units - Units selected for display.
 * @param {number} steps - Steps to move, negative to go down.
 * @returns {number} Integer mg/dl.
 */
const stepShown = (mgdl, units, steps) => {
    if (units !== "mmol") return mgdl + steps
    return Math.round((Math.round(mgdl / MGDL_PER_MMOL * 10) + steps) / 10 * MGDL_PER_MMOL)
}
/**
 * The readings shown in range, in the selected units: above the low limit and below the high limit.
 * @param {number} low - Stored low limit; readings up to it are low.
 * @param {number} high - Stored high limit; readings from it are high.
 * @param {GlucoseUnits} units - Units selected for display.
 * @returns {string}
 */
const inRangeText = (low, high, units) => {
    if (!isInt(low) || !isInt(high)) return `${mgdlToText(low, units)} – ${mgdlToText(high, units)}`
    return `${mgdlToText(stepShown(low, units, 1), units)} – ${mgdlToText(stepShown(high, units, -1), units)}`
}
/**
 * Convert the stored units code into the human-readable label displayed beside glucose values.
 * @param {GlucoseUnits} units - Stored units code.
 * @returns {string}
 */
const unitLabel = units => (units === "mmol" ? "mmol/l" : "mg/dl")

/**
 * ---------- Nightscout address ----------
 * Extract protocol, hostname, and port for separate input controls; use empty HTTPS defaults if unmatched.
 * @param {string} url - Saved or pasted Nightscout address.
 * @returns {NightscoutAddress}
 */
function parseNightscoutUrl(url) {
    const m = /^(https?):\/\/([^:/?#]*)(?::([^/?#]*))?/i.exec(String(url || "").trim())
    return m ? { protocol: m[1].toLowerCase(), host: m[2], port: m[3] || "" } : { protocol: "https", host: "", port: "" }
}
/**
 * Combine the URL controls into a trimmed Nightscout address with an optional port and trailing slash.
 * @param {NightscoutAddress} address - Protocol, hostname, and optional port.
 * @returns {string}
 */
const buildNightscoutUrl = ({ protocol, host, port }) => `${protocol}://${host.trim()}${String(port).trim() ? ":" + String(port).trim() : ""}/`

// ---------- checks ----------
const RX = {
    ssid: /^[\x20-\x7E]{1,32}$/,
    wifiPassword: /^.{8,}$/,
    macAddress: /^[0-9A-Fa-f]{2}([:-])(?:[0-9A-Fa-f]{2}\1){4}[0-9A-Fa-f]{2}$/,
    dexcomUsername: /^.{6,}$/,
    password: /^.{8,20}$/,
    libreLinkUpPassword: /^.{8,}$/,
    nsHostname: /(^(?:[0-9]{1,3}\.){3}[0-9]{1,3}$)|(^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z0-9][a-z0-9-]{0,61}[a-z0-9]$)/,
    nsPort: /(^$)|(.{3,5})/,
    apiSecret: /(^$)|(.{12,})/,
    bgMgdl: /^[3-9][0-9]$|^[1-3][0-9][0-9]$/,
    bgMmol: /^(([2-9])|([1-2][0-9]))(\.[0-9])?$/,
    email: /^[\w-\.]+(\+[A-Za-z0-9]+)?@([\w-]+\.)+[\w-]{2,4}$/,
    timezone: /^.{2,}$/,
    noDataMinutes: /^(?:[6-9]|[1-5][0-9]|60)$/,
    webPassword: /^.{8,64}$/,
}
/**
 * Check that a time uses 24-hour HH:MM format with valid hour and minute ranges.
 * @param {string} s - Time to validate as HH:MM.
 * @returns {boolean}
 */
const isTime = s => /^([01][0-9]|2[0-3]):[0-5][0-9]$/.test(s)
/**
 * Check that a value is an integer number rather than numeric text or a fractional value.
 * @param {unknown} v - Value to check without coercion.
 * @returns {boolean}
 */
const isInt = v => Number.isInteger(v)
/**
 * Check option membership by comparing string values, allowing numeric and string IDs to match.
 * @param {string | number} v - Value to find.
 * @param {SelectOption[]} options - Available value/label pairs.
 * @returns {boolean}
 */
const inOptions = (v, options) => options.some(o => String(o[0]) === String(v))
// Whether a snooze, in minutes with 0 for until the next trigger, lasts at least as long as an alert's repeat interval in seconds:
// a shorter snooze would bring the sound back sooner than not snoozing. The firmware stretches such a snooze to the interval.
const snoozeCoversRepeat = (snoozeMinutes, repeatSeconds) => Number(snoozeMinutes) === 0 || Number(snoozeMinutes) * 60 >= Number(repeatSeconds)
// The firmware's no-data time: the custom timer when it is on and 6-60, otherwise 15 minutes.
const noDataMinutes = c => (c.custom_nodatatimer_enable && isInt(c.custom_nodatatimer) && c.custom_nodatatimer > 5 && c.custom_nodatatimer <= 60 ? c.custom_nodatatimer : 15)
// A glucose value as typed in the selected units.
/**
 * Require integer mg/dl storage and check that its displayed value fits the selected units' input range.
 * @param {number | string} mgdl - Stored value or unfinished input.
 * @param {GlucoseUnits} units - Units whose displayed range must be valid.
 * @returns {boolean}
 */
const isGlucose = (mgdl, units) => isInt(mgdl) && (units === "mmol" ? RX.bgMmol : RX.bgMgdl).test(mgdlToText(mgdl, units))
const isOpenNetwork = c => !String(c.password || "").trim() && !!String(c.ssid || "").trim()
// A settings object such as a face's own settings, as opposed to a list.
const isBlock = v => v !== null && typeof v === "object" && !Array.isArray(v)

/**
 * Check the melody's name, default duration/octave/tempo fields, and allowed note characters.
 * This is a basic RTTTL format check, not a full music parser.
 * @param {string} text - RTTTL melody to validate.
 * @returns {boolean}
 */
function isValidRtttl(text) {
    const parts = String(text || "").trim().split(":")
    if (parts.length !== 3) return false
    const [name, defaults, notes] = parts
    const d = defaults.toLowerCase()
    return /^[a-zA-Z0-9 _-]{1,20}$/.test(name.trim()) && /d=\d+/.test(d) && /o=\d+/.test(d) && /b=\d+/.test(d) &&
        /^[a-grpA-GRP0-9#.,]+$/.test(notes.trim())
}

/**
 * Return errors keyed by setting, validating the selected source and enabled features.
 * Use page context for open WiFi and available timezone choices.
 * @param {ClockConfig} c - Editable settings to validate.
 * @param {FormContext} ctx - Page-only WiFi and timezone context.
 * @returns {ValidationErrors}
 */
function validateConfig(c, ctx) {
    const e = {}
    const units = c.units
    /**
     * Record the first failed check for a field, preserving the most useful error if later checks also fail.
     * @param {string} key - Setting whose error is recorded.
     * @param {boolean} ok - Whether this validation check passed.
     * @param {string} message - Error to record if the check failed.
     * @returns {void}
     */
    const need = (key, ok, message) => { if (!ok && !e[key]) e[key] = message }
    /**
     * Convert a value to text for validation, treating null or missing values as empty input.
     * @param {unknown} v - Value to convert; missing values become empty strings.
     * @returns {string}
     */
    const text = v => (v == null ? "" : String(v))

    // WiFi
    need("ssid", RX.ssid.test(text(c.ssid)), "Valid network name (SSID) is required.")
    if (!ctx.openNetwork) need("password", RX.wifiPassword.test(text(c.password)), "Password is required and must be at least 8 characters long.")
    const mac = text(c.custom_mac).trim()
    need("custom_mac", !mac || RX.macAddress.test(mac), "MAC address must look like A4:83:E7:2B:10:9C, or be left empty.")
    if (mac && RX.macAddress.test(mac)) {
        need("custom_mac", (parseInt(mac.slice(0, 2), 16) & 1) === 0,
            "MAC address must be unicast: the second character must be 0, 2, 4, 6, 8, A, C, or E.")
    }

    // Data source
    const src = c.data_source
    need("data_source", SOURCES.some(([v]) => v === src), "Please select glucose data source.")
    if (src === "nightscout") {
        const ns = parseNightscoutUrl(c.nightscout_url)
        need("ns_host", RX.nsHostname.test(ns.host), "Please enter a valid hostname.")
        need("ns_port", RX.nsPort.test(ns.port), "Port must be either empty or a valid TCP port.")
        need("api_secret", RX.apiSecret.test(text(c.api_secret)), "API secret must be at least 12 characters long.")
    }
    if (src === "dexcom") {
        need("dexcom_username", RX.dexcomUsername.test(text(c.dexcom_username)), "Dexcom username is required (at least 6 characters).")
        need("dexcom_password", RX.password.test(text(c.dexcom_password)), "Dexcom password is required (8 to 20 characters).")
        need("dexcom_server", inOptions(c.dexcom_server, DEXCOM_SERVERS), "Please select Dexcom server.")
    }
    if (src === "librelinkup") {
        need("librelinkup_email", RX.email.test(text(c.librelinkup_email)), "LibreLink Up email is required.")
        need("librelinkup_password", RX.libreLinkUpPassword.test(text(c.librelinkup_password)), "LibreLink Up password is required (at least 8 characters).")
        need("librelinkup_region", !!c.librelinkup_region, "Please select LibreLink Up server.")
    }
    if (src === "medtrum") {
        need("medtrum_email", RX.email.test(text(c.medtrum_email)), "Medtrum email is required.")
        need("medtrum_password", RX.password.test(text(c.medtrum_password)), "Medtrum password is required (8 to 20 characters).")
    }
    if (src === "medtronic") need("carelink_region", inOptions(c.carelink_region, CARELINK_REGIONS), "Please select the CareLink region.")

    // Glucose
    need("units", inOptions(units, UNITS), "Please select blood glucose units type.")
    for (const k of LIMIT_KEYS) need(k, isGlucose(c[k], units), units === "mmol" ? "Enter 2.0 to 29.9." : "Enter 30 to 399.")
    // The clock builds its glucose ranges from the four limits in this order. Out of order, a range is empty and
    // readings land in the wrong one: with low above high, an in-range reading shows as low.
    if (LIMIT_KEYS.every(k => isGlucose(c[k], units))) {
        const names = { low_urgent_mgdl: "urgent low", low_mgdl: "low", high_mgdl: "high" }
        LIMIT_KEYS.slice(1).forEach((k, i) => need(k, c[k] > c[LIMIT_KEYS[i]],
            `Must be above the ${names[LIMIT_KEYS[i]]} limit. The limits go up: urgent low, low, high, urgent high.`))
    }
    for (const b of BANDS) need(b.color, inOptions(c[b.color], BAND_COLORS), "Please choose a color.")
    const bandName = key => BANDS.find(b => b.color === key).name
    for (const [a, b] of BAND_COLORS_APART) {
        if (c[a] !== c[b]) continue
        need(a, false, `Choose a color different from ${bandName(b)}.`)
        need(b, false, `Choose a color different from ${bandName(a)}.`)
    }
    // A fresh reading must not look like old data.
    for (const b of BANDS) {
        if (!inOptions(c[b.color], BAND_COLORS) || c[b.color] !== c.data_old_color) continue
        need(b.color, false, "Old data is shown in this color (Display tab). Choose another color.")
        need("data_old_color", false, `${b.name} readings use this color. Choose another color for old data.`)
    }
    if (c.custom_nodatatimer_enable) need("custom_nodatatimer", RX.noDataMinutes.test(text(c.custom_nodatatimer)), "A valid time between 6 and 60 minutes is required.")

    // Display
    const active = activeFaceIds(c.faces)
    need("faces", active.length >= 1, "No faces active. Tap at least one face before saving.")
    if (c.face_cycle_enabled) {
        need("faces", active.length >= 2, "1 face active. Cycling needs at least two.")
    } else if (active.length) {
        need("default_face", active.includes(c.default_face), "Please select default clock face.")
    }
    if (c.face_schedule_enabled) {
        const rows = c.face_schedule
        need("face_schedule", !c.face_cycle_enabled, "Turn off face cycling before enabling the schedule.")
        need("face_schedule", rows.length >= 1 && rows.length <= 8, "Add between 1 and 8 scheduled times, or turn the schedule off.")
        need("face_schedule", rows.every(row => active.includes(row.face)), "Choose an active clock face for every scheduled time.")
        need("face_schedule", rows.every(row => isTime(row.time)), "Every row needs a valid time.")
        need("face_schedule", new Set(rows.map(row => row.time)).size === rows.length, "Two rows have the same time.")
    }
    // Big text's late color has to start before data counts as old, which the no data timer sets, and look
    // different from old data.
    const bigText = getPath(c, "faces.big_text") || {}
    const oldMinutes = noDataMinutes(c)
    const oldColor = c.data_old_color || "gray"
    if (active.includes("big_text") && (bigText.early_stale_color || "off") !== "off") {
        need("faces.big_text.early_stale_color", bigText.early_stale_color !== oldColor,
            `The Big text late color must differ from the old data color (${OLD_DATA_COLORS.find(([v]) => v === oldColor)[1]}), or the two can't be told apart.`)
        const lateBand = BANDS.find(b => c[b.color] === bigText.early_stale_color)
        if (lateBand) {
            need("faces.big_text.early_stale_color", false,
                `${lateBand.name} readings use this color. Choose another late color, or a late reading could look ${lateBand.name.toLowerCase()}.`)
            need(lateBand.color, false, "Big text shows late readings in this color. Choose another color.")
        }
        need("faces.big_text.early_stale_minutes", bigText.early_stale_minutes < oldMinutes,
            `The Big text late color must start before data counts as old (${oldMinutes} minutes). Choose fewer minutes, a longer no data timer, or Off.`)
    }
    // A fresh number in the old data color would read as old data.
    for (const { id, name } of FACES.filter(f => DARK_FACES.includes(f.id) && active.includes(f.id))) {
        const key = `faces.${id}.value_color`, darkValueColor = getPath(c, key)
        need(key, darkValueColor !== oldColor,
            `The number color of ${name} must differ from the old data color (${OLD_DATA_COLORS.find(([v]) => v === oldColor)[1]}), or a fresh reading would look old.`)
        need(key, inOptions(darkValueColor, DARK_VALUE_COLORS), "Please choose a number color.")
        // The number keeps one color whatever the reading, so it must not match a range color.
        const numberBand = BANDS.find(b => c[b.color] === darkValueColor)
        if (numberBand) {
            need(key, false,
                `${numberBand.name} readings use this color. Choose another number color for ${name}, or every reading would look ${numberBand.name.toLowerCase()}.`)
            need(numberBand.color, false, `The number of ${name} uses this color. Choose another color.`)
        }
    }
    need("tz", RX.timezone.test(text(c.tz_libc)) && (!ctx.tzNames || ctx.tzNames.has(c.tz)), "Please select your time zone.")
    need("time_format", inOptions(c.time_format, TIME_FORMATS), "Please select the time format (AM/PM or 24h).")
    need("clock_name", text(c.clock_name).length <= 32, "The clock name can be at most 32 characters.")

    // Alarms
    for (const a of ALARMS) {
        if (!c[`alarm_${a.t}_enabled`]) continue
        if (a.minutes) need(alarmValueKey(a), inOptions(c[alarmValueKey(a)], a.minutes), `Please select how long without a reading before the ${a.name} alert.`)
        else need(alarmValueKey(a), isGlucose(c[alarmValueKey(a)], units), `${a.name} alert threshold value is required.`)
        need(`alarm_${a.t}_snooze_interval`, inOptions(c[`alarm_${a.t}_snooze_interval`], a.snoozes), `Please select ${a.name} alert snooze interval.`)
        const snooze = c[`alarm_${a.t}_snooze_interval`], repeat = c[`alarm_${a.t}_repeat_interval_seconds`]
        need(`alarm_${a.t}_repeat_interval_seconds`, inOptions(repeat, REPEATS), `Please select how often the ${a.name} alert repeats.`)
        // Intensive mode repeats every 2 seconds, so any snooze is longer.
        if (!followsIntensive(a, c.alarm_intensive_mode) && inOptions(snooze, a.snoozes)) {
            need(`alarm_${a.t}_repeat_interval_seconds`, snoozeCoversRepeat(snooze, repeat),
                "The snooze time is shorter than this, so snoozing would bring the alert back sooner. Choose a shorter repeat time or a longer snooze.")
        }
        need(`alarm_${a.t}_melody`, isValidRtttl(c[`alarm_${a.t}_melody`]), `Enter a valid RTTTL string (e.g. ${a.defaultMelody}).`)
        need(`alarm_${a.t}_volume`, inOptions(c[`alarm_${a.t}_volume`], ALARM_VOLUMES), `Please select the ${a.name} alert volume.`)
        const bad = (c[`alarm_${a.t}_alert_windows`] || []).find(w => !w.days || !w.from || !w.to || w.from === w.to)
        if (bad) {
            need(`alarm_${a.t}_alert_windows`, false, !bad.days ? "Choose at least one day for every alert window."
                : !bad.from || !bad.to ? "Every alert window needs a start and an end time."
                : "An alert window cannot start and end at the same time.")
        }
    }

    // Web interface authentication
    if (c.web_auth_enable) need("web_auth_password", RX.webPassword.test(text(c.web_auth_password)), "Password is required and must be 8 to 64 characters long.")
    return e
}

/**
 * Copy the draft, derive its brightness mode, and omit incomplete alert windows before saving.
 * Preserve other settings, including keys not edited by this page.
 * @param {ClockConfig} c - Configuration to copy and normalize.
 * @returns {ClockConfig}
 */
function buildSaveJson(c) {
    const out = clone(c)
    out.brightness_mode = brightnessMode(out.brightness_level)
    // Incomplete alert windows are dropped; the firmware ignores them anyway.
    for (const a of ALARMS) {
        const k = `alarm_${a.t}_alert_windows`
        if (Array.isArray(out[k])) out[k] = out[k].filter(w => w && w.days && isTime(w.from) && isTime(w.to) && w.from !== w.to)
    }
    return out
}

/**
 * Copy incoming settings, convert numeric strings, initialize absent schedules, and normalize cycle options.
 * Supply supported interval defaults and an entry for every face this page knows.
 * @param {ClockConfig} c - Configuration to copy and normalize.
 * @returns {ClockConfig}
 */
function normalizeLoaded(c) {
    const out = readFaceIds(migrateSettings(c))
    out.face_schedule ??= []
    /**
     * Convert one integer-string setting to a number in the copied configuration, leaving other values alone.
     * @param {string} k - Key to convert within the copied configuration.
     * @returns {void}
     */
    const num = k => {
        if (typeof out[k] === "string" && /^-?\d+$/.test(out[k].trim())) out[k] = parseInt(out[k], 10)
    }
    ;[...LIMIT_KEYS, "brightness_level", "face_cycle_interval_seconds", "custom_nodatatimer",
        ...ALARMS.flatMap(a => [alarmValueKey(a), `alarm_${a.t}_snooze_interval`, `alarm_${a.t}_repeat_interval_seconds`, `alarm_${a.t}_volume`])].forEach(num)
    if (!inOptions(out.face_cycle_interval_seconds, CYCLE_INTERVALS)) out.face_cycle_interval_seconds = 60
    // The firmware reads an interval it does not offer as 5 minutes.
    for (const a of ALARMS) {
        if (!inOptions(out[`alarm_${a.t}_repeat_interval_seconds`], REPEATS)) out[`alarm_${a.t}_repeat_interval_seconds`] = 300
        // The firmware plays an unknown volume at the maximum.
        if (!inOptions(out[`alarm_${a.t}_volume`], ALARM_VOLUMES)) out[`alarm_${a.t}_volume`] = 4
    }
    // Like the firmware, take a face without an active flag as switched off.
    const active = activeFaceIds(out.faces)
    out.faces = withActiveFaces(out.faces || {}, active)
    if (active.length && !active.includes(out.default_face)) out.default_face = active[0]
    // The schedule card is not drawn while the schedule is off, so a row the clock cannot apply would otherwise
    // never be seen and would be posted back on every save. The firmware drops such a row in silence, so leaving
    // it in the file only keeps a setting that never takes effect: repair it here, the way default_face is.
    out.face_schedule = out.face_schedule.filter(row => KEY_ITEMS.face_schedule(row))
    out.surprise_mode = !!out.surprise_mode
    return out
}

/**
 * Map a setting key to its tab so dirty badges and validation navigation point to the right section.
 * @param {string} key - Setting or validation key to locate.
 * @returns {SettingsTab}
 */
function tabOfKey(key) {
    if (/^(ssid|password|additional_|custom_hostname|custom_mac|web_auth|low_battery_)/.test(key)) return "system"
    if (/^alarm_/.test(key)) return "alarms"
    if (/^(data_source|ns_|api_secret|nightscout|dexcom|librelinkup|medtrum|carelink|units|low_|high_|bg_color)/.test(key)) return "glucose"
    return "display"
}

// ---------- settings file ----------
// Never taken from a file, so a file can't lock anyone out of the clock.
const NEVER_FROM_FILE = ["web_auth_enable", "web_auth_password",
    // The file is migrated first, so its version and the face keys of version 0 no longer say anything.
    "config_version", "inactive_faces", ...Object.keys(VERSION_0_FACE_BLOCKS)]
// Taken only when asked: another clock's file would move this clock to that network.
const NETWORK_KEYS = ["ssid", "password", "custom_mac", "dhcp", "ip", "netmask", "gateway", "dns1", "dns2",
    "additional_wifi_enable", "additional_wifi_type", "additional_ssid", "additional_wifi_username", "additional_wifi_password"]
// The list the page offers for each setting that is picked from one.
const KEY_OPTIONS = {
    data_source: SOURCES, dexcom_server: DEXCOM_SERVERS, librelinkup_region: LLU_REGIONS, carelink_region: CARELINK_REGIONS, units: UNITS, data_old_color: OLD_DATA_COLORS,
    face_cycle_interval_seconds: CYCLE_INTERVALS, time_format: TIME_FORMATS, additional_wifi_type: WIFI_TYPES,
    default_face: FACES.map(f => [f.id]),
    "faces.big_text.early_stale_color": EARLY_STALE_COLORS, "faces.big_text.early_stale_minutes": EARLY_STALE_MINUTES, "faces.big_text.age_dots": AGE_DOTS,
    "faces.unicorn.mane": MANE_MODES, "faces.unicorn.speed": ANIMATION_SPEEDS, "faces.unicorn.flow": MANE_FLOWS,
    "faces.race_car.speed": ANIMATION_SPEEDS, "faces.dragon.speed": ANIMATION_SPEEDS,
    "faces.simple_dark.value_color": DARK_VALUE_COLORS, "faces.big_text_dark.value_color": DARK_VALUE_COLORS, "faces.big_text_dark.age_dots": AGE_DOTS,
    brightness_level: [...Array.from({ length: 10 }, (_, i) => [i + 1]), ...BRIGHTNESS_MODES.filter(m => m[2] != null).map(m => [m[2]])],
    ...Object.fromEntries(ALARMS.map(a => [`alarm_${a.t}_snooze_interval`, a.snoozes])),
    ...Object.fromEntries(ALARMS.filter(a => a.minutes).map(a => [alarmValueKey(a), a.minutes])),
    ...Object.fromEntries(ALARMS.map(a => [`alarm_${a.t}_repeat_interval_seconds`, REPEATS])),
    ...Object.fromEntries(ALARMS.map(a => [`alarm_${a.t}_volume`, ALARM_VOLUMES])),
}
// Alert windows, as the day buttons and time inputs write them; the clock's own list is often empty.
const KEY_ITEMS = Object.fromEntries(ALARMS.map(a => [`alarm_${a.t}_alert_windows`,
    w => isBlock(w) && typeof w.days === "string" && /^[0-6]+$/.test(w.days) && isTime(w.from) && isTime(w.to)]))

KEY_ITEMS.face_schedule = row => isBlock(row) && isTime(row.time) && typeof row.face === "string"
    && inOptions(row.face, KEY_OPTIONS.default_face) && isInt(row.brightness)
    && inOptions(row.brightness, KEY_OPTIONS.brightness_level)

// Whether a value from a file has the shape of the clock's own value and, for a list, is one of its options.
// A block's settings take their options from "<key>.<setting>".
function fitsSetting(key, value, clockValue) {
    const options = KEY_OPTIONS[key]
    if (typeof clockValue === "number") return (isInt(value) || /^\d+$/.test(typeof value === "string" ? value.trim() : "")) && (!options || inOptions(value, options))
    if (Array.isArray(clockValue)) {
        if (!Array.isArray(value)) return false
        if (KEY_ITEMS[key]) return value.every(KEY_ITEMS[key])
        // Items shaped like the clock's first item; an empty list takes numbers or blocks, and the checks decide.
        const [sample] = clockValue
        return value.every(item => sample === undefined ? (isInt(item) && (!options || inOptions(item, options))) || isBlock(item)
            : typeof item === typeof sample && fitsSetting(key, item, sample) && (!isBlock(sample) || Object.keys(item).length === Object.keys(sample).length))
    }
    // A block: only settings the clock has, each of the clock's type.
    if (isBlock(clockValue)) {
        return isBlock(value) && Object.keys(value).every(p => p in clockValue && typeof value[p] === typeof clockValue[p] && fitsSetting(`${key}.${p}`, value[p], clockValue[p]))
    }
    return clockValue !== null && typeof value === typeof clockValue && (!options || value === "" || inOptions(value, options))
}

// The clock's settings with a file's values applied. A value that doesn't fit, or that the checks run before a save
// reject, keeps the clock's value and is listed in `kept`. Keys the clock doesn't have are ignored. Each face is a
// setting of its own, faces.<id>, so a face that is refused, or unknown to this clock, leaves the others alone.
function mergeSettingsFile(file, clock, { network, tzNames }) {
    file = readFaceIds(migrateSettings(file))
    const config = clone(clock)
    const taken = [], kept = []
    const keys = Object.keys(clock).flatMap(key => (key === "faces" ? Object.keys(clock.faces).map(id => `faces.${id}`) : [key]))
    for (const key of keys) {
        const clockValue = getPath(clock, key)
        let value = getPath(file, key)
        if (value === undefined || NEVER_FROM_FILE.includes(key) || (!network && NETWORK_KEYS.includes(key))) continue
        // A number in the file for a text setting (an older page wrote time_format as 24) is read as that text.
        if (typeof clockValue === "string" && typeof value === "number") value = String(value)
        // A face's settings over the clock's own, without those this clock doesn't have.
        if (isBlock(clockValue) && isBlock(value)) {
            value = { ...clockValue, ...Object.fromEntries(Object.entries(value).filter(([p]) => p in clockValue)) }
        }
        if (sameJson(value, clockValue)) continue
        // Check the stored timer even when disabled, without enabling it for cross-setting checks.
        const validTimer = key !== "custom_nodatatimer" || RX.noDataMinutes.test(String(value))
        if (fitsSetting(key, value, clockValue) && validTimer) {
            setPath(config, key, clone(value))
            taken.push(key)
        } else {
            kept.push(key)
        }
    }
    // Check alarm values even when their alarms are switched off.
    const alarmsOn = Object.fromEntries(ALARMS.map(a => [`alarm_${a.t}_enabled`, true]))
    const errorKeys = key => (key === "nightscout_url" ? ["ns_host", "ns_port"] : key === "tz_libc" ? ["tz"] : [key])
    // A face's checks report as "faces.<id>.<setting>", and those of the active faces together as "faces".
    const hasError = (errors, key) => errorKeys(key).some(k => errors[k] || Object.keys(errors).some(e => e.startsWith(`${k}.`)))
        || (key.startsWith("faces.") && !!errors.faces)
    for (;;) {
        const c = normalizeLoaded(config)
        const errors = validateConfig({ ...c, ...alarmsOn }, { openNetwork: isOpenNetwork(c), tzNames })
        const rejected = taken.filter(key => !kept.includes(key) && hasError(errors, key))
        if (!rejected.length) return { config: c, kept }
        rejected.forEach(key => { setPath(config, key, clone(getPath(clock, key))); kept.push(key) })
    }
}

// SHA-1 for Nightscout's api-secret header; crypto.subtle needs HTTPS and the clock serves plain HTTP.
/**
 * Hash a UTF-8 string into SHA-1 hex for Nightscout's api-secret header.
 * Implement SHA-1 locally because crypto.subtle is unavailable on the clock's plain HTTP page.
 * @param {string} text - API secret to hash as UTF-8.
 * @returns {string}
 */
function sha1Hex(text) {
    const bytes = new TextEncoder().encode(text)
    const words = []
    for (let i = 0; i < bytes.length; i++) words[i >> 2] |= bytes[i] << (24 - (i % 4) * 8)
    const bitLen = bytes.length * 8
    words[bitLen >> 5] |= 0x80 << (24 - (bitLen % 32))
    words[(((bitLen + 64) >> 9) << 4) + 15] = bitLen
    let [a, b, c, d, e] = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0]
    /**
     * Rotate a 32-bit word left, wrapping shifted bits around for the SHA-1 rounds.
     * @param {number} n - 32-bit word to rotate.
     * @param {number} s - Number of bit positions.
     * @returns {number}
     */
    const rol = (n, s) => (n << s) | (n >>> (32 - s))
    for (let i = 0; i < words.length; i += 16) {
        const w = []
        const [oa, ob, oc, od, oe] = [a, b, c, d, e]
        for (let j = 0; j < 80; j++) {
            w[j] = j < 16 ? words[i + j] | 0 : rol(w[j - 3] ^ w[j - 8] ^ w[j - 14] ^ w[j - 16], 1)
            const f = j < 20 ? (b & c) | (~b & d) : j < 40 ? b ^ c ^ d : j < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d
            const k = j < 20 ? 0x5a827999 : j < 40 ? 0x6ed9eba1 : j < 60 ? 0x8f1bbcdc : 0xca62c1d6
            const t = (rol(a, 5) + f + e + k + w[j]) | 0
            e = d; d = c; c = rol(b, 30); b = a; a = t
        }
        a = (a + oa) | 0; b = (b + ob) | 0; c = (c + oc) | 0; d = (d + od) | 0; e = (e + oe) | 0
    }
    return [a, b, c, d, e].map(n => (n >>> 0).toString(16).padStart(8, "0")).join("")
}

/**
 * Compare dotted numeric versions component by component, treating missing parts as zero.
 * @param {string} a - First dotted numeric version.
 * @param {string} b - Version to compare against.
 * @returns {number} Negative if a is older, zero if equal, positive if newer.
 */
function compareVersions(a, b) {
    const pa = String(a).split(".").map(Number), pb = String(b).split(".").map(Number)
    for (let i = 0; i < Math.max(pa.length, pb.length); i++) if ((pa[i] || 0) !== (pb[i] || 0)) return (pa[i] || 0) - (pb[i] || 0)
    return 0
}

/**
 * What the firmware card offers, from the clock's version and kind and the builds nsclock.app publishes.
 * - update: a newer version, as either kind; release is the default.
 * - switch: the clock's own version, as the other kind. Never shown as an update.
 * - latest: the clock runs the published version, and the other kind is not published.
 * - ahead: the clock runs a newer version than nsclock.app has, so nothing is offered.
 * - unknown: the clock's version or the published builds could not be read.
 * @param {string} current - The clock's version, from /version.txt.
 * @param {boolean} currentIsDebug - Whether the clock runs the debug build.
 * @param {{release?: string, debug?: string}} published - Version of each published build, if read.
 * @returns {{type: 'update', version: string, kinds: string[], defaultKind: string} | {type: 'switch', version: string, kind: string} | {type: 'latest' | 'ahead', version: string} | {type: 'unknown'}}
 */
function firmwareOffer(current, currentIsDebug, published) {
    const kinds = ["release", "debug"].filter(k => published && published[k])
    if (!current || !kinds.length) return { type: "unknown" }
    const newer = kinds.filter(k => compareVersions(published[k], current) > 0)
    if (newer.length) {
        const version = newer.map(k => published[k]).reduce((a, b) => (compareVersions(b, a) > 0 ? b : a))
        const offered = newer.filter(k => compareVersions(published[k], version) === 0)
        return { type: "update", version, kinds: offered, defaultKind: offered.includes("release") ? "release" : offered[0] }
    }
    const other = currentIsDebug ? "release" : "debug"
    if (published[other] && compareVersions(published[other], current) === 0) return { type: "switch", version: current, kind: other }
    const same = kinds.find(k => compareVersions(published[k], current) === 0)
    if (same) return { type: "latest", version: current }
    return { type: "ahead", version: published[kinds[0]] }
}

// Every firmware that can be installed from this page carries this text, followed by
// "<version>:<release|debug>" (src/FirmwareUpdateManager.cpp). The clock checks it too.
const FIRMWARE_MARKER = "NSCLOCK-OTA-1:"

/**
 * Find the version and kind a firmware file names, so a wrong file is refused before the clock stops.
 * @param {Uint8Array} bytes - The firmware file.
 * @returns {{version: string, debug: boolean} | null} Null when the file is not installable NSClock firmware.
 */
function firmwareFileInfo(bytes) {
    const marker = Array.from(FIRMWARE_MARKER, ch => ch.charCodeAt(0))
    for (let i = bytes.indexOf(marker[0]); i >= 0; i = bytes.indexOf(marker[0], i + 1)) {
        if (!marker.every((b, j) => bytes[i + j] === b)) continue
        let text = ""
        for (let j = i + marker.length; j < bytes.length && bytes[j] && text.length < 48; j++) text += String.fromCharCode(bytes[j])
        const match = /^([0-9A-Za-z.\-]+):(release|debug)$/.exec(text)
        if (match) return { version: match[1], debug: match[2] === "debug" }
    }
    return null
}
