#pragma once

#include <Arduino.h>

// Minimal serial logging: [millis][LEVEL] message (printf-style), same
// format as AirMonitor.
#define LOG_LINE(LEVEL, FMT, ...) \
    Serial.printf("[%8lu][" LEVEL "] " FMT "\n", (unsigned long)millis(), ##__VA_ARGS__)

#define LOG_INFO(FMT, ...) LOG_LINE("INFO ", FMT, ##__VA_ARGS__)
#define LOG_WARN(FMT, ...) LOG_LINE("WARN ", FMT, ##__VA_ARGS__)
#define LOG_ERROR(FMT, ...) LOG_LINE("ERROR", FMT, ##__VA_ARGS__)
