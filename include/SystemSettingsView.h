#ifndef SYSTEM_SETTINGS_VIEW_H
#define SYSTEM_SETTINGS_VIEW_H

#include "Types.h"

enum SystemSettingValueKind : uint8_t {
    SYSTEM_VALUE_NONE = 0,
    SYSTEM_VALUE_UNITS,
    SYSTEM_VALUE_SWITCH_A,
    SYSTEM_VALUE_SWITCH_B,
    SYSTEM_VALUE_SPLASH_ENABLED,
    SYSTEM_VALUE_SPLASH_DURATION,
    SYSTEM_VALUE_THEME,
    SYSTEM_VALUE_TIMER_ALARM,
    SYSTEM_VALUE_INACTIVITY_ALARM,
    SYSTEM_VALUE_SOUND_ENABLED,
    SYSTEM_VALUE_SOUND_VOLUME,
    SYSTEM_VALUE_VIBRATION_ENABLED,
    SYSTEM_VALUE_VIBRATION_STRENGTH,
    SYSTEM_VALUE_KEY_FEEDBACK
};

void SystemSettingsView_showSystem(const TransmitterSettings &settings, int selected);
void SystemSettingsView_showSwitches(const TransmitterSettings &settings, int selected);
void SystemSettingsView_showBoot(const TransmitterSettings &settings, int selected);
void SystemSettingsView_showTheme(
    const TransmitterSettings &settings,
    UiAccentColor accent,
    int selected
);
void SystemSettingsView_showAlarms(const TransmitterSettings &settings, int selected);
void SystemSettingsView_showFeedback(const TransmitterSettings &settings, int selected);
void SystemSettingsView_showUpdate(int selected, bool confirmationArmed);
void SystemSettingsView_showValue(
    const TransmitterSettings &settings,
    SystemSettingValueKind kind
);

#endif
