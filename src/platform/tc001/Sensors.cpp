#include "platform/Sensors.h"

#include <Adafruit_SHT31.h>
#include <Arduino.h>

#include "Pins.h"

namespace {
Adafruit_SHT31 climateSensor;
}

void Sensors::setup() {
    analogReadResolution(10);
    pinMode(LIGHT_PIN, INPUT);
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    climateSensor.begin(0x44);
}

bool Sensors::readBattery(uint8_t& percent, uint16_t& raw) {
    raw = analogRead(BATTERY_PIN);
    percent = constrain(map(raw, 475, 665, 0, 100), 0, 100);
    return true;
}

bool Sensors::hasLightSensor() { return true; }

bool Sensors::readLight(uint16_t& raw) {
    raw = analogRead(LIGHT_PIN);
    return true;
}

bool Sensors::readClimate(float& temperature, float& humidity) {
    float measuredTemperature, measuredHumidity;
    if (!climateSensor.readBoth(&measuredTemperature, &measuredHumidity)) {
        return false;
    }
    temperature = measuredTemperature;
    humidity = measuredHumidity;
    return true;
}
