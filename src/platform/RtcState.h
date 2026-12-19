#pragma once

#include <stdint.h>

namespace surfacesensor {

// RtcState: what survives a deep sleep, in the RTC user memory (512 bytes,
// kept during deep sleep, lost on power-off). Every wake-up is a full
// restart, so it is the only memory between two cycles.
//
//  - Wi-Fi hint: channel and BSSID of the access point, for a fast
//    connection (no scan): about 1 s instead of 3-5 s awake
//  - AirMonitor address found through mDNS: no query at each wake-up
//  - consecutive failures: back-off of the retries (SleepPlanner.h)
//
// A CRC protects it: after a power-on the content is random and is ignored.
struct RtcState {
    uint32_t magic = 0;
    uint8_t wifiChannel = 0; // 0 = no hint
    uint8_t bssid[6] = {0};
    uint8_t consecutiveFailures = 0;
    uint32_t serverIp = 0; // 0 = not found yet
    uint16_t serverPort = 0;
    uint16_t reserved = 0;
    uint32_t crc = 0;

    // False (and a cleared state) when missing or corrupted.
    bool load();
    bool save();
    void clear() { *this = RtcState(); }
};

} // namespace surfacesensor
