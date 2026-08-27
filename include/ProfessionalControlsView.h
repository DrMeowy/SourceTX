#ifndef PROFESSIONAL_CONTROLS_VIEW_H
#define PROFESSIONAL_CONTROLS_VIEW_H

#include "Types.h"

static constexpr int UI_PRO_ACTION_BASE = 12000;
static constexpr int UI_PRO_CONTROL_BASE = 12100;
static constexpr int UI_PRO_CHANNEL_BASE = 12200;
static constexpr int UI_PRO_STEP_BASE = 12300;
static constexpr int UI_PRO_REVERSE_BASE = 12400;
static constexpr int UI_PRO_ENABLED_BASE = 12500;

const char *ProfessionalControlsView_actionName(ModelControlAction action);
void ProfessionalControlsView_showAssignments(
    const ModelConfig &model, int selected);
void ProfessionalControlsView_showAssignmentEdit(
    const ModelConfig &model, uint8_t assignmentIndex, int selected);
void ProfessionalControlsView_showThrottleSpeed(
    const ModelConfig &model, int selected);
void ProfessionalControlsView_showGyro(
    const ModelConfig &model, int selected);
void ProfessionalControlsView_showValue(
    const ModelConfig &model, UiScreen returnScreen, int row);
bool ProfessionalControlsView_openDropdown(int row);

#endif
