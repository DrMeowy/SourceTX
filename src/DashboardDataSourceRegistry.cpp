#include "DashboardDataSourceRegistry.h"

#include <stdio.h>
#include <string.h>

namespace {

constexpr uint16_t LINK_STALE_MS = 1000;
constexpr uint16_t CONTROL_STALE_MS = 250;
constexpr uint16_t GPS_STALE_MS = 5000;
constexpr uint16_t SENSOR_STALE_MS = 10000;

const DashboardDataSourceDefinition DEFINITIONS[] = {
    {DASHBOARD_SOURCE_NONE, "NONE", "", "", 0, 0, 1000, 0, 0,
        DASHBOARD_DATA_REQUIRE_NONE, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_TX_BATTERY, "TX BATT", "V", "V", 0, 300, 500,
        1500, 1, DASHBOARD_DATA_REQUIRE_TX_BATTERY_SENSOR,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_RX_CONNECTION, "RECEIVER", "", "", 0, 1, 250,
        0, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_RX_BATTERY, "RX BATT", "V", "V", 0, 600, 500,
        SENSOR_STALE_MS, 1, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_LINK_QUALITY, "LINK", "%", "%", 0, 100, 100,
        LINK_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_RSSI, "RSSI", "dBm", "dBm", -150, 0, 100,
        LINK_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_PACKET_RATE, "RATE", "", "", 0, 0, 1000,
        LINK_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_RF_POWER, "RF POWER", "mW", "mW", 0, 5000, 500,
        LINK_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_STEERING, "STEERING", "%", "%", -100, 100, 50,
        CONTROL_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_CHANNEL,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_THROTTLE, "THROTTLE", "%", "%", -100, 100, 50,
        CONTROL_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_CHANNEL,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_OUTPUT_CHANNEL, "CHANNEL", "%", "%", -100, 100,
        50, CONTROL_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_CHANNEL,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_DIGITAL_TRIM, "TRIM", "%", "%", -100, 100, 100,
        0, 0, DASHBOARD_DATA_REQUIRE_MODEL | DASHBOARD_DATA_REQUIRE_CHANNEL,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_DRIVE_MODE, "DRIVE", "", "", 1, 3, 250, 0, 0,
        DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_ABS_STATE, "ABS", "", "", 0, 1, 100, 0, 0,
        DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_4WS_MODE, "4WS", "", "", 0, 3, 250, 0, 0,
        DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_THROTTLE_HOLD, "TH HOLD", "", "", 0, 1, 100, 0,
        0, DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_ARM_STATE, "VEHICLE", "", "", 0, 1, 100, 0, 0,
        DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_TIMER_1, "TIMER 1", "", "", 0, INT32_MAX, 1000, 0,
        0, DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_TIMER},
    {DASHBOARD_SOURCE_TIMER_2, "TIMER 2", "", "", 0, INT32_MAX, 1000, 0,
        0, DASHBOARD_DATA_REQUIRE_MODEL, DASHBOARD_DATA_FORMAT_TIMER},
    {DASHBOARD_SOURCE_CURRENT_LAP, "LAP TIME", "", "", 0, INT32_MAX,
        100, GPS_STALE_MS, 0,
        DASHBOARD_DATA_REQUIRE_TELEMETRY | DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_LAP_TIME},
    {DASHBOARD_SOURCE_LAP_COUNT, "LAPS", "", "", 0, 65535, 250, 0, 0,
        DASHBOARD_DATA_REQUIRE_GPS, DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_BEST_LAP, "BEST LAP", "", "", 0, INT32_MAX, 250,
        0, 0, DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_LAP_TIME},
    {DASHBOARD_SOURCE_GPS_SPEED, "SPEED", "km/h", "mph", 0, 4000, 100,
        GPS_STALE_MS, 1,
        DASHBOARD_DATA_REQUIRE_TELEMETRY | DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_SPEED},
    {DASHBOARD_SOURCE_MAX_SPEED, "MAX SPEED", "km/h", "mph", 0, 4000,
        500, 0, 1, DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_SPEED},
    {DASHBOARD_SOURCE_TRIP_DISTANCE, "DISTANCE", "m", "ft", 0,
        INT32_MAX, 1000, 0, 0, DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_DISTANCE},
    {DASHBOARD_SOURCE_RPM, "RPM", "rpm", "rpm", 0, INT32_MAX, 250,
        SENSOR_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_VEHICLE_VOLTAGE, "VOLTAGE", "V", "V", 0, 600,
        500, SENSOR_STALE_MS, 1, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_CURRENT, "CURRENT", "A", "A", 0, 5000, 500,
        SENSOR_STALE_MS, 1, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_CAPACITY, "CAPACITY", "mAh", "mAh", 0, INT32_MAX,
        1000, SENSOR_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_TEMPERATURE, "TEMP", "C", "F", -500, 2500, 500,
        SENSOR_STALE_MS, 1, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_TEMPERATURE},
    {DASHBOARD_SOURCE_RESERVED_30, "", "", "", 0, 0, 1000, 0, 0,
        DASHBOARD_DATA_REQUIRE_NONE, DASHBOARD_DATA_FORMAT_STATUS},
    {DASHBOARD_SOURCE_SNR, "SNR", "dB", "dB", -50, 50, 100,
        LINK_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_TX_BATTERY_PERCENT, "TX BATT", "%", "%", 0, 100,
        500, 1500, 0, DASHBOARD_DATA_REQUIRE_TX_BATTERY_SENSOR,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_RX_BATTERY_PERCENT, "RX BATT", "%", "%", 0, 100,
        500, SENSOR_STALE_MS, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_NUMBER},
    {DASHBOARD_SOURCE_SESSION_DURATION, "SESSION", "", "", 0, INT32_MAX,
        1000, 0, 0, DASHBOARD_DATA_REQUIRE_TELEMETRY,
        DASHBOARD_DATA_FORMAT_TIMER},
    {DASHBOARD_SOURCE_ZERO_TO_50, "0-50", "s", "s", 0, INT32_MAX, 250,
        0, 2, DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_ACCELERATION_TIME},
    {DASHBOARD_SOURCE_ZERO_TO_100, "0-100", "s", "s", 0, INT32_MAX,
        250, 0, 2, DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_ACCELERATION_TIME},
    {DASHBOARD_SOURCE_GPS_FIX, "GPS", "", "", 0, 1, 500, GPS_STALE_MS,
        0, DASHBOARD_DATA_REQUIRE_TELEMETRY | DASHBOARD_DATA_REQUIRE_GPS,
        DASHBOARD_DATA_FORMAT_STATUS}
};

static_assert(
    sizeof(DEFINITIONS) / sizeof(DEFINITIONS[0]) == DASHBOARD_SOURCE_COUNT,
    "Every dashboard data-source ID needs one registry entry"
);

void copyText(char *out, size_t capacity, const char *text) {
    if (out == nullptr || capacity == 0) return;
    snprintf(out, capacity, "%s", text == nullptr ? "" : text);
}

const DashboardDataReading *readingFor(
    const DashboardDataContext &context,
    DashboardDataSource source,
    uint8_t option
) {
    if (source == DASHBOARD_SOURCE_OUTPUT_CHANNEL) {
        return option < 16 ? &context.outputChannels[option] : nullptr;
    }
    if (source == DASHBOARD_SOURCE_DIGITAL_TRIM) {
        return option < 16 ? &context.digitalTrims[option] : nullptr;
    }
    return source < DASHBOARD_SOURCE_COUNT
        ? &context.sources[source]
        : nullptr;
}

DashboardDataAvailability availability(
    const DashboardDataSourceDefinition &definition,
    const DashboardDataContext &context,
    const DashboardDataReading &reading
) {
    if (!reading.configured) return DASHBOARD_DATA_NOT_CONFIGURED;
    if (definition.staleTimeoutMs != 0 && reading.updatedAtMs != 0 &&
        context.nowMs - reading.updatedAtMs >= definition.staleTimeoutMs) {
        return DASHBOARD_DATA_STALE;
    }
    return reading.valid ? DASHBOARD_DATA_AVAILABLE : DASHBOARD_DATA_NO_DATA;
}

void formatFixed(int32_t value, uint8_t decimals, char *out, size_t capacity) {
    if (decimals == 0) {
        snprintf(out, capacity, "%ld", (long)value);
        return;
    }
    const bool negative = value < 0;
    const uint32_t magnitude = negative
        ? (uint32_t)(-(int64_t)value)
        : (uint32_t)value;
    if (decimals == 1) {
        snprintf(out, capacity, "%s%lu.%lu",
            negative ? "-" : "",
            (unsigned long)(magnitude / 10U),
            (unsigned long)(magnitude % 10U));
    } else {
        snprintf(out, capacity, "%s%lu.%02lu",
            negative ? "-" : "",
            (unsigned long)(magnitude / 100U),
            (unsigned long)(magnitude % 100U));
    }
}

void formatTimer(int32_t seconds, char *out, size_t capacity) {
    if (seconds < 0) seconds = 0;
    const uint32_t value = (uint32_t)seconds;
    const uint32_t hours = value / 3600U;
    const uint32_t minutes = (value / 60U) % 60U;
    const uint32_t remaining = value % 60U;
    if (hours > 0) {
        snprintf(out, capacity, "%lu:%02lu:%02lu",
            (unsigned long)hours,
            (unsigned long)minutes,
            (unsigned long)remaining);
    } else {
        snprintf(out, capacity, "%02lu:%02lu",
            (unsigned long)minutes,
            (unsigned long)remaining);
    }
}

void formatLapTime(int32_t milliseconds, char *out, size_t capacity) {
    if (milliseconds <= 0) {
        copyText(out, capacity, "--:--");
        return;
    }
    const uint32_t value = (uint32_t)milliseconds;
    snprintf(out, capacity, "%lu:%02lu.%lu",
        (unsigned long)(value / 60000U),
        (unsigned long)((value / 1000U) % 60U),
        (unsigned long)((value / 100U) % 10U));
}

void formatAccelerationTime(
    int32_t milliseconds,
    char *out,
    size_t capacity
) {
    if (milliseconds <= 0) {
        copyText(out, capacity, "--");
        return;
    }
    const uint32_t value = (uint32_t)milliseconds;
    snprintf(out, capacity, "%lu.%02lu",
        (unsigned long)(value / 1000U),
        (unsigned long)((value / 10U) % 100U));
}

void formatDistance(
    int32_t meters,
    bool imperial,
    DashboardDataSample &sample
) {
    if (meters < 0) meters = 0;
    if (imperial) {
        const int64_t feet = ((int64_t)meters * 328084 + 50000) / 100000;
        if (feet >= 5280) {
            const int64_t hundredths = (feet * 100 + 2640) / 5280;
            formatFixed((int32_t)hundredths, 2,
                sample.valueText, sizeof(sample.valueText));
            copyText(sample.unit, sizeof(sample.unit), "mi");
            sample.value = (int32_t)hundredths;
            sample.decimalPlaces = 2;
        } else {
            formatFixed((int32_t)feet, 0,
                sample.valueText, sizeof(sample.valueText));
            copyText(sample.unit, sizeof(sample.unit), "ft");
            sample.value = (int32_t)feet;
            sample.decimalPlaces = 0;
        }
    } else if (meters >= 10000) {
        const int32_t hundredths = (meters + 5) / 10;
        formatFixed(hundredths, 2,
            sample.valueText, sizeof(sample.valueText));
        copyText(sample.unit, sizeof(sample.unit), "km");
        sample.value = hundredths;
        sample.decimalPlaces = 2;
    } else {
        formatFixed(meters, 0, sample.valueText, sizeof(sample.valueText));
        copyText(sample.unit, sizeof(sample.unit), "m");
        sample.value = meters;
        sample.decimalPlaces = 0;
    }
}

}  // namespace

const DashboardDataSourceDefinition *DashboardDataSource_definition(
    DashboardDataSource source
) {
    if (source >= DASHBOARD_SOURCE_COUNT ||
        source == DASHBOARD_SOURCE_RESERVED_30) return nullptr;
    const DashboardDataSourceDefinition &definition = DEFINITIONS[source];
    return definition.id == source ? &definition : nullptr;
}

size_t DashboardDataSource_count() {
    return sizeof(DEFINITIONS) / sizeof(DEFINITIONS[0]);
}

const DashboardDataSourceDefinition *DashboardDataSource_definitionAt(
    size_t index
) {
    return index < DashboardDataSource_count() ? &DEFINITIONS[index] : nullptr;
}

const char *DashboardDataSource_availabilityText(
    DashboardDataAvailability value
) {
    switch (value) {
        case DASHBOARD_DATA_AVAILABLE: return "";
        case DASHBOARD_DATA_NO_DATA: return "NO DATA";
        case DASHBOARD_DATA_STALE: return "STALE";
        case DASHBOARD_DATA_NOT_CONFIGURED: return "NOT SET";
        case DASHBOARD_DATA_UNSUPPORTED: return "UNAVAILABLE";
        default: return "NO DATA";
    }
}

bool DashboardDataSource_collect(
    const DashboardDataContext &context,
    DashboardDataSource source,
    uint8_t option,
    DashboardDataSample &sample
) {
    sample = DashboardDataSample();
    const DashboardDataSourceDefinition *definition =
        DashboardDataSource_definition(source);
    const DashboardDataReading *reading = readingFor(context, source, option);
    if (definition == nullptr || reading == nullptr ||
        source == DASHBOARD_SOURCE_NONE) {
        sample.availability = DASHBOARD_DATA_UNSUPPORTED;
        copyText(sample.stateText, sizeof(sample.stateText),
            DashboardDataSource_availabilityText(sample.availability));
        return false;
    }

    sample.availability = availability(*definition, context, *reading);
    if (sample.availability != DASHBOARD_DATA_AVAILABLE) {
        copyText(sample.valueText, sizeof(sample.valueText), "--");
        copyText(sample.stateText, sizeof(sample.stateText),
            DashboardDataSource_availabilityText(sample.availability));
        return true;
    }

    sample.numeric = definition->format != DASHBOARD_DATA_FORMAT_STATUS;
    sample.value = reading->value;
    sample.decimalPlaces = definition->decimalPlaces;
    copyText(sample.unit, sizeof(sample.unit), context.imperialUnits
        ? definition->imperialUnit : definition->metricUnit);
    sample.stateText[0] = '\0';

    switch (definition->format) {
        case DASHBOARD_DATA_FORMAT_STATUS:
            sample.numeric = false;
            copyText(sample.valueText, sizeof(sample.valueText),
                reading->text[0] == '\0' ? "--" : reading->text);
            break;
        case DASHBOARD_DATA_FORMAT_TIMER:
            formatTimer(reading->value,
                sample.valueText, sizeof(sample.valueText));
            break;
        case DASHBOARD_DATA_FORMAT_LAP_TIME:
            formatLapTime(reading->value,
                sample.valueText, sizeof(sample.valueText));
            break;
        case DASHBOARD_DATA_FORMAT_SPEED:
            if (context.imperialUnits) {
                sample.value = (int32_t)(
                    ((int64_t)reading->value * 621371 + 500000) / 1000000
                );
            }
            formatFixed(sample.value, sample.decimalPlaces,
                sample.valueText, sizeof(sample.valueText));
            break;
        case DASHBOARD_DATA_FORMAT_DISTANCE:
            formatDistance(reading->value, context.imperialUnits, sample);
            break;
        case DASHBOARD_DATA_FORMAT_TEMPERATURE:
            if (context.imperialUnits) {
                const int32_t numerator = reading->value * 9;
                sample.value = numerator >= 0
                    ? (numerator + 2) / 5 + 320
                    : -((-numerator + 2) / 5) + 320;
            }
            formatFixed(sample.value, sample.decimalPlaces,
                sample.valueText, sizeof(sample.valueText));
            break;
        case DASHBOARD_DATA_FORMAT_ACCELERATION_TIME:
            formatAccelerationTime(sample.value,
                sample.valueText, sizeof(sample.valueText));
            break;
        case DASHBOARD_DATA_FORMAT_NUMBER:
        default:
            formatFixed(sample.value, sample.decimalPlaces,
                sample.valueText, sizeof(sample.valueText));
            break;
    }
    if (definition->format != DASHBOARD_DATA_FORMAT_STATUS &&
        reading->text[0] != '\0') {
        copyText(sample.stateText, sizeof(sample.stateText), reading->text);
    }
    return true;
}

bool DashboardDataSource_isAvailable(
    const DashboardDataContext &context,
    DashboardDataSource source,
    uint8_t option
) {
    DashboardDataSample sample;
    return DashboardDataSource_collect(context, source, option, sample) &&
        sample.availability == DASHBOARD_DATA_AVAILABLE;
}
