#include "HttpRemoteClient.h"

#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <string.h>

#include "client/JsonMapper.h"

namespace surfacesensor::client {

namespace dto = domain::services;

namespace {

dto::RemotePostResultDto failure(dto::RemotePostStatus status, int code, const char* message) {
    dto::RemotePostResultDto r;
    r.status = status;
    r.httpCode = code;
    strncpy(r.error, message, sizeof(r.error) - 1);
    r.error[sizeof(r.error) - 1] = '\0';
    return r;
}

} // namespace

dto::RemotePostResultDto HttpRemoteClient::send(const dto::RemotePostRequestDto& request) {
    if (!mLocator.isConfigured()) {
        return failure(dto::RemotePostStatus::NotConfigured, 0, "server not configured (setup page)");
    }
    if (WiFi.status() != WL_CONNECTED) {
        return failure(dto::RemotePostStatus::NetworkError, 0, "Wi-Fi not connected");
    }

    char body[512];
    const size_t len = json::writeRequest(request, body, sizeof(body));
    if (len == 0) {
        return failure(dto::RemotePostStatus::Rejected, 0, "request too large");
    }

    const ServerLocator::Target target = mLocator.locate();
    if (!target.found) {
        return failure(dto::RemotePostStatus::NetworkError, 0, "AirMonitor not found (mDNS)");
    }

    WiFiClient tcp;
    HTTPClient http;
    http.setTimeout(mConfig.httpTimeoutMs);
    if (!http.begin(tcp, target.host, target.port, mConfig.serverPath)) {
        return failure(dto::RemotePostStatus::NetworkError, 0, "invalid server address");
    }
    http.addHeader("Content-Type", "application/json");
    if (mConfig.apiKey != nullptr && mConfig.apiKey[0] != '\0') {
        http.addHeader("X-Api-Key", mConfig.apiKey);
    }

    const int code = http.POST((uint8_t*)body, len);
    if (code <= 0) {
        // Connection refused, timeout, ...: transient, retried by the business.
        // The server may have a new address: look it up again next time.
        const String reason = HTTPClient::errorToString(code);
        http.end();
        mLocator.invalidate();
        return failure(dto::RemotePostStatus::NetworkError, code, reason.c_str());
    }

    const String response = http.getString();
    http.end();
    return json::readResponse(code, response.c_str(), response.length());
}

} // namespace surfacesensor::client
