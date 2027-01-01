#ifndef GLUCOSEREADINGS_H
#define GLUCOSEREADINGS_H

#include <cstddef>

#include "readings/GlucoseReading.h"
#include "utilities/Common.h"

// Glucose readings in epoch order, oldest first, in a fixed array inside the object, so storing a
// reading never allocates.
//
// It replaces a list, which took one heap block of about 32 bytes per reading. With one-minute
// readings, the data source's list and the display's copy held about 360 of them, 11 KB that was
// missing from every TLS handshake, and the handshake runs out of memory first.
//
// A copy is several kilobytes, too much for a task's stack, so it is passed as a reference, and its
// functions are const for that. Assignment stays, for the display's own copy.
class GlucoseReadings {
public:
    // Three hours of one-minute readings are 181, plus room for readings that arrive a little early.
    // The data source and the display each keep one, 3 KB each.
    static const size_t CAPACITY = 192;

    GlucoseReadings() = default;
    GlucoseReadings(const GlucoseReadings&) = delete;
    GlucoseReadings& operator=(const GlucoseReadings& other);

    size_t size() const { return count; }
    bool empty() const { return count == 0; }
    void clear() { count = 0; }

    // For going through them in a loop: for (GlucoseReading reading : readings).
    const GlucoseReading* begin() const { return items; }
    const GlucoseReading* end() const { return items + count; }
    // Only when not empty.
    GlucoseReading front() const { return items[0]; }
    GlucoseReading back() const { return items[count - 1]; }
    // From 0, the oldest, to size() - 1, the newest.
    GlucoseReading at(size_t index) const { return items[index]; }

    // Puts the reading in epoch order and returns whether it was added. A reading with the epoch of
    // one already stored is left out, because sources return readings the clock already has. When
    // the buffer is full, the oldest reading makes room, and a reading older than all of them is
    // left out.
    bool add(GlucoseReading reading);
    // Adds each reading, in any order, and returns how many were added.
    size_t addAll(const list<GlucoseReading>& readings);
    // Removes the readings older than `epoch` and returns how many.
    size_t removeOlderThan(unsigned long long epoch);

private:
    GlucoseReading items[CAPACITY];
    size_t count = 0;
};

// In the header, so that the tests of single headers can use it.
inline GlucoseReadings& GlucoseReadings::operator=(const GlucoseReadings& other) {
    for (size_t i = 0; i < other.count; i++) {
        items[i] = other.items[i];
    }
    count = other.count;
    return *this;
}

inline bool GlucoseReadings::add(GlucoseReading reading) {
    // New readings are usually the newest, so search from the end.
    size_t position = count;
    while (position > 0 && items[position - 1].epoch > reading.epoch) {
        position--;
    }
    if (position > 0 && items[position - 1].epoch == reading.epoch) {
        return false;
    }
    if (count == CAPACITY) {
        if (position == 0) {
            return false;
        }
        // The oldest goes, and the ones before the new place move down by one.
        for (size_t i = 1; i < position; i++) {
            items[i - 1] = items[i];
        }
        items[position - 1] = reading;
        return true;
    }
    for (size_t i = count; i > position; i--) {
        items[i] = items[i - 1];
    }
    items[position] = reading;
    count++;
    return true;
}

inline size_t GlucoseReadings::addAll(const list<GlucoseReading>& readings) {
    size_t added = 0;
    for (GlucoseReading reading : readings) {
        if (add(reading)) {
            added++;
        }
    }
    return added;
}

inline size_t GlucoseReadings::removeOlderThan(unsigned long long epoch) {
    size_t removed = 0;
    while (removed < count && items[removed].epoch < epoch) {
        removed++;
    }
    for (size_t i = removed; i < count; i++) {
        items[i - removed] = items[i];
    }
    count -= removed;
    return removed;
}

#endif  // GLUCOSEREADINGS_H
