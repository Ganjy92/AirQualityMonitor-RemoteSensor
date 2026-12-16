#include "JsonMapper.h"

#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace surfacesensor::client::json {

namespace {

float round2(float v) { return roundf(v * 100.0f) / 100.0f; }

void setError(dto::RemotePostResultDto& r, const char* message) {
    strncpy(r.error, message, sizeof(r.error) - 1);
    r.error[sizeof(r.error) - 1] = '\0';
}

dto::RemotePostStatus statusFor(int code) {
    if (code >= 200 && code < 300) return dto::RemotePostStatus::Ok;
    if (code == 401) return dto::RemotePostStatus::Unauthorized;
    if (code >= 400 && code < 500) return dto::RemotePostStatus::Rejected;
    return dto::RemotePostStatus::ServerError; // 5xx (e.g. 507) and anything unexpected
}

} // namespace

size_t writeRequest(const dto::RemotePostRequestDto& in, char* buf, size_t size) {
    JsonDocument doc;
    doc["device"] = in.device;
    if (in.intervalSeconds > 0) {
        doc["interval"] = in.intervalSeconds;
    }
    JsonArray sensors = doc["sensors"].to<JsonArray>();
    for (uint8_t i = 0; i < in.count; ++i) {
        JsonObject s = sensors.add<JsonObject>();
        s["name"] = in.sensors[i].name;
        s["value"] = round2(in.sensors[i].value);
        s["unit"] = in.sensors[i].unit;
        if (in.sensors[i].tag != nullptr && in.sensors[i].tag[0] != '\0') {
            s["tag"] = in.sensors[i].tag;
        }
    }
    if (measureJson(doc) >= size) {
        return 0;
    }
    return serializeJson(doc, buf, size);
}

dto::RemotePostResultDto readResponse(int httpCode, const char* body, size_t length) {
    dto::RemotePostResultDto r;
    r.httpCode = httpCode;
    r.status = statusFor(httpCode);

    JsonDocument doc;
    const bool parsed = body != nullptr && length > 0 &&
                        deserializeJson(doc, body, length) == DeserializationError::Ok &&
                        doc.is<JsonObjectConst>();

    if (r.status == dto::RemotePostStatus::Ok) {
        if (parsed && doc["ok"] == true) {
            r.accepted = doc["accepted"] | (uint8_t)0;
        } else {
            // 2xx but not the expected answer: not AirMonitor, or another API version.
            r.status = dto::RemotePostStatus::ServerError;
            setError(r, "unexpected response from server");
        }
        return r;
    }

    // Error: AirMonitor explains it in {"error": "..."}.
    const char* message = parsed ? (doc["error"] | (const char*)nullptr) : nullptr;
    if (message != nullptr) {
        setError(r, message);
    } else {
        char generic[24];
        snprintf(generic, sizeof(generic), "HTTP %d", httpCode);
        setError(r, generic);
    }
    return r;
}

} // namespace surfacesensor::client::json
