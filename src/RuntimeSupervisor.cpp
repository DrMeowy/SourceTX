#include "RuntimeSupervisor.h"

#include <Arduino.h>
#include <lvgl.h>

#include "Config.h"
#include "Debug.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "ModelManager.h"

namespace {

RuntimeSupervisorSnapshot state;
uint32_t startedMs = 0;
uint32_t lastUpdateMs = 0;
uint32_t unhealthySinceMs = 0;
uint32_t healthySinceMs = 0;
uint32_t lowHeapSinceMs = 0;
uint32_t lastLvglSampleMs = 0;
uint32_t timingWarningUntilMs = 0;
uint32_t deadlineSampleMs = 0;
uint32_t previousDeadlineMisses = 0;

void clearChannelFault() {
    state.channelPipelineFault = false;
    unhealthySinceMs = 0;
    healthySinceMs = 0;
}

}  // namespace

void RuntimeSupervisor_begin() {
    state = RuntimeSupervisorSnapshot();
    startedMs = millis();
    lastUpdateMs = 0;
    unhealthySinceMs = 0;
    healthySinceMs = 0;
    lowHeapSinceMs = 0;
    lastLvglSampleMs = 0;
    timingWarningUntilMs = 0;
    deadlineSampleMs = startedMs;
    previousDeadlineMisses = 0;
    RuntimeSafety_setFaultInhibit(false);
    DEBUG_PRINTLN("[SYSTEM] Runtime safety supervisor ready");
}

void RuntimeSupervisor_update() {
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 100) return;
    lastUpdateMs = now;

    state.freeHeapBytes = ESP.getFreeHeap();
    state.storageFault = !ModelManager_isActiveModelStorageHealthy();
    if (lastLvglSampleMs == 0 || now - lastLvglSampleMs >= 1000) {
        lastLvglSampleMs = now;
        lv_mem_monitor_t memory;
        lv_mem_monitor(&memory);
        state.freeLvglBytes = memory.free_size;
        state.largestLvglBlockBytes = memory.free_biggest_size;
        state.lvglFragmentPercent = memory.frag_pct;
    }

    if (SharedState_getSystemMode() != SYSTEM_MODE_TX) {
        RcChannelState pausedChannels;
        if (SharedState_getRcSnapshot(pausedChannels, 0)) {
            previousDeadlineMisses = pausedChannels.deadlineMissCount;
        }
        deadlineSampleMs = now;
        state.recentDeadlineMisses = 0;
        clearChannelFault();
        state.outputInhibited = state.storageFault;
        RuntimeSafety_setFaultInhibit(state.outputInhibited);
        state.channelTimingWarning = false;
        state.lowMemoryWarning = false;
        lowHeapSinceMs = 0;
        timingWarningUntilMs = 0;
        return;
    }

    RcChannelState channels;
    const bool haveChannels = SharedState_getRcSnapshot(channels, 0);
    state.channelAgeMs = haveChannels
        ? SharedState_rcSnapshotAgeMs(channels)
        : UINT32_MAX;

    const bool configurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    if (haveChannels && configurationInhibit) {
        previousDeadlineMisses = channels.deadlineMissCount;
        deadlineSampleMs = now;
        state.recentDeadlineMisses = 0;
    } else if (haveChannels && now - deadlineSampleMs >= 1000) {
        state.recentDeadlineMisses =
            channels.deadlineMissCount >= previousDeadlineMisses
                ? channels.deadlineMissCount - previousDeadlineMisses
                : channels.deadlineMissCount;
        previousDeadlineMisses = channels.deadlineMissCount;
        deadlineSampleMs = now;
        if (
            state.recentDeadlineMisses >=
            SAFETY_TIMING_MISSES_PER_SECOND
        ) {
            timingWarningUntilMs = now + SAFETY_TIMING_WARNING_HOLD_MS;
        }
    }
    state.channelTimingWarning =
        timingWarningUntilMs != 0 &&
        (int32_t)(timingWarningUntilMs - now) > 0;

    if (!configurationInhibit &&
        now - startedMs >= SAFETY_SUPERVISOR_BOOT_GRACE_MS) {
        const bool healthy =
            haveChannels &&
            channels.lastUpdateMs != 0 &&
            state.channelAgeMs <= SAFETY_CHANNEL_STALE_MS;

        if (!healthy) {
            healthySinceMs = 0;
            if (unhealthySinceMs == 0) unhealthySinceMs = now;
            if (
                now - unhealthySinceMs >=
                SAFETY_CHANNEL_FAULT_CONFIRM_MS
            ) {
                state.channelPipelineFault = true;
            }
        } else {
            unhealthySinceMs = 0;
            if (state.channelPipelineFault) {
                if (healthySinceMs == 0) healthySinceMs = now;
                if (
                    now - healthySinceMs >=
                    SAFETY_CHANNEL_RECOVERY_MS
                ) {
                    clearChannelFault();
                }
            } else {
                healthySinceMs = now;
            }
        }
    }

    state.outputInhibited =
        state.channelPipelineFault || state.storageFault;
    RuntimeSafety_setFaultInhibit(state.outputInhibited);

    const bool memoryLow =
        state.freeHeapBytes < SAFETY_LOW_HEAP_BYTES ||
        state.freeLvglBytes < SAFETY_LOW_LVGL_BYTES ||
        state.largestLvglBlockBytes < SAFETY_LOW_LVGL_BIGGEST_BYTES ||
        state.lvglFragmentPercent >= SAFETY_HIGH_LVGL_FRAGMENT_PERCENT;
    const bool memoryRecovered =
        state.freeHeapBytes >= SAFETY_LOW_HEAP_CLEAR_BYTES &&
        state.freeLvglBytes >= SAFETY_LOW_LVGL_CLEAR_BYTES &&
        state.largestLvglBlockBytes >=
            SAFETY_LOW_LVGL_BIGGEST_CLEAR_BYTES &&
        state.lvglFragmentPercent <= SAFETY_LVGL_FRAGMENT_CLEAR_PERCENT;
    if (memoryLow) {
        if (lowHeapSinceMs == 0) lowHeapSinceMs = now;
        if (now - lowHeapSinceMs >= SAFETY_LOW_HEAP_CONFIRM_MS) {
            state.lowMemoryWarning = true;
        }
    } else if (memoryRecovered) {
        lowHeapSinceMs = 0;
        state.lowMemoryWarning = false;
    }
}

RuntimeSupervisorSnapshot RuntimeSupervisor_snapshot() {
    return state;
}

void RuntimeSupervisor_clearDiagnosticHistory() {
    state.channelTimingWarning = false;
    state.recentDeadlineMisses = 0;
    timingWarningUntilMs = 0;
    deadlineSampleMs = millis();
    previousDeadlineMisses = 0;
}
