#include "ServerAddress.h"

#include <string.h>

namespace surfacesensor::client {

namespace {

// ASCII case-insensitive equality (no strcasecmp: not on every host compiler).
bool equalsIgnoreCase(const char* a, const char* b) {
    for (; *a != '\0' && *b != '\0'; ++a, ++b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return *a == *b;
}

} // namespace

bool mdnsName(const char* server, char* name, size_t size) {
    if (server == nullptr || server[0] == '\0' || size == 0) return false;

    size_t len = strlen(server);
    static const char kSuffix[] = ".local";
    const size_t suffixLen = sizeof(kSuffix) - 1;
    const bool hasSuffix = len > suffixLen && equalsIgnoreCase(server + len - suffixLen, kSuffix);
    if (hasSuffix) {
        len -= suffixLen;
    } else if (strchr(server, '.') != nullptr) {
        return false; // IP address or a name for the normal DNS
    }
    if (len >= size) return false;
    memcpy(name, server, len);
    name[len] = '\0';
    return true;
}

} // namespace surfacesensor::client
