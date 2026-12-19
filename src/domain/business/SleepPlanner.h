#pragma once

#include <stdint.h>

namespace surfacesensor::domain::business {

// How long to deep sleep after a cycle (plain C++: unit tested on the host).
//
// `plannedS`: delay chosen by Business (the interval after a success, the
// retry delay after a transient error). After consecutive failures the
// delay doubles at each one (retry, 2x, 4x, ... up to `maxS`), so a long
// AirMonitor outage does not drain the battery with a wake-up every few
// minutes. At least 1 s.
inline uint32_t sleepSeconds(uint32_t plannedS, uint8_t consecutiveFailures, uint32_t maxS) {
    uint64_t s = plannedS;
    if (consecutiveFailures > 1) {
        const uint8_t shift = consecutiveFailures - 1 > 6 ? 6 : (uint8_t)(consecutiveFailures - 1);
        s <<= shift;
    }
    if (consecutiveFailures > 0 && s > maxS) s = maxS;
    return s < 1 ? 1 : (uint32_t)s;
}

} // namespace surfacesensor::domain::business
