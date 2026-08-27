#ifndef STATUS_INDICATOR_CONTROLLER_H
#define STATUS_INDICATOR_CONTROLLER_H

#include "StatusIndicatorSettings.h"

struct StatusIndicatorSnapshot {
    bool configured = false;
    bool pinConflict = false;
    StatusIndicatorSettings settings;
};

void StatusIndicatorController_begin();
void StatusIndicatorController_configure(
    const StatusIndicatorSettings &settings
);
void StatusIndicatorController_update();
StatusIndicatorSnapshot StatusIndicatorController_snapshot();
bool StatusIndicatorController_usesPin(int8_t gpio);

#endif
