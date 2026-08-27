#ifndef RADIO_CONTROL_SETTINGS_STORE_H
#define RADIO_CONTROL_SETTINGS_STORE_H

#include "Types.h"

RadioControlSettings RadioControlSettingsStore_defaults();
void RadioControlSettingsStore_sanitize(RadioControlSettings &settings);
bool RadioControlSettingsStore_load(RadioControlSettings &out);
bool RadioControlSettingsStore_save(const RadioControlSettings &settings);

#endif
