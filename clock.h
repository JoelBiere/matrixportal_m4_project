#ifndef CLOCK_H
#define CLOCK_H

#include <Arduino.h>

// Real-time clock for the matrix.
//
// - UTC time comes from the WiFi chip's built-in NTP (WiFi.getTime()).
// - The local UTC offset comes from WeatherAPI, which looks up where the board
//   is by its internet connection, so the clock follows the board when it moves.
// - Between syncs the time keeps ticking from millis().

struct LocalTime {
    int year, month, day;      // e.g. 2026, 12, 8
    int hour, minute, second;  // 24-hour
    int weekday;               // 0 = Sunday
};

// Called from the network task. Cheap to call often: it only talks to the
// WiFi chip when a (re)sync is due.
void syncClock();

// Called by the weather parser with WeatherAPI's location data:
// localtimeEpoch = "localtime_epoch" (UTC seconds), localtime = "YYYY-MM-DD HH:MM".
void setClockFromWeather(uint32_t localtimeEpoch, const String& localtime);

bool clockIsSynced();      // know the UTC time
bool clockHasTimezone();   // know the local offset
bool needsTimezone();      // true when the clock should trigger a weather fetch

bool getLocalTime(LocalTime& out);

#endif
