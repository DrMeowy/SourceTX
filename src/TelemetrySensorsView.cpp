#include "TelemetrySensorsView.h"

#include <stdio.h>
#include <string.h>

#include "UiManager.h"
#include "TelemetryUnits.h"

void TelemetrySensorsView_showSensors(
    const TelemetryState &telemetry,
    int selected
) {
    static char labels[8][48];
    static const char *items[8];

    // 0: Rx Voltage
    if (telemetry.receiverBatteryValid && telemetry.receiverVoltageMv > 0) {
        snprintf(labels[0], sizeof(labels[0]), "RX VOLTAGE  %.2fV",
            (float)telemetry.receiverVoltageMv / 1000.0f);
    } else {
        snprintf(labels[0], sizeof(labels[0]), "RX VOLTAGE  OFFLINE");
    }

    // 1: Pack Current
    if (telemetry.receiverBatteryValid && telemetry.receiverCurrentMa > 0) {
        snprintf(labels[1], sizeof(labels[1]), "PACK CURRENT  %.1fA",
            (float)telemetry.receiverCurrentMa / 1000.0f);
    } else {
        snprintf(labels[1], sizeof(labels[1]), "PACK CURRENT  OFFLINE");
    }

    // 2: Temperature (the standard CRSF frame may come from an ESC or another
    // external sensor; transmitter/receiver internal sources are filtered).
    if (telemetry.temperatureSeen) {
        char temperature[20];
        TelemetryUnits::formatTemperature(
            telemetry.temperatureDeciC, temperature, sizeof(temperature));
        snprintf(labels[2], sizeof(labels[2]), "TEMPERATURE  %s", temperature);
    } else {
        snprintf(labels[2], sizeof(labels[2]), "TEMPERATURE  OFFLINE");
    }

    // 3: Motor RPM
    if (telemetry.rpmSeen && telemetry.motorRpm > 0) {
        snprintf(labels[3], sizeof(labels[3]), "MOTOR RPM  %lu RPM",
            (unsigned long)telemetry.motorRpm);
    } else {
        snprintf(labels[3], sizeof(labels[3]), "MOTOR RPM  OFFLINE");
    }

    // 4: GPS Speed
    if (telemetry.gpsSeen && telemetry.satellites >= 4) {
        snprintf(labels[4], sizeof(labels[4]), "GPS SPEED  %.1f %s",
            TelemetryUnits::speed(telemetry.groundSpeedDeciKph),
            TelemetryUnits::speedUnit());
    } else {
        snprintf(labels[4], sizeof(labels[4]), "GPS SPEED  NO FIX");
    }

    // 5: GPS Altitude
    if (telemetry.gpsSeen && telemetry.satellites >= 4) {
        snprintf(labels[5], sizeof(labels[5]), "ALTITUDE  %.0f %s",
            TelemetryUnits::altitude(telemetry.altitudeM),
            TelemetryUnits::altitudeUnit());
    } else {
        snprintf(labels[5], sizeof(labels[5]), "ALTITUDE  NO FIX");
    }

    // 6: Link Quality & RSSI
    if (telemetry.online) {
        snprintf(labels[6], sizeof(labels[6]), "LINK LQ  %u%% (%d dBm)",
            (unsigned)telemetry.lq, (int)telemetry.rssi);
    } else {
        snprintf(labels[6], sizeof(labels[6]), "LINK LQ  OFFLINE");
    }

    // 7: Flight Mode / Arm Status
    if (telemetry.flightModeSeen && telemetry.flightMode[0] != '\0') {
        snprintf(labels[7], sizeof(labels[7]), "VEHICLE MODE  %s",
            telemetry.flightMode);
    } else {
        snprintf(labels[7], sizeof(labels[7]), "VEHICLE MODE  MANUAL");
    }

    for (int i = 0; i < 8; i++) items[i] = labels[i];

    UiManager_showMenuList(
        "DISCOVERED SENSORS",
        telemetry.online ? "LIVE TELEMETRY" : "WAITING FOR RX",
        items,
        8,
        selected,
        "REAL-TIME CRSF TELEMETRY SENSOR HEALTH & DATA"
    );
}

void TelemetrySensorsView_showAlarms(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[6][48];
    static const char *items[6];
    const TelemetryThresholdSettings &t = settings.telemetryThresholds;

    if (t.temperatureEnabled) {
        snprintf(labels[0], sizeof(labels[0]), "ESC OVERHEAT  %d degC", (int)t.maximumTemperatureC);
    } else {
        snprintf(labels[0], sizeof(labels[0]), "ESC OVERHEAT  OFF");
    }

    if (t.currentEnabled) {
        snprintf(labels[1], sizeof(labels[1]), "OVERCURRENT  %uA", (unsigned)(t.maximumCurrentDeciA / 10));
    } else {
        snprintf(labels[1], sizeof(labels[1]), "OVERCURRENT  OFF");
    }

    if (t.capacityEnabled) {
        snprintf(labels[2], sizeof(labels[2]), "MAX CAPACITY  %u mAh", (unsigned)t.maximumCapacityMah);
    } else {
        snprintf(labels[2], sizeof(labels[2]), "MAX CAPACITY  OFF");
    }

    if (t.rpmEnabled) {
        snprintf(labels[3], sizeof(labels[3]), "MAX RPM  %lu RPM", (unsigned long)t.maximumRpmHundreds * 100UL);
    } else {
        snprintf(labels[3], sizeof(labels[3]), "MAX RPM  OFF");
    }

    if (t.speedEnabled) {
        snprintf(labels[4], sizeof(labels[4]), "MAX SPEED  %u km/h", (unsigned)(t.maximumSpeedDeciKph / 10));
    } else {
        snprintf(labels[4], sizeof(labels[4]), "MAX SPEED  OFF");
    }

    snprintf(labels[5], sizeof(labels[5]), "LQ WARNING  %u%%", (unsigned)settings.telemetryLqWarningPercent);

    for (int i = 0; i < 6; i++) items[i] = labels[i];

    const UiInlineDropdownSpec dropdowns[5] = {
        {0, "OFF\nON", t.temperatureEnabled ? 1 : 0,
            UI_TELEMETRY_ALARM_ENABLE_BASE, 100},
        {1, "OFF\nON", t.currentEnabled ? 1 : 0,
            UI_TELEMETRY_ALARM_ENABLE_BASE + 2, 100},
        {2, "OFF\nON", t.capacityEnabled ? 1 : 0,
            UI_TELEMETRY_ALARM_ENABLE_BASE + 4, 100},
        {3, "OFF\nON", t.rpmEnabled ? 1 : 0,
            UI_TELEMETRY_ALARM_ENABLE_BASE + 6, 100},
        {4, "OFF\nON", t.speedEnabled ? 1 : 0,
            UI_TELEMETRY_ALARM_ENABLE_BASE + 8, 100}
    };

    UiManager_showMenuListWithDropdowns(
        "CUSTOM ALARMS",
        settings.telemetryAlarmsEnabled ? "ACTIVE" : "OFF",
        items,
        6,
        selected,
        "PRESS MID FOR VALUE / RIGHT TO TOGGLE",
        dropdowns,
        5
    );
}

void TelemetrySensorsView_showAlarmValue(
    const TransmitterSettings &settings,
    uint8_t row
) {
    const TelemetryThresholdSettings &t = settings.telemetryThresholds;
    if (row == 0) {
        UiManager_showValueEditor(
            "ESC OVERHEAT",
            "degC",
            t.maximumTemperatureC,
            40,
            130,
            1,
            "TEMP",
            SCREEN_TELEMETRY_ALARMS
        );
    } else if (row == 1) {
        UiManager_showValueEditor(
            "OVERCURRENT",
            "AMPS",
            t.maximumCurrentDeciA / 10,
            10,
            300,
            5,
            "CURRENT",
            SCREEN_TELEMETRY_ALARMS
        );
    } else if (row == 2) {
        UiManager_showValueEditor(
            "MAX CAPACITY",
            "mAh",
            t.maximumCapacityMah,
            500,
            10000,
            100,
            "CAPACITY",
            SCREEN_TELEMETRY_ALARMS
        );
    } else if (row == 3) {
        UiManager_showValueEditor(
            "MAX RPM",
            "x100 RPM",
            t.maximumRpmHundreds,
            10,
            800,
            10,
            "RPM",
            SCREEN_TELEMETRY_ALARMS
        );
    } else if (row == 4) {
        UiManager_showValueEditor(
            "MAX SPEED",
            "km/h",
            t.maximumSpeedDeciKph / 10,
            10,
            250,
            5,
            "SPEED",
            SCREEN_TELEMETRY_ALARMS
        );
    } else if (row == 5) {
        UiManager_showValueEditor(
            "LQ WARNING",
            "%",
            settings.telemetryLqWarningPercent,
            5,
            50,
            5,
            "LINK",
            SCREEN_TELEMETRY_ALARMS
        );
    }
}
