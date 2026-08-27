#ifndef BACKLIGHT_H
#define BACKLIGHT_H

#include "Types.h"

void Backlight_prepareBoot();
void Backlight_begin(const TransmitterSettings &settings);
void Backlight_configure(const TransmitterSettings &settings);
void Backlight_turnOn();
void Backlight_update();
void Backlight_keepAwake();
bool Backlight_wakeForInput();
bool Backlight_isOn();

#endif
