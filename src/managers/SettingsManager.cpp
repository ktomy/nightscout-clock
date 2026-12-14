#include "managers/SettingsManager.h"

#include <ArduinoJson.h>

#include "globals.h"
#include "managers/BGAlarmSchedule.h"
#include "platform/ConfigStore.h"
#include "platform/Sensors.h"
#include "platform/System.h"
#include "settings/SettingsAlarm.h"
#include "settings/SettingsMigration.h"
#include "settings/SettingsOverlay.h"

namespace {
bool isValidFaceCycleInterval(int intervalSeconds) {
    return intervalSeconds == 10 || intervalSeconds == 30 || intervalSeconds == 60 ||
           intervalSeconds == 120 || intervalSeconds == 180 || intervalSeconds == 300;
}

// The brightness mode as the config names it.
bool parseBrightnessMode(const std::string& name, BRIGHTNES_MODE& mode) {
    if (name == "manual") {
        mode = BRIGHTNES_MODE::MANUAL;
    } else if (name == "auto_linear") {
        mode = BRIGHTNES_MODE::AUTO_LINEAR;
    } else if (name == "auto_dimmed") {
        mode = BRIGHTNES_MODE::AUTO_DIMMED;
    } else if (name == "red") {
        mode = BRIGHTNES_MODE::RED;
    } else {
        return false;
    }
    return true;
}

const char* brightnessModeName(BRIGHTNES_MODE mode) {
    switch (mode) {
        case BRIGHTNES_MODE::AUTO_LINEAR:
            return "auto_linear";
        case BRIGHTNES_MODE::AUTO_DIMMED:
            return "auto_dimmed";
        case BRIGHTNES_MODE::RED:
            return "red";
        default:
            return "manual";
    }
}

// A clock without a light sensor shows automatic brightness, as from another clock's settings file, at
// this level.
constexpr int LEVEL_WITHOUT_LIGHT_SENSOR = 6;

void replaceAutomaticBrightness(Settings& settings) {
    if (Sensors::hasLightSensor()) {
        return;
    }
    if (settings.brightness_mode == BRIGHTNES_MODE::AUTO_LINEAR ||
        settings.brightness_mode == BRIGHTNES_MODE::AUTO_DIMMED) {
        settings.brightness_mode = BRIGHTNES_MODE::MANUAL;
        settings.brightness_level = LEVEL_WITHOUT_LIGHT_SENSOR;
    }
    for (FaceScheduleEntry& entry : settings.face_schedule) {
        if (entry.brightness == static_cast<int>(BRIGHTNES_MODE::AUTO_LINEAR) ||
            entry.brightness == static_cast<int>(BRIGHTNES_MODE::AUTO_DIMMED)) {
            entry.brightness = LEVEL_WITHOUT_LIGHT_SENSOR + 1;
        }
    }
}

// An alert's repeat interval, or the default of 5 minutes for one the settings page does not offer.
int readAlarmRepeatInterval(JsonVariantConst configured) {
    const int seconds = configured | 300;
    if (!isValidAlarmRepeatInterval(seconds)) {
        DEBUG_PRINTLN("Invalid alarm repeat interval in config, defaulting to 300 seconds");
        return 300;
    }
    return seconds;
}

}  // namespace

// The getter for the instantiated singleton instance
SettingsManager_& SettingsManager_::getInstance() {
    static SettingsManager_ instance;
    return instance;
}

// Initialize the global shared instance
SettingsManager_& SettingsManager = SettingsManager.getInstance();

void SettingsManager_::setup() { ConfigStore::setup(); }

void SettingsManager_::factoryReset() {
    JsonDocument doc;
    ConfigStore::loadFactorySettings(doc);
    trySaveJsonAsSettings(doc);
    ConfigStore::eraseSecrets();
    System::restart();
}

std::unique_ptr<JsonDocument> SettingsManager_::readConfigJsonFile() {
    auto doc = std::make_unique<JsonDocument>();
    ConfigStore::loadFactorySettings(*doc);

    std::string saved;
    ConfigStore::ReadResult result = ConfigStore::read(saved);
    if (result == ConfigStore::ReadResult::FAILED) {
        // Not a reason to replace them with the factory settings.
        DEBUG_PRINTLN("The saved settings could not be read");
        return nullptr;
    }
    if (result == ConfigStore::ReadResult::NOTHING_SAVED) {
        // The first start, or the first after an install that erased the flash.
        DEBUG_PRINTLN("No saved settings, starting from the factory settings");
        if (doc->isNull() || !trySaveJsonAsSettings(*doc)) {
            DEBUG_PRINTLN("The factory settings could not be saved");
            return nullptr;
        }
        return doc;
    }

    JsonDocument savedDoc;
    DeserializationError error = deserializeJson(savedDoc, saved);
    if (error) {
        DEBUG_PRINTF("Saved settings could not be read (%zu bytes): %s", saved.length(), error.c_str());
        return nullptr;
    }
    migrateSettings(savedDoc.as<JsonObject>(), savedDoc["config_version"] | 0);
    if (savedDoc.overflowed()) {
        DEBUG_PRINTLN("No memory to migrate the saved settings");
        return nullptr;
    }
    // Settings saved by an earlier firmware lack the ones added since; those keep their factory value.
    overlaySettings(doc->as<JsonVariant>(), savedDoc.as<JsonVariantConst>());
    if (doc->overflowed()) {
        // Out of memory partway: some saved values are missing, and saving this would lose them.
        DEBUG_PRINTLN("No memory to combine the saved settings with the factory settings");
        return nullptr;
    }
    return doc;
}

bool SettingsManager_::readConfigJson(std::string& json) {
    const auto doc = readConfigJsonFile();
    if (doc == nullptr) {
        return false;
    }
    json = "";
    serializeJson(*doc, json);
    return true;
}

bool SettingsManager_::parseCustomMac(const std::string& macStr, uint8_t* macBytes) {
    int values[6];
    int parsed = sscanf(
        macStr.c_str(), "%x:%x:%x:%x:%x:%x", &values[0], &values[1], &values[2], &values[3], &values[4],
        &values[5]);
    if (parsed != 6) {
        parsed = sscanf(
            macStr.c_str(), "%x-%x-%x-%x-%x-%x", &values[0], &values[1], &values[2], &values[3],
            &values[4], &values[5]);
    }
    if (parsed != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (values[i] < 0 || values[i] > 255) {
            return false;
        }
        macBytes[i] = (uint8_t)values[i];
    }
    return true;
}

bool SettingsManager_::loadSettingsFromFile() {
    const auto doc = readConfigJsonFile();
    if (doc == nullptr)
        return false;

    settings.ssid = (*doc)["ssid"].as<std::string>();
    settings.custom_mac = (*doc)["custom_mac"] | "";
    settings.wifi_password = (*doc)["password"].as<std::string>();

    settings.bg_low_warn_limit = (*doc)["low_mgdl"].as<int>();
    settings.bg_high_warn_limit = (*doc)["high_mgdl"].as<int>();
    settings.bg_low_urgent_limit = (*doc)["low_urgent_mgdl"].as<int>();
    settings.bg_high_urgent_limit = (*doc)["high_urgent_mgdl"].as<int>();
    settings.bg_units = (*doc)["units"].as<std::string>() == "mmol" ? BG_UNIT::MMOLL : BG_UNIT::MGDL;
    settings.bg_color_urgent_low =
        displayColorFromString((*doc)["bg_color_urgent_low"].as<std::string>(), DISPLAY_COLOR::RED);
    settings.bg_color_low =
        displayColorFromString((*doc)["bg_color_low"].as<std::string>(), DISPLAY_COLOR::YELLOW);
    settings.bg_color_normal =
        displayColorFromString((*doc)["bg_color_normal"].as<std::string>(), DISPLAY_COLOR::GREEN);
    settings.bg_color_high =
        displayColorFromString((*doc)["bg_color_high"].as<std::string>(), DISPLAY_COLOR::YELLOW);
    settings.bg_color_urgent_high =
        displayColorFromString((*doc)["bg_color_urgent_high"].as<std::string>(), DISPLAY_COLOR::RED);

    std::string brightness_mode = (*doc)["brightness_mode"].as<std::string>();
    if (!parseBrightnessMode(brightness_mode, settings.brightness_mode)) {
        DEBUG_PRINTLN(
            "Unknown brightness mode in config: " + brightness_mode + ", defaulting to AUTO_LINEAR");
        settings.brightness_mode = BRIGHTNES_MODE::AUTO_LINEAR;
    }

    settings.brightness_level = (*doc)["brightness_level"].as<int>() - 1;
    settings.default_clockface = readFaceId((*doc)["default_face"]);

    settings.face_cycle_enabled = (*doc)["face_cycle_enabled"] | false;
    settings.face_cycle_interval_seconds = (*doc)["face_cycle_interval_seconds"] | 60;
    if (!isValidFaceCycleInterval(settings.face_cycle_interval_seconds)) {
        DEBUG_PRINTLN("Invalid face cycle interval in config, defaulting to 60 seconds");
        settings.face_cycle_interval_seconds = 60;
    }

    // A face without an active flag is switched off.
    JsonObject faces = (*doc)["faces"].as<JsonObject>();
    settings.active_faces.clear();
    for (JsonPair face : faces) {
        if (face.value()["active"] | false) {
            settings.active_faces.push_back(face.key().c_str());
        }
    }

    settings.face_schedule_enabled = (*doc)["face_schedule_enabled"] | false;
    settings.face_schedule = readFaceSchedule((*doc)["face_schedule"]);
    settings.surprise_mode = (*doc)["surprise_mode"] | false;

    std::string data_source = (*doc)["data_source"].as<std::string>();
    if (data_source == "nightscout") {
        settings.bg_source = BG_SOURCE::NIGHTSCOUT;
    } else if (data_source == "dexcom") {
        settings.bg_source = BG_SOURCE::DEXCOM;
    } else if (data_source == "medtronic") {
        settings.bg_source = BG_SOURCE::MEDTRONIC;
    } else if (data_source == "api") {
        settings.bg_source = BG_SOURCE::API;
    } else if (data_source == "librelinkup") {
        settings.bg_source = BG_SOURCE::LIBRELINKUP;
    } else if (data_source == "medtrum") {
        settings.bg_source = BG_SOURCE::MEDTRUM;
    } else {
        settings.bg_source = BG_SOURCE::NO_SOURCE;
    }
    settings.medtrum_email = (*doc)["medtrum_email"].as<std::string>();
    settings.medtrum_password = (*doc)["medtrum_password"].as<std::string>();
    settings.carelink_region = (*doc)["carelink_region"].as<std::string>();
    settings.carelink_patient_id = (*doc)["carelink_patient_id"].as<std::string>();
    settings.dexcom_username = (*doc)["dexcom_username"].as<std::string>();
    settings.dexcom_password = (*doc)["dexcom_password"].as<std::string>();
    std::string dexcomServerStr = (*doc)["dexcom_server"].as<std::string>();
    if (dexcomServerStr == "us") {
        settings.dexcom_server = DEXCOM_SERVER::US;
    } else if (dexcomServerStr == "ous") {
        settings.dexcom_server = DEXCOM_SERVER::NON_US;
    } else if (dexcomServerStr == "jp") {
        settings.dexcom_server = DEXCOM_SERVER::JAPAN;
    } else {
        DEBUG_PRINTLN("Unknown Dexcom server in config, defaulting to NON_US");
        settings.dexcom_server = DEXCOM_SERVER::NON_US;
    }

    settings.librelinkup_email = (*doc)["librelinkup_email"].as<std::string>();
    settings.librelinkup_password = (*doc)["librelinkup_password"].as<std::string>();
    settings.librelinkup_region = (*doc)["librelinkup_region"].as<std::string>();
    settings.librelinkup_patient_id = (*doc)["librelinkup_patient_id"].as<std::string>();

    settings.nightscout_url = (*doc)["nightscout_url"].as<std::string>();
    settings.nightscout_api_key = (*doc)["api_secret"].as<std::string>();
    settings.nightscout_simplified_api = (*doc)["nightscout_simplified_api"].as<bool>();

    settings.tz_libc_value = (*doc)["tz_libc"].as<std::string>();
    settings.time_format =
        (*doc)["time_format"].as<std::string>() == "12" ? TIME_FORMAT::HOURS_12 : TIME_FORMAT::HOURS_24;

    // read alarms data
    settings.alarm_urgent_low_enabled = (*doc)["alarm_urgent_low_enabled"].as<bool>();
    settings.alarm_urgent_low_mgdl = (*doc)["alarm_urgent_low_value"].as<int>();
    settings.alarm_urgent_low_snooze_minutes = (*doc)["alarm_urgent_low_snooze_interval"].as<int>();
    settings.alarm_urgent_low_repeat_seconds =
        readAlarmRepeatInterval((*doc)["alarm_urgent_low_repeat_interval_seconds"]);
    settings.alarm_urgent_low_alert_windows = readAlertWindows((*doc)["alarm_urgent_low_alert_windows"]);
    settings.alarm_low_enabled = (*doc)["alarm_low_enabled"].as<bool>();
    settings.alarm_low_mgdl = (*doc)["alarm_low_value"].as<int>();
    settings.alarm_low_snooze_minutes = (*doc)["alarm_low_snooze_interval"].as<int>();
    settings.alarm_low_repeat_seconds =
        readAlarmRepeatInterval((*doc)["alarm_low_repeat_interval_seconds"]);
    settings.alarm_low_alert_windows = readAlertWindows((*doc)["alarm_low_alert_windows"]);
    settings.alarm_high_enabled = (*doc)["alarm_high_enabled"].as<bool>();
    settings.alarm_high_mgdl = (*doc)["alarm_high_value"].as<int>();
    settings.alarm_high_snooze_minutes = (*doc)["alarm_high_snooze_interval"].as<int>();
    settings.alarm_high_repeat_seconds =
        readAlarmRepeatInterval((*doc)["alarm_high_repeat_interval_seconds"]);
    settings.alarm_high_alert_windows = readAlertWindows((*doc)["alarm_high_alert_windows"]);
    settings.alarm_high_melody = (*doc)["alarm_high_melody"].as<std::string>();
    settings.alarm_low_melody = (*doc)["alarm_low_melody"].as<std::string>();
    settings.alarm_urgent_low_melody = (*doc)["alarm_urgent_low_melody"].as<std::string>();
    settings.alarm_no_data_enabled = (*doc)["alarm_no_data_enabled"].as<bool>();
    settings.alarm_no_data_minutes = (*doc)["alarm_no_data_minutes"].as<int>();
    settings.alarm_no_data_snooze_minutes = (*doc)["alarm_no_data_snooze_interval"].as<int>();
    settings.alarm_no_data_repeat_seconds =
        readAlarmRepeatInterval((*doc)["alarm_no_data_repeat_interval_seconds"]);
    settings.alarm_no_data_alert_windows = readAlertWindows((*doc)["alarm_no_data_alert_windows"]);
    settings.alarm_no_data_melody = (*doc)["alarm_no_data_melody"].as<std::string>();
    settings.alarm_intensive_mode = (*doc)["alarm_intensive_mode"].as<bool>();

    // Additional WiFi
    settings.additional_wifi_enable = (*doc)["additional_wifi_enable"].as<bool>();
    settings.additional_wifi_type = (*doc)["additional_wifi_type"].as<std::string>();
    settings.additional_wifi_ssid = (*doc)["additional_ssid"].as<std::string>();
    settings.additional_wifi_username = (*doc)["additional_wifi_username"].as<std::string>();
    settings.additional_wifi_password = (*doc)["additional_wifi_password"].as<std::string>();

    // Custom hostname
    settings.custom_hostname_enable = (*doc)["custom_hostname_enable"].as<bool>();
    settings.custom_hostname = (*doc)["custom_hostname"].as<std::string>();

    settings.low_battery_alert_enable = (*doc)["low_battery_alert_enable"].as<bool>();

    // Custom No Data Timer
    settings.custom_nodatatimer_enable = (*doc)["custom_nodatatimer_enable"].as<bool>();
    settings.custom_nodatatimer = (*doc)["custom_nodatatimer"].as<int>();
    if (settings.custom_nodatatimer_enable == true && settings.custom_nodatatimer > 5 &&
        settings.custom_nodatatimer <= 60) {
        settings.bg_data_too_old_threshold_minutes = settings.custom_nodatatimer;
    } else {
        settings.bg_data_too_old_threshold_minutes = 20;  // default value
        if (settings.custom_nodatatimer_enable == true) {
            DEBUG_PRINTLN("Custom No Data Timer value is invalid, using default value of 20 minutes.");
        }
    }

    settings.data_old_color =
        displayColorFromString((*doc)["data_old_color"].as<std::string>(), DISPLAY_COLOR::GRAY);

    // Big text face
    JsonObject bigText = faces["big_text"].as<JsonObject>();
    std::string earlyStaleColor = bigText["early_stale_color"] | "off";
    settings.face_big_text.early_stale_enabled = earlyStaleColor != "off";
    settings.face_big_text.early_stale_color =
        displayColorFromString(earlyStaleColor, DISPLAY_COLOR::CYAN);
    settings.face_big_text.early_stale_minutes = bigText["early_stale_minutes"] | 6;
    settings.face_big_text.age_dots = bigText["age_dots"].as<std::string>() != "off";

    // Unicorn face
    JsonObject unicorn = faces["unicorn"].as<JsonObject>();
    settings.face_unicorn.mane_moving = unicorn["mane"].as<std::string>() == "moving";
    settings.face_unicorn.speed = animationSpeedFromString(unicorn["speed"].as<std::string>());
    settings.face_unicorn.flow = maneFlowFromString(unicorn["flow"].as<std::string>());

    // Race car face
    JsonObject raceCar = faces["race_car"].as<JsonObject>();
    settings.face_race_car.speed = animationSpeedFromString(raceCar["speed"].as<std::string>());

    // Simple (dark) face
    settings.face_simple_dark.value_color = displayColorFromString(
        faces["simple_dark"]["value_color"].as<std::string>(), DISPLAY_COLOR::WHITE);

    // Big text (dark) face
    JsonObject bigTextDark = faces["big_text_dark"].as<JsonObject>();
    settings.face_big_text_dark.value_color =
        displayColorFromString(bigTextDark["value_color"].as<std::string>(), DISPLAY_COLOR::WHITE);
    settings.face_big_text_dark.age_dots = bigTextDark["age_dots"].as<std::string>() == "on";

    // Dragon face
    JsonObject dragon = faces["dragon"].as<JsonObject>();
    settings.face_dragon.speed = animationSpeedFromString(dragon["speed"].as<std::string>());

    // Web interface authentication
    settings.web_auth_enable = (*doc)["web_auth_enable"].as<bool>();
    settings.web_auth_password = (*doc)["web_auth_password"].as<std::string>();

    replaceAutomaticBrightness(settings);
    this->settings = settings;
    return true;
}

// Re-reads only the brightness settings from the persisted config file.
// The web UI always reboots after saving, so the file holds exactly what was
// configured there; the middle button's tweaks stay in memory only, and a
// long press restores the configured values through this. Only the knob's brightness is saved.
bool SettingsManager_::loadBrightnessFromFile() {
    const auto doc = readConfigJsonFile();
    if (doc == nullptr) {
        return false;
    }
    if (!parseBrightnessMode((*doc)["brightness_mode"].as<std::string>(), settings.brightness_mode)) {
        return false;
    }
    settings.brightness_level = (*doc)["brightness_level"].as<int>() - 1;
    replaceAutomaticBrightness(settings);
    return true;
}

bool SettingsManager_::saveBrightness() {
    const auto doc = readConfigJsonFile();
    if (doc == nullptr) {
        return false;
    }
    const char* mode = brightnessModeName(settings.brightness_mode);
    const int level = settings.brightness_level + 1;
    if ((*doc)["brightness_mode"] == mode && (*doc)["brightness_level"] == level) {
        return true;
    }
    (*doc)["brightness_mode"] = mode;
    (*doc)["brightness_level"] = level;
    return trySaveJsonAsSettings(*doc);
}

bool SettingsManager_::saveSettingsToFile() {
    const auto doc = readConfigJsonFile();
    if (doc == nullptr)
        return false;

    (*doc)["ssid"] = settings.ssid;
    (*doc)["custom_mac"] = settings.custom_mac;
    (*doc)["password"] = settings.wifi_password;

    (*doc)["low_mgdl"] = settings.bg_low_warn_limit;
    (*doc)["high_mgdl"] = settings.bg_high_warn_limit;
    (*doc)["low_urgent_mgdl"] = settings.bg_low_urgent_limit;
    (*doc)["high_urgent_mgdl"] = settings.bg_high_urgent_limit;
    (*doc)["bg_color_urgent_low"] = toString(settings.bg_color_urgent_low);
    (*doc)["bg_color_low"] = toString(settings.bg_color_low);
    (*doc)["bg_color_normal"] = toString(settings.bg_color_normal);
    (*doc)["bg_color_high"] = toString(settings.bg_color_high);
    (*doc)["bg_color_urgent_high"] = toString(settings.bg_color_urgent_high);

    (*doc)["units"] = settings.bg_units == BG_UNIT::MMOLL ? "mmol" : "mgdl";

    (*doc)["brightness_mode"] = brightnessModeName(settings.brightness_mode);
    (*doc)["brightness_level"] = settings.brightness_level + 1;
    (*doc)["default_face"] = settings.default_clockface;
    (*doc)["face_cycle_enabled"] = settings.face_cycle_enabled;
    (*doc)["face_cycle_interval_seconds"] = settings.face_cycle_interval_seconds;
    // `faces` stays as it was read: only the settings page changes it, and it can hold faces and
    // settings that only a newer firmware knows.
    (*doc)["face_schedule_enabled"] = settings.face_schedule_enabled;
    writeFaceSchedule(*doc, "face_schedule", settings.face_schedule);
    (*doc)["surprise_mode"] = settings.surprise_mode;

    std::string data_source = "no_source";
    switch (settings.bg_source) {
        case BG_SOURCE::NIGHTSCOUT:
            data_source = "nightscout";
            break;
        case BG_SOURCE::DEXCOM:
            data_source = "dexcom";
            break;
        case BG_SOURCE::MEDTRONIC:
            data_source = "medtronic";
            break;
        case BG_SOURCE::API:
            data_source = "api";
            break;
        case BG_SOURCE::LIBRELINKUP:
            data_source = "librelinkup";
            break;
        case BG_SOURCE::MEDTRUM:
            data_source = "medtrum";
            break;
        default:
            data_source = "no_source";
            break;
    }
    (*doc)["data_source"] = data_source;
    (*doc)["medtrum_email"] = settings.medtrum_email;
    (*doc)["medtrum_password"] = settings.medtrum_password;
    (*doc)["carelink_region"] = settings.carelink_region;
    (*doc)["carelink_patient_id"] = settings.carelink_patient_id;

    (*doc)["dexcom_username"] = settings.dexcom_username;
    (*doc)["dexcom_password"] = settings.dexcom_password;
    switch (settings.dexcom_server) {
        case DEXCOM_SERVER::US:
            (*doc)["dexcom_server"] = "us";
            break;
        case DEXCOM_SERVER::NON_US:
            (*doc)["dexcom_server"] = "ous";
            break;
        case DEXCOM_SERVER::JAPAN:
            (*doc)["dexcom_server"] = "jp";
            break;
        default:
            DEBUG_PRINTLN("Unknown Dexcom server, defaulting to NON_US");
            (*doc)["dexcom_server"] = "ous";
            break;
    }

    (*doc)["librelinkup_email"] = settings.librelinkup_email;
    (*doc)["librelinkup_password"] = settings.librelinkup_password;
    (*doc)["librelinkup_region"] = settings.librelinkup_region;
    (*doc)["librelinkup_patient_id"] = settings.librelinkup_patient_id;

    (*doc)["nightscout_url"] = settings.nightscout_url;
    (*doc)["api_secret"] = settings.nightscout_api_key;
    (*doc)["nightscout_simplified_api"] = settings.nightscout_simplified_api;

    (*doc)["tz_libc"] = settings.tz_libc_value;
    (*doc)["time_format"] = settings.time_format == TIME_FORMAT::HOURS_12 ? "12" : "24";

    // save alarms data
    (*doc)["alarm_urgent_low_enabled"] = settings.alarm_urgent_low_enabled;
    (*doc)["alarm_urgent_low_value"] = settings.alarm_urgent_low_mgdl;
    (*doc)["alarm_urgent_low_snooze_interval"] = settings.alarm_urgent_low_snooze_minutes;
    (*doc)["alarm_urgent_low_repeat_interval_seconds"] = settings.alarm_urgent_low_repeat_seconds;
    writeAlertWindows(*doc, "alarm_urgent_low_alert_windows", settings.alarm_urgent_low_alert_windows);
    (*doc)["alarm_low_enabled"] = settings.alarm_low_enabled;
    (*doc)["alarm_low_value"] = settings.alarm_low_mgdl;
    (*doc)["alarm_low_snooze_interval"] = settings.alarm_low_snooze_minutes;
    (*doc)["alarm_low_repeat_interval_seconds"] = settings.alarm_low_repeat_seconds;
    writeAlertWindows(*doc, "alarm_low_alert_windows", settings.alarm_low_alert_windows);
    (*doc)["alarm_high_enabled"] = settings.alarm_high_enabled;
    (*doc)["alarm_high_value"] = settings.alarm_high_mgdl;
    (*doc)["alarm_high_snooze_interval"] = settings.alarm_high_snooze_minutes;
    (*doc)["alarm_high_repeat_interval_seconds"] = settings.alarm_high_repeat_seconds;
    writeAlertWindows(*doc, "alarm_high_alert_windows", settings.alarm_high_alert_windows);
    (*doc)["alarm_high_melody"] = settings.alarm_high_melody;
    (*doc)["alarm_low_melody"] = settings.alarm_low_melody;
    (*doc)["alarm_urgent_low_melody"] = settings.alarm_urgent_low_melody;
    (*doc)["alarm_no_data_enabled"] = settings.alarm_no_data_enabled;
    (*doc)["alarm_no_data_minutes"] = settings.alarm_no_data_minutes;
    (*doc)["alarm_no_data_snooze_interval"] = settings.alarm_no_data_snooze_minutes;
    (*doc)["alarm_no_data_repeat_interval_seconds"] = settings.alarm_no_data_repeat_seconds;
    writeAlertWindows(*doc, "alarm_no_data_alert_windows", settings.alarm_no_data_alert_windows);
    (*doc)["alarm_no_data_melody"] = settings.alarm_no_data_melody;
    (*doc)["alarm_intensive_mode"] = settings.alarm_intensive_mode;

    // Additional WiFi
    (*doc)["additional_wifi_enable"] = settings.additional_wifi_enable;
    (*doc)["additional_wifi_type"] = settings.additional_wifi_type;
    (*doc)["additional_ssid"] = settings.additional_wifi_ssid;
    (*doc)["additional_wifi_username"] = settings.additional_wifi_username;
    (*doc)["additional_wifi_password"] = settings.additional_wifi_password;

    // Custom hostname
    (*doc)["custom_hostname_enable"] = settings.custom_hostname_enable;
    (*doc)["custom_hostname"] = settings.custom_hostname;

    (*doc)["low_battery_alert_enable"] = settings.low_battery_alert_enable;

    // Custom No Data Timer
    (*doc)["custom_nodatatimer_enable"] = settings.custom_nodatatimer_enable;
    (*doc)["custom_nodatatimer"] = settings.custom_nodatatimer;
    (*doc)["data_old_color"] = toString(settings.data_old_color);

    // Web interface authentication
    (*doc)["web_auth_enable"] = settings.web_auth_enable;
    (*doc)["web_auth_password"] = settings.web_auth_password;

    return trySaveJsonAsSettings(*doc);
}

bool SettingsManager_::trySaveJsonAsSettings(JsonDocument doc) {
    // A settings page opened before a firmware update saves the settings as the earlier firmware had
    // them.
    migrateSettings(doc.as<JsonObject>(), doc["config_version"] | 0);
    doc["config_version"] = CONFIG_VERSION;
    if (doc.overflowed()) {
        DEBUG_PRINTLN("No memory to save the settings");
        return false;
    }
    std::string json;
    serializeJson(doc, json);
    DEBUG_PRINTLN(json);
    if (!ConfigStore::write(json)) {
        DEBUG_PRINTF("Failed to save the settings (%zu bytes)", json.length());
        return false;
    }
    return true;
}
