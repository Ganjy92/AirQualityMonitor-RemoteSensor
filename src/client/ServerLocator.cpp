#include "ServerLocator.h"

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <string.h>
#include <strings.h>

#include "platform/Log.h"

namespace surfacesensor::client {

namespace {

bool isSet(const char* s) { return s != nullptr && s[0] != '\0'; }

// "airmonitor.local" (or "airmonitor") matches the name "airmonitor".
bool hostMatches(const char* answer, const char* name) {
    if (answer == nullptr) {
        return false;
    }
    const size_t len = strlen(name);
    return strncasecmp(answer, name, len) == 0 && (answer[len] == '\0' || answer[len] == '.');
}

void copyHost(ServerLocator::Target& t, const char* host) {
    strncpy(t.host, host, sizeof(t.host) - 1);
    t.host[sizeof(t.host) - 1] = '\0';
}

} // namespace

bool ServerLocator::isConfigured() const {
    return isSet(mConfig.serverMdnsName) || isSet(mConfig.serverHost);
}

ServerLocator::Target ServerLocator::locate() {
    Target t;

    if (!mCached && isSet(mConfig.serverMdnsName)) {
        mCached = queryMdns(mCachedIp, mCachedPort);
        if (mCached) {
            LOG_INFO("mDNS: %s.local trovato a %s:%u", mConfig.serverMdnsName, mCachedIp.toString().c_str(),
                     (unsigned)mCachedPort);
        } else if (isSet(mConfig.serverHost)) {
            LOG_WARN("mDNS: %s.local non trovato, uso %s", mConfig.serverMdnsName, mConfig.serverHost);
        } else {
            LOG_WARN("mDNS: %s.local non trovato", mConfig.serverMdnsName);
        }
    }

    if (mCached) {
        t.found = true;
        copyHost(t, mCachedIp.toString().c_str());
        t.port = mCachedPort;
    } else if (isSet(mConfig.serverHost)) {
        t.found = true;
        copyHost(t, mConfig.serverHost);
        t.port = mConfig.serverPort;
    }
    return t;
}

void ServerLocator::update() {
    if (mMdnsStarted) {
        MDNS.update();
    }
}

bool ServerLocator::startMdns() {
    if (!mMdnsStarted) {
        // The responder is needed to send queries; it also advertises the
        // sensor as <hostname>.local.
        mMdnsStarted = MDNS.begin(mConfig.hostname);
        if (!mMdnsStarted) {
            LOG_ERROR("mDNS: avvio fallito");
        }
    }
    return mMdnsStarted;
}

bool ServerLocator::queryMdns(IPAddress& ip, uint16_t& port) {
    if (!startMdns()) {
        return false;
    }
    const uint32_t count = MDNS.queryService("http", "tcp", mConfig.mdnsQueryTimeoutMs);
    bool found = false;
    for (uint32_t i = 0; i < count && !found; ++i) {
        if (!hostMatches(MDNS.answerHostname(i), mConfig.serverMdnsName)) {
            continue;
        }
        const IPAddress answerIp = MDNS.answerIP(i);
        if (answerIp.isSet()) {
            ip = answerIp;
            const uint16_t answerPort = MDNS.answerPort(i);
            port = answerPort != 0 ? answerPort : mConfig.serverPort;
            found = true;
        }
    }
    MDNS.removeQuery();
    return found;
}

} // namespace surfacesensor::client
