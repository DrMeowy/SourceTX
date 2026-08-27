#include "DebugPerformanceMonitor.h"

#if DEBUG_ENABLED

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <lvgl.h>
#include <stdio.h>

#include "RuntimeSupervisor.h"
#include "DisplayConfig.h"
#include "UiTheme.h"

namespace {

constexpr uint32_t SAMPLE_PERIOD_MS = 500;
constexpr int OVERLAY_WIDTH = 378;
constexpr int OVERLAY_HEIGHT = 70;

lv_obj_t *overlay = nullptr;
lv_obj_t *valueLabel = nullptr;
char overlayText[220] = {0};
bool enabled = false;
uint32_t lastSampleMs = 0;
uint32_t lastCpuSampleUs = 0;
configRUN_TIME_COUNTER_TYPE lastIdleRuntime[2] = {0, 0};
uint8_t cpuUsage[2] = {0, 0};

uint32_t lastLoopUs = 0;
uint64_t loopTotalUs = 0;
uint32_t loopPeakUs = 0;
uint32_t loopSamples = 0;

void resetSamplingWindow() {
    lastSampleMs = millis();
    lastCpuSampleUs = micros();
    lastIdleRuntime[0] = ulTaskGetIdleRunTimeCounterForCore(0);
    lastIdleRuntime[1] = ulTaskGetIdleRunTimeCounterForCore(1);
    lastLoopUs = 0;
    loopTotalUs = 0;
    loopPeakUs = 0;
    loopSamples = 0;
}

void ensureOverlay() {
    if (overlay != nullptr) return;

    overlay = lv_obj_create(lv_layer_top());
    const int overlayWidth = DisplayConfig_width() - 16 < OVERLAY_WIDTH
        ? DisplayConfig_width() - 16 : OVERLAY_WIDTH;
    lv_obj_set_size(overlay, overlayWidth, OVERLAY_HEIGHT);
    lv_obj_align(overlay, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(overlay, UiTheme::cardRadius(), 0);
    lv_obj_set_style_pad_all(overlay, 6, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x08090A), 0);
    // The profiler must not materially change the workload it measures. A translucent overlay forces LVGL to
    // blend the moving settings list underneath it on every scroll frame; an opaque card avoids that cost.
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(overlay, 1, 0);
    lv_obj_set_style_border_color(overlay, UiTheme::accent(), 0);

    valueLabel = lv_label_create(overlay);
    lv_obj_set_width(valueLabel, overlayWidth - 14);
    lv_obj_center(valueLabel);
    lv_obj_clear_flag(valueLabel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(valueLabel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_align(valueLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(valueLabel, lv_color_hex(0xF2F3F4), 0);
    lv_obj_set_style_text_font(valueLabel, UiTheme::bodyFont(), 0);
    snprintf(
        overlayText,
        sizeof(overlayText),
        "CPU0 --%%   CPU1 --%%   LOOP --/--ms\nSAMPLING..."
    );
    lv_label_set_text_static(valueLabel, overlayText);
}

uint8_t calculateCpuUsage(uint32_t elapsedUs, uint32_t idleUs) {
    if (elapsedUs == 0) return 0;
    if (idleUs >= elapsedUs) return 0;
    const uint32_t busyUs = elapsedUs - idleUs;
    const uint32_t percent = (busyUs * 100UL + elapsedUs / 2UL) / elapsedUs;
    return (uint8_t)(percent > 100UL ? 100UL : percent);
}

void updateCpuSample() {
    const uint32_t nowUs = micros();
    const uint32_t elapsedUs = nowUs - lastCpuSampleUs;
    const configRUN_TIME_COUNTER_TYPE idleNow0 =
        ulTaskGetIdleRunTimeCounterForCore(0);
    const configRUN_TIME_COUNTER_TYPE idleNow1 =
        ulTaskGetIdleRunTimeCounterForCore(1);
    const uint32_t idleDelta0 = (uint32_t)(idleNow0 - lastIdleRuntime[0]);
    const uint32_t idleDelta1 = (uint32_t)(idleNow1 - lastIdleRuntime[1]);

    cpuUsage[0] = calculateCpuUsage(elapsedUs, idleDelta0);
    cpuUsage[1] = calculateCpuUsage(elapsedUs, idleDelta1);
    lastCpuSampleUs = nowUs;
    lastIdleRuntime[0] = idleNow0;
    lastIdleRuntime[1] = idleNow1;
}

void updateText() {
    const uint32_t averageLoopUs = loopSamples > 0
        ? (uint32_t)(loopTotalUs / loopSamples)
        : 0;
    const uint32_t heapTotal = ESP.getHeapSize();
    const uint32_t heapFree = ESP.getFreeHeap();
    const uint8_t heapUsedPercent = heapTotal > 0
        ? (uint8_t)(((heapTotal - heapFree) * 100UL) / heapTotal)
        : 0;
    const uint32_t internalFree = heap_caps_get_free_size(
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
    );

    lv_mem_monitor_t lvglMemory;
    lv_mem_monitor(&lvglMemory);
    const RuntimeSupervisorSnapshot runtime = RuntimeSupervisor_snapshot();

    snprintf(
        overlayText,
        sizeof(overlayText),
        "CPU0 %u%%   CPU1 %u%%   LOOP %lu.%lu/%lu.%lums\n"
        "HEAP %u%%  FREE %luK  MIN %luK  INT %luK\n"
        "LV %u%% F%u  FREE %luK BIG %luK  MISS %lu",
        cpuUsage[0],
        cpuUsage[1],
        (unsigned long)(averageLoopUs / 1000UL),
        (unsigned long)((averageLoopUs % 1000UL) / 100UL),
        (unsigned long)(loopPeakUs / 1000UL),
        (unsigned long)((loopPeakUs % 1000UL) / 100UL),
        heapUsedPercent,
        (unsigned long)(heapFree / 1024UL),
        (unsigned long)(ESP.getMinFreeHeap() / 1024UL),
        (unsigned long)(internalFree / 1024UL),
        lvglMemory.used_pct,
        lvglMemory.frag_pct,
        (unsigned long)(lvglMemory.free_size / 1024UL),
        (unsigned long)(lvglMemory.free_biggest_size / 1024UL),
        (unsigned long)runtime.recentDeadlineMisses
    );
    // The backing storage is permanent. Reusing it avoids a label-text
    // allocation every 500 ms while the profiler is observing the UI.
    lv_label_set_text_static(valueLabel, overlayText);

    loopTotalUs = 0;
    loopPeakUs = 0;
    loopSamples = 0;
}

}  // namespace

void DebugPerformanceMonitor_begin() {
    enabled = false;
    overlay = nullptr;
    valueLabel = nullptr;
    resetSamplingWindow();
}

void DebugPerformanceMonitor_noteLoop() {
    if (!enabled) return;
    const uint32_t nowUs = micros();
    if (lastLoopUs != 0) {
        const uint32_t elapsedUs = nowUs - lastLoopUs;
        loopTotalUs += elapsedUs;
        loopSamples++;
        if (elapsedUs > loopPeakUs) loopPeakUs = elapsedUs;
    }
    lastLoopUs = nowUs;
}

void DebugPerformanceMonitor_update() {
    if (!enabled) return;

    ensureOverlay();
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_HIDDEN);

    const uint32_t now = millis();
    if (now - lastSampleMs < SAMPLE_PERIOD_MS) return;
    lastSampleMs = now;
    lv_obj_set_style_border_color(overlay, UiTheme::accent(), 0);
    updateCpuSample();
    updateText();
}

void DebugPerformanceMonitor_setEnabled(bool shouldEnable) {
    if (enabled == shouldEnable) return;
    enabled = shouldEnable;
    if (enabled) resetSamplingWindow();
    else if (overlay != nullptr) lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
}

void DebugPerformanceMonitor_toggle() {
    DebugPerformanceMonitor_setEnabled(!enabled);
}

bool DebugPerformanceMonitor_isEnabled() {
    return enabled;
}

#endif
