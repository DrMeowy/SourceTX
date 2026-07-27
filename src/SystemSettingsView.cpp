#include "SystemSettingsView.h"

#include <stdio.h>

#include "FeedbackController.h"
#include "FirmwareInfo.h"
#include "FeedbackController.h"
#include "UiManager.h"

namespace {

const UiValueEditorActions VALUE_ACTIONS = {"-", "", "+"};

const char *onOff(bool enabled) {
    return enabled ? "ON" : "OFF";
}

const char *unitName(UnitSystem units) {
    return units == UNIT_SYSTEM_IMPERIAL ? "IMPERIAL" : "METRIC";
}

const char *themeName(UiThemeMode theme) {
    if (theme == UI_THEME_MIDNIGHT) return "MIDNIGHT";
    if (theme == UI_THEME_HIGH_CONTRAST) return "HIGH CONTRAST";
    if (theme == UI_THEME_LIGHT) return "LIGHT";
    return "DARK";
}

const char *switchFunctionName(SwitchFunction function) {
    if (function == SWITCH_FUNCTION_AUX_1) return "AUX 1";
    if (function == SWITCH_FUNCTION_AUX_2) return "AUX 2";
    if (function == SWITCH_FUNCTION_TIMER) return "TIMER";
    if (function == SWITCH_FUNCTION_THROTTLE_HOLD) return "THROTTLE HOLD";
    if (function == SWITCH_FUNCTION_DRIVE_PROFILE) return "DRIVE PROFILE";
    return "NONE";
}

void inactivityName(char *out, size_t size, uint8_t minutes) {
    if (minutes == 0) snprintf(out, size, "OFF");
    else snprintf(out, size, "%u MIN", minutes);
}

}  // namespace

void SystemSettingsView_showSystem(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[1][40];
    static const char *items[1];
    snprintf(labels[0], sizeof(labels[0]), "UNITS  %s", unitName(settings.unitSystem));
    items[0] = labels[0];
    UiManager_showMenuList(
        "SYSTEM SETTINGS", "LANGUAGE  ENGLISH",
        items, 1, selected, "GLOBAL RADIO PREFERENCES"
    );
}

void SystemSettingsView_showSwitches(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[2][40];
    static const char *items[2];
    snprintf(labels[0], sizeof(labels[0]), "SWITCH A  %s",
        switchFunctionName(settings.switchAFunction));
    snprintf(labels[1], sizeof(labels[1]), "SWITCH B  %s",
        switchFunctionName(settings.switchBFunction));
    for (int i = 0; i < 2; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "SWITCH SETTINGS", "HARDWARE NOT FITTED",
        items, 2, selected, "ACTIVATES WHEN HARDWARE IS FITTED"
    );
}

void SystemSettingsView_showBoot(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[2][40];
    static const char *items[2];
    snprintf(labels[0], sizeof(labels[0]), "SOURCETX SPLASH  %s",
        onOff(settings.bootSplashEnabled));
    snprintf(labels[1], sizeof(labels[1]), "SPLASH TIME  %u SEC",
        settings.bootSplashSeconds);
    for (int i = 0; i < 2; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "BOOT SETTINGS", "SAFE DARK START FIXED",
        items, 2, selected, "TAP VALUE TO CHANGE / SAVES ON EXIT"
    );
}

void SystemSettingsView_showTheme(
    const TransmitterSettings &settings,
    UiAccentColor accent,
    int selected
) {
    UiManager_showThemeSettings(settings.themeMode, accent, selected);
}

void SystemSettingsView_showAlarms(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[2][40];
    static const char *items[2];
    char inactivity[16];
    inactivityName(inactivity, sizeof(inactivity), settings.inactivityAlarmMinutes);
    snprintf(labels[0], sizeof(labels[0]), "TIMER ALARM  %s", onOff(settings.timerAlarmEnabled));
    snprintf(labels[1], sizeof(labels[1]), "INACTIVITY  %s", inactivity);
    for (int i = 0; i < 2; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "ALARM SETTINGS", "CRITICAL SAFETY ALWAYS ON",
        items, 2, selected, "BATTERY ALARMS IN BATTERY"
    );
}

void SystemSettingsView_showFeedback(
    const TransmitterSettings &settings,
    int selected
) {
    static char labels[5][40];
    static const char *items[5];
    snprintf(labels[0], sizeof(labels[0]), "SOUND  %s", onOff(settings.soundEnabled));
    snprintf(labels[1], sizeof(labels[1]), "SOUND LEVEL  %u%%", settings.soundVolumePercent);
    snprintf(labels[2], sizeof(labels[2]), "VIBRATION  %s", onOff(settings.vibrationEnabled));
    snprintf(labels[3], sizeof(labels[3]), "VIBRATION LEVEL  %u%%", settings.vibrationStrengthPercent);
    snprintf(labels[4], sizeof(labels[4]), "KEY FEEDBACK  %s", onOff(settings.keyFeedbackEnabled));
    for (int i = 0; i < 5; i++) items[i] = labels[i];
    const FeedbackControllerSnapshot hardware = FeedbackController_snapshot();
    UiManager_showMenuList(
        "SOUND / VIBRATION",
        hardware.hardwareAvailable ? "HARDWARE READY" : "HARDWARE NOT FITTED",
        items, 5, selected, "NON-BLOCKING PRIORITY FEEDBACK"
    );
}

void SystemSettingsView_showValue(
    const TransmitterSettings &settings,
    SystemSettingValueKind kind
) {
    char label[28];
    char value[28];
    int meter = 0;
    bool showMeter = false;

    switch (kind) {
        case SYSTEM_VALUE_UNITS:
            snprintf(label, sizeof(label), "UNITS");
            snprintf(value, sizeof(value), "%s", unitName(settings.unitSystem));
            break;
        case SYSTEM_VALUE_SWITCH_A:
        case SYSTEM_VALUE_SWITCH_B: {
            const bool first = kind == SYSTEM_VALUE_SWITCH_A;
            snprintf(label, sizeof(label), "SWITCH %c", first ? 'A' : 'B');
            snprintf(value, sizeof(value), "%s", switchFunctionName(
                first ? settings.switchAFunction : settings.switchBFunction));
            break;
        }
        case SYSTEM_VALUE_SPLASH_ENABLED:
            snprintf(label, sizeof(label), "SOURCETX SPLASH");
            snprintf(value, sizeof(value), "%s", onOff(settings.bootSplashEnabled));
            break;
        case SYSTEM_VALUE_SPLASH_DURATION:
            snprintf(label, sizeof(label), "SPLASH TIME");
            snprintf(value, sizeof(value), "%u SEC", settings.bootSplashSeconds);
            break;
        case SYSTEM_VALUE_THEME:
            snprintf(label, sizeof(label), "UI THEME");
            snprintf(value, sizeof(value), "%s", themeName(settings.themeMode));
            break;
        case SYSTEM_VALUE_TIMER_ALARM:
            snprintf(label, sizeof(label), "TIMER ALARM");
            snprintf(value, sizeof(value), "%s", onOff(settings.timerAlarmEnabled));
            break;
        case SYSTEM_VALUE_INACTIVITY_ALARM:
            snprintf(label, sizeof(label), "INACTIVITY");
            inactivityName(value, sizeof(value), settings.inactivityAlarmMinutes);
            break;
        case SYSTEM_VALUE_SOUND_ENABLED:
            snprintf(label, sizeof(label), "SOUND");
            snprintf(value, sizeof(value), "%s", onOff(settings.soundEnabled));
            break;
        case SYSTEM_VALUE_SOUND_VOLUME:
            snprintf(label, sizeof(label), "SOUND LEVEL");
            snprintf(value, sizeof(value), "%u%%", settings.soundVolumePercent);
            meter = settings.soundVolumePercent;
            showMeter = true;
            break;
        case SYSTEM_VALUE_VIBRATION_ENABLED:
            snprintf(label, sizeof(label), "VIBRATION");
            snprintf(value, sizeof(value), "%s", onOff(settings.vibrationEnabled));
            break;
        case SYSTEM_VALUE_VIBRATION_STRENGTH:
            snprintf(label, sizeof(label), "VIBRATION LEVEL");
            snprintf(value, sizeof(value), "%u%%", settings.vibrationStrengthPercent);
            meter = settings.vibrationStrengthPercent;
            showMeter = true;
            break;
        case SYSTEM_VALUE_KEY_FEEDBACK:
            snprintf(label, sizeof(label), "KEY FEEDBACK");
            snprintf(value, sizeof(value), "%s", onOff(settings.keyFeedbackEnabled));
            break;
        default:
            snprintf(label, sizeof(label), "SETTING");
            snprintf(value, sizeof(value), "---");
            break;
    }

    const UiValueEditorField field = {label, value, meter, showMeter};
    UiManager_showValueEditor(
        "RADIO SETTINGS", "GLOBAL",
        &field, 1, 0, VALUE_ACTIONS
    );
}
