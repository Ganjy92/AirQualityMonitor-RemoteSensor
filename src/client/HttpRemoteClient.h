#pragma once

#include "AppConfig.h"
#include "client/ServerLocator.h"
#include "domain/business/IRemoteClient.h"

namespace surfacesensor::client {

// HttpRemoteClient: IRemoteClient over HTTP (ESP8266HTTPClient).
//
// Its own job: connection, headers (Content-Type, X-Api-Key), timeout and
// mapping transport errors. JSON conversion is in JsonMapper. The server
// address comes from ServerLocator (mDNS name, IP or DNS name).
class HttpRemoteClient : public domain::business::IRemoteClient {
  public:
    HttpRemoteClient(const AppConfig& config, ServerLocator& locator) : mConfig(config), mLocator(locator) {}

    domain::services::RemotePostResultDto send(const domain::services::RemotePostRequestDto& request) override;

  private:
    const AppConfig& mConfig;
    ServerLocator& mLocator;
};

} // namespace surfacesensor::client
