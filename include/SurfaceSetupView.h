#ifndef SURFACE_SETUP_VIEW_H
#define SURFACE_SETUP_VIEW_H

#include "Types.h"

static constexpr int UI_SURFACE_DROPDOWN_DRIVE_CONTROL_BASE = 6500;
static constexpr int UI_SURFACE_DROPDOWN_4WS_CONTROL_BASE = 6600;
static constexpr int UI_SURFACE_DROPDOWN_DUAL_ESC_BIAS_BASE = 6700;
static constexpr int UI_SURFACE_DROPDOWN_DUAL_ESC_DIG_BASE = 6800;
static constexpr int UI_SURFACE_DROPDOWN_IDLE_UP_BASE = 6900;
static constexpr int UI_SURFACE_DROPDOWN_ENGINE_CUT_BASE = 7000;
static constexpr int UI_SURFACE_DROPDOWN_WINCH_CONTROL_BASE = 7100;
static constexpr int UI_SURFACE_DROPDOWN_LIGHTS_CONTROL_BASE = 7200;
static constexpr int UI_SURFACE_WINCH_SPEED_1_BASE = 7400;
static constexpr int UI_SURFACE_WINCH_SPEED_2_BASE = 7600;

const char *SurfaceSetupView_profileName(
    const ModelConfig &model,
    uint8_t profile
);
void SurfaceSetupView_showProfileValue(
    const ModelConfig &model,
    uint8_t profile,
    uint8_t row
);
void SurfaceSetupView_showProfileRename(
    const ModelConfig &model,
    uint8_t profile,
    uint8_t cursor
);
void SurfaceSetupView_showDriveModesTabbed(
    const ModelConfig &model,
    uint8_t profile,
    int selected
);
bool SurfaceSetupView_openDriveControlDropdown();
bool SurfaceSetupView_openFourWsControlDropdown();
void SurfaceSetupView_showFourWheelSteer(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showDualEsc(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showDualEscValue(
    const ModelConfig &model,
    uint8_t row
);
bool SurfaceSetupView_openDualEscBiasDropdown();
bool SurfaceSetupView_openDualEscDigDropdown();
void SurfaceSetupView_showThrottlePunch(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showThrottlePunchValue(
    const ModelConfig &model,
    uint8_t row
);

void SurfaceSetupView_showIdleUpCut(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showIdleUpCutValue(
    const ModelConfig &model,
    uint8_t row
);
bool SurfaceSetupView_openIdleUpDropdown();
bool SurfaceSetupView_openEngineCutDropdown();

void SurfaceSetupView_showDragBrake(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showDragBrakeValue(
    const ModelConfig &model,
    uint8_t row
);

void SurfaceSetupView_showSpeedSteering(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showSpeedSteeringValue(
    const ModelConfig &model,
    uint8_t row
);

void SurfaceSetupView_showBrakeBias(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showBrakeBiasValue(
    const ModelConfig &model,
    uint8_t row
);

void SurfaceSetupView_showAuxControls(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showAuxControlsValue(
    const ModelConfig &model,
    uint8_t row
);
bool SurfaceSetupView_openWinchDropdown();
bool SurfaceSetupView_openLightsDropdown();

static constexpr int UI_SURFACE_DROPDOWN_CRUISE_CONTROL_BASE = 7300;

void SurfaceSetupView_showCruiseControl(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showCruiseControlValue(
    const ModelConfig &model,
    uint8_t row
);
bool SurfaceSetupView_openCruiseControlDropdown();

void SurfaceSetupView_showThermalProtection(
    const ModelConfig &model,
    int selected
);
void SurfaceSetupView_showThermalProtectionValue(
    const ModelConfig &model,
    uint8_t row
);

#endif
