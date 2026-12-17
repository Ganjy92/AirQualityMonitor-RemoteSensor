#pragma once

#include <stddef.h>
#include <stdint.h>

namespace surfacesensor::provisioning {

// Credentials: the settings entered on the setup page (/login) and kept in
// flash by CredentialStore.
//
// Plain C++ (no Arduino): validated and serialized on the host in the unit
// tests. Fixed-size buffers, no heap.
struct Credentials {
    // Confirmed: connected at least once. Pending: just saved from the setup
    // page, never connected yet. Failed: the first connection did not work,
    // the setup page comes back (with `lastError`).
    enum class Status : uint8_t { Confirmed = 0, Pending = 1, Failed = 2 };

    char ssid[33] = {0};     // Wi-Fi network, 1-32 bytes
    char password[64] = {0}; // Wi-Fi password, "" (open network) or 8-63 chars
    char deviceId[24] = {0}; // id on AirMonitor, 1-23 chars: letters, digits . _ -
    char server[64] = {0};   // AirMonitor: mDNS name ("airmonitor"), IP or DNS name
    char apiKey[65] = {0};   // sent as X-Api-Key, "" = none

    Status status = Status::Confirmed;
    char lastError[64] = {0}; // why the first connection failed (status Failed)
};

// Checks every field and normalizes the server address to lowercase.
// On failure `error` points to a static message (in Italian, shown on the
// setup page) and `field` to the name of the wrong field.
bool validate(Credentials& c, const char*& field, const char*& error);

// Safe bounded copy (always null-terminated). Returns false if `src` did not fit.
bool copyField(char* dst, size_t size, const char* src);

} // namespace surfacesensor::provisioning
