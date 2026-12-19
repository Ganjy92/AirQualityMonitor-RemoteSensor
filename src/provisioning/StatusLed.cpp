#include "StatusLed.h"

#include <Arduino.h>

namespace surfacesensor::provisioning {

void StatusLed::set(bool on) { digitalWrite(mPin, (on != mActiveLow) ? HIGH : LOW); }

void StatusLed::blink(uint8_t times, uint16_t onMs, uint16_t offMs) {
    if (!mEnabled) return; // pin tied to RST (deep sleep bridge): never drive it
    set(false);
    pinMode(mPin, OUTPUT);
    for (uint8_t i = 0; i < times; ++i) {
        set(true);
        delay(onMs); // delay() lets the Wi-Fi stack run
        set(false);
        delay(offMs);
    }
}

} // namespace surfacesensor::provisioning
