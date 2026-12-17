#pragma once

#include <stddef.h>

namespace surfacesensor::client {

// How the AirMonitor address entered on the setup page is reached:
//
//   "airmonitor", "airmonitor.local"  -> mDNS lookup of "airmonitor"
//   "192.168.1.23", "airmonitor.lan"  -> used as is (IP or normal DNS)
//
// The ESP8266 DNS resolver cannot resolve ".local" names, hence the split.
// Returns true for an mDNS name and copies it (without ".local") to `name`.
// Plain C++: unit tested on the host.
bool mdnsName(const char* server, char* name, size_t size);

} // namespace surfacesensor::client
