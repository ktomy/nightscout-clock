// Tests the fixed-size buffer that keeps the glucose readings in epoch order.

#include <cassert>
#include <cstdio>
#include <list>
#include <vector>

#include "readings/GlucoseReadings.h"

static GlucoseReading reading(int sgv, unsigned long long epoch) { return {sgv, BG_TREND::FLAT, epoch}; }

static std::vector<unsigned long long> epochs(const GlucoseReadings& readings) {
    std::vector<unsigned long long> result;
    for (GlucoseReading stored : readings) {
        result.push_back(stored.epoch);
    }
    return result;
}

static void keepsEpochOrder() {
    GlucoseReadings readings;
    assert(readings.empty());
    assert(readings.add(reading(100, 60)));
    assert(readings.add(reading(110, 180)));
    assert(readings.add(reading(105, 120)));
    assert(readings.add(reading(90, 0)));
    assert((epochs(readings) == std::vector<unsigned long long>{0, 60, 120, 180}));
    assert(readings.front().sgv == 90);
    assert(readings.back().sgv == 110);
    assert(readings.at(2).sgv == 105);
}

static void leavesOutReadingsItHas() {
    GlucoseReadings readings;
    assert(readings.add(reading(100, 60)));
    assert(!readings.add(reading(101, 60)));
    assert(readings.size() == 1);
    assert(readings.back().sgv == 100);
}

static void dropsTheOldestWhenFull() {
    GlucoseReadings readings;
    // Epochs 60, 120, ... up to a full buffer.
    for (unsigned long long i = 1; i <= GlucoseReadings::CAPACITY; i++) {
        assert(readings.add(reading(100, 60 * i)));
    }
    unsigned long long last = 60 * GlucoseReadings::CAPACITY;
    assert(readings.add(reading(100, last + 60)));
    assert(readings.size() == GlucoseReadings::CAPACITY);
    assert(readings.front().epoch == 120);
    assert(readings.back().epoch == last + 60);
    // Between stored readings: the oldest still makes room.
    assert(readings.add(reading(100, 150)));
    assert(readings.front().epoch == 150);
    assert(readings.at(1).epoch == 180);
    // Older than all of them, or already there: nothing changes.
    assert(!readings.add(reading(100, 60)));
    assert(!readings.add(reading(100, 180)));
    assert(readings.front().epoch == 150);
    assert(readings.size() == GlucoseReadings::CAPACITY);
}

static void addsListsAndCountsWhatItAdded() {
    GlucoseReadings readings;
    readings.add(reading(100, 120));
    std::list<GlucoseReading> retrieved{reading(100, 180), reading(100, 120), reading(100, 60)};
    assert(readings.addAll(retrieved) == 2);
    assert((epochs(readings) == std::vector<unsigned long long>{60, 120, 180}));
    assert(readings.addAll(retrieved) == 0);
}

static void removesOldReadings() {
    GlucoseReadings readings;
    for (unsigned long long epoch : {60, 120, 180}) {
        readings.add(reading(100, epoch));
    }
    assert(readings.removeOlderThan(0) == 0);
    assert(readings.removeOlderThan(120) == 1);
    assert((epochs(readings) == std::vector<unsigned long long>{120, 180}));
    assert(readings.removeOlderThan(1000) == 2);
    assert(readings.empty());
    assert(readings.begin() == readings.end());
}

static void copiesByAssignment() {
    GlucoseReadings source;
    GlucoseReadings copy;
    copy.add(reading(1, 1));
    copy.add(reading(2, 2));
    copy.add(reading(3, 3));
    source.add(reading(100, 60));
    copy = source;
    assert((epochs(copy) == std::vector<unsigned long long>{60}));
    source.clear();
    copy = source;
    assert(copy.empty());
}

int main() {
    keepsEpochOrder();
    leavesOutReadingsItHas();
    dropsTheOldestWhenFull();
    addsListsAndCountsWhatItAdded();
    removesOldReadings();
    copiesByAssignment();
    puts("Glucose readings tests passed");
    return 0;
}
