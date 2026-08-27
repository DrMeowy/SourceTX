#ifndef SYSTEM_DIAGNOSTICS_H
#define SYSTEM_DIAGNOSTICS_H

#include <stdint.h>

struct SystemDiagnosticsSnapshot {
    uint32_t uptimeSeconds = 0;
    uint32_t freeHeapBytes = 0;
    uint32_t minimumFreeHeapBytes = 0;
    uint32_t maximumAllocHeapBytes = 0;
    uint32_t uiStackHeadroomBytes = 0;
    uint32_t crsfStackHeadroomBytes = 0;
    uint32_t freeLvglBytes = 0;
    uint32_t largestLvglBlockBytes = 0;
    uint32_t maximumLvglUsedBytes = 0;
    uint8_t lvglFragmentPercent = 0;
    uint32_t channelUpdateCount = 0;
    uint32_t channelAgeMs = 0;
    uint16_t maximumChannelGapMs = 0;
    uint32_t channelDeadlineMissCount = 0;
    bool channelTaskHealthy = false;
    bool telemetryOnline = false;
    uint32_t telemetryAgeMs = 0;
    bool safetyOutputInhibited = false;
    bool timingWarning = false;
    bool lowMemoryWarning = false;
    uint32_t recentDeadlineMisses = 0;
    bool crsfModuleAlive = false;
    uint32_t crsfTxFrames = 0;
    uint32_t crsfTxErrors = 0;
    uint32_t crsfRxFrames = 0;
    uint32_t crsfCrcErrors = 0;
    uint32_t crsfLengthErrors = 0;
    uint32_t crsfReadErrors = 0;
    uint32_t crsfFifoOverflows = 0;
    uint32_t crsfBufferOverflows = 0;
    uint32_t crsfRecoveryFlushes = 0;
    uint16_t crsfMaximumBufferedBytes = 0;
    uint32_t crsfReconnects = 0;
    int8_t rssi = 0;
    uint8_t linkQuality = 0;
    uint16_t txPowerMw = 0;
    uint8_t rfMode = 0;
    uint32_t receiverVoltageMv = 0;
    uint32_t storageReads = 0;
    uint32_t storageWrites = 0;
    uint32_t storageValidationFailures = 0;
    uint32_t storageWriteFailures = 0;
    uint32_t storageRecoveries = 0;
    const char *resetReason = "UNKNOWN";
    uint32_t bootCount = 0;
    uint32_t abnormalResetCount = 0;
    uint32_t panicResetCount = 0;
    uint32_t watchdogResetCount = 0;
    uint32_t brownoutResetCount = 0;
};

SystemDiagnosticsSnapshot SystemDiagnostics_snapshot();
bool SystemDiagnostics_clearLogs();

#endif
