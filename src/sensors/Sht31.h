#pragma once

#include <stdint.h>

#include "domain/business/ISurfaceSensor.h"

namespace surfacesensor {

// Sensirion SHT31-D driver (I2C, no external library): temperature and
// relative humidity at the wall surface.
//
// The chip is auto-detected at 0x44 (ADDR pin low, default of the breakout
// boards) or 0x45 (ADDR high) by reading its status register with a valid
// CRC.
//
// Each read() runs a single-shot measurement (high repeatability, no clock
// stretching) and waits for it (~15 ms): with one reading a minute the
// sensor stays idle, so it does not warm itself up. Every word is checked
// against its CRC. After 3 failed reads in a row the sensor is reset and
// detected again (e.g. after a brownout or a disturbed bus).
//
// Same structure as the AirMonitor Bme280 driver: register reads with
// retries and the I2C diagnostics in lastError().
class Sht31 : public domain::business::ISurfaceSensor {
  public:
    Sht31() = default;

    const char* name() const override { return "SHT31"; }
    bool begin() override;
    bool read(domain::business::SurfaceReading& out) override;
    const char* lastError() const override { return mError; }

    uint8_t address() const { return mAddress; }

  private:
    static constexpr uint8_t kReadAttempts = 3;
    static constexpr uint8_t kReinitAfterFailures = 3;

    bool probe(uint8_t address);
    bool sendCommand(uint16_t command);
    bool readBytes(uint8_t* buf, uint8_t len);
    bool measure(uint8_t frame[6]);
    void setBusError(const char* what);
    bool fail(const char* what);

    bool mFound = false;
    uint8_t mAddress = 0;
    const char* mError = "";

    // Diagnostics of the last I2C transaction.
    uint8_t mTxError = 0; // Wire.endTransmission() result (0 = ok)
    uint8_t mRxCount = 0; // bytes received
    uint8_t mRxWanted = 0;
    uint8_t mConsecutiveFailures = 0;
    char mErrorBuf[72] = {0};
};

} // namespace surfacesensor
