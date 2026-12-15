#pragma once

#include "domain/services/RemotePostDto.h"

namespace surfacesensor::domain::business {

// IRemoteClient: sends a request to the AirMonitor remote sensor API.
//
// Implemented by client::HttpRemoteClient. The business layer only sees DTOs:
// no HTTP, no JSON.
class IRemoteClient {
  public:
    virtual ~IRemoteClient() = default;

    // POST /api/v1/remote. Never blocks longer than the configured timeout.
    virtual services::RemotePostResultDto send(const services::RemotePostRequestDto& request) = 0;
};

} // namespace surfacesensor::domain::business
