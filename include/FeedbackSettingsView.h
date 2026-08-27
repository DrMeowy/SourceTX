#ifndef FEEDBACK_SETTINGS_VIEW_H
#define FEEDBACK_SETTINGS_VIEW_H

#include "FeedbackHardwareSettings.h"
#include "DashboardClock.h"
#include "Types.h"
#include "VoiceAudioSettings.h"

static constexpr int UI_FEEDBACK_GPIO_BASE = 9000;
static constexpr int UI_FEEDBACK_ACTIVE_LEVEL_BASE = 9100;
static constexpr int UI_FEEDBACK_ENABLED_BASE = 9200;
static constexpr int UI_FEEDBACK_KEY_BASE = 9300;
static constexpr int UI_FEEDBACK_LEVEL_BASE = 9400;
static constexpr int UI_DISPLAY_BRIGHTNESS_BASE = 9500;
static constexpr int UI_DISPLAY_TIMEOUT_BASE = 9600;
static constexpr int UI_DISPLAY_INACTIVITY_BASE = 9700;
static constexpr int UI_DISPLAY_ORIENTATION_BASE = 9800;
static constexpr int UI_FEEDBACK_SOUND_MODE_BASE = 9800;
static constexpr int UI_FEEDBACK_RX_GPIO_BASE = 9900;
static constexpr int UI_VOICE_SYSTEM_BASE = 10000;
static constexpr int UI_VOICE_TIMER_BASE = 10100;
static constexpr int UI_VOICE_TELEMETRY_BASE = 10200;
static constexpr int UI_VOICE_MODEL_BASE = 10300;
static constexpr int UI_VOICE_STARTUP_BASE = 10400;
static constexpr int UI_VOICE_I2S_BCLK_BASE = 10500;
static constexpr int UI_VOICE_I2S_WS_BASE = 10600;
static constexpr int UI_VOICE_I2S_DATA_BASE = 10700;
static constexpr int UI_CLOCK_YEAR_BASE = 25000;
static constexpr int UI_CLOCK_MONTH_BASE = 25100;
static constexpr int UI_CLOCK_DAY_BASE = 25200;
static constexpr int UI_CLOCK_HOUR_BASE = 25300;
static constexpr int UI_CLOCK_MINUTE_BASE = 25400;

enum FeedbackSoundItem : uint8_t {
    FEEDBACK_SOUND_VOICE_TYPE = 0,
    FEEDBACK_SOUND_BUZZER_GPIO,
    FEEDBACK_SOUND_VOICE_RX_GPIO,
    FEEDBACK_SOUND_I2S_BCLK_GPIO,
    FEEDBACK_SOUND_I2S_WS_GPIO,
    FEEDBACK_SOUND_I2S_DATA_GPIO,
    FEEDBACK_SOUND_BUZZER_ACTIVE_LEVEL,
    FEEDBACK_SOUND_ENABLED,
    FEEDBACK_SOUND_VOLUME,
    FEEDBACK_SOUND_KEY_FEEDBACK,
    FEEDBACK_SOUND_SYSTEM_VOICE,
    FEEDBACK_SOUND_TIMER_CALLOUTS,
    FEEDBACK_SOUND_TELEMETRY_VOICE,
    FEEDBACK_SOUND_MODEL_CONFIRM,
    FEEDBACK_SOUND_STARTUP_VOICE,
    FEEDBACK_SOUND_TEST,
    FEEDBACK_SOUND_ITEM_COUNT
};

void FeedbackSettingsView_show(
    const TransmitterSettings &settings,
    const FeedbackHardwareSettings &hardware,
    const VoiceAudioSettings &voiceSettings,
    const DashboardClockSettings &clock,
    uint8_t selectedTab,
    int selectedRow
);
int8_t FeedbackSettingsView_pinForOption(int optionIndex, uint8_t selector);
bool FeedbackSettingsView_openInlineDropdown(int row);
int FeedbackSettingsView_soundRowCount(
    const FeedbackHardwareSettings &hardware);
FeedbackSoundItem FeedbackSettingsView_soundItemAt(
    const FeedbackHardwareSettings &hardware,
    int row);

#endif
