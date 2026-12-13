// Tests how the sensor, pump, and IoB and CoB faces turn their values into text, bars and levels.

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

#include "readings/DeviceValues.h"

static const unsigned long long H = 3600;
static const unsigned long long NOW = 1800000000ULL;

static std::string age(unsigned long long seconds) {
    return ageText({true, DeviceLevel::OK, NOW - seconds}, NOW);
}

static void agesUseHoursThenDaysAndHoursThenDays() {
    assert(age(0) == "0h");
    assert(age(H - 1) == "0h");
    assert(age(14 * H) == "14h");
    assert(age(24 * H - 1) == "23h");
    assert(age(24 * H) == "1d0h");
    assert(age(97 * H) == "4d1h");
    assert(age(240 * H - 1) == "9d23h");
    assert(age(240 * H) == "10d");
    assert(age(14 * 24 * H + 5 * H) == "14d");
}

static void aMissingAgeIsADash() { assert(ageText(DeviceAge{}, NOW) == "-"); }

static void aChangeInTheFutureIsZeroHours() {
    assert(ageText({true, DeviceLevel::OK, NOW + 600}, NOW) == "0h");
}

static void insulinOnBoardHasOneDecimalBelowTen() {
    assert(iobText(2.064f) == "2.1");
    assert(iobText(0.0f) == "0.0");
    assert(iobText(-0.04f) == "0.0");
    assert(iobText(-0.4f) == "-0.4");
    assert(iobText(9.94f) == "9.9");
    assert(iobText(9.95f) == "10");
    assert(iobText(12.4f) == "12");
    assert(iobText(-12.6f) == "-13");
    assert(iobText(NAN) == "-");
}

static void carbsAreWholeGrams() {
    assert(cobText(29.53f) == "30");
    assert(cobText(0.0f) == "0");
    assert(cobText(-0.3f) == "0");
    assert(cobText(120.0f) == "120");
    assert(cobText(NAN) == "-");
}

static void theBarFollowsThePercentage() {
    auto bar = [](int percent) {
        return batteryBarLength({BatteryKind::PERCENT, DeviceLevel::OK, (uint8_t)percent}, 24);
    };
    assert(bar(100) == 24 && bar(80) == 19 && bar(50) == 12 && bar(1) == 1);
    assert(batteryBarLength(DeviceBattery{}, 24) == 0);
    assert(batteryBarLength({BatteryKind::VOLTS, DeviceLevel::OK, 0}, 24) == 24);
}

static void levelsComeFromNightscout() {
    assert(deviceLevel(-3) == DeviceLevel::OK && deviceLevel(0) == DeviceLevel::OK);
    assert(deviceLevel(1) == DeviceLevel::WARNING && deviceLevel(2) == DeviceLevel::URGENT);
}

static void theCannulaGoesBeforeInsulin() {
    DeviceValues values;
    assert(!pumpAge(values).known);
    values.insulin = {true, DeviceLevel::OK, 100};
    assert(pumpAge(values).changedEpoch == 100);
    values.cannula = {true, DeviceLevel::OK, 200};
    assert(pumpAge(values).changedEpoch == 200);
}

static void valuesAreOldAfterTheLimit() {
    DeviceValues values;
    values.updatedEpoch = NOW - 20 * 60;
    assert(!areDeviceValuesOld(values, NOW, 20));
    assert(areDeviceValuesOld(values, NOW + 1, 20));
}

int main() {
    agesUseHoursThenDaysAndHoursThenDays();
    aMissingAgeIsADash();
    aChangeInTheFutureIsZeroHours();
    insulinOnBoardHasOneDecimalBelowTen();
    carbsAreWholeGrams();
    theBarFollowsThePercentage();
    levelsComeFromNightscout();
    theCannulaGoesBeforeInsulin();
    valuesAreOldAfterTheLimit();
    std::puts("test_device_values: all assertions passed");
    return 0;
}
