#pragma once

#include "AppConfig.h"
#include "domain/business/IRemoteClient.h"

namespace surfacesensor::client {

// HttpRemoteClient: IRemoteClient over HTTP (ESP8266HTTPClient).
//
// Its own job: connection, headers (Content-Type, X-Api-Key), timeout and
// mapping transport errors. JSON conversion is in JsonMapper.
class HttpRemoteClient : public domain::business::IRemoteClient {
  public:
    explicit HttpRemoteClient(const AppConfig& config) : mConfig(config) {}

    domain::services::RemotePostResultDto send(const domain::services::RemotePostRequestDto& request) override;

  private:
    const AppConfig& mConfig;
};

} // namespace surfacesensor::client
