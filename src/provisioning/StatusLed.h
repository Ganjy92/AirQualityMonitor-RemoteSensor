#pragma once

#include <stdint.h>

namespace surfacesensor::provisioning {

// StatusLed: the on-board LED, used for short confirmations (e.g. 5 blinks
// when the credentials are erased). Pin and polarity in AppConfig (GPIO16,
// on when LOW, on the WeMos ESP-WROOM-02 18650 board).
class StatusLed {
  public:
    StatusLed(uint8_t pin, bool activeLow) : mPin(pin), mActiveLow(activeLow) {}

    // Blocking (a second or two at most): `times` flashes, LED left off.
    void blink(uint8_t times, uint16_t onMs = 150, uint16_t offMs = 150);

  private:
    void set(bool on);

    uint8_t mPin;
    bool mActiveLow;
};

} // namespace surfacesensor::provisioning
