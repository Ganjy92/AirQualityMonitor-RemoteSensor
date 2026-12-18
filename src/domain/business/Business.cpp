#include "Business.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace surfacesensor::domain::business {

namespace {

using services::RemotePostRequestDto;
using services::RemotePostStatus;

bool isIdChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

bool isAlnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

// "" (no tag) or a metric key: 1-23 letters/digits. AirMonitor checks that
// the key exists.
bool isValidTag(const char* tag) {
    if (tag == nullptr) return false;
    size_t len = 0;
    for (; tag[len] != '\0'; ++len) {
        if (len >= RemotePostRequestDto::kMaxTagLength || !isAlnum(tag[len])) return false;
    }
    return true;
}

bool noControlChars(const char* s) {
    for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
        if (*p < 0x20 || *p == 0x7F) return false;
    }
    return true;
}

// Transient errors are retried soon; the others wait for the next interval.
bool isTransient(RemotePostStatus s) {
    return s == RemotePostStatus::NetworkError || s == RemotePostStatus::ServerError;
}

} // namespace

Business::Business(const AppConfig& config, ISurfaceSensor& sensor, IRemoteClient& client)
    : mConfig(config), mSensor(sensor), mClient(client) {}

const char* Business::validate(const RemotePostRequestDto& r) {
    const size_t idLen = r.device ? strlen(r.device) : 0;
    if (idLen == 0 || idLen > RemotePostRequestDto::kMaxIdLength) {
        return "device id must be 1-23 chars";
    }
    for (size_t i = 0; i < idLen; ++i) {
        if (!isIdChar(r.device[i])) return "device id: only letters, digits, '.', '_', '-'";
    }
    if (r.count == 0 || r.count > RemotePostRequestDto::kMaxSensors) {
        return "1-8 values per request";
    }
    for (uint8_t i = 0; i < r.count; ++i) {
        const services::RemoteReadingDto& s = r.sensors[i];
        const size_t nameLen = s.name ? strlen(s.name) : 0;
        if (nameLen == 0 || nameLen > RemotePostRequestDto::kMaxNameLength || !noControlChars(s.name)) {
            return "sensor name must be 1-23 bytes";
        }
        if (s.unit == nullptr || strlen(s.unit) > RemotePostRequestDto::kMaxUnitLength ||
            !noControlChars(s.unit)) {
            return "unit must be 0-11 bytes";
        }
        if (!isfinite(s.value)) {
            return "value must be a finite number";
        }
        if (!isValidTag(s.tag)) {
            return "tag: a metric key, up to 23 letters/digits";
        }
        for (uint8_t j = 0; j < i; ++j) {
            if (s.tag[0] != '\0' && strcmp(s.tag, r.sensors[j].tag) == 0) return "each tag on one value only";
        }
    }
    return nullptr;
}

bool Business::update(uint32_t nowMs) {
    if (!mStarted) {
        mStarted = true;
        mStatus.nextAttemptMs = nowMs; // first cycle right away
    }
    // Signed difference: correct across the millis() rollover.
    if ((int32_t)(nowMs - mStatus.nextAttemptMs) < 0) {
        return false;
    }
    runCycle(nowMs);
    return true;
}

void Business::sendNow(uint32_t nowMs) {
    mStarted = true;
    runCycle(nowMs);
}

void Business::scheduleNext(uint32_t nowMs, uint32_t delaySeconds) {
    mStatus.nextAttemptMs = nowMs + delaySeconds * 1000u;
}

void Business::runCycle(uint32_t nowMs) {
    ++mStatus.attempts;
    mStatus.lastSendAttempted = false;
    mStatus.lastSensorError = "";
    mStatus.lastResult = services::RemotePostResultDto();

    // 1. Measure.
    SurfaceReading reading;
    if (!mSensor.read(reading) || !isfinite(reading.temperatureC)) {
        const char* err = mSensor.lastError();
        mStatus.lastSensorError = (err != nullptr && err[0] != '\0') ? err : "invalid reading";
        ++mStatus.failed;
        scheduleNext(nowMs, mConfig.retryDelaySeconds);
        return;
    }
    reading.takenAtMs = nowMs;
    mStatus.hasReading = true;
    mStatus.lastReading = reading;

    // 2. Build the request (business data -> DTO).
    RemotePostRequestDto request;
    request.device = mConfig.deviceId;
    request.intervalSeconds = mConfig.sendIntervalSeconds;
    request.sensors[0].name = mConfig.sensorName;
    request.sensors[0].value = reading.temperatureC;
    request.sensors[0].unit = mConfig.sensorUnit;
    request.sensors[0].tag = mConfig.sensorTag;
    request.count = 1;
    // Humidity: only from sensors that measure it, and if not disabled.
    if (isfinite(reading.humidityPct) && mConfig.humidityName != nullptr && mConfig.humidityName[0] != '\0') {
        services::RemoteReadingDto& h = request.sensors[request.count++];
        h.name = mConfig.humidityName;
        h.value = reading.humidityPct;
        h.unit = mConfig.humidityUnit;
        h.tag = mConfig.humidityTag;
    }

    const char* invalid = validate(request);
    if (invalid != nullptr) {
        // Configuration error: AirMonitor would refuse it, do not send.
        mStatus.lastResult.status = RemotePostStatus::Rejected;
        snprintf(mStatus.lastResult.error, sizeof(mStatus.lastResult.error), "config: %s", invalid);
        ++mStatus.failed;
        scheduleNext(nowMs, mConfig.sendIntervalSeconds);
        return;
    }

    // 3. Send.
    mStatus.lastSendAttempted = true;
    mStatus.lastResult = mClient.send(request);
    if (mStatus.lastResult.status == RemotePostStatus::Ok) {
        mStatus.sent += mStatus.lastResult.accepted;
        scheduleNext(nowMs, mConfig.sendIntervalSeconds);
        return;
    }
    ++mStatus.failed;
    scheduleNext(nowMs, isTransient(mStatus.lastResult.status) ? mConfig.retryDelaySeconds
                                                               : mConfig.sendIntervalSeconds);
}

} // namespace surfacesensor::domain::business
