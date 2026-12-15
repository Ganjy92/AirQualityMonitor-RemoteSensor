// Host unit tests (pio test -e native): business layer and JSON mapper.

#include <math.h>
#include <string.h>
#include <unity.h>

#include "AppConfig.h"
#include "client/JsonMapper.h"
#include "domain/business/Business.h"

using namespace surfacesensor;
using namespace surfacesensor::domain::business;
namespace dto = surfacesensor::domain::services;
namespace json = surfacesensor::client::json;

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------- fakes

class FakeSensor : public ISurfaceSensor {
  public:
    bool ok = true;
    float value = 12.0f;
    const char* name() const override { return "fake"; }
    bool begin() override { return true; }
    bool read(float& t) override {
        t = value;
        return ok;
    }
    const char* lastError() const override { return ok ? "" : "sensor broken"; }
};

class FakeClient : public IRemoteClient {
  public:
    dto::RemotePostStatus next = dto::RemotePostStatus::Ok;
    int calls = 0;
    // Copy of the last request (the DTO strings point to the config).
    char device[32] = {0};
    char name[32] = {0};
    char unit[16] = {0};
    float value = 0.0f;
    uint32_t interval = 0;
    uint8_t count = 0;

    dto::RemotePostResultDto send(const dto::RemotePostRequestDto& r) override {
        ++calls;
        strncpy(device, r.device, sizeof(device) - 1);
        strncpy(name, r.sensors[0].name, sizeof(name) - 1);
        strncpy(unit, r.sensors[0].unit, sizeof(unit) - 1);
        value = r.sensors[0].value;
        interval = r.intervalSeconds;
        count = r.count;
        dto::RemotePostResultDto res;
        res.status = next;
        res.httpCode = next == dto::RemotePostStatus::Ok ? 200 : 500;
        res.accepted = next == dto::RemotePostStatus::Ok ? r.count : 0;
        return res;
    }
};

// ---------------------------------------------------------------- business

void test_first_cycle_and_schedule() {
    AppConfig config;
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    TEST_ASSERT_TRUE(b.update(1000)); // first cycle right away
    TEST_ASSERT_EQUAL_INT(1, client.calls);
    TEST_ASSERT_EQUAL_STRING(config.deviceId, client.device);
    TEST_ASSERT_EQUAL_STRING(config.sensorName, client.name);
    TEST_ASSERT_EQUAL_STRING(config.sensorUnit, client.unit);
    TEST_ASSERT_EQUAL_FLOAT(12.0f, client.value);
    TEST_ASSERT_EQUAL_UINT32(config.sendIntervalSeconds, client.interval);
    TEST_ASSERT_EQUAL_UINT8(1, client.count);
    TEST_ASSERT_EQUAL_UINT32(1, b.status().sent);

    // Not due before the interval.
    const uint32_t next = 1000 + config.sendIntervalSeconds * 1000u;
    TEST_ASSERT_FALSE(b.update(next - 1));
    TEST_ASSERT_TRUE(b.update(next));
    TEST_ASSERT_EQUAL_INT(2, client.calls);
}

void test_retry_on_transient_errors_only() {
    AppConfig config;
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    client.next = dto::RemotePostStatus::NetworkError;
    b.update(0);
    TEST_ASSERT_EQUAL_UINT32(config.retryDelaySeconds * 1000u, b.status().nextAttemptMs);
    TEST_ASSERT_EQUAL_UINT32(1, b.status().failed);

    client.next = dto::RemotePostStatus::ServerError;
    b.update(config.retryDelaySeconds * 1000u);
    TEST_ASSERT_EQUAL_UINT32(2 * config.retryDelaySeconds * 1000u, b.status().nextAttemptMs);

    // Permanent errors wait for the full interval.
    client.next = dto::RemotePostStatus::Unauthorized;
    const uint32_t t = 2 * config.retryDelaySeconds * 1000u;
    b.update(t);
    TEST_ASSERT_EQUAL_UINT32(t + config.sendIntervalSeconds * 1000u, b.status().nextAttemptMs);
}

void test_sensor_error_is_not_sent() {
    AppConfig config;
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    sensor.ok = false;
    b.update(0);
    TEST_ASSERT_EQUAL_INT(0, client.calls);
    TEST_ASSERT_EQUAL_STRING("sensor broken", b.status().lastSensorError);
    TEST_ASSERT_FALSE(b.status().lastSendAttempted);

    sensor.ok = true;
    sensor.value = NAN; // read() succeeds but the value is not usable
    b.update(config.retryDelaySeconds * 1000u);
    TEST_ASSERT_EQUAL_INT(0, client.calls);
    TEST_ASSERT_EQUAL_UINT32(2, b.status().failed);
}

void test_invalid_configuration_is_not_sent() {
    AppConfig config;
    config.deviceId = "muro nord"; // space: AirMonitor would refuse it
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    b.update(0);
    TEST_ASSERT_EQUAL_INT(0, client.calls);
    TEST_ASSERT_TRUE(b.status().lastResult.status == dto::RemotePostStatus::Rejected);
    TEST_ASSERT_TRUE(strlen(b.status().lastResult.error) > 0);
}

void test_validate() {
    dto::RemotePostRequestDto r;
    r.device = "muro-1";
    r.count = 1;
    r.sensors[0].name = "Temp";
    r.sensors[0].unit = "";
    r.sensors[0].value = 11.0f;
    TEST_ASSERT_NULL(Business::validate(r));

    r.device = "";
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.device = "abcdefghijklmnopqrstuvwx"; // 24 chars
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.device = "muro-1";

    r.sensors[0].name = "";
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.sensors[0].name = "Temp";

    r.sensors[0].unit = "unita-troppo-lunga";
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.sensors[0].unit = "";

    r.sensors[0].value = INFINITY;
    TEST_ASSERT_NOT_NULL(Business::validate(r));
}

void test_millis_rollover() {
    AppConfig config;
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    const uint32_t nearWrap = 0xFFFFFFFFu - 5000u;
    b.update(nearWrap);
    const uint32_t due = nearWrap + config.sendIntervalSeconds * 1000u; // wraps around
    TEST_ASSERT_FALSE(b.update(due - 1));
    TEST_ASSERT_TRUE(b.update(due));
}

// ---------------------------------------------------------------- JSON

void test_json_request() {
    dto::RemotePostRequestDto r;
    r.device = "muro-surface";
    r.intervalSeconds = 60;
    r.count = 1;
    r.sensors[0].name = "Temp. superficie";
    r.sensors[0].value = 12.3456f;
    r.sensors[0].unit = "C";

    char buf[256];
    TEST_ASSERT_TRUE(json::writeRequest(r, buf, sizeof(buf)) > 0);
    TEST_ASSERT_EQUAL_STRING(
        "{\"device\":\"muro-surface\",\"interval\":60,"
        "\"sensors\":[{\"name\":\"Temp. superficie\",\"value\":12.35,\"unit\":\"C\"}]}",
        buf);

    r.intervalSeconds = 0; // not sent
    json::writeRequest(r, buf, sizeof(buf));
    TEST_ASSERT_NULL(strstr(buf, "interval"));

    TEST_ASSERT_EQUAL_UINT32(0, json::writeRequest(r, buf, 10)); // too small
}

void test_json_response() {
    const char* ok = "{\"ok\":true,\"device\":\"muro-surface\",\"accepted\":1}";
    dto::RemotePostResultDto r = json::readResponse(200, ok, strlen(ok));
    TEST_ASSERT_TRUE(r.status == dto::RemotePostStatus::Ok);
    TEST_ASSERT_EQUAL_UINT8(1, r.accepted);

    const char* bad = "{\"error\":\"each sensor needs a numeric 'value'\"}";
    r = json::readResponse(400, bad, strlen(bad));
    TEST_ASSERT_TRUE(r.status == dto::RemotePostStatus::Rejected);
    TEST_ASSERT_EQUAL_STRING("each sensor needs a numeric 'value'", r.error);

    const char* key = "{\"error\":\"missing or wrong X-Api-Key\"}";
    TEST_ASSERT_TRUE(json::readResponse(401, key, strlen(key)).status == dto::RemotePostStatus::Unauthorized);

    const char* full = "{\"error\":\"too many remote devices (max 8)\"}";
    TEST_ASSERT_TRUE(json::readResponse(507, full, strlen(full)).status == dto::RemotePostStatus::ServerError);

    // 200 without the expected body (e.g. another web server).
    const char* html = "<html>hello</html>";
    r = json::readResponse(200, html, strlen(html));
    TEST_ASSERT_TRUE(r.status == dto::RemotePostStatus::ServerError);

    // Error without JSON body: generic message.
    r = json::readResponse(404, "", 0);
    TEST_ASSERT_TRUE(r.status == dto::RemotePostStatus::Rejected);
    TEST_ASSERT_EQUAL_STRING("HTTP 404", r.error);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_first_cycle_and_schedule);
    RUN_TEST(test_retry_on_transient_errors_only);
    RUN_TEST(test_sensor_error_is_not_sent);
    RUN_TEST(test_invalid_configuration_is_not_sent);
    RUN_TEST(test_validate);
    RUN_TEST(test_millis_rollover);
    RUN_TEST(test_json_request);
    RUN_TEST(test_json_response);
    return UNITY_END();
}
