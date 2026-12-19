// Host unit tests (pio test -e native): business layer and JSON mapper.

#include <math.h>
#include <string.h>
#include <unity.h>

#include "AppConfig.h"
#include "client/JsonMapper.h"
#include "domain/business/Business.h"
#include "domain/business/SleepPlanner.h"
#include "client/ServerAddress.h"
#include "provisioning/Credentials.h"
#include "provisioning/CredentialsJson.h"
#include "provisioning/LongPressDetector.h"
#include "provisioning/PendingConnection.h"
#include "sensors/Sht31Codec.h"

#include <string>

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
    float humidity = NAN; // NAN = temperature-only sensor
    const char* name() const override { return "fake"; }
    bool begin() override { return true; }
    bool read(SurfaceReading& out) override {
        out.temperatureC = value;
        out.humidityPct = humidity;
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
    char tag[32] = {0};
    float value = 0.0f;
    uint32_t interval = 0;
    uint8_t count = 0;
    // Second value (humidity), when sent.
    char name2[32] = {0};
    char unit2[16] = {0};
    char tag2[32] = {0};
    float value2 = 0.0f;

    dto::RemotePostResultDto send(const dto::RemotePostRequestDto& r) override {
        ++calls;
        strncpy(device, r.device, sizeof(device) - 1);
        strncpy(name, r.sensors[0].name, sizeof(name) - 1);
        strncpy(unit, r.sensors[0].unit, sizeof(unit) - 1);
        strncpy(tag, r.sensors[0].tag, sizeof(tag) - 1);
        value = r.sensors[0].value;
        if (r.count > 1) {
            strncpy(name2, r.sensors[1].name, sizeof(name2) - 1);
            strncpy(unit2, r.sensors[1].unit, sizeof(unit2) - 1);
            strncpy(tag2, r.sensors[1].tag, sizeof(tag2) - 1);
            value2 = r.sensors[1].value;
        }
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
    TEST_ASSERT_EQUAL_STRING("surfaceTemperature", client.tag);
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

void test_humidity_sent_when_measured() {
    AppConfig config;
    FakeSensor sensor;
    FakeClient client;
    Business b(config, sensor, client);

    sensor.humidity = 82.5f;
    b.update(0);
    TEST_ASSERT_EQUAL_UINT8(2, client.count);
    TEST_ASSERT_EQUAL_STRING("surfaceTemperature", client.tag);
    TEST_ASSERT_EQUAL_STRING(config.humidityName, client.name2);
    TEST_ASSERT_EQUAL_STRING("%", client.unit2);
    TEST_ASSERT_EQUAL_STRING("surfaceHumidity", client.tag2);
    TEST_ASSERT_EQUAL_FLOAT(82.5f, client.value2);
    TEST_ASSERT_EQUAL_FLOAT(82.5f, b.status().lastReading.humidityPct);
    TEST_ASSERT_EQUAL_UINT32(2, b.status().sent); // two values accepted

    // Disabled by configuration: temperature only.
    AppConfig noHumidity;
    noHumidity.humidityName = "";
    FakeClient client2;
    Business b2(noHumidity, sensor, client2);
    b2.update(0);
    TEST_ASSERT_EQUAL_UINT8(1, client2.count);
}

void test_sht31_codec() {
    namespace sht = surfacesensor::sht31;
    // Datasheet example: CRC of 0xBEEF is 0x92.
    const uint8_t beef[] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_HEX8(0x92, sht::crc8(beef, 2));

    // Range ends of the conversion formulas.
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -45.0f, sht::toCelsius(0));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 130.0f, sht::toCelsius(0xFFFF));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sht::toHumidity(0));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, sht::toHumidity(0xFFFF));

    // Frame: T 0x6000 (20.63 °C), RH 0xD000 (81.25 %), each with its CRC.
    uint8_t frame[6] = {0x60, 0x00, 0, 0xD0, 0x00, 0};
    frame[2] = sht::crc8(&frame[0], 2);
    frame[5] = sht::crc8(&frame[3], 2);
    float t = 0.0f;
    float rh = 0.0f;
    TEST_ASSERT_TRUE(sht::decode(frame, t, rh));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.63f, t);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 81.25f, rh);

    // A wrong CRC on either word is refused.
    frame[5] ^= 0x01;
    TEST_ASSERT_FALSE(sht::decode(frame, t, rh));
    frame[5] ^= 0x01;
    frame[1] ^= 0x01;
    TEST_ASSERT_FALSE(sht::decode(frame, t, rh));
}

void test_sleep_planner() {
    // Success: the planned delay as is (even above the cap: it is the interval).
    TEST_ASSERT_EQUAL_UINT32(3600, sleepSeconds(3600, 0, 3600));
    TEST_ASSERT_EQUAL_UINT32(3570, sleepSeconds(3570, 0, 3600));
    // Failures: retry delay, then doubled at each one, capped to the interval.
    TEST_ASSERT_EQUAL_UINT32(300, sleepSeconds(300, 1, 3600));
    TEST_ASSERT_EQUAL_UINT32(600, sleepSeconds(300, 2, 3600));
    TEST_ASSERT_EQUAL_UINT32(1200, sleepSeconds(300, 3, 3600));
    TEST_ASSERT_EQUAL_UINT32(2400, sleepSeconds(300, 4, 3600));
    TEST_ASSERT_EQUAL_UINT32(3600, sleepSeconds(300, 5, 3600));
    TEST_ASSERT_EQUAL_UINT32(3600, sleepSeconds(300, 255, 3600)); // no overflow
    // Never 0.
    TEST_ASSERT_EQUAL_UINT32(1, sleepSeconds(0, 0, 3600));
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
    r.sensors[0].value = 11.0f;

    // Tag: "" or a metric key of letters/digits.
    r.sensors[0].tag = "surfaceTemperature";
    TEST_ASSERT_NULL(Business::validate(r));
    r.sensors[0].tag = "surface-temp";
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.sensors[0].tag = "abcdefghijklmnopqrstuvwx"; // 24 chars
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.sensors[0].tag = nullptr;
    TEST_ASSERT_NOT_NULL(Business::validate(r));

    // A multi-value device: one tag per value.
    r.count = 2;
    r.sensors[0].tag = "surfaceTemperature";
    r.sensors[1].name = "Umidita";
    r.sensors[1].unit = "%";
    r.sensors[1].value = 85.0f;
    r.sensors[1].tag = "surfaceHumidity";
    TEST_ASSERT_NULL(Business::validate(r));
    r.sensors[1].tag = "surfaceTemperature";
    TEST_ASSERT_NOT_NULL(Business::validate(r));
    r.sensors[1].tag = "";
    TEST_ASSERT_NULL(Business::validate(r));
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

    r.sensors[0].tag = "surfaceTemperature";
    json::writeRequest(r, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"unit\":\"C\",\"tag\":\"surfaceTemperature\"}"));
    r.sensors[0].tag = "";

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


// ---------------------------------------------------------------- provisioning

namespace prov = surfacesensor::provisioning;

static prov::Credentials validCredentials() {
    prov::Credentials c;
    prov::copyField(c.ssid, sizeof(c.ssid), "CasaWiFi");
    prov::copyField(c.password, sizeof(c.password), "password123");
    prov::copyField(c.deviceId, sizeof(c.deviceId), "muro-surface");
    prov::copyField(c.server, sizeof(c.server), "airmonitor");
    return c;
}

static bool isValid(prov::Credentials c, const char* expectedField = nullptr) {
    const char* field = nullptr;
    const char* error = "";
    const bool ok = prov::validate(c, field, error);
    if (!ok && expectedField != nullptr) TEST_ASSERT_EQUAL_STRING(expectedField, field);
    return ok;
}

void test_credentials_validation() {
    TEST_ASSERT_TRUE(isValid(validCredentials()));

    prov::Credentials c = validCredentials();
    c.password[0] = '\0'; // open network
    TEST_ASSERT_TRUE(isValid(c));
    prov::copyField(c.password, sizeof(c.password), "short");
    TEST_ASSERT_FALSE(isValid(c, "password"));

    c = validCredentials();
    c.ssid[0] = '\0';
    TEST_ASSERT_FALSE(isValid(c, "ssid"));

    // Device id: AirMonitor rules.
    c = validCredentials();
    prov::copyField(c.deviceId, sizeof(c.deviceId), "Muro_1.nord-est");
    TEST_ASSERT_TRUE(isValid(c));
    const char* badIds[] = {"", "con spazio", "muro/1"};
    for (const char* id : badIds) {
        c = validCredentials();
        prov::copyField(c.deviceId, sizeof(c.deviceId), id);
        TEST_ASSERT_FALSE_MESSAGE(isValid(c, "deviceId"), id);
    }

    // Server: name, IP or DNS name, normalized to lowercase.
    const char* goodServers[] = {"airmonitor", "AirMonitor.local", "192.168.1.23", "air-monitor.lan"};
    for (const char* srv : goodServers) {
        c = validCredentials();
        prov::copyField(c.server, sizeof(c.server), srv);
        TEST_ASSERT_TRUE_MESSAGE(isValid(c), srv);
    }
    c = validCredentials();
    prov::copyField(c.server, sizeof(c.server), "AirMonitor.LOCAL");
    const char* field = nullptr;
    const char* error = "";
    TEST_ASSERT_TRUE(prov::validate(c, field, error));
    TEST_ASSERT_EQUAL_STRING("airmonitor.local", c.server);
    const char* badServers[] = {"", "http://airmonitor", "airmonitor:80", ".air", "air.", "air..lan", "-air", "air monitor"};
    for (const char* srv : badServers) {
        c = validCredentials();
        prov::copyField(c.server, sizeof(c.server), srv);
        TEST_ASSERT_FALSE_MESSAGE(isValid(c, "server"), srv);
    }

    // API key: optional, printable ASCII without spaces.
    c = validCredentials();
    prov::copyField(c.apiKey, sizeof(c.apiKey), "0123abcdEF-_.");
    TEST_ASSERT_TRUE(isValid(c));
    prov::copyField(c.apiKey, sizeof(c.apiKey), "with space");
    TEST_ASSERT_FALSE(isValid(c, "apiKey"));
}

void test_credentials_json() {
    prov::Credentials c = validCredentials();
    prov::copyField(c.password, sizeof(c.password), "p\"a\\ss word!");
    prov::copyField(c.apiKey, sizeof(c.apiKey), "key-1");

    char buf[512];
    const size_t len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_TRUE(len > 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"v\":1"));

    prov::Credentials back;
    const char* error = "";
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_EQUAL_STRING(c.ssid, back.ssid);
    TEST_ASSERT_EQUAL_STRING(c.password, back.password);
    TEST_ASSERT_EQUAL_STRING(c.deviceId, back.deviceId);
    TEST_ASSERT_EQUAL_STRING(c.server, back.server);
    TEST_ASSERT_EQUAL_STRING(c.apiKey, back.apiKey);

    TEST_ASSERT_EQUAL(0, prov::json::write(c, buf, 20));

    const char* wrongType = "{\"ssid\":5}";
    TEST_ASSERT_FALSE(prov::json::read(wrongType, strlen(wrongType), back, error));
    const std::string longId = "{\"deviceId\":\"" + std::string(24, 'a') + "\"}";
    TEST_ASSERT_FALSE(prov::json::read(longId.c_str(), longId.size(), back, error));
    TEST_ASSERT_FALSE(prov::json::read("not json", 8, back, error));
}

void test_server_address() {
    namespace client = surfacesensor::client;
    char name[32];
    TEST_ASSERT_TRUE(client::mdnsName("airmonitor", name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("airmonitor", name);
    TEST_ASSERT_TRUE(client::mdnsName("airmonitor.local", name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("airmonitor", name);
    TEST_ASSERT_TRUE(client::mdnsName("AirMonitor.LOCAL", name, sizeof(name)));
    TEST_ASSERT_EQUAL_STRING("AirMonitor", name);
    TEST_ASSERT_FALSE(client::mdnsName("192.168.1.23", name, sizeof(name)));
    TEST_ASSERT_FALSE(client::mdnsName("airmonitor.lan", name, sizeof(name)));
    TEST_ASSERT_FALSE(client::mdnsName(".local", name, sizeof(name)));
    TEST_ASSERT_FALSE(client::mdnsName("", name, sizeof(name)));
    char tiny[4];
    TEST_ASSERT_FALSE(client::mdnsName("airmonitor", tiny, sizeof(tiny)));
}

void test_long_press_detector() {
    using Event = prov::LongPressDetector::Event;
    prov::LongPressDetector d(5000, 50);

    TEST_ASSERT_TRUE(d.update(false, 0) == Event::None);
    // Bounces shorter than the debounce time are ignored.
    TEST_ASSERT_TRUE(d.update(true, 100) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 120) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 400) == Event::None);
    // Press, release before 5 s: no long press.
    TEST_ASSERT_TRUE(d.update(true, 1000) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 1050) == Event::Pressed);
    TEST_ASSERT_TRUE(d.update(true, 5900) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 5950) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 6000) == Event::Released);
    // Held: the long press fires once, 5 s after the press began.
    TEST_ASSERT_TRUE(d.update(true, 10000) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 10050) == Event::Pressed);
    TEST_ASSERT_TRUE(d.update(true, 14999) == Event::None);
    TEST_ASSERT_TRUE(d.update(true, 15000) == Event::LongPress);
    TEST_ASSERT_TRUE(d.update(true, 20000) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 21050) == Event::None);
    TEST_ASSERT_TRUE(d.update(false, 21100) == Event::Released);
    // millis() rollover while held.
    prov::LongPressDetector r(5000, 50);
    TEST_ASSERT_TRUE(r.update(true, 0xFFFFF000u) == Event::None);
    TEST_ASSERT_TRUE(r.update(true, 0xFFFFF040u) == Event::Pressed);
    TEST_ASSERT_TRUE(r.update(true, 0x00000100u) == Event::None);
    TEST_ASSERT_TRUE(r.update(true, 0x00000388u) == Event::LongPress);
}


void test_pending_connection() {
    using Link = prov::PendingConnection::Link;
    using Result = prov::PendingConnection::Result;

    // Not started: nothing happens.
    prov::PendingConnection idle(30000);
    TEST_ASSERT_TRUE(idle.update(Link::Connected, 100) == Result::Wait);

    // Connects within the time: confirmed once.
    prov::PendingConnection ok(30000);
    ok.start(1000);
    TEST_ASSERT_TRUE(ok.update(Link::Connecting, 5000) == Result::Wait);
    TEST_ASSERT_TRUE(ok.update(Link::Connected, 8000) == Result::Confirmed);
    TEST_ASSERT_TRUE(ok.update(Link::Connected, 9000) == Result::Wait);

    // Wrong password: fails at once.
    prov::PendingConnection pwd(30000);
    pwd.start(0);
    TEST_ASSERT_TRUE(pwd.update(Link::WrongPassword, 2000) == Result::Failed);
    TEST_ASSERT_EQUAL_STRING("password errata", pwd.reason());
    TEST_ASSERT_TRUE(pwd.update(Link::WrongPassword, 3000) == Result::Wait);

    // Network not found, then back to "connecting" while retrying: the
    // timeout reports the last real problem.
    prov::PendingConnection noNet(30000);
    noNet.start(0);
    TEST_ASSERT_TRUE(noNet.update(Link::NoNetwork, 5000) == Result::Wait);
    TEST_ASSERT_TRUE(noNet.update(Link::Connecting, 29999) == Result::Wait);
    TEST_ASSERT_TRUE(noNet.update(Link::Connecting, 30000) == Result::Failed);
    TEST_ASSERT_NOT_NULL(strstr(noNet.reason(), "rete non trovata"));

    // No answer at all.
    prov::PendingConnection silent(30000);
    silent.start(0xFFFFF000u); // across the millis() rollover
    TEST_ASSERT_TRUE(silent.update(Link::Connecting, 0x00005000u) == Result::Wait);
    TEST_ASSERT_TRUE(silent.update(Link::Connecting, 0x00006530u) == Result::Failed);
    TEST_ASSERT_EQUAL_STRING("nessuna risposta dalla rete", silent.reason());

    // Refused.
    prov::PendingConnection refused(1000);
    refused.start(0);
    refused.update(Link::Refused, 500);
    TEST_ASSERT_TRUE(refused.update(Link::Connecting, 1000) == Result::Failed);
    TEST_ASSERT_NOT_NULL(strstr(refused.reason(), "rifiutata"));
}

void test_credentials_status_json() {
    using Status = prov::Credentials::Status;
    prov::Credentials c = validCredentials();
    char buf[700];
    prov::Credentials back;
    const char* error = "";

    // Default and round trip of each status, with the error text.
    TEST_ASSERT_TRUE(c.status == Status::Confirmed);
    c.status = Status::Pending;
    size_t len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"status\":\"pending\""));
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_TRUE(back.status == Status::Pending);

    c.status = Status::Failed;
    prov::copyField(c.lastError, sizeof(c.lastError), "password errata");
    len = prov::json::write(c, buf, sizeof(buf));
    TEST_ASSERT_TRUE(prov::json::read(buf, len, back, error));
    TEST_ASSERT_TRUE(back.status == Status::Failed);
    TEST_ASSERT_EQUAL_STRING("password errata", back.lastError);

    // Credentials saved by older firmware (no "status"): confirmed.
    const char* old = "{\"v\":1,\"ssid\":\"x\"}";
    TEST_ASSERT_TRUE(prov::json::read(old, strlen(old), back, error));
    TEST_ASSERT_TRUE(back.status == Status::Confirmed);
    TEST_ASSERT_EQUAL_STRING("", back.lastError);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_first_cycle_and_schedule);
    RUN_TEST(test_humidity_sent_when_measured);
    RUN_TEST(test_sht31_codec);
    RUN_TEST(test_sleep_planner);
    RUN_TEST(test_retry_on_transient_errors_only);
    RUN_TEST(test_sensor_error_is_not_sent);
    RUN_TEST(test_invalid_configuration_is_not_sent);
    RUN_TEST(test_validate);
    RUN_TEST(test_millis_rollover);
    RUN_TEST(test_json_request);
    RUN_TEST(test_json_response);
    RUN_TEST(test_credentials_validation);
    RUN_TEST(test_credentials_json);
    RUN_TEST(test_server_address);
    RUN_TEST(test_long_press_detector);
    RUN_TEST(test_pending_connection);
    RUN_TEST(test_credentials_status_json);
    return UNITY_END();
}
