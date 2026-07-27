#include "TransmitterSettingsView.h"

#include <stdio.h>

#include "BatterySafety.h"
#include "Config.h"
#include "FirmwareInfo.h"
#include "SystemDiagnostics.h"
#include "AlertCenter.h"
#include "UiManager.h"

namespace {

const UiValueEditorActions VALUE_ACTIONS = {"-", "", "+"};

const char *displayTimeoutName(uint8_t minutes) {
    if (minutes == 0) return "NEVER";
    if (minutes == 1) return "1 MIN";
    if (minutes == 2) return "2 MIN";
    if (minutes == 10) return "10 MIN";
    return "5 MIN";
}

}  // namespace

void TransmitterSettingsView_showBattery(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[4][40];
    static const char *items[4];
    snprintf(labels[0], sizeof(labels[0]), "TYPE  %s",
        BatterySafety_typeName(settings.batteryType));
    snprintf(labels[1], sizeof(labels[1]), "WARNINGS  %s",
        settings.batteryWarningsEnabled ? "ON" : "OFF");
    snprintf(labels[2], sizeof(labels[2]), "LOW  %.2fV / CELL",
        settings.batteryLowMvPerCell / 1000.0f);
    snprintf(labels[3], sizeof(labels[3]), "CRITICAL  %.2fV / CELL",
        settings.batteryCriticalMvPerCell / 1000.0f);
    for (int i = 0; i < 4; i++) items[i] = labels[i];

    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    char subtitle[32];
    if (battery.sensorOk) {
        snprintf(subtitle, sizeof(subtitle), "%.2fV / %uS DETECTED",
            battery.voltage, battery.resolvedCellCount);
    } else {
        snprintf(subtitle, sizeof(subtitle), "SENSOR NOT FOUND");
    }
    UiManager_showMenuList(
        "BATTERY SAFETY",
        subtitle,
        items,
        4,
        selected,
        "AUTO CONVENIENT / 3S SELECT"
    );
}

void TransmitterSettingsView_showValue(
    const TransmitterSettings &settings,
    TransmitterValueKind kind
) {
    char label[28];
    char value[28];
    switch (kind) {
        case TX_VALUE_BATTERY_TYPE:
            snprintf(label, sizeof(label), "BATTERY TYPE");
            snprintf(value, sizeof(value), "%s",
                BatterySafety_typeName(settings.batteryType));
            break;
        case TX_VALUE_WARNINGS_ENABLED:
            snprintf(label, sizeof(label), "BATTERY WARNINGS");
            snprintf(value, sizeof(value), "%s",
                settings.batteryWarningsEnabled ? "ON" : "OFF");
            break;
        case TX_VALUE_LOW_THRESHOLD:
            snprintf(label, sizeof(label), "LOW / CELL");
            snprintf(value, sizeof(value), "%.2fV",
                settings.batteryLowMvPerCell / 1000.0f);
            break;
        case TX_VALUE_CRITICAL_THRESHOLD:
            snprintf(label, sizeof(label), "CRITICAL / CELL");
            snprintf(value, sizeof(value), "%.2fV",
                settings.batteryCriticalMvPerCell / 1000.0f);
            break;
        case TX_VALUE_DISPLAY_BRIGHTNESS:
            snprintf(label, sizeof(label), "BRIGHTNESS");
            snprintf(value, sizeof(value), "%u%%",
                settings.displayBrightnessPercent);
            break;
        case TX_VALUE_DISPLAY_TIMEOUT:
            snprintf(label, sizeof(label), "DISPLAY TIMEOUT");
            snprintf(value, sizeof(value), "%s",
                displayTimeoutName(settings.displayTimeoutMinutes));
            break;
        default:
            snprintf(label, sizeof(label), "VALUE");
            snprintf(value, sizeof(value), "---");
            break;
    }
    const UiValueEditorField field = {label, value, 0, false};
    const bool displayValue =
        kind == TX_VALUE_DISPLAY_BRIGHTNESS ||
        kind == TX_VALUE_DISPLAY_TIMEOUT;
    UiManager_showValueEditor(
        displayValue ? "DISPLAY SETTINGS" : "BATTERY SAFETY",
        "TRANSMITTER",
        &field, 1, 0, VALUE_ACTIONS
    );
}

void TransmitterSettingsView_showDisplay(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[2][40];
    static const char *items[2];
    snprintf(labels[0], sizeof(labels[0]), "BRIGHTNESS  %u%%",
        settings.displayBrightnessPercent);
    snprintf(labels[1], sizeof(labels[1]), "TIMEOUT  %s",
        displayTimeoutName(settings.displayTimeoutMinutes));
    for (int i = 0; i < 2; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "DISPLAY SETTINGS",
        "BACKLIGHT",
        items,
        2,
        selected,
        "FIRST KEY WAKES DISPLAY"
    );
}

void TransmitterSettingsView_showDiagnostics() {
    const SystemDiagnosticsSnapshot diagnostics = SystemDiagnostics_snapshot();
    static char page[700];
    snprintf(
        page,
        sizeof(page),
        "#F7C95C SYSTEM DIAGNOSTICS#\n"
        "CRSF  %s  AGE %lums\n"
        "CORE 0  P3  %uHz\n"
        "MODULE %s  RECON %lu\n"
        "TX %lu  ERR %lu\n"
        "RX %lu  CRC %lu  LEN %lu\n"
        "UART ERR %lu  PEAK %uB\n"
        "RF %ddBm LQ%u PWR%umW M%u\n"
        "RX BAT %.1fV\n"
        "NVS R%lu W%lu REC%lu\n"
        "NVS BAD%lu WERR%lu\n"
        "MAX GAP %ums  MISS %lu\n"
        "SAFETY %s  1S MISS %lu\n"
        "HEAP %luK  MIN %luK\n"
        "MAX BLOCK %luK\n"
        "STACK UI %luB  CRSF %luB\n"
        "LVGL %luK FREE  FRAG %u%%\n"
        "RESET %s  BOOT %lu\n"
        "ABNORMAL %lu  PANIC %lu  WDT %lu  BRN %lu\n"
        "TELEM %s  UP %lum\n"
        "#718099 LEFT BACK#",
        diagnostics.channelTaskHealthy ? "OK" : "WAIT",
        diagnostics.channelAgeMs == UINT32_MAX ? 0UL :
            (unsigned long)diagnostics.channelAgeMs,
        CRSF_SEND_RATE_HZ,
        diagnostics.crsfModuleAlive ? "ONLINE" : "WAIT",
        (unsigned long)diagnostics.crsfReconnects,
        (unsigned long)diagnostics.crsfTxFrames,
        (unsigned long)diagnostics.crsfTxErrors,
        (unsigned long)diagnostics.crsfRxFrames,
        (unsigned long)diagnostics.crsfCrcErrors,
        (unsigned long)diagnostics.crsfLengthErrors,
        (unsigned long)diagnostics.crsfReadErrors,
        diagnostics.crsfMaximumBufferedBytes,
        diagnostics.rssi,
        diagnostics.linkQuality,
        diagnostics.txPowerMw,
        diagnostics.rfMode,
        diagnostics.receiverVoltageMv / 1000.0f,
        (unsigned long)diagnostics.storageReads,
        (unsigned long)diagnostics.storageWrites,
        (unsigned long)diagnostics.storageRecoveries,
        (unsigned long)diagnostics.storageValidationFailures,
        (unsigned long)diagnostics.storageWriteFailures,
        diagnostics.maximumChannelGapMs,
        (unsigned long)diagnostics.channelLockMissCount,
        diagnostics.safetyOutputInhibited ? "LOCKED" :
            (diagnostics.timingWarning ? "TIMING" : "READY"),
        (unsigned long)diagnostics.recentLockMisses,
        (unsigned long)(diagnostics.freeHeapBytes / 1024UL),
        (unsigned long)(diagnostics.minimumFreeHeapBytes / 1024UL),
        (unsigned long)(diagnostics.maximumAllocHeapBytes / 1024UL),
        (unsigned long)diagnostics.uiStackHeadroomBytes,
        (unsigned long)diagnostics.crsfStackHeadroomBytes,
        (unsigned long)(diagnostics.freeLvglBytes / 1024UL),
        (unsigned)diagnostics.lvglFragmentPercent,
        diagnostics.resetReason,
        (unsigned long)diagnostics.bootCount,
        (unsigned long)diagnostics.abnormalResetCount,
        (unsigned long)diagnostics.panicResetCount,
        (unsigned long)diagnostics.watchdogResetCount,
        (unsigned long)diagnostics.brownoutResetCount,
        diagnostics.telemetryOnline ? "ONLINE" : "OFFLINE",
        (unsigned long)(diagnostics.uptimeSeconds / 60UL)
    );
    UiManager_showPage("DIAGNOSTICS", page);
}

void TransmitterSettingsView_showAlertHistory(int selected) {
    static char labels[ALERT_HISTORY_CAPACITY + 1][48];
    static const char *items[ALERT_HISTORY_CAPACITY + 1];
    const uint8_t historyCount = AlertCenter_historyCount();
    int count = 0;

    for (uint8_t index = 0; index < historyCount; index++) {
        AlertHistoryEntry entry;
        if (!AlertCenter_historyEntry(index, entry)) continue;
        const char severity = entry.severity == ALERT_SEVERITY_CRITICAL
            ? 'C'
            : (entry.severity == ALERT_SEVERITY_WARNING ? 'W' : 'I');
        const char *status = entry.active
            ? (entry.acknowledged ? "ACK" : "ACTIVE")
            : "CLEAR";
        const uint32_t minutes = (entry.timestampSeconds / 60UL) % 100UL;
        const uint32_t seconds = entry.timestampSeconds % 60UL;
        snprintf(
            labels[count],
            sizeof(labels[count]),
            "%c %02lu:%02lu %s  %s",
            severity,
            (unsigned long)minutes,
            (unsigned long)seconds,
            entry.title,
            status
        );
        items[count] = labels[count];
        count++;
    }

    if (historyCount == 0) {
        snprintf(labels[0], sizeof(labels[0]), "NO ALERTS THIS SESSION");
        items[0] = labels[0];
        count = 1;
    } else {
        snprintf(labels[count], sizeof(labels[count]), "CLEAR RESOLVED EVENTS");
        items[count] = labels[count];
        count++;
    }

    UiManager_showMenuList(
        "ALERT HISTORY",
        "CURRENT SESSION",
        items,
        count,
        selected,
        "C CRITICAL  W WARNING"
    );
}

void TransmitterSettingsView_showAbout() {
    char page[260];
    snprintf(
        page,
        sizeof(page),
        "#F7C95C %s#\n"
        "FIRMWARE  v%s\n"
        "HARDWARE  %s\n"
        "DISPLAY   ST7796U 480x320\n"
        "LINK      CRSF / ELRS\n"
        "BUILD     %s\n"
        "#718099 LEFT BACK#",
        SOURCETX_PRODUCT_NAME,
        SOURCETX_FIRMWARE_VERSION,
        SOURCETX_HARDWARE_NAME,
        SOURCETX_BUILD_DATE
    );
    UiManager_showPage("ABOUT", page);
}
