#pragma once

#include "AppConfig.h"
#include "domain/business/IBusiness.h"
#include "domain/business/IRemoteClient.h"
#include "domain/business/ISurfaceSensor.h"

namespace surfacesensor::domain::business {

// Business: implements IBusiness.
//
// Every `sendIntervalSeconds`: read the sensor, build the request DTO
// (temperature, plus humidity when the sensor measures it) and send it
// through IRemoteClient. Transient errors (network, server) are
// retried after `retryDelaySeconds`; permanent ones (payload rejected,
// wrong API key, missing configuration) wait for the next interval.
//
// Pure C++ (no Arduino): unit tested on the host with fakes.
class Business : public IBusiness {
  public:
    Business(const AppConfig& config, ISurfaceSensor& sensor, IRemoteClient& client);

    bool update(uint32_t nowMs) override;
    void sendNow(uint32_t nowMs) override;
    const SendStatus& status() const override { return mStatus; }

    // Checks the device id/name/unit/tag against the AirMonitor rules.
    // Returns nullptr when valid, otherwise the reason.
    static const char* validate(const services::RemotePostRequestDto& request);

  private:
    void runCycle(uint32_t nowMs);
    void scheduleNext(uint32_t nowMs, uint32_t delaySeconds);

    const AppConfig& mConfig;
    ISurfaceSensor& mSensor;
    IRemoteClient& mClient;
    SendStatus mStatus;
    bool mStarted = false;
};

} // namespace surfacesensor::domain::business
