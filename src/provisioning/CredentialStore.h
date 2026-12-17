#pragma once

#include <stddef.h>
#include <stdint.h>

#include "provisioning/Credentials.h"

namespace surfacesensor::provisioning {

// CredentialStore: keeps the Credentials as JSON in the ESP8266 EEPROM
// sector, a flash sector separate from the sketch: the credentials survive
// a firmware upload. They are removed only by clear() (the reset button) or
// by a full flash erase.
//
// Layout at offset 0:  magic (4) | JSON length (2) | reserved (2) | CRC32 (4) | JSON
// A missing magic, a wrong length or CRC, or invalid content reads as
// "no credentials" (the sensor then starts the setup access point).
class CredentialStore {
  public:
    static constexpr size_t kSize = 1024; // bytes of EEPROM used

    bool load(Credentials& out);
    bool save(const Credentials& in);

    // Wipes the whole area (the password is not left in flash).
    bool clear();
};

} // namespace surfacesensor::provisioning
