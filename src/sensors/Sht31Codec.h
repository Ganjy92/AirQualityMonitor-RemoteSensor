#pragma once

#include <stdint.h>

namespace surfacesensor::sht31 {

// Sensirion SHT3x data format (datasheet section 4.12-4.13), plain C++:
// unit tested on the host.
//
// Each 16-bit word (MSB first) is followed by a CRC-8: polynomial 0x31
// (x^8 + x^5 + x^4 + 1), init 0xFF, no reflection, no final XOR.

inline uint8_t crc8(const uint8_t* data, uint8_t len) {
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

// Word + CRC (3 bytes) -> true if the CRC matches.
inline bool checkWord(const uint8_t* p, uint16_t& word) {
    if (crc8(p, 2) != p[2]) return false;
    word = (uint16_t)((p[0] << 8) | p[1]);
    return true;
}

// T [°C] = -45 + 175 * raw / (2^16 - 1)
inline float toCelsius(uint16_t raw) { return -45.0f + 175.0f * (float)raw / 65535.0f; }

// RH [%] = 100 * raw / (2^16 - 1)
inline float toHumidity(uint16_t raw) { return 100.0f * (float)raw / 65535.0f; }

// Measurement frame: T(2) CRC RH(2) CRC. False if a CRC is wrong.
inline bool decode(const uint8_t frame[6], float& temperatureC, float& humidityPct) {
    uint16_t t = 0;
    uint16_t rh = 0;
    if (!checkWord(&frame[0], t) || !checkWord(&frame[3], rh)) return false;
    temperatureC = toCelsius(t);
    humidityPct = toHumidity(rh);
    return true;
}

} // namespace surfacesensor::sht31
