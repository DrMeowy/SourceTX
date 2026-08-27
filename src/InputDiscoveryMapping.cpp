#include "InputDiscoveryMapping.h"

#include <stdio.h>

#include "ModelInputReferences.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "StartupPreflight.h"

namespace {

// These transaction copies are too large for the UI task stack.
RadioControlSettings mappingInputsScratch;
ModelConfig mappingModelScratch;

int8_t firstFreeSlot(const RadioControlSettings &settings) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio < 0 && input.function == RADIO_INPUT_DISABLED) {
            return (int8_t)slot;
        }
    }
    return -1;
}

int8_t slotOwningGpio(
    const RadioControlSettings &settings,
    int8_t gpio
) {
    if (gpio < 0) return -1;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio == gpio || input.secondaryGpio == gpio) {
            return (int8_t)slot;
        }
    }
    return -1;
}

bool isDigitalThreePosition(RadioInputFunction function) {
    return RadioInputMap_usesSecondaryGpio(function);
}

bool samePhysicalMapping(
    const RadioInputSlotSettings &input,
    const InputDiscoveryMappingRequest &request
) {
    if (input.function != request.function) return false;
    if (isDigitalThreePosition(request.function)) {
        return
            (input.gpio == request.primaryGpio &&
             input.secondaryGpio == request.secondaryGpio) ||
            (input.gpio == request.secondaryGpio &&
             input.secondaryGpio == request.primaryGpio);
    }
    return input.gpio == request.primaryGpio && input.secondaryGpio < 0;
}

int8_t otherUniqueFunctionSlot(
    const RadioControlSettings &settings,
    RadioInputFunction function,
    int8_t selectedSlot
) {
    if (function != RADIO_INPUT_STEERING &&
        function != RADIO_INPUT_THROTTLE &&
        function != RADIO_INPUT_ARM_SWITCH) return -1;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (slot != selectedSlot && settings.inputs[slot].function == function) {
            return (int8_t)slot;
        }
    }
    return -1;
}

void writeStatus(
    char *status,
    size_t statusSize,
    const char *text
) {
    if (status == nullptr || statusSize == 0) return;
    snprintf(status, statusSize, "%s", text);
}

}  // namespace

InputDiscoveryMappingResult InputDiscoveryMapping_commit(
    RadioControlSettings &inputs,
    ModelConfig &model,
    const InputDiscoveryMappingRequest &request,
    char *status,
    size_t statusSize
) {
    if (request.targetChannel >= CRSF_CHANNEL_COUNT) {
        writeStatus(status, statusSize, "INVALID MODEL CHANNEL");
        return INPUT_MAPPING_BLOCKED;
    }
    const int8_t primaryOwner = slotOwningGpio(
        inputs,
        request.primaryGpio
    );
    const int8_t secondaryOwner = slotOwningGpio(
        inputs,
        request.secondaryGpio
    );
    if (primaryOwner >= 0 && secondaryOwner >= 0 &&
        primaryOwner != secondaryOwner) {
        writeStatus(
            status,
            statusSize,
            "GPIO CONTACTS BELONG TO DIFFERENT INPUTS"
        );
        return INPUT_MAPPING_BLOCKED;
    }

    int8_t slot = primaryOwner >= 0 ? primaryOwner : secondaryOwner;
    if (slot < 0) slot = firstFreeSlot(inputs);
    // A full map may only replace the target channel's current slot.
    if (slot < 0) slot = request.currentSlot;
    if (slot < 0 || request.primaryGpio < 0) {
        writeStatus(status, statusSize, "NO FREE GLOBAL INPUT SLOT");
        return INPUT_MAPPING_BLOCKED;
    }

    if (otherUniqueFunctionSlot(inputs, request.function, slot) >= 0) {
        const char *role = request.function == RADIO_INPUT_STEERING
            ? "STEERING"
            : request.function == RADIO_INPUT_THROTTLE
                ? "THROTTLE"
                : "ARM SWITCH";
        snprintf(status, statusSize, "%s ALREADY USES ANOTHER GPIO", role);
        return INPUT_MAPPING_BLOCKED;
    }

    const RadioInputSlotSettings &existing = inputs.inputs[slot];
    const bool existingConfigured =
        existing.gpio >= 0 && existing.function != RADIO_INPUT_DISABLED;
    const bool reuseExisting =
        existingConfigured && samePhysicalMapping(existing, request);
    if (
        existingConfigured && !reuseExisting &&
        !request.replacementApproved
    ) {
        snprintf(
            status,
            statusSize,
            "GPIO %d IS %s.\nREPLACING THIS GLOBAL INPUT AFFECTS EVERY MODEL.",
            existing.gpio,
            RadioInputMap_functionName(existing.function)
        );
        return INPUT_MAPPING_NEEDS_REPLACEMENT_CONFIRMATION;
    }

    mappingInputsScratch = inputs;
    mappingModelScratch = model;
    if (!reuseExisting) {
        const uint8_t retainedDeadZone =
            mappingInputsScratch.inputs[slot].deadZonePercent;
        RadioInputSlotSettings configured;
        configured.gpio = request.primaryGpio;
        configured.secondaryGpio = isDigitalThreePosition(request.function)
            ? request.secondaryGpio
            : -1;
        configured.function = request.function;
        configured.deadZonePercent = retainedDeadZone;
        if (RadioInputMap_isAnalog(request.function)) {
            configured.minimum = request.captures[0] < request.captures[2]
                ? request.captures[0]
                : request.captures[2];
            configured.center = request.captures[1];
            configured.maximum = request.captures[0] > request.captures[2]
                ? request.captures[0]
                : request.captures[2];
            configured.calibratedInverted =
                request.captures[0] > request.captures[2];
        }
        mappingInputsScratch.inputs[slot] = configured;
    }

    mappingModelScratch.channels[request.targetChannel].source =
        RadioInputMap_slotToSource((uint8_t)slot);
    const bool committed = reuseExisting
        ? ModelManager_commitActiveModel(
            request.modelIndex,
            mappingModelScratch,
            ACTIVE_MODEL_COMMIT_LIVE_TUNING
        )
        : ModelManager_commitControlConfiguration(
            request.modelIndex,
            mappingModelScratch,
            mappingInputsScratch
        );
    if (!committed) {
        writeStatus(status, statusSize, "SAVE FAILED - CONFIG RESTORED");
        return INPUT_MAPPING_BLOCKED;
    }

    inputs = ModelManager_getRadioControlSettings();
    uint8_t publishedIndex = request.modelIndex;
    SharedState_getActiveModel(model, publishedIndex, 0);
    writeStatus(
        status,
        statusSize,
        reuseExisting
            ? "EXISTING GLOBAL INPUT REUSED"
            : "GLOBAL INPUT SAVED"
    );
    return INPUT_MAPPING_SAVED;
}
