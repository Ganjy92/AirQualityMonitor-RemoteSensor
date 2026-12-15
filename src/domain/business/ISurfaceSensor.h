#pragma once

namespace surfacesensor::domain::business {

// ISurfaceSensor: the surface temperature sensor, as seen by the business
// layer. Implemented by the drivers in src/sensors (today: a mock).
class ISurfaceSensor {
  public:
    virtual ~ISurfaceSensor() = default;

    virtual const char* name() const = 0;

    // Called once at startup. Returns true on success.
    virtual bool begin() = 0;

    // Read the temperature (°C). Returns false on error (see lastError()).
    virtual bool read(float& temperatureC) = 0;

    virtual const char* lastError() const = 0;

    // True for simulated sensors.
    virtual bool isSimulated() const { return false; }
};

} // namespace surfacesensor::domain::business
