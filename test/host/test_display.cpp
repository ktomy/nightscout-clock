// What the display shows, compared with the pictures in test/golden/display-<width>x<height>.txt: every
// face with many readings and options, as they age, at times of the day, and what the buttons, the
// light, cycling, the schedule, surprise mode and an alarm do to it.
//
// The file has one line for each start of the clock, with 4 hex digits for each picture. After a
// deliberate change of the display, write it again with UPDATE_GOLDEN=1 test/run_tests.sh, and look at
// the faces that changed in the settings page's preview.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

#include "Firmware.h"
#include "globals.h"
#include "managers/BGAlarmManager.h"
#include "managers/BGDisplayManager.h"
#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/PeripheryManager.h"
#include "managers/SettingsManager.h"
#include "platform/System.h"

namespace {
const std::string GOLDEN_FILE = std::string(PROJECT_DIR) + "/test/golden/display-" +
                                std::to_string(MATRIX_WIDTH) + "x" + std::to_string(MATRIX_HEIGHT) +
                                ".txt";
constexpr time_t T = Host::START_TIME;

const std::vector<std::string> FACES = {
    "simple",         "graph",         "graph_and_bg",  "big_text",         "value_and_diff",
    "clock",          "unicorn",       "time_only",     "simple_dark",      "race_car",
    "dragon",         "big_text_dark", "rainbow_clock", "big_text_rainbow", "rainbow_mood",
    "battery_uptime", "sensor",        "pump",          "iob_cob"};

bool updating() { return getenv("UPDATE_GOLDEN") != nullptr; }

std::map<std::string, std::string> readGolden() {
    std::map<std::string, std::string> golden;
    std::ifstream file(GOLDEN_FILE);
    std::string name;
    std::string pictures;
    while (file >> name >> pictures) {
        golden[name] = pictures;
    }
    return golden;
}

// The pictures of this start of the clock, and how many differ from the golden ones.
std::string pictures;
std::string expected;
int differences = 0;

// SAVE_PICTURES names a directory for what the LEDs show at each check, at full brightness.
void savePicture(std::string label) {
    const char* directory = getenv("SAVE_PICTURES");
    if (directory == nullptr) {
        return;
    }
    std::replace(label.begin(), label.end(), '/', '_');
    std::ofstream file(
        std::string(directory) + "/" + std::to_string(MATRIX_WIDTH) + "x" +
            std::to_string(MATRIX_HEIGHT) + "_" + label + ".ppm",
        std::ios::binary);
    file << "P6 " << MATRIX_WIDTH << ' ' << MATRIX_HEIGHT << " 255\n";
    for (const Rgb& pixel : Host::panel.frame) {
        file << pixel.r << pixel.g << pixel.b;
    }
}

void check(const std::string& label) {
    savePicture(label);
    // FNV-1a over what the LEDs emit, and what the managers say about it.
    uint64_t hash = 0xcbf29ce484222325;
    const auto add = [&hash](uint8_t byte) { hash = (hash ^ byte) * 0x100000001b3; };
    for (const uint8_t byte : Host::panel.light()) {
        add(byte);
    }
    add(DisplayManager.getLedBrightness());
    add(MATRIX_OFF);
    for (const char c : bgDisplayManager.getCurrentFaceId()) {
        add(static_cast<uint8_t>(c));
    }
    char digits[5];
    snprintf(digits, sizeof(digits), "%04x", static_cast<unsigned>(hash & 0xffff));
    if (!updating() && expected.compare(pictures.size(), 4, digits) != 0 && differences++ == 0) {
        Test::fail(
            __FILE__, __LINE__,
            "the display changed at \"" + label + "\", where it now shows, at brightness " +
                std::to_string(Host::panel.brightness) + ":\n" + Host::panel.toText());
    }
    pictures += digits;
}

// The room at `lux` for the light sensor: a GL5516 photocell on the supply side of a 10 kOhm resistor.
// The firmware averages the sensor, so it reads for 130 s.
void setLight(double lux) {
    const double photocellOhms = std::pow(29634400.0 / std::max(lux, 0.001), 1.0 / 1.6689);
    Host::sensors.light = static_cast<uint16_t>(std::lround(1023 / (photocellOhms / 10000.0 + 1.0)));
    for (int i = 0; i < 1300; i++) {
        Host::advance(100);
        PeripheryManager.tick();
    }
}

// The values only Nightscout knows: a sensor 4d1h old, a cannula 2d5h old, and good batteries.
struct SourceAccess : BGSource {
    static constexpr DeviceValues BGSource::* VALUES = &SourceAccess::deviceValues;
};
void fillDeviceValues() {
    DeviceValues& values = bgSourceManager.getSource()->*SourceAccess::VALUES;
    const unsigned long long now = System::now();
    values.sensor.known = true;
    values.sensor.changedEpoch = now - 97 * 3600;
    values.cannula.known = true;
    values.cannula.changedEpoch = now - 53 * 3600;
    values.uploader.kind = BatteryKind::PERCENT;
    values.uploader.percent = 80;
    values.pump.kind = BatteryKind::PERCENT;
    values.pump.percent = 64;
    values.iob = 2.1f;
    values.cob = 30;
    values.updatedEpoch = now;
}

void setClock(time_t utc, int zoneHours) {
    // POSIX counts the hours west of UTC.
    const std::string zone = "<zone>" + std::to_string(-zoneHours);
    System::setTimezone(zone.c_str());
    Host::setTime(utc);
    if (bgSourceManager.getSource() != nullptr) {
        fillDeviceValues();
    }
}

// setup() without the network, at 10:42 UTC, in a time zone an hour ahead.
void boot(const std::string& settings) {
    Host::panel.showMs = 0;
    Host::hostClock.frozen = true;
    setClock(T, 1);
    Firmware::save(settings);
    DisplayManager.setup();
    SettingsManager.setup();
    CHECK(SettingsManager.loadSettingsFromFile());
    DisplayManager.applySettings();
    PeripheryManager.setup();
    bgSourceManager.setup(BG_SOURCE::NO_SOURCE);
    fillDeviceValues();
    bgDisplayManager.setup();
    bgAlarmManager.setup();
    setLight(40);
}

// Passes of loop(), one every `ms`.
void loop(uint32_t ms, int times) {
    for (int i = 0; i < times; i++) {
        Host::advance(ms);
        bgDisplayManager.tick();
        bgAlarmManager.tick();
        DisplayManager.tick();
        PeripheryManager.tick();
    }
}

// A click that ends now.
void click(Button button) {
    Host::hostClock.ms -= 60;
    Host::buttonDown[static_cast<int>(button)] = true;
    PeripheryManager.tick();
    Host::hostClock.ms += 60;
    Host::buttonDown[static_cast<int>(button)] = false;
    PeripheryManager.tick();
}

// A history that swings above `sgv` and ends at it, `ageMinutes` ago.
void showReadings(
    int sgv, int trend, int ageMinutes, int count = 36, int stepSeconds = 300, double swing = 25) {
    GlucoseReadings readings;
    for (int k = count - 1; k >= 0; k--) {
        GlucoseReading reading;
        reading.sgv =
            std::max(1, static_cast<int>(std::floor(sgv + swing * (1 - std::cos(k / 6.0)) + 0.5)));
        reading.trend = static_cast<BG_TREND>(trend);
        reading.epoch = T - (ageMinutes * 60 + k * stepSeconds);
        readings.add(reading);
    }
    bgDisplayManager.showData(readings);
}

// Settings with every face switched on, `faces` laid over their options, and `settings` over the rest.
std::string with(const std::string& settings, const std::string& faces = "{}") {
    JsonDocument doc;
    deserializeJson(doc, settings);
    JsonDocument options;
    deserializeJson(options, faces);
    for (const std::string& face : FACES) {
        if (options[face].is<JsonObject>()) {
            doc["faces"][face] = options[face];
        }
        doc["faces"][face]["active"] = true;
    }
    std::string json;
    serializeJson(doc, json);
    return json;
}

// One start of the clock, in a process of its own.
void scenario(const std::string& name, const std::function<void()>& run) {
    static const std::map<std::string, std::string> golden = readGolden();
    Test::inOwnProcess([&] {
        const auto found = golden.find(name);
        expected = found != golden.end() ? found->second : "";
        run();
        if (updating()) {
            std::ofstream(GOLDEN_FILE, std::ios::app) << name << ' ' << pictures << '\n';
            return;
        }
        if (differences > 0) {
            printf("%s: %d of %zu pictures changed\n", name.c_str(), differences, pictures.size() / 4);
        }
        CHECK_EQUAL(pictures.size(), expected.size());
    });
}

void everyFace(const std::string& name, const std::string& settings, const std::string& options) {
    struct Reading {
        int sgv;
        int trend;
        int ageMinutes;
    };
    const Reading READINGS[] = {{118, 4, 1}, {39, 7, 0},   {40, 6, 2},  {54, 5, 3},  {65, 5, 5},
                                {70, 4, 7},  {99, 3, 1},   {100, 4, 1}, {101, 2, 4}, {180, 2, 1},
                                {181, 3, 6}, {250, 1, 2},  {400, 1, 1}, {401, 0, 1}, {120, 8, 1},
                                {130, 9, 1}, {118, 4, 19}, {118, 4, 25}};
    for (const std::string& face : FACES) {
        scenario(name + "/" + face, [&] {
            const std::string label = name + "/" + face + "/";
            boot(with(settings, options));
            bgDisplayManager.setFace(face);
            loop(50, 3);
            check(label + "no-data");
            for (const Reading& reading : READINGS) {
                const std::string text = std::to_string(reading.sgv) + "-" +
                                         std::to_string(reading.trend) + "-" +
                                         std::to_string(reading.ageMinutes);
                showReadings(reading.sgv, reading.trend, reading.ageMinutes);
                loop(50, 2);
                check(label + text);
                loop(50, 13);
                check(label + text + "+0.75s");
            }
            // The clock's time moves on without a new reading.
            showReadings(118, 4, 0);
            for (int minute = 1; minute <= 24; minute++) {
                setClock(T + minute * 60, 1);
                loop(100, 3);
                check(label + "aged-" + std::to_string(minute) + "m");
            }
        });
    }
}
}  // namespace

TEST(displayLooksAsBefore) {
    if (updating()) {
        std::ofstream(GOLDEN_FILE, std::ios::trunc);
    }

    everyFace("mgdl", R"({"units": "mgdl"})", "{}");
    everyFace("mmol", R"({"units": "mmol", "time_format": "12"})", "{}");
    everyFace(
        "options",
        R"({"units": "mgdl", "custom_nodatatimer_enable": true, "custom_nodatatimer": 6,
            "data_old_color": "magenta", "bg_color_normal": "blue", "bg_color_low": "cyan",
            "brightness_mode": "manual", "brightness_level": 4})",
        R"({"big_text": {"early_stale_color": "cyan", "early_stale_minutes": 4, "age_dots": "on"},
            "big_text_dark": {"value_color": "gray", "age_dots": "on"},
            "simple_dark": {"value_color": "red"},
            "unicorn": {"mane": "moving", "speed": "lively", "flow": "back"},
            "race_car": {"speed": "calm"}, "dragon": {"speed": "lively"}})");
    everyFace(
        "options2", R"({"units": "mmol", "brightness_mode": "red", "surprise_mode": true})",
        R"({"big_text": {"early_stale_color": "off", "age_dots": "off"},
            "unicorn": {"mane": "moving", "speed": "calm", "flow": "run"},
            "race_car": {"speed": "lively"}, "dragon": {"speed": "calm"}})");

    scenario("sparse", [] {
        boot(with("{}"));
        CHECK_EQUAL(bgDisplayManager.getFaces().size(), FACES.size());
        const int HISTORIES[][2] = {{1, 300}, {2, 300}, {3, 900}, {8, 1500}, {150, 60}};
        for (const std::string& face : FACES) {
            for (const auto& [count, step] : HISTORIES) {
                bgDisplayManager.setFace(face);
                showReadings(140, 3, 1, count, step, 60);
                loop(50, 5);
                check("sparse/" + face + "/" + std::to_string(count) + "x" + std::to_string(step));
            }
        }
    });

    for (const std::string format : {"12", "24"}) {
        scenario("time" + format, [&format] {
            boot(with("{\"time_format\": \"" + format + "\"}"));
            for (const std::string& face : FACES) {
                bgDisplayManager.setFace(face);
                for (const int hour : {0, 1, 9, 11, 12, 13, 21, 23}) {
                    setClock(T + hour * 3600 + 17 * 60, -5);
                    loop(100, 3);
                    check("time" + format + "/" + face + "/" + std::to_string(hour) + "h");
                }
            }
        });
    }

    scenario("buttons", [] {
        boot(with(R"({"brightness_mode": "manual", "brightness_level": 8})"));
        showReadings(118, 4, 1);
        loop(50, 5);
        check("buttons/start");
        for (int i = 0; i < 17; i++) {
            const std::string label = "buttons/select-" + std::to_string(i);
            click(Button::SELECT);
            loop(50, 3);
            check(label);
            loop(50, 42);
            check(label + "-fading");
            loop(50, 12);
            check(label + "-done");
        }
        for (int i = 0; i < 4; i++) {
            click(Button::RIGHT);
            loop(50, 3);
            check("buttons/right-" + std::to_string(i));
        }
        for (int i = 0; i < 7; i++) {
            click(Button::LEFT);
            loop(50, 3);
            check("buttons/left-" + std::to_string(i));
        }
    });

    for (const std::string mode : {"auto_linear", "auto_dimmed"}) {
        scenario(mode, [&mode] {
            boot(with("{\"brightness_mode\": \"" + mode + "\"}"));
            showReadings(118, 4, 1);
            for (const char* lux :
                 {"0.01", "0.5", "1", "5", "12", "30", "80", "200", "300", "900", "5"}) {
                setLight(atof(lux));
                loop(50, 4);
                check(mode + "/" + lux);
            }
        });
    }

    scenario("cycling", [] {
        boot(with(R"({"face_cycle_enabled": true, "face_cycle_interval_seconds": 10})"));
        showReadings(118, 4, 1);
        for (int i = 0; i < 25; i++) {
            loop(100, 50);
            check("cycling/" + std::to_string(i));
        }
    });

    scenario("schedule", [] {
        boot(with(
            R"({"face_schedule_enabled": true, "face_schedule": [
                {"time": "07:00", "face": "big_text", "brightness": 8},
                {"time": "12:00", "face": "clock", "brightness": 101},
                {"time": "22:30", "face": "simple_dark", "brightness": 102}]})"));
        showReadings(118, 4, 1);
        for (int hour = 0; hour < 26; hour++) {
            setClock(T + hour * 3600, 1);
            loop(200, 12);
            check("schedule/" + std::to_string(hour));
        }
    });

    for (const std::string units : {"mgdl", "mmol"}) {
        scenario("surprise-" + units, [&units] {
            boot(with("{\"surprise_mode\": true, \"units\": \"" + units + "\"}"));
            showReadings(118, 4, 1);
            loop(50, 3);
            showReadings(units == "mgdl" ? 100 : 101, 4, 0, 36, 300, 0);
            for (int i = 0; i < 20; i++) {
                loop(50, 9);
                check("surprise/" + units + "/" + std::to_string(i));
            }
        });
    }

    // The middle button snoozes an alarm, and only the next press changes the brightness.
    scenario("snooze", [] {
        boot(with(R"({"alarm_urgent_low_enabled": true, "alarm_urgent_low_value": 55})"));
        showReadings(45, 5, 1, 36, 300, 0);
        loop(50, 3);
        check("snooze/low");
        click(Button::SELECT);
        loop(50, 2);
        check("snooze/after");
        click(Button::SELECT);
        loop(50, 2);
        check("snooze/second-press-brightness");
    });
}

// The amounts are white and the icons are not, so the column before the carbs icon, the first one in
// another color after the insulin's amount, is dark wherever the two do not meet.
TEST(insulinAndCarbsNeverMeet) {
    Test::inOwnProcess([] {
        boot(with("{}"));
        bgDisplayManager.setFace("iob_cob");
        DeviceValues& values = bgSourceManager.getSource()->*SourceAccess::VALUES;
        const auto white = [](Rgb pixel) {
            return pixel.r > 0 && pixel.r == pixel.g && pixel.g == pixel.b;
        };
        const auto lit = [](Rgb pixel) { return pixel.r > 0 || pixel.g > 0 || pixel.b > 0; };
        for (const float iob : {0.0f, 0.7f, -0.7f, 1.1f, 2.1f, 4.8f, 9.9f, 12.0f}) {
            for (const float cob : {0.0f, 4.0f, 7.0f, 30.0f, 88.0f, 120.0f}) {
                // The TC001 has no room for a negative amount of insulin beside three digits of carbs.
                if (MATRIX_WIDTH == 32 && iob < 0 && cob >= 100) {
                    continue;
                }
                values.iob = iob;
                values.cob = cob;
                showReadings(118, 4, 1);
                loop(50, 3);
                int x = 0;
                const auto column = [&](int at, const std::function<bool(Rgb)>& is) {
                    for (int y = 0; y < MATRIX_HEIGHT; y++) {
                        if (is(Host::panel.at(at, y))) {
                            return true;
                        }
                    }
                    return false;
                };
                const auto icon = [&](Rgb pixel) { return lit(pixel) && !white(pixel); };
                while (x < MATRIX_WIDTH && !column(x, white)) {
                    x++;
                }
                while (x < MATRIX_WIDTH && !column(x, icon)) {
                    x++;
                }
                if (x == MATRIX_WIDTH || column(x - 1, lit)) {
                    printf("IoB %.1f and CoB %.0f meet:\n%s", iob, cob, Host::panel.toText().c_str());
                }
                CHECK(x < MATRIX_WIDTH && !column(x - 1, lit));
            }
        }
    });
}
