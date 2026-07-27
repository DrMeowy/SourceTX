#ifndef MODEL_TIMER_SETTINGS_VIEW_H
#define MODEL_TIMER_SETTINGS_VIEW_H

#include "Types.h"

enum ModelTimerValueKind : uint8_t {
    MODEL_TIMER_VALUE_NONE = 0,
    MODEL_TIMER_VALUE_MODE,
    MODEL_TIMER_VALUE_DURATION,
    MODEL_TIMER_VALUE_AUTO_START
};

void ModelTimerSettingsView_show(
    const ModelConfig &model,
    int selected
);
void ModelTimerSettingsView_showValue(
    const ModelConfig &model,
    uint8_t timerIndex,
    ModelTimerValueKind kind
);

#endif
