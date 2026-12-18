#include "Sht31.h"

#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sensors/Sht31Codec.h"

namespace surfacesensor {

namespace {

constexpr uint8_t kAddresses[] = {0x44, 0x45};

// Commands (datasheet table 9-17).
constexpr uint16_t CMD_MEASURE_HIGH = 0x2400; // single shot, high repeatability, no clock stretching
constexpr uint16_t CMD_SOFT_RESET = 0x30A2;
constexpr uint16_t CMD_READ_STATUS = 0xF32D;
constexpr uint16_t CMD_CLEAR_STATUS = 0x3041;

constexpr uint8_t kMeasureMs = 16;  // max 15 ms at high repeatability
constexpr uint8_t kResetMs = 2;     // max 1.5 ms after a soft reset

} // namespace

bool Sht31::sendCommand(uint16_t command) {
    Wire.beginTransmission(mAddress);
    Wire.write((uint8_t)(command >> 8));
    Wire.write((uint8_t)(command & 0xFF));
    mTxError = Wire.endTransmission();
    return mTxError == 0;
}

// The SHT31 answers with a NACK while a measurement is running: then
// requestFrom() returns 0 and the read is retried.
bool Sht31::readBytes(uint8_t* buf, uint8_t len) {
    mRxWanted = len;
    mRxCount = (uint8_t)Wire.requestFrom((int)mAddress, (int)len);
    if (mRxCount != len) {
        while (Wire.available()) {
            Wire.read(); // drop a partial answer
        }
        return false;
    }
    for (uint8_t i = 0; i < len; ++i) {
        buf[i] = (uint8_t)Wire.read();
    }
    return true;
}

// Wire.endTransmission() codes: 1 data too long, 2 NACK on address,
// 3 NACK on data, 4 other error (e.g. SDA held low / bus busy).
void Sht31::setBusError(const char* what) {
    snprintf(mErrorBuf, sizeof(mErrorBuf), "%s (addr 0x%02X, tx=%u, rx=%u/%u)", what, mAddress,
             (unsigned)mTxError, (unsigned)mRxCount, (unsigned)mRxWanted);
    mError = mErrorBuf;
}

bool Sht31::fail(const char* what) {
    setBusError(what);
    if (++mConsecutiveFailures >= kReinitAfterFailures) {
        mConsecutiveFailures = 0;
        // The chip may have been reset (brownout) or the bus disturbed:
        // detect and reset it again, keeping the diagnostic message.
        char saved[sizeof(mErrorBuf)];
        strncpy(saved, mErrorBuf, sizeof(saved));
        const bool ok = begin();
        snprintf(mErrorBuf, sizeof(mErrorBuf), "%.56s; reinit %s", saved, ok ? "ok" : "failed");
        mError = mErrorBuf;
    }
    return false;
}

bool Sht31::probe(uint8_t address) {
    mAddress = address;
    for (uint8_t attempt = 0; attempt < kReadAttempts; ++attempt) {
        uint8_t st[3];
        uint16_t status = 0;
        if (sendCommand(CMD_READ_STATUS) && readBytes(st, sizeof(st)) && sht31::checkWord(st, status)) {
            return true;
        }
        delay(2);
    }
    return false;
}

bool Sht31::begin() {
    mFound = false;
    for (uint8_t addr : kAddresses) {
        if (probe(addr)) {
            mFound = true;
            break;
        }
    }
    if (!mFound) {
        mAddress = kAddresses[0];
        setBusError("SHT31 not found at 0x44/0x45, last try");
        return false;
    }

    // Known state: soft reset (heater off, default settings), then clear
    // the status flags (reset detected, alerts).
    if (!sendCommand(CMD_SOFT_RESET)) {
        setBusError("soft reset failed");
        mFound = false;
        return false;
    }
    delay(kResetMs);
    if (!sendCommand(CMD_CLEAR_STATUS)) {
        setBusError("clear status failed");
        mFound = false;
        return false;
    }
    mError = "";
    return true;
}

bool Sht31::measure(uint8_t frame[6]) {
    for (uint8_t attempt = 0; attempt < kReadAttempts; ++attempt) {
        if (sendCommand(CMD_MEASURE_HIGH)) {
            delay(kMeasureMs);
            if (readBytes(frame, 6)) {
                return true;
            }
        }
        delay(2);
    }
    return false;
}

bool Sht31::read(domain::business::SurfaceReading& out) {
    if (!mFound) {
        // Not found at startup (or lost): try again now, the sensor may
        // have been connected later.
        if (!begin()) {
            return false;
        }
    }

    uint8_t frame[6];
    if (!measure(frame)) {
        return fail("measurement failed");
    }
    float t = NAN;
    float rh = NAN;
    if (!sht31::decode(frame, t, rh)) {
        mRxCount = 6;
        mRxWanted = 6;
        return fail("CRC error");
    }

    out.temperatureC = t;
    out.humidityPct = rh;
    mConsecutiveFailures = 0;
    mError = "";
    return true;
}

} // namespace surfacesensor
