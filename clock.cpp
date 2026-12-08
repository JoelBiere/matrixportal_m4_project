#include "clock.h"
#include <WiFiNINA.h>

namespace {

const uint32_t MIN_VALID_EPOCH     = 1700000000UL;       // Nov 2023: anything earlier is bogus
const uint32_t RESYNC_INTERVAL_MS  = 6UL * 3600UL * 1000UL;  // re-check NTP every 6 h
const uint32_t RETRY_INTERVAL_MS   = 10UL * 1000UL;      // retry NTP every 10 s until it works
const uint32_t TZ_REFRESH_MS       = 6UL * 3600UL * 1000UL;  // re-check offset (DST, moved) every 6 h

volatile uint32_t baseUtc     = 0;   // UTC seconds at baseMillis
volatile uint32_t baseMillis  = 0;
volatile int32_t  utcOffset   = 0;   // local - UTC, seconds
volatile bool     synced      = false;
volatile bool     haveOffset  = false;
uint32_t lastSyncAttempt = 0;
uint32_t lastOffsetUpdate = 0;

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
int32_t daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void civilFromDays(int32_t z, int& y, int& m, int& d) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y = yoe + era * 400 + (m <= 2);
}

void setUtc(uint32_t utc) {
    baseMillis = millis();
    baseUtc = utc;
    synced = true;
}

}  // namespace

void syncClock() {
    uint32_t now = millis();
    uint32_t interval = synced ? RESYNC_INTERVAL_MS : RETRY_INTERVAL_MS;
    if (lastSyncAttempt != 0 && now - lastSyncAttempt < interval) return;
    lastSyncAttempt = now;

    unsigned long utc = WiFi.getTime();   // 0 until the WiFi chip has NTP time
    if (utc >= MIN_VALID_EPOCH) {
        setUtc(utc);
        Serial.print("Clock: NTP time synced, UTC epoch ");
        Serial.println(utc);
    } else {
        Serial.println("Clock: NTP time not available yet");
    }
}

void setClockFromWeather(uint32_t localtimeEpoch, const String& localtime) {
    // localtime looks like "2026-12-08 14:05" (sometimes "2026-12-8 9:05")
    int y, mo, d, h, mi;
    if (sscanf(localtime.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5) {
        Serial.println("Clock: could not parse weather localtime: " + localtime);
        return;
    }
    if (localtimeEpoch < MIN_VALID_EPOCH) return;

    int64_t localAsUtc = (int64_t)daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60;
    int32_t offset = (int32_t)(localAsUtc - (int64_t)localtimeEpoch);

    // localtime is truncated to the minute; snap to the nearest 15 minutes
    offset = ((offset + (offset >= 0 ? 450 : -450)) / 900) * 900;

    utcOffset = offset;
    haveOffset = true;
    lastOffsetUpdate = millis();

    // If NTP hasn't come through yet, WeatherAPI's epoch is close enough
    if (!synced) setUtc(localtimeEpoch);

    Serial.print("Clock: UTC offset ");
    Serial.print(offset / 3600.0);
    Serial.println(" h (from weather location)");
}

bool clockIsSynced()    { return synced; }
bool clockHasTimezone() { return haveOffset; }

bool needsTimezone() {
    return !haveOffset || (millis() - lastOffsetUpdate > TZ_REFRESH_MS);
}

bool getLocalTime(LocalTime& out) {
    if (!synced) return false;

    uint32_t local = baseUtc + (millis() - baseMillis) / 1000 + utcOffset;
    int32_t days = local / 86400;
    uint32_t secs = local % 86400;

    civilFromDays(days, out.year, out.month, out.day);
    out.hour = secs / 3600;
    out.minute = (secs / 60) % 60;
    out.second = secs % 60;
    out.weekday = (days + 4) % 7;   // 1970-01-01 was a Thursday
    return true;
}
