#include "FeedbackSettingsEditor.h"

#include <stdio.h>

#include "BatterySafety.h"
#include "Backlight.h"
#include "FeedbackController.h"
#include "FeedbackHardwareSettings.h"
#include "FeedbackSettingsView.h"
#include "ModelManager.h"
#include "InactivityMonitor.h"
#include "StatusIndicatorEditor.h"
#include "TransmitterMenuIds.h"
#include "UiTabbedMenuView.h"
#include "UiManager.h"
#include "VoiceAudioSettings.h"
#include "DisplayOrientation.h"
#include "UiGlobalActions.h"

namespace {

constexpr uint8_t TAB_DISPLAY = 0;
constexpr uint8_t TAB_VIBRATION = 1;
constexpr uint8_t TAB_SOUND = 2;
constexpr uint8_t TAB_LED = 3;
constexpr uint8_t TAB_TIME = 4;

FeedbackSettingsEditor_NavigateFn navigateFn = nullptr;
FeedbackSettingsEditor_RedrawFn redrawFn = nullptr;
TransmitterSettings working;
FeedbackHardwareSettings hardware;
VoiceAudioSettings voiceSettings;
DashboardClockSettings clockSettings;
uint8_t selectedTab = TAB_VIBRATION;
int selectedRow = 0;
bool settingsDirty = false;
bool hardwareDirty = false;
bool clockDirty = false;
bool orientationPreviewActive = false;
DisplayOrientation orientationBeforePreview = DISPLAY_ORIENTATION_DEFAULT;
uint32_t orientationPreviewDeadlineMs = 0;
uint32_t orientationPreviewAcceptAfterMs = 0;
uint8_t orientationPreviewSeconds = 0;

constexpr uint32_t ORIENTATION_PREVIEW_MS = 15000UL;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

int8_t &activePin() {
    return selectedTab == TAB_VIBRATION
        ? hardware.vibrationPin
        : hardware.soundPin;
}

bool &activeLevel() {
    return selectedTab == TAB_VIBRATION
        ? hardware.vibrationActiveHigh
        : hardware.soundActiveHigh;
}

bool &activeEnabled() {
    return selectedTab == TAB_VIBRATION
        ? working.vibrationEnabled
        : working.soundEnabled;
}

uint8_t &activeStrength() {
    return selectedTab == TAB_VIBRATION
        ? working.vibrationStrengthPercent
        : working.soundVolumePercent;
}

void applyPreview(bool hardwareChanged = false) {
    FeedbackController_configure(working);
    FeedbackController_configureVoice(voiceSettings);
    if (hardwareChanged) FeedbackController_configureHardware(hardware);
}

bool voiceConfigured() {
    if (hardware.soundOutputMode == SOUND_OUTPUT_DFPLAYER) {
        return hardware.soundPin >= 0 && hardware.voiceRxPin >= 0;
    }
    return hardware.soundOutputMode == SOUND_OUTPUT_I2S_VOICE &&
        hardware.voiceBclkPin >= 0 &&
        hardware.voiceWordSelectPin >= 0 &&
        hardware.voiceDataPin >= 0;
}

bool soundConfigured() {
    return hardware.soundPin >= 0 || voiceConfigured();
}

bool soundSelected() {
    return hardware.soundOutputMode != SOUND_OUTPUT_DISABLED;
}

bool rowEnabled(int row) {
    if (selectedTab == TAB_VIBRATION) {
        return row == 0 || hardware.vibrationPin >= 0;
    }
    if (selectedTab != TAB_SOUND) return true;
    const FeedbackSoundItem item =
        FeedbackSettingsView_soundItemAt(hardware, row);
    return item != FEEDBACK_SOUND_TEST || soundConfigured();
}

bool leapYear(uint16_t year) {
    return year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
}

uint8_t daysInMonth(uint16_t year, uint8_t month) {
    static const uint8_t DAYS[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    return month == 2 && leapYear(year) ? 29 : DAYS[month - 1];
}

void clampClockDay() {
    const uint8_t maximum = daysInMonth(
        clockSettings.year,
        clockSettings.month
    );
    if (clockSettings.day > maximum) clockSettings.day = maximum;
}

int activeRowCount() {
    if (selectedTab == TAB_DISPLAY) return 4;
    if (selectedTab == TAB_VIBRATION) return 5;
    if (selectedTab == TAB_SOUND) {
        return FeedbackSettingsView_soundRowCount(hardware);
    }
    if (selectedTab == TAB_LED) return StatusIndicatorEditor_rowCount();
    return 2;
}

void showOrientationConfirmation() {
    char message[72];
    snprintf(
        message,
        sizeof(message),
        "KEEP THIS ORIENTATION? REVERTING IN %u SECONDS.",
        orientationPreviewSeconds
    );
    UiManager_showChoiceConfirmation(
        "SCREEN ORIENTATION",
        message,
        "KEEP",
        "REVERT",
        true,
        false,
        false
    );
}

void rebuildForOrientation(DisplayOrientation orientation) {
    UiManager_restartDisplay(orientation);
    redraw();
}

void revertOrientation(bool showNotice) {
    if (!orientationPreviewActive) return;
    orientationPreviewActive = false;
    orientationPreviewDeadlineMs = 0;
    orientationPreviewAcceptAfterMs = 0;
    orientationPreviewSeconds = 0;
    rebuildForOrientation(orientationBeforePreview);
    if (showNotice) {
        UiManager_showRuntimeToast(
            "ORIENTATION REVERTED", "PREVIOUS LAYOUT RESTORED");
    }
}

void confirmOrientation() {
    if (!orientationPreviewActive) return;
    const DisplayOrientation candidate = DisplayOrientation_current();
    orientationPreviewActive = false;
    orientationPreviewDeadlineMs = 0;
    orientationPreviewAcceptAfterMs = 0;
    orientationPreviewSeconds = 0;
    UiManager_hideConfirmation();
    if (!DisplayOrientation_saveConfirmed(candidate)) {
        rebuildForOrientation(orientationBeforePreview);
        UiManager_showRuntimeToast(
            "SAVE FAILED", "ORIENTATION WAS REVERTED");
        return;
    }
    redraw();
    UiManager_showRuntimeToast("ORIENTATION SAVED", "DISPLAY UPDATED");
}

void startOrientationPreview(DisplayOrientation orientation) {
    if (orientation >= DISPLAY_ORIENTATION_COUNT ||
        orientation == DisplayOrientation_current()) return;
    orientationBeforePreview = DisplayOrientation_confirmed();
    orientationPreviewActive = true;
    orientationPreviewDeadlineMs = millis() + ORIENTATION_PREVIEW_MS;
    orientationPreviewAcceptAfterMs = millis() + 350U;
    orientationPreviewSeconds = ORIENTATION_PREVIEW_MS / 1000UL;
    if (!UiManager_restartDisplay(orientation)) {
        orientationPreviewActive = false;
        orientationPreviewDeadlineMs = 0;
        orientationPreviewAcceptAfterMs = 0;
        orientationPreviewSeconds = 0;
        UiManager_showRuntimeToast(
            "ORIENTATION FAILED", "DISPLAY WAS NOT CHANGED");
        return;
    }
    redraw();
    showOrientationConfirmation();
}

void saveAndReturn() {
    if (orientationPreviewActive) {
        revertOrientation(false);
        return;
    }
    bool saved = true;
    if (settingsDirty) {
        if (ModelManager_saveTransmitterSettings(working)) {
            BatterySafety_configure(working);
            settingsDirty = false;
        } else saved = false;
    }
    if (hardwareDirty) {
        if (FeedbackHardwareSettings_save(hardware)) {
            hardwareDirty = false;
        } else saved = false;
    }
    if (!StatusIndicatorEditor_saveEmbedded()) saved = false;
    if (clockDirty) {
        if (DashboardClock_set(clockSettings)) {
            clockDirty = false;
        } else saved = false;
    }
    applyPreview(true);
    Backlight_configure(working);
    InactivityMonitor_configure(working);
    if (!saved) {
        UiManager_showRuntimeToast("SAVE FAILED", "SETTINGS REMAIN UNSAVED");
        return;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void changeTab(uint8_t tab) {
    if (tab > TAB_TIME || tab == selectedTab) return;
    selectedTab = tab;
    selectedRow = 0;
    redraw();
}

void activateRow(int row) {
    const int rowCount = activeRowCount();
    if (row < 0 || row >= rowCount) return;
    selectedRow = row;
    if (selectedTab == TAB_DISPLAY) {
        if (row >= 1 && row <= 3) {
            FeedbackSettingsView_openInlineDropdown(row);
        }
    } else if (selectedTab == TAB_VIBRATION) {
        if (row == 0 || row == 1 || row == 2 || row == 4) {
            FeedbackSettingsView_openInlineDropdown(row);
        }
    } else if (selectedTab == TAB_SOUND) {
        if (!rowEnabled(row)) return;
        const FeedbackSoundItem item =
            FeedbackSettingsView_soundItemAt(hardware, row);
        if (item == FEEDBACK_SOUND_TEST) {
            FeedbackController_testAudio();
            UiManager_showRuntimeToast("AUDIO TEST", "PLAYBACK REQUESTED");
        } else if (item != FEEDBACK_SOUND_VOLUME) {
            FeedbackSettingsView_openInlineDropdown(row);
        }
    } else if (selectedTab == TAB_LED) {
        StatusIndicatorEditor_handleTouch(row);
    } else if (selectedTab == TAB_TIME) {
        FeedbackSettingsView_openInlineDropdown(row);
    }
}

}  // namespace

void FeedbackSettingsEditor_begin(
    FeedbackSettingsEditor_NavigateFn navigateCallback,
    FeedbackSettingsEditor_RedrawFn redrawCallback
) {
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
    StatusIndicatorEditor_begin(redrawCallback);
}

bool FeedbackSettingsEditor_openFromList(int itemIndex) {
    if (itemIndex != TX_MENU_SYSTEM) return false;
    FeedbackSettingsEditor_openSection(FEEDBACK_SECTION_DISPLAY);
    return true;
}

void FeedbackSettingsEditor_openSection(FeedbackSettingsSection section) {
    working = BatterySafety_settings();
    if (!FeedbackHardwareSettings_load(hardware)) {
        hardware = FeedbackHardwareSettings_defaults();
    }
    voiceSettings = hardware.voice;
    clockSettings = DashboardClock_settings();
    StatusIndicatorEditor_openEmbedded();
    selectedTab = section <= FEEDBACK_SECTION_TIME
        ? (uint8_t)section
        : TAB_DISPLAY;
    selectedRow = 0;
    settingsDirty = false;
    hardwareDirty = false;
    clockDirty = false;
    orientationPreviewActive = false;
    orientationPreviewDeadlineMs = 0;
    orientationPreviewAcceptAfterMs = 0;
    orientationPreviewSeconds = 0;
    navigate(SCREEN_TX_FEEDBACK_SETTINGS);
}

bool FeedbackSettingsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_TX_FEEDBACK_SETTINGS;
}

void FeedbackSettingsEditor_render(UiScreen screen) {
    if (screen != SCREEN_TX_FEEDBACK_SETTINGS) return;
    if (selectedTab == TAB_LED) {
        StatusIndicatorEditor_render();
        return;
    }
    FeedbackSettingsView_show(
        working,
        hardware,
        voiceSettings,
        clockSettings,
        selectedTab,
        selectedRow
    );
}

void FeedbackSettingsEditor_handleBack(UiScreen) {
    saveAndReturn();
}

void FeedbackSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (screen != SCREEN_TX_FEEDBACK_SETTINGS) return;
    if (orientationPreviewActive) {
        if ((int32_t)(millis() - orientationPreviewAcceptAfterMs) < 0) return;
        if (mid) confirmOrientation();
        else if (left) revertOrientation(true);
        return;
    }
    if (left) {
        saveAndReturn();
        return;
    }
    if (right) {
        changeTab(selectedTab >= TAB_TIME ? TAB_DISPLAY : selectedTab + 1);
        return;
    }
    const int rowCount = activeRowCount();
    if (up || down) {
        const int direction = up ? -1 : 1;
        for (int attempt = 0; attempt < rowCount; attempt++) {
            selectedRow = (selectedRow + direction + rowCount) % rowCount;
            if (rowEnabled(selectedRow)) break;
        }
    }
    if (selectedTab == TAB_LED) {
        StatusIndicatorEditor_handleEmbeddedInput(up, down, mid);
        return;
    }
    if (up || down) redraw();
    else if (mid) {
        if (selectedTab == TAB_DISPLAY && selectedRow == 0) {
            working.displayBrightnessPercent = (uint8_t)(
                working.displayBrightnessPercent >= 100
                    ? 20 : working.displayBrightnessPercent + 10);
            settingsDirty = true;
            Backlight_configure(working);
            redraw();
        } else if (selectedTab == TAB_VIBRATION && selectedRow == 3 &&
            activePin() >= 0) {
            activeStrength() = (uint8_t)(
                activeStrength() >= 100 ? 0 : activeStrength() + 10);
            settingsDirty = true;
            applyPreview();
            redraw();
        } else if (selectedTab == TAB_SOUND &&
            FeedbackSettingsView_soundItemAt(hardware, selectedRow) ==
                FEEDBACK_SOUND_VOLUME &&
            soundSelected()) {
            activeStrength() = (uint8_t)(
                activeStrength() >= 100 ? 0 : activeStrength() + 10);
            settingsDirty = true;
            applyPreview();
            redraw();
        } else activateRow(selectedRow);
    }
}

void FeedbackSettingsEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen != SCREEN_TX_FEEDBACK_SETTINGS) return;
    if (orientationPreviewActive) {
        if ((int32_t)(millis() - orientationPreviewAcceptAfterMs) < 0) return;
        if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CONFIRM ||
            itemOrAction == UI_GLOBAL_ACTION_DIALOG_OK) {
            confirmOrientation();
        } else if (itemOrAction == UI_GLOBAL_ACTION_DIALOG_CANCEL ||
            itemOrAction == UI_GLOBAL_ACTION_BACK) {
            revertOrientation(true);
        }
        return;
    }
    if (itemOrAction >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        itemOrAction < UI_TABBED_MENU_ACTION_TAB_BASE + 5) {
        changeTab((uint8_t)(
            itemOrAction - UI_TABBED_MENU_ACTION_TAB_BASE));
        return;
    }
    if (selectedTab == TAB_LED) {
        StatusIndicatorEditor_handleTouch(itemOrAction);
        return;
    }
    if (selectedTab == TAB_DISPLAY) {
        if (itemOrAction >= UI_DISPLAY_BRIGHTNESS_BASE &&
            itemOrAction <= UI_DISPLAY_BRIGHTNESS_BASE + 100) {
            working.displayBrightnessPercent = (uint8_t)constrain(
                itemOrAction - UI_DISPLAY_BRIGHTNESS_BASE, 20, 100);
            settingsDirty = true;
            Backlight_configure(working);
            redraw();
            return;
        }
        if (itemOrAction >= UI_DISPLAY_ORIENTATION_BASE &&
            itemOrAction < UI_DISPLAY_ORIENTATION_BASE + 4) {
            static const DisplayOrientation ORIENTATIONS[] = {
                DISPLAY_ORIENTATION_LANDSCAPE,
                DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED,
                DISPLAY_ORIENTATION_PORTRAIT_RIGHT,
                DISPLAY_ORIENTATION_PORTRAIT_LEFT
            };
            startOrientationPreview(
                ORIENTATIONS[itemOrAction - UI_DISPLAY_ORIENTATION_BASE]);
            return;
        }
        if (itemOrAction >= UI_DISPLAY_TIMEOUT_BASE &&
            itemOrAction < UI_DISPLAY_TIMEOUT_BASE + 5) {
            constexpr uint8_t values[] = {0, 1, 2, 5, 10};
            working.displayTimeoutMinutes =
                values[itemOrAction - UI_DISPLAY_TIMEOUT_BASE];
            settingsDirty = true;
            Backlight_configure(working);
            redraw();
            return;
        }
        if (itemOrAction >= UI_DISPLAY_INACTIVITY_BASE &&
            itemOrAction < UI_DISPLAY_INACTIVITY_BASE + 5) {
            constexpr uint8_t values[] = {0, 5, 10, 15, 30};
            working.inactivityAlarmMinutes =
                values[itemOrAction - UI_DISPLAY_INACTIVITY_BASE];
            settingsDirty = true;
            InactivityMonitor_configure(working);
            redraw();
            return;
        }
        if (itemOrAction >= 0 && itemOrAction < 4) activateRow(itemOrAction);
        return;
    }
    if (selectedTab == TAB_TIME) {
        if (itemOrAction >= UI_CLOCK_YEAR_BASE &&
            itemOrAction < UI_CLOCK_YEAR_BASE + 76) {
            clockSettings.year = (uint16_t)(
                2024 + itemOrAction - UI_CLOCK_YEAR_BASE);
            clampClockDay();
        } else if (itemOrAction >= UI_CLOCK_MONTH_BASE &&
            itemOrAction < UI_CLOCK_MONTH_BASE + 12) {
            clockSettings.month = (uint8_t)(
                1 + itemOrAction - UI_CLOCK_MONTH_BASE);
            clampClockDay();
        } else if (itemOrAction >= UI_CLOCK_DAY_BASE &&
            itemOrAction < UI_CLOCK_DAY_BASE + 31) {
            clockSettings.day = (uint8_t)(
                1 + itemOrAction - UI_CLOCK_DAY_BASE);
            clampClockDay();
        } else if (itemOrAction >= UI_CLOCK_HOUR_BASE &&
            itemOrAction < UI_CLOCK_HOUR_BASE + 24) {
            clockSettings.hour = (uint8_t)(
                itemOrAction - UI_CLOCK_HOUR_BASE);
        } else if (itemOrAction >= UI_CLOCK_MINUTE_BASE &&
            itemOrAction < UI_CLOCK_MINUTE_BASE + 60) {
            clockSettings.minute = (uint8_t)(
                itemOrAction - UI_CLOCK_MINUTE_BASE);
        } else if (itemOrAction >= 0 && itemOrAction < 2) {
            activateRow(itemOrAction);
            return;
        } else return;
        clockDirty = true;
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_FEEDBACK_SOUND_MODE_BASE &&
        itemOrAction < UI_FEEDBACK_SOUND_MODE_BASE + 4) {
        hardware.soundOutputMode = (SoundOutputMode)(
            itemOrAction - UI_FEEDBACK_SOUND_MODE_BASE);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        selectedRow = 0;
        applyPreview(true);
        redraw();
        return;
    }
    if (itemOrAction >= UI_FEEDBACK_GPIO_BASE &&
        itemOrAction < UI_FEEDBACK_ACTIVE_LEVEL_BASE) {
        activePin() = FeedbackSettingsView_pinForOption(
            itemOrAction - UI_FEEDBACK_GPIO_BASE, 0);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_FEEDBACK_RX_GPIO_BASE &&
        itemOrAction < UI_FEEDBACK_RX_GPIO_BASE + 100) {
        hardware.voiceRxPin = FeedbackSettingsView_pinForOption(
            itemOrAction - UI_FEEDBACK_RX_GPIO_BASE, 1);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_I2S_BCLK_BASE &&
        itemOrAction < UI_VOICE_I2S_BCLK_BASE + 100) {
        hardware.voiceBclkPin = FeedbackSettingsView_pinForOption(
            itemOrAction - UI_VOICE_I2S_BCLK_BASE, 2);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_I2S_WS_BASE &&
        itemOrAction < UI_VOICE_I2S_WS_BASE + 100) {
        hardware.voiceWordSelectPin = FeedbackSettingsView_pinForOption(
            itemOrAction - UI_VOICE_I2S_WS_BASE, 3);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_I2S_DATA_BASE &&
        itemOrAction < UI_VOICE_I2S_DATA_BASE + 100) {
        hardware.voiceDataPin = FeedbackSettingsView_pinForOption(
            itemOrAction - UI_VOICE_I2S_DATA_BASE, 4);
        FeedbackHardwareSettings_sanitize(hardware);
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (itemOrAction >= UI_FEEDBACK_ACTIVE_LEVEL_BASE &&
        itemOrAction < UI_FEEDBACK_ACTIVE_LEVEL_BASE + 2) {
        if (activePin() < 0 ||
            (selectedTab == TAB_SOUND &&
             hardware.soundOutputMode != SOUND_OUTPUT_TONE)) return;
        activeLevel() = itemOrAction - UI_FEEDBACK_ACTIVE_LEVEL_BASE == 1;
        hardwareDirty = true;
        applyPreview(true);
        redraw();
        return;
    }
    if (itemOrAction >= UI_FEEDBACK_ENABLED_BASE &&
        itemOrAction < UI_FEEDBACK_ENABLED_BASE + 2) {
        if (selectedTab == TAB_SOUND && !soundSelected()) return;
        if (selectedTab == TAB_VIBRATION && hardware.vibrationPin < 0) return;
        activeEnabled() = itemOrAction - UI_FEEDBACK_ENABLED_BASE == 1;
        settingsDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (itemOrAction >= UI_FEEDBACK_KEY_BASE &&
        itemOrAction < UI_FEEDBACK_KEY_BASE + 2) {
        if (selectedTab == TAB_SOUND && !soundSelected()) return;
        if (selectedTab == TAB_VIBRATION && hardware.vibrationPin < 0) return;
        working.keyFeedbackEnabled =
            itemOrAction - UI_FEEDBACK_KEY_BASE == 1;
        settingsDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (itemOrAction >= UI_FEEDBACK_LEVEL_BASE &&
        itemOrAction <= UI_FEEDBACK_LEVEL_BASE + 100) {
        if (selectedTab == TAB_SOUND && !soundSelected()) return;
        if (selectedTab == TAB_VIBRATION && hardware.vibrationPin < 0) return;
        activeStrength() = (uint8_t)constrain(
            itemOrAction - UI_FEEDBACK_LEVEL_BASE,
            0,
            100
        );
        settingsDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_SYSTEM_BASE &&
        itemOrAction < UI_VOICE_SYSTEM_BASE + 2) {
        voiceSettings.systemAlertsEnabled =
            itemOrAction - UI_VOICE_SYSTEM_BASE == 1;
        hardware.voice = voiceSettings;
        hardwareDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_TIMER_BASE &&
        itemOrAction < UI_VOICE_TIMER_BASE + 2) {
        voiceSettings.timerAnnouncementsEnabled =
            itemOrAction - UI_VOICE_TIMER_BASE == 1;
        hardware.voice = voiceSettings;
        hardwareDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_TELEMETRY_BASE &&
        itemOrAction < UI_VOICE_TELEMETRY_BASE + 4) {
        constexpr uint16_t intervals[] = {0, 30, 60, 120};
        voiceSettings.telemetryIntervalSeconds =
            intervals[itemOrAction - UI_VOICE_TELEMETRY_BASE];
        hardware.voice = voiceSettings;
        hardwareDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_MODEL_BASE &&
        itemOrAction < UI_VOICE_MODEL_BASE + 2) {
        voiceSettings.modelConfirmationEnabled =
            itemOrAction - UI_VOICE_MODEL_BASE == 1;
        hardware.voice = voiceSettings;
        hardwareDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (selectedTab == TAB_SOUND &&
        itemOrAction >= UI_VOICE_STARTUP_BASE &&
        itemOrAction < UI_VOICE_STARTUP_BASE + 2) {
        voiceSettings.startupPromptEnabled =
            itemOrAction - UI_VOICE_STARTUP_BASE == 1;
        hardware.voice = voiceSettings;
        hardwareDirty = true;
        applyPreview();
        redraw();
        return;
    }
    if (itemOrAction >= 0 && itemOrAction < activeRowCount()) {
        activateRow(itemOrAction);
    }
}

void FeedbackSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    const int rowCount = activeRowCount();
    if (screen == SCREEN_TX_FEEDBACK_SETTINGS &&
        itemIndex >= 0 && itemIndex < rowCount) {
        selectedRow = itemIndex;
        if (selectedTab == TAB_LED) {
            StatusIndicatorEditor_handleFocus(itemIndex);
        }
    }
}

void FeedbackSettingsEditor_update(UiScreen screen) {
    if (!orientationPreviewActive) return;
    Backlight_keepAwake();
    const int32_t remainingMs =
        (int32_t)(orientationPreviewDeadlineMs - millis());
    if (remainingMs <= 0 || screen != SCREEN_TX_FEEDBACK_SETTINGS) {
        revertOrientation(true);
        return;
    }
    const uint8_t seconds = (uint8_t)((remainingMs + 999) / 1000);
    if (seconds != orientationPreviewSeconds) {
        orientationPreviewSeconds = seconds;
        showOrientationConfirmation();
    }
}

int FeedbackSettingsEditor_lastListIndex() {
    return TX_MENU_SYSTEM;
}
