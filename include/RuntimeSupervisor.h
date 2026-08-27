#ifndef RUNTIME_SUPERVISOR_H
#define RUNTIME_SUPERVISOR_H

#include <stdint.h>

struct RuntimeSupervisorSnapshot {
    bool channelPipelineFault = false;
    bool channelTimingWarning = false;
    bool lowMemoryWarning = false;
    bool storageFault = false;
    bool outputInhibited = false;
    uint32_t channelAgeMs = 0;
    uint32_t freeHeapBytes = 0;
    uint32_t freeLvglBytes = 0;
    uint32_t largestLvglBlockBytes = 0;
    uint8_t lvglFragmentPercent = 0;
    uint32_t recentDeadlineMisses = 0;
};

void RuntimeSupervisor_begin();
void RuntimeSupervisor_update();
RuntimeSupervisorSnapshot RuntimeSupervisor_snapshot();
void RuntimeSupervisor_clearDiagnosticHistory();

#endif
