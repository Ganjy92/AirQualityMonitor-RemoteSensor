#include "Credentials.h"

#include <string.h>

namespace surfacesensor::provisioning {

namespace {

bool fail(const char* f, const char* e, const char*& field, const char*& error) {
    field = f;
    error = e;
    return false;
}

bool hasControlChars(const char* s) {
    for (; *s != '\0'; ++s) {
        if ((unsigned char)*s < 0x20 || *s == 0x7F) return true;
    }
    return false;
}

bool isIdChar(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.' ||
           ch == '_' || ch == '-';
}

} // namespace

bool copyField(char* dst, size_t size, const char* src) {
    if (size == 0) return false;
    if (src == nullptr) src = "";
    const size_t len = strlen(src);
    const size_t n = len < size - 1 ? len : size - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
    return len < size;
}

bool validate(Credentials& c, const char*& field, const char*& error) {
    // Wi-Fi: the SSID is up to 32 bytes, WPA2 passwords are 8-63 characters.
    const size_t ssidLen = strlen(c.ssid);
    if (ssidLen == 0) return fail("ssid", "inserisci il nome della rete Wi-Fi", field, error);
    if (ssidLen > 32) return fail("ssid", "nome della rete troppo lungo (max 32 caratteri)", field, error);

    const size_t pwdLen = strlen(c.password);
    if (pwdLen > 0 && pwdLen < 8) {
        return fail("password", "la password Wi-Fi deve avere almeno 8 caratteri (vuota per reti aperte)",
                    field, error);
    }
    if (pwdLen > 63) return fail("password", "password Wi-Fi troppo lunga (max 63 caratteri)", field, error);
    if (hasControlChars(c.password)) return fail("password", "la password contiene caratteri non validi", field, error);

    // Device id: the AirMonitor rules (see Business::validate).
    const size_t idLen = strlen(c.deviceId);
    if (idLen == 0 || idLen > 23) {
        return fail("deviceId", "l'ID dispositivo deve avere da 1 a 23 caratteri", field, error);
    }
    for (size_t i = 0; i < idLen; ++i) {
        if (!isIdChar(c.deviceId[i])) {
            return fail("deviceId", "l'ID dispositivo puo' contenere solo lettere, numeri, '.', '_' e '-'", field,
                        error);
        }
    }

    // AirMonitor address: host name, mDNS name or IPv4 (letters, digits, '.', '-').
    const size_t srvLen = strlen(c.server);
    if (srvLen == 0) return fail("server", "inserisci l'indirizzo di AirMonitor", field, error);
    if (srvLen > 63) return fail("server", "indirizzo troppo lungo (max 63 caratteri)", field, error);
    for (size_t i = 0; i < srvLen; ++i) {
        char ch = c.server[i];
        if (ch >= 'A' && ch <= 'Z') {
            ch = (char)(ch - 'A' + 'a');
            c.server[i] = ch;
        }
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
        if (!ok) {
            return fail("server", "indirizzo non valido: usa un nome (es. airmonitor) o un IP, senza http:// ne' porta",
                        field, error);
        }
    }
    const char first = c.server[0];
    const char last = c.server[srvLen - 1];
    if (first == '.' || first == '-' || last == '.' || last == '-' || strstr(c.server, "..") != nullptr) {
        return fail("server", "indirizzo non valido", field, error);
    }

    // API key: optional, printable ASCII without spaces (it travels in a header).
    const size_t keyLen = strlen(c.apiKey);
    if (keyLen > 64) return fail("apiKey", "API key troppo lunga (max 64 caratteri)", field, error);
    for (size_t i = 0; i < keyLen; ++i) {
        const unsigned char ch = (unsigned char)c.apiKey[i];
        if (ch <= 0x20 || ch >= 0x7F) {
            return fail("apiKey", "l'API key puo' contenere solo caratteri ASCII stampabili senza spazi", field,
                        error);
        }
    }
    return true;
}

} // namespace surfacesensor::provisioning
