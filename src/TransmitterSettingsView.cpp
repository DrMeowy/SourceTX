#include "TransmitterSettingsView.h"

#include <stdio.h>

#include "CrashReport.h"
#include "SharedState.h"
#include "SystemDiagnostics.h"
#include "AlertCenter.h"
#include "UiManager.h"

namespace {

const char *screenName(UiScreen screen) {
    switch (screen) {
        case SCREEN_DASHBOARD: return "DASHBOARD";
        case SCREEN_MODEL_SELECT: return "MODEL SELECT";
        case SCREEN_SETTINGS_ROOT: return "SETTINGS";
        case SCREEN_SETTINGS_BASIC: return "BASIC";
        case SCREEN_SETTINGS_ADVANCED: return "ADVANCED";
        case SCREEN_SETTINGS_TRANSMITTER: return "TRANSMITTER";
        case SCREEN_SETTINGS_RECEIVER: return "RECEIVER";
        case SCREEN_SETTINGS_MODEL: return "MODEL";
        case SCREEN_SETTINGS_LINK: return "LINK";
        case SCREEN_SETTINGS_RADIO: return "RADIO";
        case SCREEN_SETTINGS_SYSTEM: return "SYSTEM";
        case SCREEN_SETTINGS_TOOLS: return "TOOLS";
        case SCREEN_BASIC_EDIT_ENDPOINTS: return "ENDPOINTS";
        case SCREEN_BASIC_EDIT_TRIM: return "TRIM";
        case SCREEN_BASIC_EDIT_EXPO: return "EXPO";
        case SCREEN_BASIC_INPUT_MAP: return "INPUT MAP";
        case SCREEN_BASIC_INPUT_EDIT: return "INPUT EDIT";
        case SCREEN_BASIC_INPUT_WIZARD_TYPE:
        case SCREEN_BASIC_INPUT_WIZARD_CAPTURE:
            return "CONTROL WIZARD";
        case SCREEN_MODEL_RENAME: return "MODEL RENAME";
        case SCREEN_MODEL_CONFIRM: return "MODEL CONFIRM";
        case SCREEN_CHANNEL_MONITOR: return "CHANNEL MONITOR";
        case SCREEN_SERVO_VIEW: return "SERVO VIEW";
        case SCREEN_TX_THEME_SETTINGS: return "THEME";
        case SCREEN_CRSF_PARAMETERS: return "ELRS PARAMS";
        case SCREEN_TX_UPDATE: return "UPDATE";
        case SCREEN_TX_DIAGNOSTICS: return "DIAGNOSTICS";
        case SCREEN_TX_DEVELOPER_OPTIONS: return "DEVELOPER";
        default: return "OTHER";
    }
}

}  // namespace

void TransmitterSettingsView_showDiagnostics() {
    const SystemDiagnosticsSnapshot diagnostics = SystemDiagnostics_snapshot();
    const SystemMode systemMode = SharedState_getSystemMode();
    const char *channelStatus = systemMode == SYSTEM_MODE_ERROR
        ? "SYSTEM ERROR"
        : systemMode == SYSTEM_MODE_MAINTENANCE
            ? "PAUSED"
            : diagnostics.channelTaskHealthy ? "OK" : "WAIT";
    const char *moduleStatus = systemMode == SYSTEM_MODE_ERROR
        ? "TX BLOCKED"
        : diagnostics.crsfModuleAlive ? "ONLINE" : "WAIT";
    const char *safetyStatus = systemMode == SYSTEM_MODE_ERROR
        ? "ERROR"
        : systemMode == SYSTEM_MODE_MAINTENANCE
            ? "PAUSED"
            : diagnostics.safetyOutputInhibited
                ? "LOCKED"
                : diagnostics.timingWarning ? "TIMING" : "READY";
    static char left[420];
    static char right[420];
    snprintf(
        left,
        sizeof(left),
        "CHANNEL TASK  %s\n"
        "AGE  %lums\n"
        "CORE 0  P3  %uHz\n"
        "MAX GAP  %ums\n"
        "DEADLINE MISS  %lu\n"
        "SAFETY  %s\n"
        "\nMODULE  %s\n"
        "TX  %lu  ERR %lu\n"
        "RX  %lu  CRC %lu\n"
        "LENGTH ERR  %lu\n"
        "UART ERR  %lu  OVF %lu/%lu\n"
        "RX RECOVERY  %lu\n"
        "RX PEAK  %uB",
        channelStatus,
        diagnostics.channelAgeMs == UINT32_MAX ? 0UL :
            (unsigned long)diagnostics.channelAgeMs,
        CRSF_SEND_RATE_HZ,
        diagnostics.maximumChannelGapMs,
        (unsigned long)diagnostics.channelDeadlineMissCount,
        safetyStatus,
        moduleStatus,
        (unsigned long)diagnostics.crsfTxFrames,
        (unsigned long)diagnostics.crsfTxErrors,
        (unsigned long)diagnostics.crsfRxFrames,
        (unsigned long)diagnostics.crsfCrcErrors,
        (unsigned long)diagnostics.crsfLengthErrors,
        (unsigned long)diagnostics.crsfReadErrors,
        (unsigned long)diagnostics.crsfFifoOverflows,
        (unsigned long)diagnostics.crsfBufferOverflows,
        (unsigned long)diagnostics.crsfRecoveryFlushes,
        diagnostics.crsfMaximumBufferedBytes
    );
    snprintf(
        right,
        sizeof(right),
        "HEAP FREE  %luK\n"
        "HEAP MIN  %luK\n"
        "MAX BLOCK  %luK\n"
        "STACK UI/CRSF  %lu/%luB\n"
        "\nLVGL FREE  %luK\n"
        "LVGL BIG  %luK\n"
        "LVGL PEAK  %luK\n"
        "FRAGMENT  %u%%\n"
        "\nRESET  %s\n"
        "BOOT  %lu  UP %lum\n"
        "PANIC/WDT/BROWN  %lu/%lu/%lu",
        (unsigned long)(diagnostics.freeHeapBytes / 1024UL),
        (unsigned long)(diagnostics.minimumFreeHeapBytes / 1024UL),
        (unsigned long)(diagnostics.maximumAllocHeapBytes / 1024UL),
        (unsigned long)diagnostics.uiStackHeadroomBytes,
        (unsigned long)diagnostics.crsfStackHeadroomBytes,
        (unsigned long)(diagnostics.freeLvglBytes / 1024UL),
        (unsigned long)(diagnostics.largestLvglBlockBytes / 1024UL),
        (unsigned long)(diagnostics.maximumLvglUsedBytes / 1024UL),
        (unsigned)diagnostics.lvglFragmentPercent,
        diagnostics.resetReason,
        (unsigned long)diagnostics.bootCount,
        (unsigned long)(diagnostics.uptimeSeconds / 60UL),
        (unsigned long)diagnostics.panicResetCount,
        (unsigned long)diagnostics.watchdogResetCount,
        (unsigned long)diagnostics.brownoutResetCount
    );
    UiManager_showTwoColumnPage(
        "DIAGNOSTICS", "REAL-TIME LINK", left, "MEMORY / RESET", right);
}

void TransmitterSettingsView_showCrashReport() {
    const CrashReportSnapshot report = CrashReport_snapshot();
    const SystemDiagnosticsSnapshot diagnostics = SystemDiagnostics_snapshot();
    static char left[360];
    static char right[360];
    if (!report.available) {
        snprintf(
            left,
            sizeof(left),
            "NO ABNORMAL RESET\nHAS BEEN CAPTURED.\n\n"
            "PANIC AND WATCHDOG\nCONTEXT WILL APPEAR\nHERE AFTER REBOOT."
        );
    } else {
        snprintf(
            left,
            sizeof(left),
            "REASON  %s\n"
            "DATE  %s\n"
            "TIME  %s\n"
            "UPTIME  %lus\n"
            "SCREEN  %s (%u)\n"
            "BOOT  %lu",
            report.resetReason,
            report.date[0] == '\0' ? "UNKNOWN" : report.date,
            report.time[0] == '\0' ? "UNKNOWN" : report.time,
            (unsigned long)(report.previousUptimeMs / 1000UL),
            screenName(report.lastScreen),
            (unsigned)report.lastScreen,
            (unsigned long)report.bootCount
        );
    }
    if (!report.available) {
        snprintf(right, sizeof(right), "WAITING FOR A REPORT");
    } else {
        char panicContext[144];
        if (report.panicContextAvailable) {
            snprintf(
                panicContext,
                sizeof(panicContext),
                "PANIC  %s\n"
                "PANIC CORE  %u\n"
                "PANIC PC  %08lX\n"
                "TRACE  %02u ADDR",
                report.panicReason[0] == '\0'
                    ? "UNKNOWN"
                    : report.panicReason,
                (unsigned)report.panicCore,
                (unsigned long)report.panicPc,
                (unsigned)report.panicBacktraceLength
            );
        } else {
            snprintf(
                panicContext,
                sizeof(panicContext),
                "PANIC CONTEXT  NONE"
            );
        }
        snprintf(
            right,
            sizeof(right),
            "HEAP FREE  %luK\n"
            "HEAP MIN  %luK\n"
            "MAX BLOCK  %luK\n"
            "LVGL FREE  %luK\n"
            "LVGL BIG  %luK\n"
            "FRAGMENT  %u%%\n\n"
            "%s\n\n"
            "TOTAL PANIC  %lu\n"
            "TOTAL WDT  %lu\n"
            "TOTAL BRN  %lu",
            (unsigned long)(report.freeHeapBytes / 1024UL),
            (unsigned long)(report.minimumHeapBytes / 1024UL),
            (unsigned long)(report.largestInternalBlockBytes / 1024UL),
            (unsigned long)(report.freeLvglBytes / 1024UL),
            (unsigned long)(report.largestLvglBlockBytes / 1024UL),
            (unsigned)report.lvglFragmentPercent,
            panicContext,
            (unsigned long)diagnostics.panicResetCount,
            (unsigned long)diagnostics.watchdogResetCount,
            (unsigned long)diagnostics.brownoutResetCount
        );
    }
    UiManager_showTwoColumnPage(
        "CRASH REPORT", "LAST ABNORMAL RESET", left, "LAST MEMORY", right);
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
