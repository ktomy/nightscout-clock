#ifndef PHOTOCELL_H
#define PHOTOCELL_H

#include <cmath>
#include <cstddef>
#include <cstdint>

// The light in lux, averaged over the last 10 readings, from the light sensor of the Ulanzi TC001: a
// GL5516 photocell on the supply side of a 10 kOhm resistor. The constants are those of the
// LightDependentResistor library, which the clock used before.
class Photocell {
public:
    // `raw` is the voltage over the resistor as a share of the supply, 0 to 1023.
    float addReading(uint16_t raw) {
        history[next] = lux(raw);
        next = (next + 1) % HISTORY;
        count = count < HISTORY ? count + 1 : HISTORY;
        float sum = 0;
        for (size_t i = 0; i < count; i++) {
            sum += history[i];
        }
        return sum / static_cast<float>(count);
    }

    static float lux(uint16_t raw) {
        if (raw == 0) {
            return 0;  // No light the sensor could measure.
        }
        const double ohms = 10000.0 * (1024.0 / raw - 1.0);
        return static_cast<float>(29634400.0 / std::pow(ohms, 1.6689));
    }

private:
    static constexpr size_t HISTORY = 10;
    float history[HISTORY] = {};
    size_t count = 0;
    size_t next = 0;
};

#endif
