#include "SurfaceSetupView.h"

#include <stdio.h>

#include "ControlAssignment.h"
#include "UiManager.h"
#include "UiMenuView.h"
#include "UiTabbedMenuView.h"

namespace {

const char *fourWsModeName(FourWheelSteerMode mode) {
    switch (mode) {
        case FOUR_WS_CRAB: return "CRAB";
        case FOUR_WS_FRONT_ONLY: return "FRONT ONLY";
        case FOUR_WS_REAR_ONLY: return "REAR ONLY";
        case FOUR_WS_COUNTER_PHASE:
        default: return "COUNTER PHASE";
    }
}

}  // namespace

const char *SurfaceSetupView_profileName(
    const ModelConfig &model,
    uint8_t profile
) {
    if (profile >= DRIVE_PROFILE_COUNT ||
        model.driveProfileNames[profile][0] == '\0') return "PROFILE";
    return model.driveProfileNames[profile];
}

void SurfaceSetupView_showDriveModesTabbed(
    const ModelConfig &model,
    uint8_t profile,
    int selected
) {
    static char tabLabels[DRIVE_PROFILE_COUNT][22];
    static const char *tabs[DRIVE_PROFILE_COUNT];
    static char labels[8][44];
    static const char *items[8];
    for (uint8_t index = 0; index < DRIVE_PROFILE_COUNT; index++) {
        snprintf(tabLabels[index], sizeof(tabLabels[index]), "%u  %s",
            index + 1, SurfaceSetupView_profileName(model, index));
        tabs[index] = tabLabels[index];
    }
    char assignment[28];
    ControlAssignment_format(
        model, model.driveModeControlSlot,
        assignment, sizeof(assignment)
    );
    const DriveProfileConfig &config = model.driveProfiles.profiles[profile];
    snprintf(labels[0], sizeof(labels[0]), "CONTROL  %s", assignment);
    snprintf(labels[1], sizeof(labels[1]), "ACTIVE NOW  %s",
        model.driveProfiles.activeProfile == profile ? "YES" : "NO");
    snprintf(labels[2], sizeof(labels[2]), "MODE NAME  %s",
        SurfaceSetupView_profileName(model, profile));
    snprintf(labels[3], sizeof(labels[3]), "STEERING RATE  %u%%",
        config.steeringRatePercent);
    snprintf(labels[4], sizeof(labels[4]), "STEERING EXPO  %+d%%",
        config.steeringExpoPercent);
    snprintf(labels[5], sizeof(labels[5]), "FORWARD LIMIT  %u%%",
        config.throttleRatePercent);
    snprintf(labels[6], sizeof(labels[6]), "BRAKE / REVERSE  %u%%",
        model.driveProfileBrakeRatePercent[profile]);
    snprintf(labels[7], sizeof(labels[7]), "THROTTLE EXPO  %+d%%",
        config.throttleExpoPercent);
    for (int row = 0; row < 8; row++) items[row] = labels[row];
    static char controlOptions[512];
    int selectedControl = 0;
    ControlAssignment_buildOptions(
        model,
        CONTROL_ASSIGN_DRIVE_MODE,
        model.driveModeControlSlot,
        controlOptions,
        sizeof(controlOptions),
        &selectedControl);
    const UiInlineDropdownSpec dropdown = {
        0, controlOptions, selectedControl,
        UI_SURFACE_DROPDOWN_DRIVE_CONTROL_BASE, 250};

    UiManager_showTabbedMenuWithDropdowns(
        "DRIVE MODES",
        tabs,
        DRIVE_PROFILE_COUNT,
        profile,
        model.driveProfiles.activeProfile,
        items,
        8,
        selected,
        "BUTTON CYCLES / 3-POS SELECTS / BRAKING INDEPENDENT",
        &dropdown,
        1
    );
}

bool SurfaceSetupView_openDriveControlDropdown() {
    return UiTabbedMenuView_openDropdownForItem(0);
}

void SurfaceSetupView_showProfileValue(
    const ModelConfig &model,
    uint8_t profile,
    uint8_t row
) {
    const DriveProfileConfig &config = model.driveProfiles.profiles[profile];
    const char *label = "VALUE";
    int value = 0;
    char assignment[28];
    if (row == 0) {
        label = "CONTROL CHANNEL";
        ControlAssignment_format(
            model, model.driveModeControlSlot,
            assignment, sizeof(assignment)
        );
    } else if (row == 3) {
        label = "STEERING RATE";
        value = config.steeringRatePercent;
    } else if (row == 4) {
        label = "STEERING EXPO";
        value = config.steeringExpoPercent;
    } else if (row == 5) {
        label = "FORWARD LIMIT";
        value = config.throttleRatePercent;
    } else if (row == 6) {
        label = "BRAKE / REVERSE";
        value = model.driveProfileBrakeRatePercent[profile];
    } else if (row == 7) {
        label = "THROTTLE EXPO";
        value = config.throttleExpoPercent;
    }
    char text[32];
    if (row == 0) snprintf(text, sizeof(text), "%s", assignment);
    else snprintf(text, sizeof(text), "%d%%", value);
    UiValueEditorField field = {label, text, value, row != 0};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "PROFILE RESPONSE",
        SurfaceSetupView_profileName(model, profile),
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showProfileRename(
    const ModelConfig &model,
    uint8_t profile,
    uint8_t cursor
) {
    UiManager_showTextKeyboard(
        "DRIVE MODE NAME",
        "PER MODEL",
        "MODE NAME",
        model.driveProfileNames[profile],
        cursor,
        DRIVE_PROFILE_NAME_LENGTH - 1,
        false
    );
}

void SurfaceSetupView_showFourWheelSteer(
    const ModelConfig &model,
    int selected
) {
    static char labels[6][42];
    static const char *items[6];
    const FourWheelSteerConfig &config = model.fourWheelSteer;
    char assignment[28];
    ControlAssignment_format(
        model, model.fourWsModeControlSlot, assignment, sizeof(assignment));
    snprintf(labels[0], sizeof(labels[0]), "4WS  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "MODE  %s",
        fourWsModeName(config.mode));
    snprintf(labels[2], sizeof(labels[2]), "MODE CONTROL  %s", assignment);
    snprintf(labels[3], sizeof(labels[3]), "FRONT OUTPUT  CH%02u",
        config.frontChannel + 1);
    snprintf(labels[4], sizeof(labels[4]), "REAR OUTPUT  CH%02u",
        config.rearChannel + 1);
    snprintf(labels[5], sizeof(labels[5]), "REAR RATE  %u%%",
        config.rearRatePercent);
    for (int row = 0; row < 6; row++) items[row] = labels[row];

    static char controlOptions[512];
    int selectedControl = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_4WS_MODE, model.fourWsModeControlSlot,
        controlOptions, sizeof(controlOptions), &selectedControl);
    const UiInlineDropdownSpec dropdown = {
        2, controlOptions, selectedControl,
        UI_SURFACE_DROPDOWN_4WS_CONTROL_BASE, 250};

    UiManager_showMenuListWithDropdowns(
        "4WS STEERING",
        config.enabled ? "DYNAMIC OUTPUT CONTROL" : "OFF",
        items,
        6,
        selected,
        "BUTTON CYCLES MODES / 3-POS SELECTS MODES",
        &dropdown,
        1
    );
}

bool SurfaceSetupView_openFourWsControlDropdown() {
    return UiMenuView_openDropdownForItem(2);
}

namespace {

const char *dualEscModeName(DualEscMode mode) {
    switch (mode) {
        case DUAL_ESC_TANK_SKID_STEER: return "TANK / SKID STEER";
        case DUAL_ESC_BOAT_DIFF_THRUST: return "BOAT DIFF THRUST";
        case DUAL_ESC_SYNC_TWIN: return "TWIN SYNC";
        case DUAL_ESC_MOA_CRAWLER:
        default: return "MOA CRAWLER";
    }
}

}  // namespace

void SurfaceSetupView_showDualEsc(
    const ModelConfig &model,
    int selected
) {
    static char labels[8][44];
    static const char *items[8];
    const DualEscConfig &config = model.dualEsc;
    char biasControlStr[28];
    char digControlStr[28];
    ControlAssignment_format(
        model, config.biasControlSlot, biasControlStr, sizeof(biasControlStr));
    ControlAssignment_format(
        model, config.digControlSlot, digControlStr, sizeof(digControlStr));

    snprintf(labels[0], sizeof(labels[0]), "DUAL ESC  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "MODE  %s",
        dualEscModeName(config.mode));
    snprintf(labels[2], sizeof(labels[2]), "PRIMARY (FRONT/L)  CH%02u",
        config.primaryChannel + 1);
    snprintf(labels[3], sizeof(labels[3]), "SECONDARY (REAR/R) CH%02u",
        config.secondaryChannel + 1);
    snprintf(labels[4], sizeof(labels[4]), "POWER BIAS  %+d%%",
        config.biasPercent);
    snprintf(labels[5], sizeof(labels[5]), "BIAS CONTROL  %s", biasControlStr);
    snprintf(labels[6], sizeof(labels[6]), "DIG CONTROL  %s", digControlStr);
    snprintf(labels[7], sizeof(labels[7]), "DIFF GAIN  %u%%",
        config.diffThrustGainPercent);
    for (int row = 0; row < 8; row++) items[row] = labels[row];

    static char biasOptions[512];
    int selectedBias = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_DUAL_ESC_BIAS, config.biasControlSlot,
        biasOptions, sizeof(biasOptions), &selectedBias);

    static char digOptions[512];
    int selectedDig = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_DUAL_ESC_DIG, config.digControlSlot,
        digOptions, sizeof(digOptions), &selectedDig);

    const UiInlineDropdownSpec dropdowns[2] = {
        {5, biasOptions, selectedBias, UI_SURFACE_DROPDOWN_DUAL_ESC_BIAS_BASE, 250},
        {6, digOptions, selectedDig, UI_SURFACE_DROPDOWN_DUAL_ESC_DIG_BASE, 250}
    };

    UiManager_showMenuListWithDropdowns(
        "DUAL ESC / MOA",
        config.enabled ? "DUAL MOTOR MIXING" : "OFF",
        items,
        8,
        selected,
        "MOA BIAS / DIG MODES / DIFFERENTIAL THRUST",
        dropdowns,
        2
    );
}

bool SurfaceSetupView_openDualEscBiasDropdown() {
    return UiMenuView_openDropdownForItem(5);
}

bool SurfaceSetupView_openDualEscDigDropdown() {
    return UiMenuView_openDropdownForItem(6);
}

void SurfaceSetupView_showDualEscValue(
    const ModelConfig &model,
    uint8_t row
) {
    const DualEscConfig &config = model.dualEsc;
    const char *label = "VALUE";
    int value = 0;
    char text[32];
    if (row == 4) {
        label = "POWER BIAS";
        value = config.biasPercent;
        snprintf(text, sizeof(text), "%+d%%", value);
    } else if (row == 7) {
        label = "DIFFERENTIAL GAIN";
        value = config.diffThrustGainPercent;
        snprintf(text, sizeof(text), "%u%%", (unsigned)value);
    } else {
        snprintf(text, sizeof(text), "%d", value);
    }

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "DUAL ESC VALUE",
        dualEscModeName(config.mode),
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showThrottlePunch(
    const ModelConfig &model,
    int selected
) {
    static char labels[4][44];
    static const char *items[4];
    const ThrottlePunchConfig &config = model.throttlePunch;

    snprintf(labels[0], sizeof(labels[0]), "THROTTLE PUNCH  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "INITIAL STEP  %u%%",
        config.punchPercent);
    if (config.durationMs == 0) {
        snprintf(labels[2], sizeof(labels[2]), "LAUNCH WINDOW  CONTINUOUS");
    } else {
        snprintf(labels[2], sizeof(labels[2]), "LAUNCH WINDOW  %u ms",
            config.durationMs);
    }
    snprintf(labels[3], sizeof(labels[3]), "TRIGGER THRESHOLD  %u%%",
        config.triggerThresholdPercent);
    for (int row = 0; row < 4; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "THROTTLE PUNCH",
        config.enabled ? "LAUNCH & HOLE-SHOT BOOST" : "OFF",
        items,
        4,
        selected,
        "OVERCOMES MOTOR COGGING & CLUTCH SLIP"
    );
}

void SurfaceSetupView_showThrottlePunchValue(
    const ModelConfig &model,
    uint8_t row
) {
    const ThrottlePunchConfig &config = model.throttlePunch;
    const char *label = "VALUE";
    int value = 0;
    char text[32];
    if (row == 1) {
        label = "INITIAL STEP";
        value = config.punchPercent;
        snprintf(text, sizeof(text), "%u%%", value);
    } else if (row == 2) {
        label = "LAUNCH DURATION";
        value = config.durationMs;
        if (value == 0) snprintf(text, sizeof(text), "CONTINUOUS (0 ms)");
        else snprintf(text, sizeof(text), "%u ms", (unsigned)value);
    } else if (row == 3) {
        label = "TRIGGER THRESHOLD";
        value = config.triggerThresholdPercent;
        snprintf(text, sizeof(text), "%u%%", value);
    } else {
        snprintf(text, sizeof(text), "%d", value);
    }

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "THROTTLE PUNCH",
        config.enabled ? "PUNCH SETTING" : "DISABLED",
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showIdleUpCut(
    const ModelConfig &model,
    int selected
) {
    static char labels[6][44];
    static const char *items[6];
    const IdleUpConfig &idle = model.idleUp;
    const EngineCutConfig &cut = model.engineCut;

    char idleControlStr[28];
    char cutControlStr[28];
    ControlAssignment_format(
        model, idle.controlSlot, idleControlStr, sizeof(idleControlStr));
    ControlAssignment_format(
        model, cut.controlSlot, cutControlStr, sizeof(cutControlStr));

    snprintf(labels[0], sizeof(labels[0]), "IDLE-UP  %s",
        idle.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "IDLE OFFSET  %+d%%",
        idle.offsetPercent);
    snprintf(labels[2], sizeof(labels[2]), "IDLE CONTROL  %s", idleControlStr);

    snprintf(labels[3], sizeof(labels[3]), "ENGINE CUT  %s",
        cut.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[4], sizeof(labels[4]), "CUT POSITION  %d%%",
        cut.cutPositionPercent);
    snprintf(labels[5], sizeof(labels[5]), "CUT CONTROL  %s", cutControlStr);

    for (int row = 0; row < 6; row++) items[row] = labels[row];

    static char idleOptions[512];
    int selectedIdle = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_IDLE_UP, idle.controlSlot,
        idleOptions, sizeof(idleOptions), &selectedIdle);

    static char cutOptions[512];
    int selectedCut = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_ENGINE_CUT, cut.controlSlot,
        cutOptions, sizeof(cutOptions), &selectedCut);

    const UiInlineDropdownSpec dropdowns[2] = {
        {2, idleOptions, selectedIdle, UI_SURFACE_DROPDOWN_IDLE_UP_BASE, 250},
        {5, cutOptions, selectedCut, UI_SURFACE_DROPDOWN_ENGINE_CUT_BASE, 250}
    };

    UiManager_showMenuListWithDropdowns(
        "IDLE-UP & CUT",
        (idle.enabled || cut.enabled) ? "ENGINE MANAGEMENT" : "OFF",
        items,
        6,
        selected,
        "WARM-UP IDLE OFFSET & EMERGENCY KILL SWITCH",
        dropdowns,
        2
    );
}

bool SurfaceSetupView_openIdleUpDropdown() {
    return UiMenuView_openDropdownForItem(2);
}

bool SurfaceSetupView_openEngineCutDropdown() {
    return UiMenuView_openDropdownForItem(5);
}

void SurfaceSetupView_showIdleUpCutValue(
    const ModelConfig &model,
    uint8_t row
) {
    const char *label = "VALUE";
    int value = 0;
    char text[32];
    if (row == 1) {
        label = "IDLE OFFSET";
        value = model.idleUp.offsetPercent;
        snprintf(text, sizeof(text), "%+d%%", value);
    } else if (row == 4) {
        label = "CUT POSITION";
        value = model.engineCut.cutPositionPercent;
        snprintf(text, sizeof(text), "%d%%", value);
    } else {
        snprintf(text, sizeof(text), "%d", value);
    }

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "IDLE-UP / CUT",
        "ENGINE SETTING",
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showDragBrake(
    const ModelConfig &model,
    int selected
) {
    static char labels[2][44];
    static const char *items[2];
    const NeutralDragBrakeConfig &config = model.dragBrake;

    snprintf(labels[0], sizeof(labels[0]), "DRAG BRAKE  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "BRAKE FORCE  %u%%",
        config.brakePercent);
    items[0] = labels[0];
    items[1] = labels[1];

    UiManager_showMenuList(
        "NEUTRAL DRAG BRAKE",
        config.enabled ? "ACTIVE AT NEUTRAL" : "OFF",
        items,
        2,
        selected,
        "AUTOMATIC BRAKING IN NEUTRAL DEADBAND"
    );
}

void SurfaceSetupView_showDragBrakeValue(
    const ModelConfig &model,
    uint8_t row
) {
    const NeutralDragBrakeConfig &config = model.dragBrake;
    const char *label = "BRAKE FORCE";
    int value = config.brakePercent;
    char text[32];
    snprintf(text, sizeof(text), "%u%%", (unsigned)value);

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "DRAG BRAKE",
        config.enabled ? "ACTIVE" : "DISABLED",
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showSpeedSteering(
    const ModelConfig &model,
    int selected
) {
    static char labels[4][44];
    static const char *items[4];
    const SpeedSteeringConfig &config = model.speedSteering;

    snprintf(labels[0], sizeof(labels[0]), "SPEED STEERING  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "START SPEED  %u km/h",
        config.startSpeedKmH);
    snprintf(labels[2], sizeof(labels[2]), "MAX SPEED  %u km/h",
        config.maxSpeedKmH);
    snprintf(labels[3], sizeof(labels[3]), "MINIMUM RATE  %u%%",
        config.minRatePercent);
    for (int row = 0; row < 4; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "SPEED STEERING",
        config.enabled ? "DYNAMIC RATE SCALING" : "OFF",
        items,
        4,
        selected,
        "SCALES STEERING RATE BY TELEMETRY SPEED"
    );
}

void SurfaceSetupView_showSpeedSteeringValue(
    const ModelConfig &model,
    uint8_t row
) {
    const SpeedSteeringConfig &config = model.speedSteering;
    const char *label = "VALUE";
    int value = 0;
    char text[32];
    if (row == 1) {
        label = "START SPEED";
        value = config.startSpeedKmH;
        snprintf(text, sizeof(text), "%u km/h", (unsigned)value);
    } else if (row == 2) {
        label = "MAX SPEED";
        value = config.maxSpeedKmH;
        snprintf(text, sizeof(text), "%u km/h", (unsigned)value);
    } else if (row == 3) {
        label = "MINIMUM RATE";
        value = config.minRatePercent;
        snprintf(text, sizeof(text), "%u%%", (unsigned)value);
    } else {
        snprintf(text, sizeof(text), "%d", value);
    }

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "SPEED STEERING",
        config.enabled ? "DYNAMIC RATE" : "DISABLED",
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showBrakeBias(
    const ModelConfig &model,
    int selected
) {
    static char labels[5][44];
    static const char *items[5];
    const BrakeBiasConfig &config = model.brakeBias;

    int frontPct = 50 - (config.balancePercent / 2);
    int rearPct = 50 + (config.balancePercent / 2);
    if (frontPct < 0) frontPct = 0;
    if (frontPct > 100) frontPct = 100;
    if (rearPct < 0) rearPct = 0;
    if (rearPct > 100) rearPct = 100;

    snprintf(labels[0], sizeof(labels[0]), "BRAKE BIAS  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "FRONT BRAKE  CH%u",
        (unsigned)(config.frontChannel + 1));
    snprintf(labels[2], sizeof(labels[2]), "REAR BRAKE  CH%u",
        (unsigned)(config.rearChannel + 1));
    snprintf(labels[3], sizeof(labels[3]), "RATIO  F:%d%% / R:%d%%",
        frontPct, rearPct);
    snprintf(labels[4], sizeof(labels[4]), "CORNER RELEASE  %u%%",
        config.cornerReleasePercent);
    for (int row = 0; row < 5; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "BRAKE BIAS",
        config.enabled ? "DUAL SERVO MIX" : "OFF",
        items,
        5,
        selected,
        "INDEPENDENT FRONT & REAR MECHANICAL BRAKES"
    );
}

void SurfaceSetupView_showBrakeBiasValue(
    const ModelConfig &model,
    uint8_t row
) {
    const BrakeBiasConfig &config = model.brakeBias;
    const char *label = "VALUE";
    int value = 0;
    char text[32];
    if (row == 3) {
        label = "BALANCE BIAS";
        value = config.balancePercent;
        int frontPct = 50 - (value / 2);
        int rearPct = 50 + (value / 2);
        snprintf(text, sizeof(text), "F:%d%% / R:%d%%", frontPct, rearPct);
    } else if (row == 4) {
        label = "CORNER RELEASE";
        value = config.cornerReleasePercent;
        snprintf(text, sizeof(text), "%u%%", (unsigned)value);
    } else {
        snprintf(text, sizeof(text), "%d", value);
    }

    UiValueEditorField field = {label, text, value, true};
    static const UiValueEditorActions actions = {"-", "DONE", "+"};
    UiManager_showValueEditor(
        "BRAKE BIAS",
        "BRAKE SPLIT",
        &field,
        1,
        0,
        actions
    );
}

void SurfaceSetupView_showAuxControls(
    const ModelConfig &model,
    int selected
) {
    static char labels[8][44];
    static const char *items[8];
    const AuxControlConfig &config = model.auxControl;

    char winchControlStr[28];
    char lightsControlStr[28];
    ControlAssignment_format(
        model, config.winchControlSlot, winchControlStr, sizeof(winchControlStr));
    ControlAssignment_format(
        model, config.lightsControlSlot, lightsControlStr, sizeof(lightsControlStr));

    snprintf(labels[0], sizeof(labels[0]), "WINCH  %s",
        config.winchEnabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "WINCH CHANNEL  CH%u",
        (unsigned)(config.winchChannel + 1));
    snprintf(labels[2], sizeof(labels[2]), "SPEED 1  %u%%",
        (unsigned)config.winchSpeed1Percent);
    snprintf(labels[3], sizeof(labels[3]), "SPEED 2  %u%%",
        (unsigned)config.winchSpeed2Percent);
    snprintf(labels[4], sizeof(labels[4]), "WINCH CONTROL  %s", winchControlStr);

    snprintf(labels[5], sizeof(labels[5]), "AUX LIGHTS  %s",
        config.lightsEnabled ? "ENABLED" : "DISABLED");
    snprintf(labels[6], sizeof(labels[6]), "LIGHTS CHANNEL  CH%u",
        (unsigned)(config.lightsChannel + 1));
    snprintf(labels[7], sizeof(labels[7]), "LIGHTS CONTROL  %s", lightsControlStr);

    for (int row = 0; row < 8; row++) items[row] = labels[row];

    static char winchOptions[512];
    int selectedWinch = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_WINCH, config.winchControlSlot,
        winchOptions, sizeof(winchOptions), &selectedWinch);

    static char lightsOptions[512];
    int selectedLights = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_LIGHTS, config.lightsControlSlot,
        lightsOptions, sizeof(lightsOptions), &selectedLights);

    const UiInlineDropdownSpec dropdowns[2] = {
        {4, winchOptions, selectedWinch, UI_SURFACE_DROPDOWN_WINCH_CONTROL_BASE, 250},
        {7, lightsOptions, selectedLights, UI_SURFACE_DROPDOWN_LIGHTS_CONTROL_BASE, 250}
    };
    const UiInlineSliderSpec sliders[2] = {
        {2, 0, 100, config.winchSpeed1Percent, 5,
            UI_SURFACE_WINCH_SPEED_1_BASE, 160},
        {3, 0, 100, config.winchSpeed2Percent, 5,
            UI_SURFACE_WINCH_SPEED_2_BASE, 160}
    };

    UiManager_showMenuListWithControls(
        "WINCH & AUX LIGHTS",
        (config.winchEnabled || config.lightsEnabled) ? "AUX ACTIVE" : "OFF",
        items,
        8,
        selected,
        "SPEED 1/2 LIMIT EACH SIDE OF CENTER",
        dropdowns,
        2,
        sliders,
        2
    );
}

bool SurfaceSetupView_openWinchDropdown() {
    return UiMenuView_openDropdownForItem(4);
}

bool SurfaceSetupView_openLightsDropdown() {
    return UiMenuView_openDropdownForItem(7);
}

void SurfaceSetupView_showAuxControlsValue(
    const ModelConfig &model,
    uint8_t row
) {
    (void)model;
    (void)row;
}

void SurfaceSetupView_showCruiseControl(
    const ModelConfig &model,
    int selected
) {
    static char labels[4][44];
    static const char *items[4];
    const CruiseControlConfig &config = model.cruiseControl;

    char controlStr[28];
    ControlAssignment_format(
        model, config.controlSlot, controlStr, sizeof(controlStr));

    snprintf(labels[0], sizeof(labels[0]), "CRUISE CONTROL  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "TARGET SPEED  %u%%",
        (unsigned)config.targetPercent);
    snprintf(labels[2], sizeof(labels[2]), "CANCEL ON BRAKE  %s",
        config.cancelOnBrake ? "YES" : "NO");
    snprintf(labels[3], sizeof(labels[3]), "SWITCH  %s", controlStr);

    for (int row = 0; row < 4; row++) items[row] = labels[row];

    static char options[512];
    int selectedOption = 0;
    ControlAssignment_buildOptions(
        model, CONTROL_ASSIGN_CRUISE_CONTROL, config.controlSlot,
        options, sizeof(options), &selectedOption);

    const UiInlineDropdownSpec dropdowns[1] = {
        {3, options, selectedOption, UI_SURFACE_DROPDOWN_CRUISE_CONTROL_BASE, 250}
    };

    UiManager_showMenuListWithDropdowns(
        "CRUISE CONTROL",
        config.enabled ? "ACTIVE" : "OFF",
        items,
        4,
        selected,
        "SPEED / THROTTLE HOLD FOR SCALE TRAIL & CRAWLERS",
        dropdowns,
        1
    );
}

bool SurfaceSetupView_openCruiseControlDropdown() {
    return UiMenuView_openDropdownForItem(3);
}

void SurfaceSetupView_showCruiseControlValue(
    const ModelConfig &model,
    uint8_t row
) {
    const CruiseControlConfig &config = model.cruiseControl;
    if (row == 1) {
        UiManager_showValueEditor(
            "TARGET SPEED",
            "THROTTLE %",
            config.targetPercent,
            1,
            100,
            1,
            "SPEED",
            SCREEN_ADV_CRUISE_CONTROL
        );
    }
}

void SurfaceSetupView_showThermalProtection(
    const ModelConfig &model,
    int selected
) {
    static char labels[5][44];
    static const char *items[5];
    const ThermalProtectionConfig &config = model.thermalProtection;

    snprintf(labels[0], sizeof(labels[0]), "THERMAL PROTECT  %s",
        config.enabled ? "ENABLED" : "DISABLED");
    if (config.warningTempC > 0) {
        snprintf(labels[1], sizeof(labels[1]), "WARN TEMP  %u degC", (unsigned)config.warningTempC);
    } else {
        snprintf(labels[1], sizeof(labels[1]), "WARN TEMP  OFF");
    }
    if (config.limitTempC > 0) {
        snprintf(labels[2], sizeof(labels[2]), "LIMIT TEMP  %u degC", (unsigned)config.limitTempC);
    } else {
        snprintf(labels[2], sizeof(labels[2]), "LIMIT TEMP  OFF");
    }
    snprintf(labels[3], sizeof(labels[3]), "LIMP THROTTLE  %u%%", (unsigned)config.limpThrottlePercent);
    if (config.maxCurrentAmps > 0) {
        snprintf(labels[4], sizeof(labels[4]), "MAX CURRENT  %uA", (unsigned)config.maxCurrentAmps);
    } else {
        snprintf(labels[4], sizeof(labels[4]), "MAX CURRENT  OFF");
    }

    for (int row = 0; row < 5; row++) items[row] = labels[row];

    UiManager_showMenuList(
        "THERMAL PROTECTION",
        config.enabled ? "PROTECTED" : "OFF",
        items,
        5,
        selected,
        "TELEMETRY ESC/MOTOR OVERHEAT & OVERCURRENT PROTECTION"
    );
}

void SurfaceSetupView_showThermalProtectionValue(
    const ModelConfig &model,
    uint8_t row
) {
    const ThermalProtectionConfig &config = model.thermalProtection;
    if (row == 1) {
        UiManager_showValueEditor(
            "WARN TEMP",
            "degC",
            config.warningTempC,
            0,
            120,
            1,
            "TEMP",
            SCREEN_ADV_THERMAL_PROT
        );
    } else if (row == 2) {
        UiManager_showValueEditor(
            "LIMIT TEMP",
            "degC",
            config.limitTempC,
            0,
            130,
            1,
            "TEMP",
            SCREEN_ADV_THERMAL_PROT
        );
    } else if (row == 3) {
        UiManager_showValueEditor(
            "LIMP THROTTLE",
            "%",
            config.limpThrottlePercent,
            10,
            60,
            1,
            "LIMP",
            SCREEN_ADV_THERMAL_PROT
        );
    } else if (row == 4) {
        UiManager_showValueEditor(
            "MAX CURRENT",
            "AMPS",
            config.maxCurrentAmps,
            0,
            300,
            5,
            "CURRENT",
            SCREEN_ADV_THERMAL_PROT
        );
    }
}


