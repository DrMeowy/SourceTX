#ifndef CONTROL_ASSIGNMENT_H
#define CONTROL_ASSIGNMENT_H

#include <stddef.h>
#include <stdint.h>

#include "Types.h"

enum ControlAssignmentPurpose : uint8_t {
    CONTROL_ASSIGN_THROTTLE_HOLD = 0,
    CONTROL_ASSIGN_DRIVE_MODE,
    CONTROL_ASSIGN_BRAKE_ABS,
    CONTROL_ASSIGN_MIX_CONDITION,
    CONTROL_ASSIGN_4WS_MODE,
    CONTROL_ASSIGN_DUAL_ESC_BIAS,
    CONTROL_ASSIGN_DUAL_ESC_DIG,
    CONTROL_ASSIGN_IDLE_UP,
    CONTROL_ASSIGN_ENGINE_CUT,
    CONTROL_ASSIGN_WINCH,
    CONTROL_ASSIGN_LIGHTS,
    CONTROL_ASSIGN_CRUISE_CONTROL,
    CONTROL_ASSIGN_TRIM_BUTTON,
    CONTROL_ASSIGN_ANALOG_DIAL,
    CONTROL_ASSIGN_ANY
};

// Required physical-control type for an action.
ControlAssignmentPurpose ControlAssignment_purposeForAction(
    ModelControlAction action
);

bool ControlAssignment_slotEligible(
    int8_t slot,
    ControlAssignmentPurpose purpose
);

// Returns the next eligible mapped control.  NONE (-1) is part of the cycle.
int8_t ControlAssignment_cycle(
    int8_t currentSlot,
    ControlAssignmentPurpose purpose,
    int direction
);

// Formats the assignment using an RF channel when routed, otherwise its transmitter-global GPIO/touch
// identity. Local controls need not consume an RF output channel.
void ControlAssignment_format(
    const ModelConfig &model,
    int8_t slot,
    char *output,
    size_t outputSize
);

// Builds an LVGL newline-separated selector. Option zero is NONE, followed by mapped and eligible controls.
int ControlAssignment_buildOptions(
    const ModelConfig &model,
    ControlAssignmentPurpose purpose,
    int8_t currentSlot,
    char *options,
    size_t optionsSize,
    int *selectedOption
);

// Resolves an option index produced by ControlAssignment_buildOptions() back
// to a radio input slot. Zero and invalid indexes resolve to NONE (-1).
int8_t ControlAssignment_slotForOption(
    const ModelConfig &model,
    ControlAssignmentPurpose purpose,
    int optionIndex
);

#endif
