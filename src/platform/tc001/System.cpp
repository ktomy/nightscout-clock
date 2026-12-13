#include "platform/System.h"

#include <Arduino.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_timer.h>

uint32_t System::millis() { return ::millis(); }

// esp_timer is 64-bit, unlike millis().
uint64_t System::uptimeSeconds() { return esp_timer_get_time() / 1000000ULL; }

void System::delay(uint32_t ms) { ::delay(ms); }

time_t System::now() { return time(nullptr); }

tm System::localTime(time_t time) {
    tm result;
    localtime_r(&time, &result);
    return result;
}

void System::setTimezone(const char* posixTimezone) {
    setenv("TZ", posixTimezone, 1);
    tzset();
}

// This also sets the time zone to UTC.
void System::startTimeSync(const char* server) { configTime(0, 0, server); }

void System::restart() { esp_restart(); }

void System::fillRandom(uint8_t* data, size_t size) { esp_fill_random(data, size); }

// Tells a crash or a watchdog apart from a power cut or the reset line, which the USB serial adapter
// pulls when a computer opens the port, or when the port comes back after a USB hiccup. The ESP32
// reports both of those as power-on.
const char* System::startReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:
            return "power-on or the reset line";
        case ESP_RST_SW:
            return "a software restart";
        case ESP_RST_PANIC:
            return "a crash";
        case ESP_RST_INT_WDT:
            return "the interrupt watchdog";
        case ESP_RST_TASK_WDT:
            return "the task watchdog";
        case ESP_RST_WDT:
            return "another watchdog";
        case ESP_RST_BROWNOUT:
            return "a brownout";
        case ESP_RST_DEEPSLEEP:
            return "waking from deep sleep";
        default:
            return "an unknown reason";
    }
}
