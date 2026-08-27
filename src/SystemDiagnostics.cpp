#include "SystemDiagnostics.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lvgl.h>

#include "AlertCenter.h"
#include "BootDiagnostics.h"
#include "CrashReport.h"
#include "CrsfTransportHealth.h"
#include "RuntimeSupervisor.h"
#include "SharedState.h"
#include "StorageHealth.h"

SystemDiagnosticsSnapshot SystemDiagnostics_snapshot() {
    SystemDiagnosticsSnapshot result;
    const uint32_t now = millis();
    result.uptimeSeconds = now / 1000UL;
    result.freeHeapBytes = ESP.getFreeHeap();
    result.minimumFreeHeapBytes = ESP.getMinFreeHeap();
    result.maximumAllocHeapBytes = ESP.getMaxAllocHeap();
    lv_mem_monitor_t lvgl;
    lv_mem_monitor(&lvgl);
    result.freeLvglBytes = lvgl.free_size;
    result.largestLvglBlockBytes = lvgl.free_biggest_size;
    result.maximumLvglUsedBytes = lvgl.max_used;
    result.lvglFragmentPercent = lvgl.frag_pct;
    // ESP-IDF's FreeRTOS port reports this watermark in bytes (standard
    // FreeRTOS reports words), so no StackType_t multiplier belongs here.
    result.uiStackHeadroomBytes = uxTaskGetStackHighWaterMark(nullptr);
    const TaskHandle_t crsfTask = xTaskGetHandle("CRSF_Task");
    if (crsfTask != nullptr) {
        result.crsfStackHeadroomBytes = uxTaskGetStackHighWaterMark(crsfTask);
    }

    RcChannelState channels;
    if (SharedState_getRcSnapshot(channels, 0)) {
        result.channelUpdateCount = channels.updateCount;
        result.maximumChannelGapMs = channels.maxUpdateGapMs;
        result.channelDeadlineMissCount = channels.deadlineMissCount;
        result.channelAgeMs = SharedState_rcSnapshotAgeMs(channels);
        // The CRSF task waits for the module during startup.
        result.channelTaskHealthy =
            channels.lastUpdateMs != 0 && result.channelAgeMs < 100;
    }

    TelemetryState telemetry;
    if (SharedState_getTelemetry(telemetry, 0)) {
        result.telemetryOnline = telemetry.online;
        const uint32_t telemetryNow = millis();
        result.telemetryAgeMs = telemetry.lastUpdateMs == 0
            ? UINT32_MAX
            : telemetryNow - telemetry.lastUpdateMs;
        result.rssi = telemetry.rssi;
        result.linkQuality = telemetry.lq;
        result.txPowerMw = telemetry.txPowerMw;
        result.rfMode = telemetry.rfMode;
        result.receiverVoltageMv = telemetry.receiverBatteryValid
            ? telemetry.receiverVoltageMv
            : 0;
    }
    const CrsfTransportHealthSnapshot crsf =
        CrsfTransportHealth_snapshot();
    result.crsfModuleAlive = crsf.moduleAlive;
    result.crsfTxFrames = crsf.txFrames;
    result.crsfTxErrors = crsf.txErrors;
    result.crsfRxFrames = crsf.validRxFrames;
    result.crsfCrcErrors = crsf.crcErrors;
    result.crsfLengthErrors = crsf.invalidLengths;
    result.crsfReadErrors = crsf.rxReadErrors;
    result.crsfFifoOverflows = crsf.rxFifoOverflows;
    result.crsfBufferOverflows = crsf.rxBufferOverflows;
    result.crsfRecoveryFlushes = crsf.rxRecoveryFlushes;
    result.crsfMaximumBufferedBytes = crsf.maximumBufferedBytes;
    result.crsfReconnects = crsf.moduleReconnects;
    const StorageHealthSnapshot storage = StorageHealth_snapshot();
    result.storageReads = storage.successfulReads;
    result.storageWrites = storage.successfulWrites;
    result.storageValidationFailures = storage.validationFailures;
    result.storageWriteFailures = storage.writeFailures;
    result.storageRecoveries = storage.recoveries;
    const RuntimeSupervisorSnapshot supervisor = RuntimeSupervisor_snapshot();
    result.safetyOutputInhibited = supervisor.outputInhibited;
    result.timingWarning = supervisor.channelTimingWarning;
    result.lowMemoryWarning = supervisor.lowMemoryWarning;
    result.recentDeadlineMisses = supervisor.recentDeadlineMisses;
    const BootDiagnosticsSnapshot boot = BootDiagnostics_snapshot();
    result.resetReason = boot.resetReason;
    result.bootCount = boot.bootCount;
    result.abnormalResetCount = boot.abnormalResetCount;
    result.panicResetCount = boot.panicResetCount;
    result.watchdogResetCount = boot.watchdogResetCount;
    result.brownoutResetCount = boot.brownoutResetCount;
    return result;
}

bool SystemDiagnostics_clearLogs() {
    const bool crashCleared = CrashReport_clear();
    const bool bootHealthCleared = BootDiagnostics_clear();

    AlertCenter_clearHistory();
    CrsfTransportHealth_reset();
    SharedState_clearRcDiagnosticCounters();
    RuntimeSupervisor_clearDiagnosticHistory();
    StorageHealth_reset();

    return crashCleared && bootHealthCleared;
}
