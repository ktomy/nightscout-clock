// Loading, saving and resetting the settings.
#include "App.h"
#include "Firmware.h"
#include "managers/SettingsManager.h"

using namespace Firmware;

namespace {
JsonDocument parsed(const std::string& json) {
    JsonDocument doc;
    CHECK(deserializeJson(doc, json) == DeserializationError::Ok);
    return doc;
}

// Values other than the factory ones, for every setting the clock saves itself.
const char* ALL = R"({
    "config_version": 99, "ssid": "home", "password": "secret", "custom_mac": "02:00:00:00:00:01",
    "data_source": "dexcom", "dexcom_username": "jane", "dexcom_password": "pass", "dexcom_server": "jp",
    "nightscout_url": "https://ns.example/", "nightscout_simplified_api": true, "api_secret": "x",
    "units": "mmol", "low_mgdl": 71, "low_urgent_mgdl": 56, "high_mgdl": 181, "high_urgent_mgdl": 251,
    "bg_color_urgent_low": "magenta", "bg_color_low": "cyan", "bg_color_normal": "white",
    "bg_color_high": "blue", "bg_color_urgent_high": "yellow", "brightness_mode": "manual",
    "brightness_level": 3, "default_face": "clock", "face_cycle_enabled": true,
    "face_cycle_interval_seconds": 30, "face_schedule_enabled": true,
    "face_schedule": [{"time": "07:30", "face": "simple", "brightness": 5}], "surprise_mode": false,
    "tz_libc": "CET-1", "time_format": "12", "alarm_high_enabled": true, "alarm_low_enabled": true,
    "alarm_urgent_low_enabled": true, "alarm_high_value": 281, "alarm_low_value": 72,
    "alarm_urgent_low_value": 57, "alarm_high_snooze_interval": 61, "alarm_low_snooze_interval": 31,
    "alarm_urgent_low_snooze_interval": 16, "alarm_high_repeat_interval_seconds": 600,
    "alarm_low_repeat_interval_seconds": 60, "alarm_urgent_low_repeat_interval_seconds": 120,
    "alarm_high_alert_windows": [{"days": "12345", "from": "08:00", "to": "22:00"}],
    "alarm_low_alert_windows": [{"days": "06", "from": "22:00", "to": "07:15"}],
    "alarm_urgent_low_alert_windows": [{"days": "0123456", "from": "00:00", "to": "12:00"}],
    "alarm_high_melody": "a:d=4:c", "alarm_low_melody": "b:d=4:c", "alarm_urgent_low_melody": "c:d=4:c",
    "alarm_no_data_enabled": true, "alarm_no_data_minutes": 21, "alarm_no_data_snooze_interval": 22,
    "alarm_no_data_repeat_interval_seconds": 900,
    "alarm_no_data_alert_windows": [{"days": "1", "from": "01:00", "to": "02:00"}],
    "alarm_no_data_melody": "d:d=4:c", "alarm_intensive_mode": true, "librelinkup_email": "e",
    "librelinkup_password": "p", "librelinkup_region": "US", "librelinkup_patient_id": "id",
    "medtrum_email": "me", "medtrum_password": "mp", "carelink_region": "US",
    "carelink_patient_id": "cid", "additional_wifi_enable": true, "additional_wifi_type": "wpa_eap",
    "additional_ssid": "campus", "additional_wifi_username": "u", "additional_wifi_password": "w",
    "custom_hostname_enable": true, "custom_hostname": "bedroom", "custom_nodatatimer_enable": true,
    "custom_nodatatimer": 15, "low_battery_alert_enable": true, "data_old_color": "red",
    "web_auth_enable": true, "web_auth_password": "open"})";
}  // namespace

TEST(settingsSurviveBeingSavedByTheClock) {
    Host::storage.saved = ALL;
    CHECK(SettingsManager.loadSettingsFromFile());
    CHECK(SettingsManager.saveSettingsToFile());
    JsonDocument before = parsed(ALL);
    const JsonDocument after = parsed(Host::storage.saved);
    before.remove("config_version");
    for (JsonPair setting : before.as<JsonObject>()) {
        std::string expected;
        std::string actual;
        serializeJson(setting.value(), expected);
        serializeJson(after[setting.key()], actual);
        CHECK_EQUAL(
            std::string(setting.key().c_str()) + ": " + actual,
            std::string(setting.key().c_str()) + ": " + expected);
    }
}

TEST(settingsAreReadAsTheyAre) {
    Host::storage.saved = ALL;
    CHECK(SettingsManager.loadSettingsFromFile());
    const Settings& settings = SettingsManager.settings;
    CHECK_EQUAL(settings.bg_low_warn_limit, 71);
    CHECK(settings.bg_units == BG_UNIT::MMOLL);
    CHECK(settings.bg_color_low == DISPLAY_COLOR::CYAN);
    CHECK_EQUAL(settings.brightness_level, 2);
    CHECK(settings.bg_source == BG_SOURCE::DEXCOM);
    CHECK(settings.dexcom_server == DEXCOM_SERVER::JAPAN);
    CHECK_EQUAL(settings.alarm_high_alert_windows.size(), 1u);
    CHECK(settings.alarm_high_alert_windows[0].days[1] && !settings.alarm_high_alert_windows[0].days[6]);
    CHECK_EQUAL(settings.alarm_low_alert_windows[0].endMinutes, 7 * 60 + 15);
    CHECK_EQUAL(settings.bg_data_too_old_threshold_minutes, 15);
    CHECK_EQUAL(settings.face_schedule.size(), 1u);
    CHECK_EQUAL(settings.face_schedule[0].startMinutes, 450);
}

TEST(firstStartSavesTheFactorySettings) {
    CHECK(SettingsManager.loadSettingsFromFile());
    CHECK_EQUAL(Host::storage.writes, 1);
    CHECK_EQUAL(SettingsManager.settings.default_clockface, "big_text");
    CHECK_EQUAL(SettingsManager.settings.active_faces.size(), 4u);
    CHECK(SettingsManager.settings.bg_source == BG_SOURCE::NO_SOURCE);
}

TEST(unreadableSettingsAreNotReplaced) {
    Host::storage.saved = "{broken";
    CHECK(!SettingsManager.loadSettingsFromFile());
    CHECK_EQUAL(Host::storage.saved, "{broken");
    Host::storage.saved = ALL;
    Host::storage.readFails = true;
    CHECK(!SettingsManager.loadSettingsFromFile());
    CHECK_EQUAL(Host::storage.writes, 0);
}

TEST(clockWithUnreadableSettingsSaysSo) {
    Host::storage.saved = "{broken";
    CHECK_RESTARTS(App::setup());
    CHECK_CONTAINS(Host::consoleOutput, "Fatal error: Error loading software, please reinstall");
}

TEST(unusableSettingsGetTheirDefaults) {
    save(
        R"({"brightness_mode": "bright", "face_cycle_interval_seconds": 11, "dexcom_server": "xx",
            "alarm_low_repeat_interval_seconds": 7, "custom_nodatatimer_enable": true,
            "custom_nodatatimer": 5, "data_source": "unknown", "bg_color_low": "pink",
            "alarm_low_alert_windows": [
                {"days": "", "from": "01:00", "to": "02:00"}, {"days": "77", "from": "01:00", "to": "02:00"},
                {"days": "11", "from": "01:00", "to": "02:00"}, {"days": "1", "from": "01:00", "to": "01:00"},
                {"days": "1", "from": "25:00", "to": "01:00"}, 5,
                {"days": "1", "from": "01:00", "to": "02:00"}],
            "face_schedule": [{"time": "x", "face": "simple"}, {"time": "07:00"}]})");
    CHECK(SettingsManager.loadSettingsFromFile());
    const Settings& settings = SettingsManager.settings;
    CHECK(settings.brightness_mode == BRIGHTNES_MODE::AUTO_LINEAR);
    CHECK_EQUAL(settings.face_cycle_interval_seconds, 60);
    CHECK(settings.dexcom_server == DEXCOM_SERVER::NON_US);
    CHECK_EQUAL(settings.alarm_low_repeat_seconds, 300);
    CHECK_EQUAL(settings.bg_data_too_old_threshold_minutes, 20);
    CHECK(settings.bg_source == BG_SOURCE::NO_SOURCE);
    CHECK(settings.bg_color_low == DISPLAY_COLOR::YELLOW);
    CHECK_EQUAL(settings.alarm_low_alert_windows.size(), 1u);
}

TEST(macAddressesAreRead) {
    uint8_t mac[6];
    CHECK(SettingsManager.parseCustomMac("02:1a:2B:00:ff:7", mac));
    CHECK(mac[1] == 0x1a && mac[2] == 0x2b && mac[4] == 0xff && mac[5] == 7);
    CHECK(SettingsManager.parseCustomMac("02-1a-2b-00-ff-07", mac));
    CHECK(!SettingsManager.parseCustomMac("02:1a:2b:00:ff", mac));
    CHECK(!SettingsManager.parseCustomMac("02:1a:2b:00:ff:100", mac));
    CHECK(!SettingsManager.parseCustomMac("home", mac));
}

#ifdef __SANITIZE_ADDRESS__
extern "C" size_t __sanitizer_get_current_allocated_bytes();

TEST(settingsThatCannotBeSavedAreFreed) {
    Host::storage.saved = ALL;
    CHECK(SettingsManager.loadSettingsFromFile());
    Host::storage.writeFails = true;
    Host::consoleOutput.reserve(1000000);
    const auto saveTimes = [](int times) {
        for (int i = 0; i < times; i++) {
            CHECK(!SettingsManager.saveSettingsToFile());
        }
        return __sanitizer_get_current_allocated_bytes();
    };
    const size_t before = saveTimes(2);
    CHECK_EQUAL(saveTimes(5), before);
}
#endif
