#ifndef Settings_h
#define Settings_h

#include <vector>

#include "enums.h"
#include "settings/SettingsAlarm.h"
#include "settings/SettingsSchedule.h"

// Big text face: the value takes early_stale_color once a reading is early_stale_minutes old, and age
// dots under the trend arrow count the minutes since the reading.
struct BigTextFaceSettings {
    bool early_stale_enabled = false;
    DISPLAY_COLOR early_stale_color = DISPLAY_COLOR::CYAN;
    int early_stale_minutes = 6;
    bool age_dots = true;
};

// Big text (dark) face: the color of the number while the reading is fresh, and optional age dots under
// the trend arrow, which count the minutes since the reading.
struct BigTextDarkFaceSettings {
    DISPLAY_COLOR value_color = DISPLAY_COLOR::WHITE;
    bool age_dots = false;
};

// Unicorn face: a moving mane moves its colors at `speed` in the `flow` style while the reading is
// fresh.
struct UnicornFaceSettings {
    bool mane_moving = false;
    ANIMATION_SPEED speed = ANIMATION_SPEED::NORMAL;
    MANE_FLOW flow = MANE_FLOW::DOWN;
};

// Race car face: the race moves at `speed` while the reading is fresh.
struct RaceCarFaceSettings {
    ANIMATION_SPEED speed = ANIMATION_SPEED::NORMAL;
};

// Simple (dark) face: the color of the number while the reading is fresh.
struct SimpleDarkFaceSettings {
    DISPLAY_COLOR value_color = DISPLAY_COLOR::WHITE;
};

// Dragon face: the flame moves at `speed` while the reading is fresh.
struct DragonFaceSettings {
    ANIMATION_SPEED speed = ANIMATION_SPEED::NORMAL;
};

class Settings {
public:
    std::string ssid;
    std::string wifi_password;
    std::string hostname;
    std::string custom_mac;
    std::string nightscout_url;
    std::string nightscout_api_key;
    bool nightscout_simplified_api;
    BG_UNIT bg_units;
    int bg_low_warn_limit;
    int bg_high_warn_limit;
    int bg_low_urgent_limit;
    int bg_high_urgent_limit;
    DISPLAY_COLOR bg_color_urgent_low;
    DISPLAY_COLOR bg_color_low;
    DISPLAY_COLOR bg_color_normal;
    DISPLAY_COLOR bg_color_high;
    DISPLAY_COLOR bg_color_urgent_high;
    BRIGHTNES_MODE brightness_mode;
    int brightness_level;
    std::string default_clockface;
    bool face_cycle_enabled = false;
    std::vector<std::string> active_faces;
    int face_cycle_interval_seconds = 60;
    bool face_schedule_enabled = false;
    std::vector<FaceScheduleEntry> face_schedule;
    bool surprise_mode = false;
    BG_SOURCE bg_source;
    std::string dexcom_username;
    std::string dexcom_password;
    DEXCOM_SERVER dexcom_server;
    std::string librelinkup_email;
    std::string librelinkup_password;
    std::string librelinkup_region;
    std::string librelinkup_patient_id;
    // Medtrum Easy Follow
    std::string medtrum_email;
    std::string medtrum_password;
    // Medtronic CareLink: "EU" or "US", and the patient a care partner follows (empty: the first).
    // The sign-in itself is not a setting; BGSourceMedtronic keeps it.
    std::string carelink_region;
    std::string carelink_patient_id;
    std::string tz_libc_value;
    TIME_FORMAT time_format;
    bool alarm_urgent_low_enabled;
    int alarm_urgent_low_mgdl;
    int alarm_urgent_low_snooze_minutes;
    int alarm_urgent_low_repeat_seconds = 300;
    std::vector<AlertWindow> alarm_urgent_low_alert_windows;
    bool alarm_low_enabled;
    int alarm_low_mgdl;
    int alarm_low_snooze_minutes;
    int alarm_low_repeat_seconds = 300;
    std::vector<AlertWindow> alarm_low_alert_windows;
    bool alarm_high_enabled;
    int alarm_high_mgdl;
    int alarm_high_snooze_minutes;
    int alarm_high_repeat_seconds = 300;
    std::vector<AlertWindow> alarm_high_alert_windows;
    std::string alarm_high_melody;
    std::string alarm_low_melody;
    std::string alarm_urgent_low_melody;
    // Sounds when the newest reading is older than alarm_no_data_minutes, and no glucose alert applies.
    bool alarm_no_data_enabled = false;
    int alarm_no_data_minutes = 20;
    // 0 snoozes until a new reading arrives.
    int alarm_no_data_snooze_minutes = 20;
    int alarm_no_data_repeat_seconds = 600;
    std::vector<AlertWindow> alarm_no_data_alert_windows;
    std::string alarm_no_data_melody;
    bool additional_wifi_enable;
    std::string additional_wifi_type;
    std::string additional_wifi_ssid;
    std::string additional_wifi_username;
    std::string additional_wifi_password;
    bool custom_hostname_enable;
    std::string custom_hostname;
    bool custom_nodatatimer_enable;
    int custom_nodatatimer;
    bool low_battery_alert_enable = false;
    int bg_data_too_old_threshold_minutes = 20;
    DISPLAY_COLOR data_old_color = DISPLAY_COLOR::GRAY;
    BigTextFaceSettings face_big_text;
    UnicornFaceSettings face_unicorn;
    RaceCarFaceSettings face_race_car;
    SimpleDarkFaceSettings face_simple_dark;
    BigTextDarkFaceSettings face_big_text_dark;
    DragonFaceSettings face_dragon;
    bool alarm_intensive_mode;
    bool web_auth_enable;
    std::string web_auth_password;
};

#endif
