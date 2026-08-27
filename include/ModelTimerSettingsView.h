#ifndef MODEL_TIMER_SETTINGS_VIEW_H
#define MODEL_TIMER_SETTINGS_VIEW_H

#include "Types.h"

static constexpr int UI_TIMER_DROPDOWN_MODE_BASE = 6700;
static constexpr int UI_TIMER_DROPDOWN_DURATION_BASE = 6800;
static constexpr int UI_TIMER_DROPDOWN_START_BASE = 6900;
static constexpr int UI_TIMER_DROPDOWN_ALERT_BASE = 6950;

void ModelTimerSettingsView_show(
    const ModelConfig &model,
    bool timerAlertsEnabled,
    uint8_t timerIndex,
    int selectedRow
);
bool ModelTimerSettingsView_openInlineDropdown(int row);

#endif
