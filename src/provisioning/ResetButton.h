#pragma once

#include <stdint.h>

#include "provisioning/LongPressDetector.h"

namespace surfacesensor::provisioning {

// ResetButton: a push button between `pin` and GND (INPUT_PULLUP, pressed =
// LOW). Held for `holdMs` while the sensor runs, update() returns true once.
//
// Default: GPIO0, the FLASH/BOOT button of the development boards. Do not
// hold it while powering on or resetting: GPIO0 low at boot starts the
// flash bootloader instead of the firmware.
class ResetButton {
  public:
    ResetButton(uint8_t pin, uint32_t holdMs) : mPin(pin), mHoldMs(holdMs), mDetector(holdMs) {}

    void begin();

    // Call every loop. True when the long press is reached.
    bool update(uint32_t nowMs);

    // Blocks until the button is released (or `timeoutMs` elapses), so a
    // restart never happens with the button still held.
    void waitForRelease(uint32_t timeoutMs);

  private:
    uint8_t mPin;
    uint32_t mHoldMs;
    LongPressDetector mDetector;
};

} // namespace surfacesensor::provisioning
