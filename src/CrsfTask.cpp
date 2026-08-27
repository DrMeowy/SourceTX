#include "CrsfTask.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "Types.h"
#include "SharedState.h"
#include "ModelDefaults.h"
#include "InputManager.h"
#include "ChannelManager.h"
#include "RadioInputMap.h"
#include "RadioInputFilter.h"
#include "CrsfDeviceManager.h"
#include "CrsfCommandManager.h"
#include "CrsfProtocol.h"
#include "CrsfTransportHealth.h"
#include "RuntimeSafety.h"
#include "TransportSafetyFrame.h"

// Internal task handle

static TaskHandle_t crsfTaskHandle = nullptr;

static bool timeReached(uint32_t nowMs, uint32_t deadlineMs) {
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

static bool transmitterModuleSeenSince(uint32_t epochMs) {
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        CrsfDeviceSnapshot device;
        if (
            CrsfDeviceManager_getDevice(index, device) &&
            device.address == CRSF_ADDRESS_CRSF_TRANSMITTER &&
            CrsfTransportHealth_responseAtOrAfter(
                device.lastSeenMs,
                epochMs
            )
        ) {
            return true;
        }
    }
    return false;
}
static void crsfTask(void *pvParameters) {
    (void)pvParameters;

    DEBUG_PRINTLN(
        "[CRSF] Local controls starting; probing transmitter module"
    );
    CrsfProtocol_prepareRuntimeRx();
    uint32_t moduleProbeEpochMs = millis();
    uint32_t nextModuleProbeMs =
        moduleProbeEpochMs + CRSF_MODULE_PROBE_INTERVAL_MS;
    bool moduleDetected = false;
    bool firstSafetyFramePending = true;

    InputSnapshot inputs;
    RadioControlSettings localInputMap;
    if (!SharedState_getRadioControlSettings(
            localInputMap,
            pdMS_TO_TICKS(10)
        )) {
        localInputMap = {};
    }
    InputManager_readRadioInputs(localInputMap, inputs);

    int reportedInputs[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        reportedInputs[slot] = inputs.radioRaw[slot];
    }
    RadioInputFilter_reset();

    uint16_t channels[CRSF_CHANNEL_COUNT];
    uint16_t transmittedChannels[CRSF_CHANNEL_COUNT];

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        channels[i] = CRSF_CHANNEL_MID;
    }

    ModelConfig localModel = ModelDefaults::model();
    uint8_t localModelIndex = 1;
    uint32_t localConfigurationGeneration = 0;
    bool configurationPublicationPaused = false;
    bool systemModePublicationPaused = false;

    if (SharedState_getControlConfiguration(
        localModel,
        localModelIndex,
        localInputMap,
        pdMS_TO_TICKS(10),
        &localConfigurationGeneration
    )) {
        SharedState_acknowledgeControlConfiguration(
            localConfigurationGeneration
        );
    }

    // Discard the one-shot core-1 primer from runtime timing statistics. From this point onward the task
    // publishes local controls continuously while the transmitter module is discovered independently.
    SharedState_resetRcTimingDiagnostics();

    TickType_t lastWakeTime = xTaskGetTickCount();
    const TickType_t frequency = pdMS_TO_TICKS(CRSF_SEND_PERIOD_MS);

    DEBUG_PRINTLN("[CRSF] Task started on core 0");

    for (;;) {
        vTaskDelayUntil(&lastWakeTime, frequency);

        const uint32_t now = millis();
        if (
            moduleDetected &&
            !CrsfTransportHealth_snapshot().moduleAlive
        ) {
            // A reset or unplugged module must not inherit an already-open channel gate. Require a new device-info
            // response before sending any further channel frame.
            moduleDetected = false;
            firstSafetyFramePending = true;
            moduleProbeEpochMs = now;
            nextModuleProbeMs = now + CRSF_MODULE_PROBE_INTERVAL_MS;
            DEBUG_PRINTLN(
                "[CRSF] Transmitter module lost; returning to discovery"
            );
        }

        SystemMode mode = SharedState_getSystemMode();

        // Non-transmit modes inhibit channel frames.
        if (mode != SYSTEM_MODE_TX) {
            if (!systemModePublicationPaused) {
                // Exclude maintenance time from channel deadline diagnostics.
                SharedState_pauseRcTimingDiagnostics();
                systemModePublicationPaused = true;
            }
            // Continue RX polling while output is inhibited.
            CrsfProtocol_pollRx();
            continue;
        }
        systemModePublicationPaused = false;

        const uint32_t publishedGeneration =
            SharedState_controlConfigurationGeneration();
        if (publishedGeneration != localConfigurationGeneration) {
            uint32_t copiedGeneration = 0;
            if (SharedState_getControlConfiguration(
                localModel,
                localModelIndex,
                localInputMap,
                0,
                &copiedGeneration
            )) {
                localConfigurationGeneration = copiedGeneration;
                SharedState_acknowledgeControlConfiguration(
                    copiedGeneration
                );
            }
        }

        // The discovery scanner owns GPIO sampling while configuration is inhibited.
        const bool configurationInhibited =
            RuntimeSafety_snapshot().configurationInhibit;
        if (configurationInhibited) {
            if (!configurationPublicationPaused) {
                SharedState_pauseRcTimingDiagnostics();
                configurationPublicationPaused = true;
            }
            TransportSafetyFrame_build(
                localModel,
                localInputMap,
                transmittedChannels
            );
        } else {
            configurationPublicationPaused = false;

            // Navigation buttons belong to the UI task. Core 0 only samples
            // the radio controls needed to construct the outgoing frame.
            InputManager_readRadioInputs(localInputMap, inputs);

            for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
                reportedInputs[slot] = RadioInputFilter_update(
                    slot,
                    inputs.radioRaw[slot],
                    localInputMap.inputs[slot]
                );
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

            // Publish the local pipeline before applying the external output
            // gate so calibration and live monitors never depend on RF state.
            memcpy(transmittedChannels, channels, sizeof(transmittedChannels));
            if (RuntimeSafety_isTransportInhibitActive()) {
                TransportSafetyFrame_build(
                    localModel,
                    localInputMap,
                    transmittedChannels
                );
            }
        }

        if (!moduleDetected) {
            // Keep this module's input synchronized with the inhibited frame while discovery is in progress.
            TransportSafetyFrame_build(
                localModel,
                localInputMap,
                transmittedChannels
            );
            if (timeReached(now, nextModuleProbeMs)) {
                CrsfProtocol_sendExtendedFrame(
                    CRSF_TYPE_DEVICE_PING,
                    CRSF_ADDRESS_BROADCAST,
                    CRSF_ADDRESS_RADIO_TRANSMITTER,
                    nullptr,
                    0
                );
                nextModuleProbeMs = now + CRSF_MODULE_PROBE_INTERVAL_MS;
            } else {
                CrsfProtocol_sendChannels(transmittedChannels);
            }
            CrsfProtocol_pollRx();
            if (transmitterModuleSeenSince(moduleProbeEpochMs)) {
                moduleDetected = true;
                firstSafetyFramePending = true;
                DEBUG_PRINTLN(
                    "[CRSF] Transmitter module detected; channel gate ready"
                );
            }
            continue;
        }

        if (firstSafetyFramePending) {
            // Send one inhibited frame before output after boot or reconnect.
            TransportSafetyFrame_build(
                localModel,
                localInputMap,
                transmittedChannels
            );
            CrsfProtocol_sendChannels(transmittedChannels);
            firstSafetyFramePending = false;
            CrsfProtocol_pollRx();
            continue;
        }

        CrsfCommandManager_service(now);
        const bool managementFrameSent =
            CrsfDeviceManager_serviceTx(now);
        if (!managementFrameSent) {
            CrsfProtocol_sendChannels(transmittedChannels);
        }
        // This non-blocking drain has time and byte limits. Long multi-chunk ELRS parameters are spread over task
        // passes instead of monopolizing the 4 ms channel-frame loop.
        CrsfProtocol_pollRx();
    }
}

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
