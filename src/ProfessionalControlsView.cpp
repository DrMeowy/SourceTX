#include "ProfessionalControlsView.h"

#include <stdio.h>

#include "ControlAssignment.h"
#include "UiManager.h"
#include "UiMenuView.h"
#include "UiValueEditorView.h"

namespace {

const char *const ENABLE_OPTIONS = "OFF\nON";

void buildChannelOptions(char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    size_t used = 0;
    out[0] = '\0';
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int written = snprintf(
            out + used, outSize - used, "%sCH%02d",
            channel == 0 ? "" : "\n", channel + 1);
        if (written < 0 || (size_t)written >= outSize - used) break;
        used += (size_t)written;
    }
}

}  // namespace

const char *ProfessionalControlsView_actionName(ModelControlAction action) {
    switch (action) {
        case MODEL_CONTROL_DIGITAL_TRIM_DECREASE: return "TRIM -";
        case MODEL_CONTROL_DIGITAL_TRIM_INCREASE: return "TRIM +";
        case MODEL_CONTROL_RATE_DIAL: return "RATE DIAL";
        case MODEL_CONTROL_EXPO_DIAL: return "EXPO DIAL";
        case MODEL_CONTROL_THROTTLE_HOLD: return "THROTTLE HOLD";
        case MODEL_CONTROL_BRAKE_ABS: return "BRAKE ABS";
        case MODEL_CONTROL_DRIVE_MODE: return "DRIVE MODE";
        case MODEL_CONTROL_4WS_MODE: return "4WS MODE";
        case MODEL_CONTROL_GYRO_GAIN: return "GYRO GAIN";
        case MODEL_CONTROL_TIMER_1: return "TIMER 1";
        case MODEL_CONTROL_TIMER_2: return "TIMER 2";
        case MODEL_CONTROL_SUBTRIM_DIAL: return "SUBTRIM DIAL";
        case MODEL_CONTROL_BRAKE_BIAS_DIAL: return "BRAKE BIAS DIAL";
        case MODEL_CONTROL_DRAG_BRAKE_DIAL: return "DRAG BRAKE DIAL";
        case MODEL_CONTROL_CRUISE_SPEED_DIAL: return "CRUISE SPEED DIAL";
        case MODEL_CONTROL_PUNCH_DIAL: return "PUNCH DIAL";
        case MODEL_CONTROL_NONE:
        default: return "UNASSIGNED";
    }
}

void ProfessionalControlsView_showAssignments(
    const ModelConfig &model,
    int selected
) {
    static char labels[MODEL_CONTROL_ASSIGNMENT_COUNT][48];
    static const char *items[MODEL_CONTROL_ASSIGNMENT_COUNT];
    for (int index = 0; index < MODEL_CONTROL_ASSIGNMENT_COUNT; index++) {
        const ModelControlAssignment &assignment =
            model.controlAssignments[index];
        char control[24];
        ControlAssignment_format(
            model, assignment.inputSlot, control, sizeof(control));
        snprintf(labels[index], sizeof(labels[index]), "A%02d  %-14s  %s",
            index + 1,
            ProfessionalControlsView_actionName(assignment.action),
            control);
        items[index] = labels[index];
    }
    UiManager_showMenuList(
        "CONTROL ASSIGNMENTS", "MODEL / LIVE CONTROLS",
        items, MODEL_CONTROL_ASSIGNMENT_COUNT, selected,
        "ASSIGN BUTTONS, SWITCHES OR DIALS TO MODEL FUNCTIONS");
}

void ProfessionalControlsView_showAssignmentEdit(
    const ModelConfig &model,
    uint8_t assignmentIndex,
    int selected
) {
    const ModelControlAssignment &assignment =
        model.controlAssignments[assignmentIndex];
    static char labels[5][48];
    static const char *items[5];
    char control[24];
    ControlAssignment_format(
        model, assignment.inputSlot, control, sizeof(control));
    snprintf(labels[0], sizeof(labels[0]), "ACTION  %s",
        ProfessionalControlsView_actionName(assignment.action));
    snprintf(labels[1], sizeof(labels[1]), "CONTROL  %s", control);
    snprintf(labels[2], sizeof(labels[2]), "TARGET  CH%02u",
        assignment.targetChannel + 1);
    snprintf(labels[3], sizeof(labels[3]), "STEP  %u%%",
        assignment.stepPercent);
    snprintf(labels[4], sizeof(labels[4]), "DIRECTION  %s",
        assignment.reversed ? "REVERSED" : "NORMAL");
    for (int row = 0; row < 5; row++) items[row] = labels[row];

    static char actionOptions[256];
    if (actionOptions[0] == '\0') {
        size_t used = 0;
        for (int action = 0; action < MODEL_CONTROL_ACTION_COUNT; action++) {
            const int written = snprintf(
                actionOptions + used, sizeof(actionOptions) - used,
                "%s%s", action == 0 ? "" : "\n",
                ProfessionalControlsView_actionName(
                    (ModelControlAction)action));
            if (written < 0 ||
                (size_t)written >= sizeof(actionOptions) - used) break;
            used += (size_t)written;
        }
    }
    static char controlOptions[640];
    int selectedControl = 0;
    const ControlAssignmentPurpose purpose =
        ControlAssignment_purposeForAction(assignment.action);
    ControlAssignment_buildOptions(
        model, purpose, assignment.inputSlot,
        controlOptions, sizeof(controlOptions), &selectedControl);
    static char channelOptions[128];
    if (channelOptions[0] == '\0') {
        buildChannelOptions(channelOptions, sizeof(channelOptions));
    }
    static const char *stepOptions = "1%\n2%\n5%\n10%\n20%";
    int stepSelection = 0;
    if (assignment.stepPercent >= 20) stepSelection = 4;
    else if (assignment.stepPercent >= 10) stepSelection = 3;
    else if (assignment.stepPercent >= 5) stepSelection = 2;
    else if (assignment.stepPercent >= 2) stepSelection = 1;
    const UiInlineDropdownSpec dropdowns[] = {
        {0, actionOptions, assignment.action, UI_PRO_ACTION_BASE, 240},
        {1, controlOptions, selectedControl, UI_PRO_CONTROL_BASE, 240},
        {2, channelOptions, assignment.targetChannel, UI_PRO_CHANNEL_BASE, 150},
        {3, stepOptions, stepSelection, UI_PRO_STEP_BASE, 140},
        {4, "NORMAL\nREVERSED", assignment.reversed ? 1 : 0,
            UI_PRO_REVERSE_BASE, 160}
    };
    char subtitle[20];
    snprintf(subtitle, sizeof(subtitle), "ASSIGNMENT %02u",
        assignmentIndex + 1);
    UiManager_showMenuListWithDropdowns(
        "CONTROL ASSIGNMENT", subtitle, items, 5, selected,
        "CHANGES APPLY LIVE AND SAVE WHEN YOU LEAVE",
        dropdowns, 5);
}

void ProfessionalControlsView_showThrottleSpeed(
    const ModelConfig &model,
    int selected
) {
    static char labels[3][44];
    static const char *items[3];
    snprintf(labels[0], sizeof(labels[0]), "THROTTLE SPEED  %s",
        model.throttleSpeed.enabled ? "ON" : "OFF");
    snprintf(labels[1], sizeof(labels[1]), "ACCELERATION  %u%%",
        model.throttleSpeed.accelerationPercent);
    snprintf(labels[2], sizeof(labels[2]), "RETURN / BRAKE  %u%%",
        model.throttleSpeed.returnPercent);
    for (int row = 0; row < 3; row++) items[row] = labels[row];
    const UiInlineDropdownSpec dropdown = {
        0, ENABLE_OPTIONS, model.throttleSpeed.enabled ? 1 : 0,
        UI_PRO_ENABLED_BASE, 130};
    UiManager_showMenuListWithDropdowns(
        "THROTTLE SPEED", "INDEPENDENT RESPONSE", items, 3, selected,
        "100% DIRECT / LOWER VALUES SLOW THE OUTPUT", &dropdown, 1);
}

void ProfessionalControlsView_showGyro(
    const ModelConfig &model,
    int selected
) {
    const GyroGainConfig &gyro = model.gyroGain;
    static char labels[7][44];
    static const char *items[7];
    char control[24];
    ControlAssignment_format(model, gyro.controlSlot, control, sizeof(control));
    snprintf(labels[0], sizeof(labels[0]), "GYRO GAIN  %s",
        gyro.enabled ? "ON" : "OFF");
    snprintf(labels[1], sizeof(labels[1]), "OUTPUT  CH%02u",
        gyro.outputChannel + 1);
    snprintf(labels[2], sizeof(labels[2]), "CONTROL  %s", control);
    snprintf(labels[3], sizeof(labels[3]), "FIXED GAIN  %+d%%", gyro.fixedGainPercent);
    snprintf(labels[4], sizeof(labels[4]), "MINIMUM  %+d%%", gyro.minimumGainPercent);
    snprintf(labels[5], sizeof(labels[5]), "MAXIMUM  %+d%%", gyro.maximumGainPercent);
    snprintf(labels[6], sizeof(labels[6]), "DIRECTION  %s",
        gyro.reversed ? "REVERSED" : "NORMAL");
    for (int row = 0; row < 7; row++) items[row] = labels[row];
    static char channelOptions[128];
    if (channelOptions[0] == '\0') buildChannelOptions(
        channelOptions, sizeof(channelOptions));
    static char controlOptions[640];
    int selectedControl = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_ANALOG_DIAL, gyro.controlSlot,
        controlOptions, sizeof(controlOptions), &selectedControl);
    const UiInlineDropdownSpec dropdowns[] = {
        {0, ENABLE_OPTIONS, gyro.enabled ? 1 : 0, UI_PRO_ENABLED_BASE, 130},
        {1, channelOptions, gyro.outputChannel, UI_PRO_CHANNEL_BASE, 150},
        {2, controlOptions, selectedControl, UI_PRO_CONTROL_BASE, 240},
        {6, "NORMAL\nREVERSED", gyro.reversed ? 1 : 0,
            UI_PRO_REVERSE_BASE, 160}
    };
    UiManager_showMenuListWithDropdowns(
        "GYRO GAIN", "DEDICATED OUTPUT", items, 7, selected,
        "FIXED GAIN OR LIVE ANALOG DIAL", dropdowns, 4);
}

void ProfessionalControlsView_showValue(
    const ModelConfig &model,
    UiScreen returnScreen,
    int row
) {
    char value[20];
    const char *label = "VALUE";
    int meter = 0;
    if (returnScreen == SCREEN_ADV_THROTTLE_SPEED) {
        if (row == 1) {
            label = "ACCELERATION";
            meter = model.throttleSpeed.accelerationPercent;
        } else {
            label = "RETURN / BRAKE";
            meter = model.throttleSpeed.returnPercent;
        }
        snprintf(value, sizeof(value), "%d%%", meter);
    } else {
        const GyroGainConfig &gyro = model.gyroGain;
        if (row == 3) { label = "FIXED GAIN"; meter = gyro.fixedGainPercent; }
        else if (row == 4) { label = "MINIMUM GAIN"; meter = gyro.minimumGainPercent; }
        else { label = "MAXIMUM GAIN"; meter = gyro.maximumGainPercent; }
        snprintf(value, sizeof(value), "%+d%%", meter);
    }
    const UiValueEditorField field = {label, value, meter, true};
    const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        returnScreen == SCREEN_ADV_THROTTLE_SPEED
            ? "THROTTLE SPEED" : "GYRO GAIN",
        "MODEL", &field, 1, 0, actions);
}

bool ProfessionalControlsView_openDropdown(int row) {
    return UiMenuView_openDropdownForItem(row);
}
