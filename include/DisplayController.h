#ifndef DISPLAY_CONTROLLER_H
#define DISPLAY_CONTROLLER_H

#include "Types.h"

// Backlight and inactivity policy only. TFT/LVGL rendering remains owned by
// UiManager so future display hardware can replace either side independently.
void DisplayController_prepareBoot();
void DisplayController_begin(const TransmitterSettings &settings);
void DisplayController_configure(const TransmitterSettings &settings);
void DisplayController_turnOn();
void DisplayController_update();
void DisplayController_keepAwake();
bool DisplayController_wakeForInput();
bool DisplayController_isOn();

#endif
