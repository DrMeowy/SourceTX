#include "DashboardClock.h"

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

#include "FirmwareInfo.h"

namespace {

constexpr uint32_t CLOCK_MAGIC = 0x53545843UL;
constexpr uint8_t CLOCK_VERSION = 1;

struct ClockDateTime {
    int year = 2026;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

struct StoredClock {
    uint32_t magic = CLOCK_MAGIC;
    uint8_t version = CLOCK_VERSION;
    DashboardClockSettings settings;
    uint32_t checksum = 0;
};

ClockDateTime baseTime;
uint32_t startedAtMs = 0;
const char *const MONTHS[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

uint32_t checksum(const DashboardClockSettings &settings) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&settings);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < sizeof(settings); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

int monthIndex(const char *name) {
    for (int index = 0; index < 12; index++) {
        if (strncmp(name, MONTHS[index], 3) == 0) return index + 1;
    }
    return 1;
}

int decimalDigit(char value) {
    return value >= '0' && value <= '9' ? value - '0' : 0;
}

int decimal2(const char *text) {
    return decimalDigit(text[0]) * 10 + decimalDigit(text[1]);
}

int decimal4(const char *text) {
    return decimal2(text) * 100 + decimal2(text + 2);
}

bool leapYear(int year) {
    return year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
}

int daysInMonth(int year, int month) {
    static const uint8_t DAYS[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    return month == 2 && leapYear(year) ? 29 : DAYS[month - 1];
}

bool valid(const DashboardClockSettings &settings) {
    return settings.year >= 2024 && settings.year <= 2099 &&
        settings.month >= 1 && settings.month <= 12 &&
        settings.day >= 1 &&
        settings.day <= daysInMonth(settings.year, settings.month) &&
        settings.hour <= 23 && settings.minute <= 59;
}

void addSeconds(ClockDateTime &value, uint32_t seconds) {
    uint32_t total = (uint32_t)value.second + seconds;
    value.second = total % 60U;
    total = (uint32_t)value.minute + total / 60U;
    value.minute = total % 60U;
    total = (uint32_t)value.hour + total / 60U;
    value.hour = total % 24U;
    uint32_t days = total / 24U;
    while (days > 0) {
        const int remaining = daysInMonth(value.year, value.month) - value.day;
        if (days <= (uint32_t)remaining) {
            value.day += (int)days;
            break;
        }
        days -= (uint32_t)remaining + 1U;
        value.day = 1;
        if (++value.month > 12) {
            value.month = 1;
            value.year++;
        }
    }
}

ClockDateTime currentTime() {
    ClockDateTime current = baseTime;
    addSeconds(current, (millis() - startedAtMs) / 1000U);
    return current;
}

void apply(const DashboardClockSettings &settings) {
    baseTime.year = settings.year;
    baseTime.month = settings.month;
    baseTime.day = settings.day;
    baseTime.hour = settings.hour;
    baseTime.minute = settings.minute;
    baseTime.second = 0;
    startedAtMs = millis();
}

}  // namespace

void DashboardClock_begin() {
    baseTime.year = decimal4(SOURCETX_BUILD_DATE + 7);
    baseTime.month = monthIndex(SOURCETX_BUILD_DATE);
    baseTime.day = decimalDigit(SOURCETX_BUILD_DATE[4]) * 10 +
        decimalDigit(SOURCETX_BUILD_DATE[5]);
    baseTime.hour = decimal2(SOURCETX_BUILD_TIME);
    baseTime.minute = decimal2(SOURCETX_BUILD_TIME + 3);
    baseTime.second = decimal2(SOURCETX_BUILD_TIME + 6);
    startedAtMs = millis();

    Preferences preferences;
    if (!preferences.begin("stxClock", true)) return;
    StoredClock stored;
    const bool loaded =
        preferences.getBytesLength("dateTime") == sizeof(stored) &&
        preferences.getBytes("dateTime", &stored, sizeof(stored)) ==
            sizeof(stored);
    preferences.end();
    if (
        loaded && stored.magic == CLOCK_MAGIC &&
        stored.version == CLOCK_VERSION && valid(stored.settings) &&
        stored.checksum == checksum(stored.settings)
    ) apply(stored.settings);
}

DashboardClockSettings DashboardClock_settings() {
    const ClockDateTime current = currentTime();
    DashboardClockSettings settings;
    settings.year = current.year;
    settings.month = current.month;
    settings.day = current.day;
    settings.hour = current.hour;
    settings.minute = current.minute;
    return settings;
}

bool DashboardClock_set(const DashboardClockSettings &settings) {
    if (!valid(settings)) return false;
    StoredClock stored;
    stored.settings = settings;
    stored.checksum = checksum(stored.settings);
    Preferences preferences;
    if (!preferences.begin("stxClock", false)) return false;
    const bool saved = preferences.putBytes(
        "dateTime", &stored, sizeof(stored)
    ) == sizeof(stored);
    preferences.end();
    if (saved) apply(settings);
    return saved;
}

void DashboardClock_format(
    char *timeText,
    size_t timeTextSize,
    char *dateText,
    size_t dateTextSize
) {
    const ClockDateTime current = currentTime();
    const bool afternoon = current.hour >= 12;
    int displayHour = current.hour % 12;
    if (displayHour == 0) displayHour = 12;
    snprintf(
        timeText, timeTextSize, "%d:%02d %s",
        displayHour, current.minute, afternoon ? "PM" : "AM"
    );
    snprintf(
        dateText, dateTextSize, "%s %d, %d",
        MONTHS[current.month - 1], current.day, current.year
    );
}
