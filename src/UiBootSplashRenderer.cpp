#include "UiBootSplashRenderer.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <lvgl.h>

#include "Debug.h"
#include "UiBootSplashView.h"

namespace {

constexpr uint32_t FRAME_PERIOD_MS = 16;
constexpr uint32_t STOP_TIMEOUT_MS = 500;
constexpr uint32_t REVEAL_GUARD_MS = 100;
constexpr uint32_t TASK_STACK_BYTES = 4096;
constexpr UBaseType_t TASK_PRIORITY = 2;
constexpr BaseType_t TASK_CORE = 1;

TaskHandle_t renderTask = nullptr;
SemaphoreHandle_t stoppedSignal = nullptr;
volatile bool stopRequested = false;
volatile bool running = false;

void renderLoop(void *) {
    running = true;
    TickType_t lastWake = xTaskGetTickCount();
    while (!stopRequested) {
        // No other task mutates LVGL while this renderer is running. setup()
        // only initializes peripherals until finishAndStop() has joined us.
        lv_timer_handler();
        lv_refr_now(nullptr);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(FRAME_PERIOD_MS));
    }
    running = false;
    renderTask = nullptr;
    if (stoppedSignal != nullptr) xSemaphoreGive(stoppedSignal);
    vTaskDelete(nullptr);
}

}  // namespace

bool UiBootSplashRenderer_begin() {
    if (renderTask != nullptr || running) return true;
    if (!UiBootSplashView_isVisible()) return false;
    if (stoppedSignal == nullptr) {
        stoppedSignal = xSemaphoreCreateBinary();
        if (stoppedSignal == nullptr) {
            DEBUG_PRINTLN("[BOOT] Splash renderer semaphore allocation failed");
            return false;
        }
    }
    // Discard a stale completion signal from an earlier guarded restart.
    xSemaphoreTake(stoppedSignal, 0);
    stopRequested = false;
    const BaseType_t created = xTaskCreatePinnedToCore(
        renderLoop,
        "Splash_Render",
        TASK_STACK_BYTES,
        nullptr,
        TASK_PRIORITY,
        &renderTask,
        TASK_CORE
    );
    if (created != pdPASS) {
        renderTask = nullptr;
        DEBUG_PRINTLN("[BOOT] Splash renderer task allocation failed");
        return false;
    }
    DEBUG_PRINTF(
        "[BOOT] Smooth splash renderer started (%lums animation)\n",
        (unsigned long)UiBootSplashView_animationDurationMs());
    return true;
}

void UiBootSplashRenderer_finishAndStop() {
    if (renderTask == nullptr && !running) return;

    // If peripheral initialization completed unusually quickly, spend only
    // the remaining reveal time here. Normally this loop is already complete.
    const uint32_t deadline = millis() +
        UiBootSplashView_animationDurationMs() + REVEAL_GUARD_MS;
    while (!UiBootSplashView_animationComplete() &&
        (int32_t)(millis() - deadline) < 0) {
        delay(1);
    }

    stopRequested = true;
    TaskHandle_t task = renderTask;
    if (task != nullptr) xTaskNotifyGive(task);
    if (stoppedSignal == nullptr ||
        xSemaphoreTake(stoppedSignal, pdMS_TO_TICKS(STOP_TIMEOUT_MS)) !=
            pdTRUE) {
        // Do not continue into concurrent LVGL construction. A timeout here
        // indicates a display flush that did not return and is unsafe to mask.
        DEBUG_PRINTLN("[CRITICAL] Splash renderer did not stop cleanly");
        while (running || renderTask != nullptr) delay(1);
    }
    DEBUG_PRINTLN("[BOOT] Smooth splash renderer stopped");
}

bool UiBootSplashRenderer_isRunning() {
    return running || renderTask != nullptr;
}
