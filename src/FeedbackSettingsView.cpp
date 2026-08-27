#include "FeedbackSettingsView.h"

#include <stdio.h>

#include "HardwareGpioMap.h"
#include "DisplayOrientation.h"
#include "HardwareProvisioningManager.h"
#include "ModelManager.h"
#include "StatusIndicatorController.h"
#include "UiManager.h"
#include "UiTabbedMenuView.h"

namespace {

constexpr uint8_t TAB_DISPLAY = 0;
constexpr uint8_t TAB_VIBRATION = 1;
constexpr uint8_t TAB_SOUND = 2;
constexpr uint8_t TAB_LED = 3;
constexpr uint8_t TAB_TIME = 4;
constexpr uint8_t PIN_OPTION_CAPACITY = 18;
constexpr uint8_t PIN_SELECTOR_COUNT = 5;

char pinOptions[PIN_SELECTOR_COUNT][256] = {{0}};
int8_t pinValues[PIN_SELECTOR_COUNT][PIN_OPTION_CAPACITY] = {{-1}};
uint8_t pinOptionCount[PIN_SELECTOR_COUNT] = {0};

bool inputUsesPin(int8_t gpio) {
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    for (const RadioInputSlotSettings &input : controls.inputs) {
        if (input.gpio == gpio || input.secondaryGpio == gpio) return true;
    }
    return false;
}

void appendPinOption(uint8_t selector, const char *label, int8_t value) {
    if (selector >= PIN_SELECTOR_COUNT ||
        pinOptionCount[selector] >= PIN_OPTION_CAPACITY) return;
    const size_t used = strlen(pinOptions[selector]);
    const int written = snprintf(
        pinOptions[selector] + used,
        sizeof(pinOptions[selector]) - used,
        "%s%s",
        pinOptionCount[selector] == 0 ? "" : "\n",
        label
    );
    if (written < 0 ||
        (size_t)written >= sizeof(pinOptions[selector]) - used) return;
    pinValues[selector][pinOptionCount[selector]++] = value;
}

int buildPinOptions(
    const FeedbackHardwareSettings &hardware,
    uint8_t selectedTab,
    uint8_t selector
) {
    selector = selector >= PIN_SELECTOR_COUNT ? 0 : selector;
    pinOptions[selector][0] = '\0';
    pinOptionCount[selector] = 0;
    appendPinOption(selector, "NOT SET", -1);
    const int8_t current = selectedTab == TAB_VIBRATION
        ? hardware.vibrationPin
        : selector == 1 ? hardware.voiceRxPin
        : selector == 2 ? hardware.voiceBclkPin
        : selector == 3 ? hardware.voiceWordSelectPin
        : selector == 4 ? hardware.voiceDataPin
        : hardware.soundPin;
    const int8_t assigned[] = {
        hardware.soundPin,
        hardware.voiceRxPin,
        hardware.voiceBclkPin,
        hardware.voiceWordSelectPin,
        hardware.voiceDataPin,
        hardware.vibrationPin
    };
    int selectedOption = 0;
    const uint8_t optionCount = selector == 1
        ? HardwareGpioMap_inputOptionCount()
        : HardwareGpioMap_outputOptionCount();
    for (uint8_t index = 0; index < optionCount; index++) {
        const int8_t gpio = selector == 1
            ? HardwareGpioMap_inputOptionAt(index)
            : HardwareGpioMap_outputOptionAt(index);
        bool usedByOtherFeedback = false;
        for (int8_t assignedPin : assigned) {
            if (assignedPin == gpio && assignedPin != current) {
                usedByOtherFeedback = true;
                break;
            }
        }
        if (gpio != current &&
            (usedByOtherFeedback ||
             HardwareProvisioningManager_isCoreOrCrsfPin(gpio) ||
             inputUsesPin(gpio) ||
             StatusIndicatorController_usesPin(gpio))) continue;
        char label[20];
        snprintf(
            label,
            sizeof(label),
            HardwareGpioMap_isBootStrap(gpio) ? "GPIO %d *" : "GPIO %d",
            gpio
        );
        appendPinOption(selector, label, gpio);
        if (gpio == current) {
            selectedOption = pinOptionCount[selector] - 1;
        }
    }
    return selectedOption;
}

void appendNumberOption(
    char *buffer,
    size_t capacity,
    int &used,
    int value,
    bool twoDigits
) {
    const int written = snprintf(
        buffer + used,
        capacity - (size_t)used,
        used == 0 ? (twoDigits ? "%02d" : "%d") :
            (twoDigits ? "\n%02d" : "\n%d"),
        value
    );
    if (written > 0 && (size_t)written < capacity - (size_t)used) {
        used += written;
    }
}

void buildClockOptions(
    char *buffer,
    size_t capacity,
    int first,
    int last,
    bool twoDigits = false
) {
    buffer[0] = '\0';
    int used = 0;
    for (int value = first; value <= last; value++) {
        appendNumberOption(
            buffer, capacity, used, value, twoDigits
        );
    }
}

}  // namespace

int FeedbackSettingsView_soundRowCount(
    const FeedbackHardwareSettings &hardware
) {
    int count = 1;
    const bool tone = hardware.soundOutputMode == SOUND_OUTPUT_TONE;
    const bool dfPlayer = hardware.soundOutputMode == SOUND_OUTPUT_DFPLAYER;
    const bool i2sVoice =
        hardware.soundOutputMode == SOUND_OUTPUT_I2S_VOICE;
    const bool voice = dfPlayer || i2sVoice;
    count += tone ? 2 : (dfPlayer ? 2 : (i2sVoice ? 3 : 0));
    if (tone || voice) count += 3;
    if (dfPlayer) count += 5;
    else if (i2sVoice) count += 2;
    if (tone || voice) count++;
    return count;
}

FeedbackSoundItem FeedbackSettingsView_soundItemAt(
    const FeedbackHardwareSettings &hardware,
    int row
) {
    if (row < 0) return FEEDBACK_SOUND_ITEM_COUNT;
    FeedbackSoundItem items[13];
    int count = 0;
    items[count++] = FEEDBACK_SOUND_VOICE_TYPE;
    const bool tone = hardware.soundOutputMode == SOUND_OUTPUT_TONE;
    const bool dfPlayer = hardware.soundOutputMode == SOUND_OUTPUT_DFPLAYER;
    const bool i2sVoice =
        hardware.soundOutputMode == SOUND_OUTPUT_I2S_VOICE;
    const bool voice = dfPlayer || i2sVoice;
    if (tone) {
        items[count++] = FEEDBACK_SOUND_BUZZER_GPIO;
        items[count++] = FEEDBACK_SOUND_BUZZER_ACTIVE_LEVEL;
    } else if (dfPlayer) {
        items[count++] = FEEDBACK_SOUND_BUZZER_GPIO;
        items[count++] = FEEDBACK_SOUND_VOICE_RX_GPIO;
    } else if (i2sVoice) {
        items[count++] = FEEDBACK_SOUND_I2S_BCLK_GPIO;
        items[count++] = FEEDBACK_SOUND_I2S_WS_GPIO;
        items[count++] = FEEDBACK_SOUND_I2S_DATA_GPIO;
    }
    if (tone || voice) {
        items[count++] = FEEDBACK_SOUND_ENABLED;
        items[count++] = FEEDBACK_SOUND_VOLUME;
        items[count++] = FEEDBACK_SOUND_KEY_FEEDBACK;
    }
    if (voice) {
        items[count++] = FEEDBACK_SOUND_SYSTEM_VOICE;
        if (dfPlayer) {
            items[count++] = FEEDBACK_SOUND_TIMER_CALLOUTS;
            items[count++] = FEEDBACK_SOUND_TELEMETRY_VOICE;
            items[count++] = FEEDBACK_SOUND_MODEL_CONFIRM;
        }
        items[count++] = FEEDBACK_SOUND_STARTUP_VOICE;
    }
    if (tone || voice) items[count++] = FEEDBACK_SOUND_TEST;
    return row < count ? items[row] : FEEDBACK_SOUND_ITEM_COUNT;
}

void FeedbackSettingsView_show(
    const TransmitterSettings &settings,
    const FeedbackHardwareSettings &hardware,
    const VoiceAudioSettings &voiceSettings,
    const DashboardClockSettings &clock,
    uint8_t selectedTab,
    int selectedRow
) {
    UiTabbedMenuView_setNextLandscapeTabGap(5);
    selectedTab = selectedTab > TAB_TIME ? TAB_DISPLAY : selectedTab;
    static const char *const tabs[] = {
        "DISPLAY", "VIBRATION", "SOUND", "LED", "TIME"
    };

    if (selectedTab == TAB_DISPLAY) {
        static char labels[4][40];
        static const char *items[4];
        const char *timeout = settings.displayTimeoutMinutes == 0 ? "NEVER" :
            settings.displayTimeoutMinutes == 1 ? "1 MIN" :
            settings.displayTimeoutMinutes == 2 ? "2 MIN" :
            settings.displayTimeoutMinutes == 10 ? "10 MIN" : "5 MIN";
        const char *inactivity = settings.inactivityAlarmMinutes == 0 ? "OFF" :
            settings.inactivityAlarmMinutes == 5 ? "5 MIN" :
            settings.inactivityAlarmMinutes == 15 ? "15 MIN" :
            settings.inactivityAlarmMinutes == 30 ? "30 MIN" : "10 MIN";
        snprintf(labels[0], sizeof(labels[0]), "BRIGHTNESS  %u%%",
            settings.displayBrightnessPercent);
        snprintf(labels[1], sizeof(labels[1]), "ORIENTATION  %s",
            DisplayOrientation_label(DisplayOrientation_current()));
        snprintf(labels[2], sizeof(labels[2]), "TIMEOUT  %s", timeout);
        snprintf(labels[3], sizeof(labels[3]), "INACTIVITY WARNING  %s",
            inactivity);
        for (int row = 0; row < 4; row++) items[row] = labels[row];
        const DisplayOrientation orientation = DisplayOrientation_current();
        const int orientationOption =
            orientation == DISPLAY_ORIENTATION_LANDSCAPE ? 0 :
            orientation == DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED ? 1 :
            orientation == DISPLAY_ORIENTATION_PORTRAIT_RIGHT ? 2 : 3;
        const UiInlineDropdownSpec dropdowns[] = {
            {1, "LANDSCAPE\nLANDSCAPE FLIPPED\nPORTRAIT\nPORTRAIT FLIPPED",
                orientationOption, UI_DISPLAY_ORIENTATION_BASE, 190},
            {2, "NEVER\n1 MIN\n2 MIN\n5 MIN\n10 MIN",
                settings.displayTimeoutMinutes == 0 ? 0 :
                    settings.displayTimeoutMinutes == 1 ? 1 :
                    settings.displayTimeoutMinutes == 2 ? 2 :
                    settings.displayTimeoutMinutes == 10 ? 4 : 3,
                UI_DISPLAY_TIMEOUT_BASE, 140},
            {3, "OFF\n5 MIN\n10 MIN\n15 MIN\n30 MIN",
                settings.inactivityAlarmMinutes == 0 ? 0 :
                    settings.inactivityAlarmMinutes == 5 ? 1 :
                    settings.inactivityAlarmMinutes == 15 ? 3 :
                    settings.inactivityAlarmMinutes == 30 ? 4 : 2,
                UI_DISPLAY_INACTIVITY_BASE, 140}
        };
        const UiInlineSliderSpec slider = {
            0, 20, 100, settings.displayBrightnessPercent, 10,
            UI_DISPLAY_BRIGHTNESS_BASE, 180
        };
        UiManager_showTabbedMenuWithControls(
            "SYSTEM SETTINGS", tabs, 5, selectedTab, -1,
            items, 4, selectedRow, "",
            dropdowns, 3, &slider, 1
        );
        return;
    }

    if (selectedTab == TAB_TIME) {
        static const char *const items[] = {"DATE", "TIME"};
        static char years[400];
        static char months[40];
        static char days[96];
        static char hours[72];
        static char minutes[180];
        static bool optionsReady = false;
        if (!optionsReady) {
            buildClockOptions(years, sizeof(years), 2024, 2099);
            buildClockOptions(months, sizeof(months), 1, 12, true);
            buildClockOptions(days, sizeof(days), 1, 31, true);
            buildClockOptions(hours, sizeof(hours), 0, 23, true);
            buildClockOptions(minutes, sizeof(minutes), 0, 59, true);
            optionsReady = true;
        }
        const UiInlineDropdownSpec dropdowns[] = {
            {0, years, constrain((int)clock.year - 2024, 0, 75),
                UI_CLOCK_YEAR_BASE, 100, 148},
            {0, months, constrain((int)clock.month - 1, 0, 11),
                UI_CLOCK_MONTH_BASE, 82, 254},
            {0, days, constrain((int)clock.day - 1, 0, 30),
                UI_CLOCK_DAY_BASE, 82, 342},
            {1, hours, constrain((int)clock.hour, 0, 23),
                UI_CLOCK_HOUR_BASE, 82, 254},
            {1, minutes, constrain((int)clock.minute, 0, 59),
                UI_CLOCK_MINUTE_BASE, 82, 342}
        };
        UiManager_showTabbedMenuWithControls(
            "SYSTEM SETTINGS", tabs, 5, selectedTab, -1,
            items, 2, selectedRow,
            "DATE AND TIME SAVE WHEN LEAVING SYSTEM SETTINGS",
            dropdowns, 5, nullptr, 0
        );
        return;
    }

    const bool vibration = selectedTab == TAB_VIBRATION;
    if (selectedTab == TAB_SOUND) {
        const bool tone = hardware.soundOutputMode == SOUND_OUTPUT_TONE;
        const bool dfPlayer =
            hardware.soundOutputMode == SOUND_OUTPUT_DFPLAYER;
        const bool i2sVoice =
            hardware.soundOutputMode == SOUND_OUTPUT_I2S_VOICE;
        const bool voiceConfigured =
            (dfPlayer && hardware.soundPin >= 0 &&
             hardware.voiceRxPin >= 0) ||
            (i2sVoice && hardware.voiceBclkPin >= 0 &&
             hardware.voiceWordSelectPin >= 0 &&
             hardware.voiceDataPin >= 0);
        const bool configured =
            (tone && hardware.soundPin >= 0) || voiceConfigured;
        static char labels[13][40];
        static const char *items[13];
        UiInlineDropdownSpec dropdowns[11];
        int dropdownCount = 0;
        int sliderRow = -1;
        const char *mode = tone ? "BUZZER" :
            (dfPlayer ? "DFPLAYER" :
             (i2sVoice ? "MAX98357A" : "NOT SET"));
        const char *telemetry =
            voiceSettings.telemetryIntervalSeconds == 30 ? "30 SEC" :
            voiceSettings.telemetryIntervalSeconds == 60 ? "1 MIN" :
            voiceSettings.telemetryIntervalSeconds == 120 ? "2 MIN" : "OFF";
        const int telemetryOption =
            voiceSettings.telemetryIntervalSeconds == 30 ? 1 :
            voiceSettings.telemetryIntervalSeconds == 60 ? 2 :
            voiceSettings.telemetryIntervalSeconds == 120 ? 3 : 0;
        const int rowCount = FeedbackSettingsView_soundRowCount(hardware);
        for (int row = 0; row < rowCount; row++) {
            items[row] = labels[row];
            const FeedbackSoundItem item =
                FeedbackSettingsView_soundItemAt(hardware, row);
            UiInlineDropdownSpec spec;
            bool hasDropdown = true;
            switch (item) {
                case FEEDBACK_SOUND_VOICE_TYPE:
                    snprintf(labels[row], sizeof(labels[row]),
                        "AUDIO TYPE  %s", mode);
                    spec = {row, "NOT SET\nBUZZER\nDFPLAYER\nMAX98357A",
                        hardware.soundOutputMode,
                        UI_FEEDBACK_SOUND_MODE_BASE, 160};
                    break;
                case FEEDBACK_SOUND_BUZZER_GPIO:
                    snprintf(labels[row], sizeof(labels[row]), "%s",
                        dfPlayer ? "UART TX GPIO" : "OUTPUT GPIO");
                    spec = {row, pinOptions[0],
                        buildPinOptions(hardware, selectedTab, 0),
                        UI_FEEDBACK_GPIO_BASE, 150};
                    break;
                case FEEDBACK_SOUND_VOICE_RX_GPIO:
                    snprintf(labels[row], sizeof(labels[row]), "UART RX GPIO");
                    spec = {row, pinOptions[1],
                        buildPinOptions(hardware, selectedTab, 1),
                        UI_FEEDBACK_RX_GPIO_BASE, 145};
                    break;
                case FEEDBACK_SOUND_I2S_BCLK_GPIO:
                    snprintf(labels[row], sizeof(labels[row]), "I2S BCLK GPIO");
                    spec = {row, pinOptions[2],
                        buildPinOptions(hardware, selectedTab, 2),
                        UI_VOICE_I2S_BCLK_BASE, 145};
                    break;
                case FEEDBACK_SOUND_I2S_WS_GPIO:
                    snprintf(labels[row], sizeof(labels[row]), "I2S LRC / WS GPIO");
                    spec = {row, pinOptions[3],
                        buildPinOptions(hardware, selectedTab, 3),
                        UI_VOICE_I2S_WS_BASE, 145};
                    break;
                case FEEDBACK_SOUND_I2S_DATA_GPIO:
                    snprintf(labels[row], sizeof(labels[row]), "I2S DIN GPIO");
                    spec = {row, pinOptions[4],
                        buildPinOptions(hardware, selectedTab, 4),
                        UI_VOICE_I2S_DATA_BASE, 145};
                    break;
                case FEEDBACK_SOUND_BUZZER_ACTIVE_LEVEL:
                    snprintf(labels[row], sizeof(labels[row]),
                        "ACTIVE LEVEL  %s",
                        hardware.soundActiveHigh ? "HIGH" : "LOW");
                    spec = {row, "LOW\nHIGH",
                        hardware.soundActiveHigh ? 1 : 0,
                        UI_FEEDBACK_ACTIVE_LEVEL_BASE, 120};
                    break;
                case FEEDBACK_SOUND_ENABLED:
                    snprintf(labels[row], sizeof(labels[row]),
                        "AUDIO ENABLED  %s", settings.soundEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON", settings.soundEnabled ? 1 : 0,
                        UI_FEEDBACK_ENABLED_BASE, 110};
                    break;
                case FEEDBACK_SOUND_VOLUME:
                    snprintf(labels[row], sizeof(labels[row]), "VOLUME  %u%%",
                        settings.soundVolumePercent);
                    sliderRow = row;
                    hasDropdown = false;
                    break;
                case FEEDBACK_SOUND_KEY_FEEDBACK:
                    snprintf(labels[row], sizeof(labels[row]), "KEY FEEDBACK  %s",
                        settings.keyFeedbackEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON", settings.keyFeedbackEnabled ? 1 : 0,
                        UI_FEEDBACK_KEY_BASE, 110};
                    break;
                case FEEDBACK_SOUND_SYSTEM_VOICE:
                    snprintf(labels[row], sizeof(labels[row]), "SYSTEM VOICE  %s",
                        voiceSettings.systemAlertsEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON",
                        voiceSettings.systemAlertsEnabled ? 1 : 0,
                        UI_VOICE_SYSTEM_BASE, 110};
                    break;
                case FEEDBACK_SOUND_TIMER_CALLOUTS:
                    snprintf(labels[row], sizeof(labels[row]), "TIMER CALLOUTS  %s",
                        voiceSettings.timerAnnouncementsEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON",
                        voiceSettings.timerAnnouncementsEnabled ? 1 : 0,
                        UI_VOICE_TIMER_BASE, 110};
                    break;
                case FEEDBACK_SOUND_TELEMETRY_VOICE:
                    snprintf(labels[row], sizeof(labels[row]),
                        "TELEMETRY VOICE  %s", telemetry);
                    spec = {row, "OFF\n30 SEC\n1 MIN\n2 MIN", telemetryOption,
                        UI_VOICE_TELEMETRY_BASE, 130};
                    break;
                case FEEDBACK_SOUND_MODEL_CONFIRM:
                    snprintf(labels[row], sizeof(labels[row]), "MODEL CONFIRM  %s",
                        voiceSettings.modelConfirmationEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON",
                        voiceSettings.modelConfirmationEnabled ? 1 : 0,
                        UI_VOICE_MODEL_BASE, 110};
                    break;
                case FEEDBACK_SOUND_STARTUP_VOICE:
                    snprintf(labels[row], sizeof(labels[row]), "STARTUP VOICE  %s",
                        voiceSettings.startupPromptEnabled ? "ON" : "OFF");
                    spec = {row, "OFF\nON",
                        voiceSettings.startupPromptEnabled ? 1 : 0,
                        UI_VOICE_STARTUP_BASE, 110};
                    break;
                case FEEDBACK_SOUND_TEST:
                    snprintf(labels[row], sizeof(labels[row]), "TEST AUDIO");
                    hasDropdown = false;
                    break;
                default:
                    labels[row][0] = '\0';
                    hasDropdown = false;
                    break;
            }
            if (hasDropdown && dropdownCount < 11) {
                dropdowns[dropdownCount++] = spec;
            }
        }
        const UiInlineSliderSpec slider = {
            sliderRow, 0, 100, settings.soundVolumePercent, 10,
            UI_FEEDBACK_LEVEL_BASE, 160};
        const bool bootStrap =
            HardwareGpioMap_isBootStrap(hardware.soundPin) ||
            HardwareGpioMap_isBootStrap(hardware.voiceRxPin) ||
            HardwareGpioMap_isBootStrap(hardware.voiceBclkPin) ||
            HardwareGpioMap_isBootStrap(hardware.voiceWordSelectPin) ||
            HardwareGpioMap_isBootStrap(hardware.voiceDataPin);
        UiManager_showTabbedMenuWithControls(
            "SYSTEM SETTINGS", tabs, 5, selectedTab, -1,
            items, rowCount, selectedRow,
            !voiceConfigured && i2sVoice
                ? "SET BCLK + LRC + DIN GPIO TO ENABLE VOICE"
                : (!voiceConfigured && dfPlayer
                    ? "SET UART TX + RX GPIO TO ENABLE VOICE"
                : (hardware.soundOutputMode == SOUND_OUTPUT_DISABLED
                    ? "SELECT AN AUDIO TYPE TO CONFIGURE SOUND"
                : (bootStrap
                    ? "* GPIO45/46 MUST NOT BE FORCED AT BOOT" : ""))),
            dropdowns, dropdownCount,
            sliderRow >= 0 ? &slider : nullptr, sliderRow >= 0 ? 1 : 0
        );
        for (int row = 0; row < rowCount; row++) {
            if (FeedbackSettingsView_soundItemAt(hardware, row) ==
                FEEDBACK_SOUND_TEST) {
                UiTabbedMenuView_setItemEnabled(row, configured);
                break;
            }
        }
        return;
    }
    const int8_t pin = vibration ? hardware.vibrationPin : hardware.soundPin;
    const bool configured = pin >= 0;
    const bool activeHigh = vibration
        ? hardware.vibrationActiveHigh
        : hardware.soundActiveHigh;
    const bool enabled = vibration
        ? settings.vibrationEnabled
        : settings.soundEnabled;
    const uint8_t level = vibration
        ? settings.vibrationStrengthPercent
        : settings.soundVolumePercent;

    static char labels[5][36];
    static const char *items[5];
    snprintf(labels[0], sizeof(labels[0]), "OUTPUT GPIO");
    snprintf(labels[1], sizeof(labels[1]), "ACTIVE LEVEL");
    snprintf(labels[2], sizeof(labels[2]), "%s ENABLED",
        vibration ? "VIBRATION" : "SOUND");
    snprintf(labels[3], sizeof(labels[3]), "LEVEL  %u%%", level);
    snprintf(labels[4], sizeof(labels[4]), "KEY FEEDBACK");
    for (int row = 0; row < 5; row++) items[row] = labels[row];

    const int selectedPin = buildPinOptions(hardware, selectedTab, 0);
    const UiInlineDropdownSpec dropdowns[] = {
        {0, pinOptions[0], selectedPin, UI_FEEDBACK_GPIO_BASE, 150},
        {1, "LOW\nHIGH", activeHigh ? 1 : 0,
            UI_FEEDBACK_ACTIVE_LEVEL_BASE, 130},
        {2, "OFF\nON", enabled ? 1 : 0,
            UI_FEEDBACK_ENABLED_BASE, 120},
        {4, "OFF\nON", settings.keyFeedbackEnabled ? 1 : 0,
            UI_FEEDBACK_KEY_BASE, 120}
    };
    const UiInlineSliderSpec slider = {
        3, 0, 100, level, 10, UI_FEEDBACK_LEVEL_BASE, 170
    };
    UiManager_showTabbedMenuWithControls(
        "SYSTEM SETTINGS",
        tabs,
        5,
        selectedTab,
        -1,
        items,
        5,
        selectedRow,
        HardwareGpioMap_isBootStrap(pin)
            ? "* GPIO45/46 MUST NOT BE FORCED AT BOOT"
            : "",
        dropdowns,
        4,
        &slider,
        1
    );
    for (int row = 1; row < 5; row++) {
        UiTabbedMenuView_setItemEnabled(row, configured);
    }
}

int8_t FeedbackSettingsView_pinForOption(int optionIndex, uint8_t selector) {
    selector = selector >= PIN_SELECTOR_COUNT ? 0 : selector;
    return optionIndex >= 0 && optionIndex < pinOptionCount[selector]
        ? pinValues[selector][optionIndex]
        : -1;
}

bool FeedbackSettingsView_openInlineDropdown(int row) {
    return UiTabbedMenuView_openDropdownForItem(row);
}
