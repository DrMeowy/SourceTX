#include "SystemSettingsEditor.h"

#include "BatterySafety.h"
#include "DisplayController.h"
#include "FeedbackController.h"
#include "FirmwareUpdateManager.h"
#include "InactivityMonitor.h"
#include "ModelManager.h"
#include "SystemSettingsView.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiThemeSettingsView.h"
#include "UiValueEditorView.h"
#include "SecureUpdatePortal.h"

namespace {

SystemSettingsEditor_NavigateFn navigateFn = nullptr;
SystemSettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
UiAccentColor workingAccent = UI_ACCENT_BLUE;
int selected = 0;
int lastListIndex = 0;
SystemSettingValueKind valueKind = SYSTEM_VALUE_NONE;
UiScreen valueReturnScreen = SCREEN_TX_SYSTEM_SETTINGS;
bool updateConfirmationArmed = false;
bool updateReturnToAbout = false;
bool dirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadWorking() {
    working = BatterySafety_settings();
    workingAccent = ModelManager_loadUiAccentColor();
    dirty = false;
}

void applyThemePreview() {
    // Theme browsing can generate many rapid changes. Keep preview entirely
    // in RAM and commit once when the user leaves the page.
    UiManager_applyTheme(working.themeMode, workingAccent);
}

void commitThemePreference() {
    if (!dirty) return;
    ModelManager_saveTransmitterSettings(working);
    ModelManager_saveUiAccentColor(workingAccent);
    BatterySafety_configure(working);
    dirty = false;
}

void saveAndReturn() {
    if (dirty && ModelManager_saveTransmitterSettings(working)) {
        BatterySafety_configure(working);
        DisplayController_configure(working);
        FeedbackController_configure(working);
        InactivityMonitor_configure(working);
        dirty = false;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void openValue(SystemSettingValueKind kind, UiScreen returnScreen) {
    valueKind = kind;
    valueReturnScreen = returnScreen;
    navigate(SCREEN_TX_SYSTEM_VALUE_EDIT);
}

void adjustValue(int direction);

int rowCount(UiScreen screen) {
    if (screen == SCREEN_TX_SYSTEM_SETTINGS) return 1;
    if (screen == SCREEN_TX_SWITCH_SETTINGS) return 2;
    if (screen == SCREEN_TX_BOOT_SETTINGS) return 2;
    if (screen == SCREEN_TX_THEME_SETTINGS) return 2;
    if (screen == SCREEN_TX_ALARM_SETTINGS) return 2;
    if (screen == SCREEN_TX_FEEDBACK_SETTINGS) return 5;
    if (screen == SCREEN_TX_UPDATE) return 6;
    return 0;
}

void activateRow(UiScreen screen, int row) {
    if (screen == SCREEN_TX_SYSTEM_SETTINGS) {
        if (row == 0) {
            valueKind = SYSTEM_VALUE_UNITS;
            adjustValue(1);
        }
    } else if (screen == SCREEN_TX_SWITCH_SETTINGS) {
        if (row == 0) {
            valueKind = SYSTEM_VALUE_SWITCH_A;
            adjustValue(1);
        } else if (row == 1) {
            valueKind = SYSTEM_VALUE_SWITCH_B;
            adjustValue(1);
        }
    } else if (screen == SCREEN_TX_BOOT_SETTINGS) {
        if (row == 0) {
            valueKind = SYSTEM_VALUE_SPLASH_ENABLED;
            adjustValue(1);
        } else if (row == 1) {
            valueKind = SYSTEM_VALUE_SPLASH_DURATION;
            adjustValue(1);
        }
    } else if (screen == SCREEN_TX_THEME_SETTINGS) {
        if (row == 0) {
            working.themeMode = working.themeMode == UI_THEME_LIGHT
                ? UI_THEME_DARK
                : UI_THEME_LIGHT;
        } else if (row == 1) {
            workingAccent = (UiAccentColor)(
                ((int)workingAccent + 1) % UI_ACCENT_COUNT
            );
        }
        applyThemePreview();
        dirty = true;
        redraw();
    } else if (screen == SCREEN_TX_ALARM_SETTINGS) {
        if (row == 0) {
            valueKind = SYSTEM_VALUE_TIMER_ALARM;
            adjustValue(1);
        } else if (row == 1) {
            valueKind = SYSTEM_VALUE_INACTIVITY_ALARM;
            adjustValue(1);
        }
    } else if (screen == SCREEN_TX_FEEDBACK_SETTINGS) {
        if (row == 0) {
            valueKind = SYSTEM_VALUE_SOUND_ENABLED;
            adjustValue(1);
        }
        else if (row == 1) openValue(SYSTEM_VALUE_SOUND_VOLUME, screen);
        else if (row == 2) {
            valueKind = SYSTEM_VALUE_VIBRATION_ENABLED;
            adjustValue(1);
        }
        else if (row == 3) openValue(SYSTEM_VALUE_VIBRATION_STRENGTH, screen);
        else if (row == 4) {
            valueKind = SYSTEM_VALUE_KEY_FEEDBACK;
            adjustValue(1);
        }
    } else if (screen == SCREEN_TX_UPDATE && row == 5) {
        if (!FirmwareUpdateManager_capabilities().wifiUpdateCompiled) {
            updateConfirmationArmed = false;
            redraw();
            return;
        }
        const SecureUpdateSnapshot portal = SecureUpdatePortal_snapshot();
        if (portal.active) {
            SecureUpdatePortal_stop();
            updateConfirmationArmed = false;
        } else if (!updateConfirmationArmed) {
            updateConfirmationArmed = true;
        } else {
            SecureUpdatePortal_start();
            updateConfirmationArmed = false;
        }
        redraw();
    }
}

void cycleInactivity(int direction) {
    constexpr uint8_t values[] = {0, 5, 10, 15, 30};
    int index = 2;
    for (int i = 0; i < 5; i++) {
        if (working.inactivityAlarmMinutes == values[i]) index = i;
    }
    index += direction;
    if (index < 0) index = 4;
    if (index > 4) index = 0;
    working.inactivityAlarmMinutes = values[index];
}

void cycleSwitch(SwitchFunction &function, int direction) {
    int value = (int)function + direction;
    if (value < SWITCH_FUNCTION_NONE) value = SWITCH_FUNCTION_DRIVE_PROFILE;
    if (value > SWITCH_FUNCTION_DRIVE_PROFILE) value = SWITCH_FUNCTION_NONE;
    function = (SwitchFunction)value;
}

void adjustValue(int direction) {
    switch (valueKind) {
        case SYSTEM_VALUE_UNITS:
            working.unitSystem = working.unitSystem == UNIT_SYSTEM_METRIC
                ? UNIT_SYSTEM_IMPERIAL
                : UNIT_SYSTEM_METRIC;
            break;
        case SYSTEM_VALUE_SWITCH_A:
            cycleSwitch(working.switchAFunction, direction);
            break;
        case SYSTEM_VALUE_SWITCH_B:
            cycleSwitch(working.switchBFunction, direction);
            break;
        case SYSTEM_VALUE_SPLASH_ENABLED:
            working.bootSplashEnabled = !working.bootSplashEnabled;
            break;
        case SYSTEM_VALUE_SPLASH_DURATION:
            if (direction > 0) {
                working.bootSplashSeconds = working.bootSplashSeconds >= 4
                    ? 2
                    : working.bootSplashSeconds + 1;
            } else {
                working.bootSplashSeconds = working.bootSplashSeconds <= 2
                    ? 4
                    : working.bootSplashSeconds - 1;
            }
            break;
        case SYSTEM_VALUE_THEME: {
            (void)direction;
            working.themeMode = working.themeMode == UI_THEME_LIGHT
                ? UI_THEME_DARK
                : UI_THEME_LIGHT;
            break;
        }
        case SYSTEM_VALUE_TIMER_ALARM:
            working.timerAlarmEnabled = !working.timerAlarmEnabled;
            break;
        case SYSTEM_VALUE_INACTIVITY_ALARM:
            cycleInactivity(direction);
            break;
        case SYSTEM_VALUE_SOUND_ENABLED:
            working.soundEnabled = !working.soundEnabled;
            break;
        case SYSTEM_VALUE_SOUND_VOLUME:
            working.soundVolumePercent = (uint8_t)constrain(
                (int)working.soundVolumePercent + direction * 10,
                0,
                100
            );
            break;
        case SYSTEM_VALUE_VIBRATION_ENABLED:
            working.vibrationEnabled = !working.vibrationEnabled;
            break;
        case SYSTEM_VALUE_VIBRATION_STRENGTH:
            working.vibrationStrengthPercent = (uint8_t)constrain(
                (int)working.vibrationStrengthPercent + direction * 10,
                0,
                100
            );
            break;
        case SYSTEM_VALUE_KEY_FEEDBACK:
            working.keyFeedbackEnabled = !working.keyFeedbackEnabled;
            break;
        default:
            break;
    }
    dirty = true;
    redraw();
}

}  // namespace

void SystemSettingsEditor_begin(
    SystemSettingsEditor_NavigateFn navigateCallback,
    SystemSettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

bool SystemSettingsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_SYSTEM_SETTINGS ||
        screen == SCREEN_TX_SWITCH_SETTINGS ||
        screen == SCREEN_TX_BOOT_SETTINGS ||
        screen == SCREEN_TX_THEME_SETTINGS ||
        screen == SCREEN_TX_ALARM_SETTINGS ||
        screen == SCREEN_TX_FEEDBACK_SETTINGS ||
        screen == SCREEN_TX_UPDATE ||
        screen == SCREEN_TX_SYSTEM_VALUE_EDIT;
}

bool SystemSettingsEditor_openFromList(int itemIndex) {
    UiScreen destination;
    if (itemIndex == 0) destination = SCREEN_TX_SYSTEM_SETTINGS;
    else if (itemIndex == 2) destination = SCREEN_TX_SWITCH_SETTINGS;
    else if (itemIndex == 3) destination = SCREEN_TX_BOOT_SETTINGS;
    else if (itemIndex == 4) destination = SCREEN_TX_THEME_SETTINGS;
    else if (itemIndex == 5) destination = SCREEN_TX_ALARM_SETTINGS;
    else if (itemIndex == 6) destination = SCREEN_TX_FEEDBACK_SETTINGS;
    else return false;

    lastListIndex = itemIndex;
    selected = 0;
    updateConfirmationArmed = false;
    updateReturnToAbout = false;
    loadWorking();
    navigate(destination);
    return true;
}

void SystemSettingsEditor_openUpdateFromAbout() {
    selected = 0;
    updateConfirmationArmed = false;
    updateReturnToAbout = true;
    loadWorking();
    navigate(SCREEN_TX_UPDATE);
}

int SystemSettingsEditor_lastListIndex() {
    return lastListIndex;
}

void SystemSettingsEditor_render(UiScreen screen) {
    if (screen == SCREEN_TX_SYSTEM_SETTINGS) {
        SystemSettingsView_showSystem(working, selected);
    } else if (screen == SCREEN_TX_SWITCH_SETTINGS) {
        SystemSettingsView_showSwitches(working, selected);
    } else if (screen == SCREEN_TX_BOOT_SETTINGS) {
        SystemSettingsView_showBoot(working, selected);
    } else if (screen == SCREEN_TX_THEME_SETTINGS) {
        SystemSettingsView_showTheme(working, workingAccent, selected);
    } else if (screen == SCREEN_TX_ALARM_SETTINGS) {
        SystemSettingsView_showAlarms(working, selected);
    } else if (screen == SCREEN_TX_FEEDBACK_SETTINGS) {
        SystemSettingsView_showFeedback(working, selected);
    } else if (screen == SCREEN_TX_UPDATE) {
        SystemSettingsView_showUpdate(selected, updateConfirmationArmed);
    } else if (screen == SCREEN_TX_SYSTEM_VALUE_EDIT) {
        SystemSettingsView_showValue(working, valueKind);
    }
}

void SystemSettingsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_TX_SYSTEM_VALUE_EDIT) {
        navigate(valueReturnScreen);
        return;
    }
    if (screen == SCREEN_TX_UPDATE) {
        const UiScreen destination = updateReturnToAbout
            ? SCREEN_TX_ABOUT
            : SCREEN_SETTINGS_TRANSMITTER;
        updateReturnToAbout = false;
        navigate(destination);
        return;
    }
    if (screen == SCREEN_TX_THEME_SETTINGS) {
        commitThemePreference();
        navigate(SCREEN_SETTINGS_TRANSMITTER);
    } else if (
        screen == SCREEN_TX_SYSTEM_SETTINGS ||
        screen == SCREEN_TX_SWITCH_SETTINGS ||
        screen == SCREEN_TX_BOOT_SETTINGS ||
        screen == SCREEN_TX_ALARM_SETTINGS ||
        screen == SCREEN_TX_FEEDBACK_SETTINGS
    ) {
        saveAndReturn();
    } else {
        navigate(SCREEN_SETTINGS_TRANSMITTER);
    }
}

void SystemSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        SystemSettingsEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_TX_SYSTEM_VALUE_EDIT) {
        if (up || right) adjustValue(1);
        else if (down) adjustValue(-1);
        else if (mid) navigate(valueReturnScreen);
        return;
    }

    const int count = rowCount(screen);
    if (count <= 0) return;
    if (up) selected = selected <= 0 ? count - 1 : selected - 1;
    else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) activateRow(screen, selected);
}

void SystemSettingsEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen == SCREEN_TX_THEME_SETTINGS) {
        if (
            itemOrAction >= UI_THEME_ACTION_MODE_BASE &&
            itemOrAction < UI_THEME_ACTION_MODE_BASE + 2
        ) {
            working.themeMode = itemOrAction == UI_THEME_ACTION_MODE_BASE
                ? UI_THEME_DARK
                : UI_THEME_LIGHT;
            applyThemePreview();
            dirty = true;
            redraw();
        } else if (
            itemOrAction >= UI_THEME_ACTION_ACCENT_BASE &&
            itemOrAction < UI_THEME_ACTION_ACCENT_BASE + UI_ACCENT_COUNT
        ) {
            workingAccent = (UiAccentColor)(
                itemOrAction - UI_THEME_ACTION_ACCENT_BASE
            );
            applyThemePreview();
            dirty = true;
            redraw();
        }
        return;
    }
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        if (screen == SCREEN_TX_UPDATE) {
            SystemSettingsEditor_handleBack(screen);
            return;
        }
        if (
            screen == SCREEN_TX_SYSTEM_SETTINGS ||
            screen == SCREEN_TX_SWITCH_SETTINGS ||
            screen == SCREEN_TX_BOOT_SETTINGS ||
            screen == SCREEN_TX_ALARM_SETTINGS ||
            screen == SCREEN_TX_FEEDBACK_SETTINGS
        ) {
            saveAndReturn();
        }
        return;
    }
    if (screen == SCREEN_TX_SYSTEM_VALUE_EDIT) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustValue(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustValue(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) navigate(valueReturnScreen);
        return;
    }
    const int count = rowCount(screen);
    if (itemOrAction < 0 || itemOrAction >= count) return;
    selected = itemOrAction;
    activateRow(screen, selected);
}

void SystemSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    const int count = rowCount(screen);
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
