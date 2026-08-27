#ifndef BOOT_DIAGNOSTICS_H
#define BOOT_DIAGNOSTICS_H

#include <stdint.h>

struct BootDiagnosticsSnapshot {
    const char *resetReason = "UNKNOWN";
    uint32_t bootCount = 0;
    uint32_t abnormalResetCount = 0;
    uint32_t panicResetCount = 0;
    uint32_t watchdogResetCount = 0;
    uint32_t brownoutResetCount = 0;
};

void BootDiagnostics_begin();
BootDiagnosticsSnapshot BootDiagnostics_snapshot();
bool BootDiagnostics_clear();

#endif
