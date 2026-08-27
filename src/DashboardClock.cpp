#include "DashboardClock.h"

#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <time.h>
#include <string.h>

#include "FirmwareInfo.h"
#include "I2cBus.h"

namespace {

constexpr uint32_t CLOCK_MAGIC = 0x53545843UL;
constexpr uint8_t CLOCK_VERSION = 2;
constexpr uint8_t RTC_ADDRESS = 0x68;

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

struct DashboardClockSettingsV1 {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
};

struct StoredClockV1 {
    uint32_t magic;
    uint8_t version;
    DashboardClockSettingsV1 settings;
    uint32_t checksum;
};

ClockDateTime baseTime;
uint32_t startedAtMs = 0;
int8_t utcOffsetQuarterHours = 0;
enum ClockSource : uint8_t { CLOCK_BUILD = 0, CLOCK_NVS, CLOCK_RTC, CLOCK_NTP };
ClockSource clockSource = CLOCK_BUILD;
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

int decimal2(char tens, char ones) {
    return decimalDigit(tens) * 10 + decimalDigit(ones);
}

int decimal4(const char *text) {
    return decimal2(text[0], text[1]) * 100 +
        decimal2(text[2], text[3]);
}

void parseBuildTime(
    const char *text,
    int &hour,
    int &minute,
    int &second
) {
    hour = decimal2(text[0], text[1]);
    minute = decimal2(text[3], text[4]);
    second = decimal2(text[6], text[7]);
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
        settings.hour <= 23 && settings.minute <= 59 &&
        settings.utcOffsetQuarterHours >= -48 &&
        settings.utcOffsetQuarterHours <= 56;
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
    utcOffsetQuarterHours = settings.utcOffsetQuarterHours;
    startedAtMs = millis();
}

uint8_t bcdToBinary(uint8_t value) {
    return (uint8_t)((value >> 4) * 10U + (value & 0x0FU));
}

uint8_t binaryToBcd(uint8_t value) {
    return (uint8_t)(((value / 10U) << 4) | (value % 10U));
}

bool rtcRead(DashboardClockSettings &settings) {
    if (!I2cBus_isReady()) return false;
    Wire.beginTransmission(RTC_ADDRESS);
    Wire.write((uint8_t)0x0F);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(RTC_ADDRESS, (uint8_t)1) != 1) return false;
    if ((Wire.read() & 0x80U) != 0) return false;
    Wire.beginTransmission(RTC_ADDRESS);
    Wire.write((uint8_t)0x00);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(RTC_ADDRESS, (uint8_t)7) != 7) return false;
    Wire.read();
    settings.minute = bcdToBinary(Wire.read() & 0x7F);
    settings.hour = bcdToBinary(Wire.read() & 0x3F);
    Wire.read();
    settings.day = bcdToBinary(Wire.read() & 0x3F);
    settings.month = bcdToBinary(Wire.read() & 0x1F);
    settings.year = 2000U + bcdToBinary(Wire.read());
    return valid(settings);
}

bool rtcWrite(const DashboardClockSettings &settings) {
    if (!I2cBus_isReady()) return false;
    Wire.beginTransmission(RTC_ADDRESS);
    Wire.write((uint8_t)0x00);
    Wire.write(binaryToBcd(0));
    Wire.write(binaryToBcd(settings.minute));
    Wire.write(binaryToBcd(settings.hour));
    Wire.write(binaryToBcd(1));
    Wire.write(binaryToBcd(settings.day));
    Wire.write(binaryToBcd(settings.month));
    Wire.write(binaryToBcd((uint8_t)(settings.year - 2000U)));
    if (Wire.endTransmission() != 0) return false;
    Wire.beginTransmission(RTC_ADDRESS);
    Wire.write((uint8_t)0x0F);
    Wire.write((uint8_t)0x00);
    return Wire.endTransmission() == 0;
}

}  // namespace

void DashboardClock_begin() {
    static constexpr char buildDate[] = SOURCETX_BUILD_DATE;
    static constexpr char buildTime[] = SOURCETX_BUILD_TIME;
    static_assert(sizeof(buildDate) == 12, "Unexpected build date format");
    static_assert(sizeof(buildTime) == 9, "Unexpected build time format");

    baseTime.year = decimal4(buildDate + 7);
    baseTime.month = monthIndex(buildDate);
    baseTime.day = decimalDigit(buildDate[4]) * 10 +
        decimalDigit(buildDate[5]);
    parseBuildTime(
        buildTime,
        baseTime.hour,
        baseTime.minute,
        baseTime.second
    );
    startedAtMs = millis();
    clockSource = CLOCK_BUILD;

    Preferences preferences;
    // Read/write avoids an NVS_NOT_FOUND log on first boot.
    if (!preferences.begin("stxClock", false)) return;
    StoredClock stored;
    bool loaded = false;
    const size_t storedSize = preferences.isKey("dateTime")
        ? preferences.getBytesLength("dateTime") : 0;
    if (storedSize == sizeof(stored)) {
        loaded = preferences.getBytes("dateTime", &stored, sizeof(stored)) ==
            sizeof(stored);
    } else if (storedSize == sizeof(StoredClockV1)) {
        StoredClockV1 old;
        if (preferences.getBytes("dateTime", &old, sizeof(old)) == sizeof(old) &&
            old.magic == CLOCK_MAGIC && old.version == 1) {
            stored = StoredClock();
            stored.settings.year = old.settings.year;
            stored.settings.month = old.settings.month;
            stored.settings.day = old.settings.day;
            stored.settings.hour = old.settings.hour;
            stored.settings.minute = old.settings.minute;
            stored.checksum = checksum(stored.settings);
            loaded = true;
        }
    }
    preferences.end();
    if (
        loaded && stored.magic == CLOCK_MAGIC &&
        stored.version == CLOCK_VERSION && valid(stored.settings) &&
        stored.checksum == checksum(stored.settings)
    ) {
        apply(stored.settings);
        clockSource = CLOCK_NVS;
    }
    DashboardClockSettings rtc = DashboardClock_settings();
    if (rtcRead(rtc)) {
        apply(rtc);
        clockSource = CLOCK_RTC;
    }
}

DashboardClockSettings DashboardClock_settings() {
    const ClockDateTime current = currentTime();
    DashboardClockSettings settings;
    settings.year = current.year;
    settings.month = current.month;
    settings.day = current.day;
    settings.hour = current.hour;
    settings.minute = current.minute;
    settings.utcOffsetQuarterHours = utcOffsetQuarterHours;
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
    if (saved) {
        apply(settings);
        clockSource = CLOCK_NVS;
        rtcWrite(settings);
    }
    return saved;
}

bool DashboardClock_syncFromSystemTime() {
    time_t epoch = time(nullptr);
    if (epoch < 1704067200) return false;
    epoch += (time_t)utcOffsetQuarterHours * 15 * 60;
    struct tm calendar;
    gmtime_r(&epoch, &calendar);
    DashboardClockSettings settings;
    settings.year = (uint16_t)(calendar.tm_year + 1900);
    settings.month = (uint8_t)(calendar.tm_mon + 1);
    settings.day = (uint8_t)calendar.tm_mday;
    settings.hour = (uint8_t)calendar.tm_hour;
    settings.minute = (uint8_t)calendar.tm_min;
    settings.utcOffsetQuarterHours = utcOffsetQuarterHours;
    if (!DashboardClock_set(settings)) return false;
    clockSource = CLOCK_NTP;
    return true;
}

const char *DashboardClock_sourceName() {
    if (clockSource == CLOCK_NTP) return "NTP";
    if (clockSource == CLOCK_RTC) return "RTC";
    if (clockSource == CLOCK_NVS) return "MANUAL";
    return "BUILD TIME";
}

bool DashboardClock_clear() {
    Preferences preferences;
    if (!preferences.begin("stxClock", false)) return false;
    const bool cleared = preferences.clear();
    preferences.end();
    return cleared;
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
