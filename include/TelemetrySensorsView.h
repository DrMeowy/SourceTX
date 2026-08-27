#ifndef TELEMETRY_SENSORS_VIEW_H
#define TELEMETRY_SENSORS_VIEW_H

#include "Types.h"

static constexpr int UI_TELEMETRY_ALARM_ENABLE_BASE = 9880;

void TelemetrySensorsView_showSensors(
    const TelemetryState &telemetry,
    int selected
);

void TelemetrySensorsView_showAlarms(
    const TransmitterSettings &settings,
    int selected
);

void TelemetrySensorsView_showAlarmValue(
    const TransmitterSettings &settings,
    uint8_t row
);

#endif
