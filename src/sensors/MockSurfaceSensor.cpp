#include "MockSurfaceSensor.h"

#include <Arduino.h>

namespace surfacesensor {

bool MockSurfaceSensor::begin() {
    // ESP8266 hardware random number generator as seed.
    randomSeed(RANDOM_REG32);
    return true;
}

bool MockSurfaceSensor::read(float& temperatureC) {
    // 0.01 °C resolution inside [min, max].
    const long steps = (long)((mMaxC - mMinC) * 100.0f);
    temperatureC = mMinC + (float)random(0, steps + 1) / 100.0f;
    return true;
}

} // namespace surfacesensor
