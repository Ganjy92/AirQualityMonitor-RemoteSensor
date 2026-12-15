#pragma once

#include "domain/business/ISurfaceSensor.h"

namespace surfacesensor {

// MockSurfaceSensor: random but plausible wall temperatures, uniformly
// distributed in [minC, maxC] (default 10-14 °C).
//
// Replace it with the real driver (e.g. DS18B20 or an IR sensor) by
// implementing the same ISurfaceSensor interface.
class MockSurfaceSensor : public domain::business::ISurfaceSensor {
  public:
    MockSurfaceSensor(float minC, float maxC) : mMinC(minC), mMaxC(maxC) {}

    const char* name() const override { return "mock-surface"; }
    bool begin() override;
    bool read(float& temperatureC) override;
    const char* lastError() const override { return ""; }
    bool isSimulated() const override { return true; }

  private:
    float mMinC;
    float mMaxC;
};

} // namespace surfacesensor
