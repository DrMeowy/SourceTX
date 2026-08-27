#include "ControlAssignment.h"

#include <Arduino.h>
#include <stdio.h>

#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"

namespace {

bool eligible(
    RadioInputFunction function,
    ControlAssignmentPurpose purpose
) {
    if (purpose == CONTROL_ASSIGN_ANY) {
        return function != RADIO_INPUT_DISABLED &&
            !RadioInputMap_isSystemAction(function);
    }
    if (purpose == CONTROL_ASSIGN_ANALOG_DIAL ||
        purpose == CONTROL_ASSIGN_DUAL_ESC_BIAS) {
        return function == RADIO_INPUT_ANALOG;
    }
    if (purpose == CONTROL_ASSIGN_TRIM_BUTTON) {
        return function == RADIO_INPUT_BUTTON;
    }
    if (purpose == CONTROL_ASSIGN_WINCH) {
        return function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
            function == RADIO_INPUT_SWITCH_3POS_DIGITAL;
    }
    if (purpose == CONTROL_ASSIGN_DRIVE_MODE ||
        purpose == CONTROL_ASSIGN_4WS_MODE ||
        purpose == CONTROL_ASSIGN_DUAL_ESC_DIG ||
        purpose == CONTROL_ASSIGN_IDLE_UP ||
        purpose == CONTROL_ASSIGN_ENGINE_CUT ||
        purpose == CONTROL_ASSIGN_LIGHTS ||
        purpose == CONTROL_ASSIGN_CRUISE_CONTROL ||
        purpose == CONTROL_ASSIGN_MIX_CONDITION) {
        return function == RADIO_INPUT_BUTTON ||
            function == RADIO_INPUT_SWITCH_2POS ||
            function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
            function == RADIO_INPUT_SWITCH_3POS_DIGITAL;
    }
    return function == RADIO_INPUT_BUTTON ||
        function == RADIO_INPUT_SWITCH_2POS;
}

const char *compactFunctionName(RadioInputFunction function) {
    switch (function) {
        case RADIO_INPUT_BUTTON: return "BUTTON";
        case RADIO_INPUT_SWITCH_2POS: return "2-POS";
        case RADIO_INPUT_SWITCH_3POS_ANALOG: return "3-POS ADC";
        case RADIO_INPUT_SWITCH_3POS_DIGITAL: return "3-POS DIG";
        default: return "CONTROL";
    }
}

int firstOutputChannelForSlot(const ModelConfig &model, uint8_t slot) {
    const ChannelSource source = RadioInputMap_slotToSource(slot);
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (model.channels[channel].source == source) return channel;
    }
    return -1;
}

int buildEligibleSlots(
    const ModelConfig &model,
    const RadioControlSettings &settings,
    ControlAssignmentPurpose purpose,
    int8_t slots[RADIO_INPUT_SLOT_COUNT]
) {
    int count = 0;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (!eligible(settings.inputs[slot].function, purpose)) {
            continue;
        }
        slots[count++] = (int8_t)slot;
    }
    return count;
}

}  // namespace

ControlAssignmentPurpose ControlAssignment_purposeForAction(
    ModelControlAction action
) {
    switch (action) {
        case MODEL_CONTROL_DIGITAL_TRIM_DECREASE:
        case MODEL_CONTROL_DIGITAL_TRIM_INCREASE:
            return CONTROL_ASSIGN_TRIM_BUTTON;
        case MODEL_CONTROL_RATE_DIAL:
        case MODEL_CONTROL_EXPO_DIAL:
        case MODEL_CONTROL_GYRO_GAIN:
        case MODEL_CONTROL_SUBTRIM_DIAL:
        case MODEL_CONTROL_BRAKE_BIAS_DIAL:
        case MODEL_CONTROL_DRAG_BRAKE_DIAL:
        case MODEL_CONTROL_CRUISE_SPEED_DIAL:
        case MODEL_CONTROL_PUNCH_DIAL:
            return CONTROL_ASSIGN_ANALOG_DIAL;
        case MODEL_CONTROL_THROTTLE_HOLD:
            return CONTROL_ASSIGN_THROTTLE_HOLD;
        case MODEL_CONTROL_BRAKE_ABS:
            return CONTROL_ASSIGN_BRAKE_ABS;
        case MODEL_CONTROL_DRIVE_MODE:
            return CONTROL_ASSIGN_DRIVE_MODE;
        case MODEL_CONTROL_4WS_MODE:
            return CONTROL_ASSIGN_4WS_MODE;
        case MODEL_CONTROL_TIMER_1:
        case MODEL_CONTROL_TIMER_2:
            return CONTROL_ASSIGN_MIX_CONDITION;
        case MODEL_CONTROL_NONE:
        default:
            return CONTROL_ASSIGN_ANY;
    }
}

bool ControlAssignment_slotEligible(
    int8_t slot,
    ControlAssignmentPurpose purpose
) {
    if (slot < 0) return true;
    if (slot >= RADIO_INPUT_SLOT_COUNT) return false;
    const RadioControlSettings settings =
        ModelManager_getRadioControlSettings();
    return eligible(settings.inputs[slot].function, purpose);
}

int8_t ControlAssignment_cycle(
    int8_t currentSlot,
    ControlAssignmentPurpose purpose,
    int direction
) {
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex)) {
        model = ModelManager_createDefaultModel(1);
    }
    const RadioControlSettings settings =
        ModelManager_getRadioControlSettings();
    int8_t slots[RADIO_INPUT_SLOT_COUNT];
    const int count = buildEligibleSlots(model, settings, purpose, slots);

    // Index zero represents NONE; eligible controls follow it.
    int currentIndex = 0;
    for (int index = 0; index < count; index++) {
        if (slots[index] == currentSlot) {
            currentIndex = index + 1;
            break;
        }
    }
    int next = currentIndex + (direction >= 0 ? 1 : -1);
    const int optionCount = count + 1;
    if (next < 0) next = optionCount - 1;
    if (next >= optionCount) next = 0;
    return next == 0 ? -1 : slots[next - 1];
}

void ControlAssignment_format(
    const ModelConfig &model,
    int8_t slot,
    char *output,
    size_t outputSize
) {
    if (output == nullptr || outputSize == 0) return;
    if (slot < 0 || slot >= RADIO_INPUT_SLOT_COUNT) {
        snprintf(output, outputSize, "NONE");
        return;
    }
    const RadioControlSettings settings =
        ModelManager_getRadioControlSettings();
    const int channel = firstOutputChannelForSlot(model, (uint8_t)slot);
    if (settings.inputs[slot].function == RADIO_INPUT_DISABLED) {
        snprintf(output, outputSize, "UNAVAILABLE");
        return;
    }
    const RadioInputSlotSettings &input = settings.inputs[slot];
    if (channel >= 0) {
        snprintf(output, outputSize, "CH%02d  %s", channel + 1,
            RadioInputMap_functionName(input.function));
    } else if (input.gpio == RADIO_INPUT_GPIO_TOUCH) {
        snprintf(output, outputSize, "TOUCH %u  %s", slot + 1,
            RadioInputMap_functionName(input.function));
    } else {
        snprintf(output, outputSize, "GPIO%d  %s", input.gpio,
            RadioInputMap_functionName(input.function));
    }
}

int ControlAssignment_buildOptions(
    const ModelConfig &model,
    ControlAssignmentPurpose purpose,
    int8_t currentSlot,
    char *options,
    size_t optionsSize,
    int *selectedOption
) {
    if (selectedOption != nullptr) *selectedOption = 0;
    if (options == nullptr || optionsSize == 0) return 0;

    const RadioControlSettings settings =
        ModelManager_getRadioControlSettings();
    int8_t slots[RADIO_INPUT_SLOT_COUNT];
    const int count = buildEligibleSlots(model, settings, purpose, slots);
    size_t used = (size_t)snprintf(options, optionsSize, "NONE");
    if (used >= optionsSize) used = optionsSize - 1;

    for (int index = 0; index < count; index++) {
        const int8_t slot = slots[index];
        const int channel = firstOutputChannelForSlot(model, (uint8_t)slot);
        const RadioInputSlotSettings &input = settings.inputs[slot];
        char source[18];
        if (input.gpio != RADIO_INPUT_GPIO_TOUCH) {
            snprintf(source, sizeof(source), "GPIO%d", input.gpio);
        } else {
            snprintf(source, sizeof(source), "TOUCH %u", slot + 1);
        }
        const int written = channel >= 0
            ? snprintf(options + used, optionsSize - used,
                "\nCH%02d / %s / %s", channel + 1, source,
                compactFunctionName(input.function))
            : snprintf(options + used, optionsSize - used,
                "\n%s / %s", source, compactFunctionName(input.function));
        if (written < 0 || (size_t)written >= optionsSize - used) {
            options[optionsSize - 1] = '\0';
            break;
        }
        used += (size_t)written;
        if (selectedOption != nullptr && slot == currentSlot) {
            *selectedOption = index + 1;
        }
    }
    return count + 1;
}

int8_t ControlAssignment_slotForOption(
    const ModelConfig &model,
    ControlAssignmentPurpose purpose,
    int optionIndex
) {
    if (optionIndex <= 0) return -1;
    const RadioControlSettings settings =
        ModelManager_getRadioControlSettings();
    int8_t slots[RADIO_INPUT_SLOT_COUNT];
    const int count = buildEligibleSlots(model, settings, purpose, slots);
    const int slotIndex = optionIndex - 1;
    return slotIndex >= 0 && slotIndex < count ? slots[slotIndex] : -1;
}
