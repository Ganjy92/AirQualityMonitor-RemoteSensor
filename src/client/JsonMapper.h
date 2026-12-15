#pragma once

#include <stddef.h>

#include "domain/services/RemotePostDto.h"

// JsonMapper: DTO <-> JSON for the AirMonitor remote sensor API.
//
// Depends only on ArduinoJson (not on HTTP), so it is unit tested on the host.
namespace surfacesensor::client::json {

namespace dto = domain::services;

// Serialize the request body. Returns the bytes written, 0 if `size` is too small.
size_t writeRequest(const dto::RemotePostRequestDto& in, char* buf, size_t size);

// Turn an HTTP response (status code + body) into the result DTO.
// `httpCode` must be > 0 (a real HTTP status).
dto::RemotePostResultDto readResponse(int httpCode, const char* body, size_t length);

} // namespace surfacesensor::client::json
