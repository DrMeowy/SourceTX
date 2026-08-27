#ifndef CRASH_REPORT_H
#define CRASH_REPORT_H

#include <stdint.h>

#include "Types.h"

constexpr uint8_t CRASH_REPORT_BACKTRACE_MAX = 24;

struct CrashReportSnapshot {
    bool available = false;
    char resetReason[16] = {0};
    char date[20] = {0};
    char time[16] = {0};
    uint32_t previousUptimeMs = 0;
    UiScreen lastScreen = SCREEN_DASHBOARD;
    uint32_t freeHeapBytes = 0;
    uint32_t minimumHeapBytes = 0;
    uint32_t largestInternalBlockBytes = 0;
    uint32_t freeLvglBytes = 0;
    uint32_t largestLvglBlockBytes = 0;
    uint8_t lvglFragmentPercent = 0;
    uint32_t bootCount = 0;
    bool panicContextAvailable = false;
    uint8_t panicCore = 0;
    bool panicBacktraceCorrupt = false;
    bool panicBacktraceContinues = false;
    uint32_t panicPc = 0;
    char panicReason[32] = {0};
    uint8_t panicBacktraceLength = 0;
    uint32_t panicBacktrace[CRASH_REPORT_BACKTRACE_MAX] = {};
};

// Install the panic hook before any subsystem starts. The hook only copies
// CPU context into RTC memory and performs no allocation, logging, or NVS I/O.
void CrashReport_installPanicHandler();

// Copies a valid RTC breadcrumb into NVS after an abnormal reset. Normal boots
// leave the previous abnormal report untouched.
void CrashReport_begin();

// Records a double-buffered RTC breadcrumb. No flash write occurs here.
void CrashReport_update(UiScreen screen);
CrashReportSnapshot CrashReport_snapshot();
bool CrashReport_clear();

#endif
