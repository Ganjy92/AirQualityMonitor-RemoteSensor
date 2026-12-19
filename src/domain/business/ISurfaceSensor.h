#pragma once

#include "domain/business/SurfaceReading.h"

namespace surfacesensor::domain::business {

// ISurfaceSensor: the wall surface sensor, as seen by the business layer.
// Implemented by the drivers in src/sensors (today: Sht31).
class ISurfaceSensor {
  public:
    virtual ~ISurfaceSensor() = default;

    virtual const char* name() const = 0;

    // Called once at startup. Returns true on success.
    virtual bool begin() = 0;

    // Reads temperature (°C) and, if the sensor measures it, relative
    // humidity (%; leave NAN otherwise) into `out`. `takenAtMs` is set by
    // the caller. Returns false on error (see lastError()).
    virtual bool read(SurfaceReading& out) = 0;

    virtual const char* lastError() const = 0;
};

} // namespace surfacesensor::domain::business
