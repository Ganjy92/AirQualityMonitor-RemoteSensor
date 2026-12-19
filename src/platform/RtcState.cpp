#include "RtcState.h"

#include <Arduino.h>
#include <stddef.h>

namespace surfacesensor {

namespace {

constexpr uint32_t kMagic = 0x53535231; // "SSR1"
// Offset in 4-byte blocks: after the area the OTA/eboot code may use.
constexpr uint32_t kOffsetBlocks = 32;

static_assert(sizeof(RtcState) % 4 == 0, "RTC memory is written in 4-byte blocks");

uint32_t crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

uint32_t crcOf(const RtcState& s) { return crc32((const uint8_t*)&s, offsetof(RtcState, crc)); }

} // namespace

bool RtcState::load() {
    RtcState s;
    if (!ESP.rtcUserMemoryRead(kOffsetBlocks, (uint32_t*)&s, sizeof(s)) || s.magic != kMagic ||
        s.crc != crcOf(s)) {
        clear();
        return false;
    }
    *this = s;
    return true;
}

bool RtcState::save() {
    magic = kMagic;
    crc = crcOf(*this);
    return ESP.rtcUserMemoryWrite(kOffsetBlocks, (uint32_t*)this, sizeof(*this));
}

} // namespace surfacesensor
