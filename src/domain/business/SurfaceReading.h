#pragma once

#include <stdint.h>

namespace surfacesensor::domain::business {

// A surface temperature reading, as used by the business layer.
struct SurfaceReading {
    float temperatureC = 0.0f;
    uint32_t takenAtMs = 0; // millis() of the reading
};

} // namespace surfacesensor::domain::business
