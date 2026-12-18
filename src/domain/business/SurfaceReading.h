#pragma once

#include <math.h>
#include <stdint.h>

namespace surfacesensor::domain::business {

// A wall surface reading, as used by the business layer.
struct SurfaceReading {
    float temperatureC = NAN;
    float humidityPct = NAN; // NAN = not measured by this sensor
    uint32_t takenAtMs = 0;  // millis() of the reading
};

} // namespace surfacesensor::domain::business
