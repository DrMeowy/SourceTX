#include "CrsfTask.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "Config.h"
#include "Debug.h"
#include "Types.h"
#include "SharedState.h"
#include "InputManager.h"
#include "ChannelManager.h"
#include "RadioInputMap.h"
#include "CrsfDeviceManager.h"
#include "CrsfCommandManager.h"
#include "CrsfProtocol.h"

// ==========================================================
// INTERNAL TASK HANDLE
// ==========================================================

static TaskHandle_t crsfTaskHandle = nullptr;

// ==========================================================
// TASK
// ==========================================================

static void crsfTask(void *pvParameters) {
    (void)pvParameters;

    DEBUG_PRINTF(
        "[CRSF] Waiting %ums for ELRS module boot...\n",
        CRSF_MODULE_BOOT_DELAY_MS
    );
    vTaskDelay(pdMS_TO_TICKS(CRSF_MODULE_BOOT_DELAY_MS));

    InputSnapshot inputs;
    RadioControlSettings localInputMap;
    if (!SharedState_getRadioControlSettings(
            localInputMap,
            pdMS_TO_TICKS(10)
        )) {
        localInputMap = {};
    }
    InputManager_readRadioInputs(localInputMap, inputs);

    float smoothedInputs[RADIO_INPUT_SLOT_COUNT];
    int reportedInputs[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        smoothedInputs[slot] = (float)inputs.radioRaw[slot];
        reportedInputs[slot] = inputs.radioRaw[slot];
    }

    uint16_t channels[CRSF_CHANNEL_COUNT];

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        channels[i] = CRSF_CHANNEL_MID;
    }

    ModelConfig localModel = SharedState_defaultModel();
    uint8_t localModelIndex = 1;

    SharedState_getActiveModel(localModel, localModelIndex, pdMS_TO_TICKS(10));

    uint32_t lastModelRefreshMs = 0;

    TickType_t lastWakeTime = xTaskGetTickCount();
    const TickType_t frequency = pdMS_TO_TICKS(CRSF_SEND_PERIOD_MS);

    DEBUG_PRINTLN("[CRSF] Task started on core 0");

    for (;;) {
        vTaskDelayUntil(&lastWakeTime, frequency);

        SystemMode mode = SharedState_getSystemMode();

        // A non-transmit mode explicitly inhibits channel frames.
        if (mode != SYSTEM_MODE_TX) {
            // RX ownership remains with this task even while output is
            // inhibited. This keeps module/device state current without
            // introducing a second UART reader or weakening the TX gate.
            CrsfProtocol_pollRx();
            continue;
        }

        // Refresh model config at low rate.
        // Do not lock model mutex every 4ms unless needed later.
        uint32_t now = millis();
        if (now - lastModelRefreshMs > 100) {
            lastModelRefreshMs = now;
            SharedState_getActiveModel(localModel, localModelIndex, 0);
            SharedState_getRadioControlSettings(localInputMap, 0);
        }

        // Navigation buttons belong to the UI task. Core 0 only samples the
        // radio controls needed to construct the outgoing channel frame.
        InputManager_readRadioInputs(localInputMap, inputs);

        for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
            if (RadioInputMap_isAnalog(localInputMap.inputs[slot].function)) {
                smoothedInputs[slot] =
                    (STICK_EMA_ALPHA * inputs.radioRaw[slot]) +
                    ((1.0f - STICK_EMA_ALPHA) * smoothedInputs[slot]);

                if (abs((int)smoothedInputs[slot] - reportedInputs[slot]) >=
                    STICK_OUTPUT_HYSTERESIS) {
                    reportedInputs[slot] = (int)smoothedInputs[slot];
                }
            } else {
                smoothedInputs[slot] = (float)inputs.radioRaw[slot];
                reportedInputs[slot] = inputs.radioRaw[slot];
            }
        }

        ChannelManager_buildChannels(
            reportedInputs,
            localInputMap,
            localModel,
            channels
        );

        SharedState_setRcChannels(
            channels,
            inputs.radioRaw,
            reportedInputs,
            0
        );

        CrsfCommandManager_service(now);
        const bool managementFrameSent =
            CrsfDeviceManager_serviceTx(now);
        if (!managementFrameSent) {
            CrsfProtocol_sendChannels(channels);
        }
        // This is a non-blocking, bounded drain (at most one 64-byte CRSF
        // frame). Long multi-chunk ELRS parameters are therefore spread over
        // task passes instead of monopolizing the 4 ms channel-frame loop.
        CrsfProtocol_pollRx();
    }
}

// ==========================================================
// BEGIN
// ==========================================================

bool CrsfTask_begin() {
    BaseType_t result = xTaskCreatePinnedToCore(
        crsfTask,
        "CRSF_Task",
        CRSF_TASK_STACK,
        nullptr,
        CRSF_TASK_PRIORITY,
        &crsfTaskHandle,
        CRSF_TASK_CORE
    );

    if (result != pdPASS) {
        DEBUG_PRINTLN("[CRITICAL] Failed to create CRSF task");
        return false;
    }

    DEBUG_PRINTLN("[SYSTEM] CRSF task created");
    return true;
}
