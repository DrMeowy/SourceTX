#ifndef DASHBOARD_DATA_SOURCE_REGISTRY_H
#define DASHBOARD_DATA_SOURCE_REGISTRY_H

#include <stddef.h>
#include <stdint.h>

#include "DashboardSchema.h"

enum DashboardDataRequirement : uint8_t {
    DASHBOARD_DATA_REQUIRE_NONE = 0,
    DASHBOARD_DATA_REQUIRE_TELEMETRY = 1U << 0,
    DASHBOARD_DATA_REQUIRE_GPS = 1U << 1,
    DASHBOARD_DATA_REQUIRE_CHANNEL = 1U << 2,
    DASHBOARD_DATA_REQUIRE_MODEL = 1U << 3,
    DASHBOARD_DATA_REQUIRE_TX_BATTERY_SENSOR = 1U << 4
};

enum DashboardDataAvailability : uint8_t {
    DASHBOARD_DATA_AVAILABLE = 0,
    DASHBOARD_DATA_NO_DATA,
    DASHBOARD_DATA_STALE,
    DASHBOARD_DATA_NOT_CONFIGURED,
    DASHBOARD_DATA_UNSUPPORTED
};

enum DashboardDataFormat : uint8_t {
    DASHBOARD_DATA_FORMAT_NUMBER = 0,
    DASHBOARD_DATA_FORMAT_STATUS,
    DASHBOARD_DATA_FORMAT_TIMER,
    DASHBOARD_DATA_FORMAT_LAP_TIME,
    DASHBOARD_DATA_FORMAT_SPEED,
    DASHBOARD_DATA_FORMAT_DISTANCE,
    DASHBOARD_DATA_FORMAT_TEMPERATURE,
    DASHBOARD_DATA_FORMAT_ACCELERATION_TIME
};

struct DashboardDataSourceDefinition {
    DashboardDataSource id = DASHBOARD_SOURCE_NONE;
    const char *label = "";
    const char *metricUnit = "";
    const char *imperialUnit = "";
    int32_t minimum = 0;
    int32_t maximum = 0;
    uint16_t refreshIntervalMs = 1000;
    uint16_t staleTimeoutMs = 0;
    uint8_t decimalPlaces = 0;
    uint8_t requirements = DASHBOARD_DATA_REQUIRE_NONE;
    DashboardDataFormat format = DASHBOARD_DATA_FORMAT_NUMBER;
};

struct DashboardDataReading {
    bool configured = false;
    bool valid = false;
    uint32_t updatedAtMs = 0;
    int32_t value = 0;
    char text[16] = {0};
};

struct DashboardDataContext {
    uint32_t nowMs = 0;
    bool imperialUnits = false;
    DashboardDataReading sources[DASHBOARD_SOURCE_COUNT] = {};
    DashboardDataReading outputChannels[16] = {};
    DashboardDataReading digitalTrims[16] = {};
};

struct DashboardDataSample {
    DashboardDataAvailability availability = DASHBOARD_DATA_NO_DATA;
    bool numeric = false;
    int32_t value = 0;
    uint8_t decimalPlaces = 0;
    char valueText[20] = "--";
    char unit[8] = {0};
    char stateText[16] = "NO DATA";
};

const DashboardDataSourceDefinition *DashboardDataSource_definition(
    DashboardDataSource source
);
size_t DashboardDataSource_count();
const DashboardDataSourceDefinition *DashboardDataSource_definitionAt(
    size_t index
);
const char *DashboardDataSource_availabilityText(
    DashboardDataAvailability availability
);
bool DashboardDataSource_collect(
    const DashboardDataContext &context,
    DashboardDataSource source,
    uint8_t option,
    DashboardDataSample &sample
);
bool DashboardDataSource_isAvailable(
    const DashboardDataContext &context,
    DashboardDataSource source,
    uint8_t option
);

#endif
