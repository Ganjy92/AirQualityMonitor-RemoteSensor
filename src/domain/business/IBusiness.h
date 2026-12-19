#pragma once

#include <stdint.h>

#include "domain/business/SurfaceReading.h"
#include "domain/services/RemotePostDto.h"

namespace surfacesensor::domain::business {

// State of the measure-and-send cycle, for logging/diagnostics.
struct SendStatus {
    uint32_t attempts = 0;  // cycles run
    uint32_t sent = 0;      // values accepted by AirMonitor
    uint32_t failed = 0;    // sensor errors + failed sends

    bool hasReading = false;
    SurfaceReading lastReading;

    // Last cycle: sensor error ("" if the reading was fine) and send result.
    const char* lastSensorError = "";
    bool lastSendAttempted = false;
    services::RemotePostResultDto lastResult;

    uint32_t nextAttemptMs = 0; // millis() of the next cycle
};

// IBusiness: what the firmware does. Read the surface temperature (and
// humidity) and send it to AirMonitor, on schedule, with retries on transient errors.
class IBusiness {
  public:
    virtual ~IBusiness() = default;

    // Run a cycle when it is due. Returns true if a cycle ran (the caller
    // can then log status()). Call it from loop().
    virtual bool update(uint32_t nowMs) = 0;

    // Read and send immediately, ignoring the schedule.
    virtual void sendNow(uint32_t nowMs) = 0;

    virtual const SendStatus& status() const = 0;
};

} // namespace surfacesensor::domain::business
