#include "SystemDiagnostics.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "BootDiagnostics.h"
#include "SharedState.h"
#include "RuntimeSupervisor.h"
#include "CrsfTransportHealth.h"
#include "StorageHealth.h"

SystemDiagnosticsSnapshot SystemDiagnostics_snapshot() {
    SystemDiagnosticsSnapshot result;
    const uint32_t now = millis();
    result.uptimeSeconds = now / 1000UL;
    result.freeHeapBytes = ESP.getFreeHeap();
    result.minimumFreeHeapBytes = ESP.getMinFreeHeap();
    result.maximumAllocHeapBytes = ESP.getMaxAllocHeap();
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
        result.channelLockMissCount = channels.lockMissCount;
        result.channelAgeMs = channels.lastUpdateMs == 0
            ? UINT32_MAX
            : now - channels.lastUpdateMs;
        // The CRSF task deliberately waits for the module during startup.
        result.channelTaskHealthy =
            channels.lastUpdateMs != 0 && result.channelAgeMs < 100;
    }

    TelemetryState telemetry;
    if (SharedState_getTelemetry(telemetry, 0)) {
        result.telemetryOnline = telemetry.online;
        result.telemetryAgeMs = telemetry.lastUpdateMs == 0
            ? UINT32_MAX
            : now - telemetry.lastUpdateMs;
        result.rssi = telemetry.rssi;
        result.linkQuality = telemetry.lq;
        result.txPowerMw = telemetry.txPowerMw;
        result.rfMode = telemetry.rfMode;
        result.receiverVoltageMv = telemetry.receiverVoltageMv;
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
    result.freeLvglBytes = supervisor.freeLvglBytes;
    result.lvglFragmentPercent = supervisor.lvglFragmentPercent;
    result.recentLockMisses = supervisor.recentLockMisses;
    const BootDiagnosticsSnapshot boot = BootDiagnostics_snapshot();
    result.resetReason = boot.resetReason;
    result.bootCount = boot.bootCount;
    result.abnormalResetCount = boot.abnormalResetCount;
    result.panicResetCount = boot.panicResetCount;
    result.watchdogResetCount = boot.watchdogResetCount;
    result.brownoutResetCount = boot.brownoutResetCount;
    return result;
}
