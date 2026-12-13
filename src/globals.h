#ifndef GLOBALS_H
#define GLOBALS_H

#include <cstdint>

#include "enums.h"
#include "utilities/Log.h"

#define VERSION "1.5.1"

#define WIFI_CONNECT_TIMEOUT 15000
#define AP_MODE_PASSWORD ""
#define HOSTNAME_PREFIX "nsclock"
#define AP_IP "192.168.4.1"
#define AP_NETMASK "255.255.255.0"
#define AP_GATEWAY "192.168.4.1"
#define DEFAULT_TIMEZONE "UTC0"
#define TIME_SYNC_INTERVAL 86400
// Defined from DISPLAY_COLOR so the RGB565 codes are declared in exactly one place.
#define COLOR_RED static_cast<uint16_t>(DISPLAY_COLOR::RED)
#define COLOR_GREEN static_cast<uint16_t>(DISPLAY_COLOR::GREEN)
#define COLOR_YELLOW static_cast<uint16_t>(DISPLAY_COLOR::YELLOW)
#define COLOR_WHITE static_cast<uint16_t>(DISPLAY_COLOR::WHITE)
#define COLOR_GRAY static_cast<uint16_t>(DISPLAY_COLOR::GRAY)
#define COLOR_BLACK static_cast<uint16_t>(DISPLAY_COLOR::BLACK)
#define COLOR_BLUE static_cast<uint16_t>(DISPLAY_COLOR::BLUE)
#define COLOR_CYAN static_cast<uint16_t>(DISPLAY_COLOR::CYAN)
#define COLOR_MAGENTA static_cast<uint16_t>(DISPLAY_COLOR::MAGENTA)

extern float TEMP_OFFSET;
extern float CURRENT_TEMP;
extern float CURRENT_HUM;
extern float CURRENT_LUX;
extern uint8_t BATTERY_PERCENT;
extern uint16_t BATTERY_RAW;
extern bool MATRIX_OFF;
extern uint8_t MIN_BRIGHTNESS;
extern uint8_t MAX_BRIGHTNESS;
#endif  // Globals_H
