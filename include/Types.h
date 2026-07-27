#ifndef TYPES_H
#define TYPES_H

#include <Arduino.h>
#include "Config.h"

// ==========================================================
// SYSTEM MODES
// ==========================================================

enum SystemMode {
    SYSTEM_MODE_TX = 0,
    SYSTEM_MODE_MAINTENANCE,
    SYSTEM_MODE_ERROR
};

// ==========================================================
// DASHBOARD FOCUS
// ==========================================================

enum DashboardFocus {
    DASH_FOCUS_NONE = 0,
    DASH_FOCUS_TIMER,
    DASH_FOCUS_MODEL,
    DASH_FOCUS_TX,
    DASH_FOCUS_TRIM,
    DASH_FOCUS_SERVO,
    DASH_FOCUS_EXPO,
    DASH_FOCUS_MIXERS,
    DASH_FOCUS_SETTINGS
};

// ==========================================================
// BOTTOM NAV
// Current bottom dock:
// ELRS MODULE | SETTINGS
// ==========================================================

enum BottomNavItem {
    BOTTOM_ELRS = 0,
    BOTTOM_SETTINGS,
    BOTTOM_COUNT
};

// ==========================================================
// UI SCREENS
// ==========================================================

enum UiScreen {
    SCREEN_DASHBOARD = 0,
    SCREEN_MODEL_SELECT,
    SCREEN_ELRS,
    SCREEN_SETTINGS_ROOT,
    SCREEN_SETTINGS_BASIC,
    SCREEN_SETTINGS_ADVANCED,
    SCREEN_SETTINGS_TRANSMITTER,
    SCREEN_SETTINGS_RECEIVER,

    // ---- Added in Stage 2 (Basic Settings editors) ----
    // Appended after the existing values so every pre-existing
    // UiScreen constant keeps its original integer value; nothing
    // in the project compares UiScreen against a raw int (verified
    // by grep before adding these), but this keeps it that way.

    // Shared "pick a channel 1-16" screen, reused by every
    // per-channel editor below. Which editor opens after a channel
    // is picked is tracked separately (see BasicEditKind in
    // MenuManager.cpp), not by having one screen per combination.
    SCREEN_BASIC_CHANNEL_PICK,

    // Value-editing screens, one per Basic Settings item that
    // operates on a single picked channel.
    SCREEN_BASIC_EDIT_REVERSE,
    SCREEN_BASIC_EDIT_ENDPOINTS,
    SCREEN_BASIC_EDIT_TRIM,
    SCREEN_BASIC_EDIT_EXPO,
    SCREEN_BASIC_EDIT_RATE,
    SCREEN_BASIC_EDIT_CHANNEL_MAP,
    SCREEN_BASIC_INPUT_MAP,
    SCREEN_BASIC_INPUT_EDIT,

    // Stick calibration wizard. Structurally different from the
    // per-channel editors above -- this is a guided multi-step
    // capture (steering min/center/max, then throttle min/center/max)
    // driven by live stick position, not a stored-value editor.
    SCREEN_BASIC_CALIBRATION,

    // Per-model steering/throttle center dead-zone editor.
    SCREEN_BASIC_DEAD_ZONE,

    // Per-slot model management. Choosing a model row opens actions; it does
    // not change the active model until Select is explicitly chosen.
    SCREEN_MODEL_ACTIONS,
    SCREEN_MODEL_RENAME,
    SCREEN_MODEL_CONFIRM,

    // Read-only live view of all 16 output channels. Appended to preserve
    // existing UiScreen integer values.
    SCREEN_CHANNEL_MONITOR,
    SCREEN_SERVO_VIEW,
    SCREEN_OUTPUT_TEST_SAFETY_CHECK,
    SCREEN_INPUT_MONITOR,

    // CRSF device discovery and ExpressLRS parameter browser. Kept as a
    // separate feature module so protocol state and menu state do not grow
    // into MenuManager.
    SCREEN_CRSF_DEVICES,
    SCREEN_CRSF_PARAMETERS,
    SCREEN_CRSF_PARAMETER_EDIT,
    SCREEN_CRSF_COMMAND,

    SCREEN_ADV_FAILSAFE,
    SCREEN_ADV_THROTTLE_CURVE,
    SCREEN_ADV_MIXES,
    SCREEN_ADV_MIX_EDIT,
    SCREEN_ADV_VALUE_EDIT,
    SCREEN_ADV_THROTTLE_HOLD,
    SCREEN_STARTUP_PREFLIGHT,
    SCREEN_TX_BATTERY_SETTINGS,
    SCREEN_TX_BATTERY_VALUE_EDIT,
    SCREEN_TX_DIAGNOSTICS,
    SCREEN_TX_ABOUT,
    SCREEN_BOOT_SPLASH,
    SCREEN_TX_ALERT_HISTORY,
    SCREEN_ADV_STEERING_SPEED,
    SCREEN_TX_DISPLAY_SETTINGS,
    SCREEN_TX_DISPLAY_VALUE_EDIT,
    SCREEN_MODEL_TIMER_SETTINGS,
    SCREEN_MODEL_TIMER_VALUE_EDIT,

    // Destructive, confirmation-gated model layouts. Appended so existing
    // screen identifiers retain their current numeric values.
    SCREEN_MODEL_TEMPLATE,

    // Radio-level settings implemented after v0.16. Kept separate from the
    // existing battery/display editor so neither module becomes monolithic.
    SCREEN_TX_SYSTEM_SETTINGS,
    SCREEN_TX_SWITCH_SETTINGS,
    SCREEN_TX_BOOT_SETTINGS,
    SCREEN_TX_THEME_SETTINGS,
    SCREEN_TX_ALARM_SETTINGS,
    SCREEN_TX_FEEDBACK_SETTINGS,
    SCREEN_TX_UPDATE,
    SCREEN_TX_SYSTEM_VALUE_EDIT,

    // Confirmation-gated radio reset from the centered About page.
    SCREEN_TX_FACTORY_RESET_CONFIRM,

    // Surface-radio brake pulsing, appended to preserve all prior screen IDs.
    SCREEN_ADV_BRAKE_ABS,

    // Per-model surface driving controls. Kept in a focused editor rather
    // than expanding the already-large general advanced-settings module.
    SCREEN_ADV_DRIVE_PROFILES,
    SCREEN_ADV_DRIVE_PROFILE_EDIT,
    SCREEN_ADV_4WS,

    SCREEN_TELEMETRY,
    SCREEN_TELEMETRY_PAGE,
    SCREEN_TELEMETRY_LOG,
    SCREEN_RX_FAILSAFE_SYNC,

    // Appended for the v1.00 model identity and persistent clock editors.
    SCREEN_MODEL_DESCRIPTION,
    SCREEN_TX_DATE_TIME_SETTINGS,
    SCREEN_TX_DATE_TIME_VALUE_EDIT,
    SCREEN_MODEL_IMAGE_SELECT,

    // Signed OTA workflow screens. Appended to preserve all existing IDs.
    SCREEN_TX_UPDATE_WIFI,
    SCREEN_TX_UPDATE_PASSWORD
};

// ==========================================================
// BUTTON STATE
// ==========================================================

struct ButtonState {
    bool isPressed = false;
    unsigned long pressTime = 0;
    unsigned long lastFire = 0;
};

// ==========================================================
// STICK CALIBRATION
// ==========================================================

struct StickCalibration {
    int steering_min;
    int steering_center;
    int steering_max;

    int throttle_min;
    int throttle_center;
    int throttle_max;
};

// ==========================================================
// TELEMETRY STATE
// ==========================================================

struct TelemetryState {
    int8_t rssi = 0;
    int8_t rssi2 = 0;
    uint8_t lq = 0;
    int8_t snr = 0;
    uint8_t activeAntenna = 0;
    uint8_t rfMode = 0;
    uint8_t txPowerIndex = 0;
    uint16_t txPowerMw = 0;
    int8_t downlinkRssi = 0;
    uint8_t downlinkLq = 0;
    int8_t downlinkSnr = 0;
    int8_t minimumRssi = 0;
    uint8_t minimumLq = 0;
    bool linkSampleSeen = false;

    uint32_t receiverVoltageMv = 0;
    uint32_t receiverCurrentMa = 0;
    uint32_t receiverCapacityMah = 0;
    uint8_t receiverRemainingPercent = 0;
    uint32_t receiverBatteryUpdateMs = 0;

    bool gpsSeen = false;
    int32_t latitudeDegE7 = 0;
    int32_t longitudeDegE7 = 0;
    uint16_t groundSpeedDeciKph = 0;
    uint16_t headingCentiDeg = 0;
    int16_t altitudeM = 0;
    uint8_t satellites = 0;
    uint32_t gpsUpdateMs = 0;

    bool varioSeen = false;
    int16_t verticalSpeedCms = 0;
    uint32_t varioUpdateMs = 0;

    bool attitudeSeen = false;
    int16_t pitchRadX10000 = 0;
    int16_t rollRadX10000 = 0;
    int16_t yawRadX10000 = 0;
    uint32_t attitudeUpdateMs = 0;

    bool flightModeSeen = false;
    char flightMode[20] = {0};
    uint32_t flightModeUpdateMs = 0;

    uint32_t lastUpdateMs = 0;
    bool online = false;
};

// ==========================================================
// RC CHANNEL SNAPSHOT
// ==========================================================

struct RcChannelState {
    uint16_t channels[CRSF_CHANNEL_COUNT];

    // Raw and filtered transmitter input slots. Output channels are kept
    // separate above: AUX1 does not imply CH1.
    int rawInputs[8] = {0};
    int filteredInputs[8] = {0};

    uint32_t lastUpdateMs = 0;
    uint32_t updateCount = 0;
    uint16_t maxUpdateGapMs = 0;
    uint32_t lockMissCount = 0;
};

// ==========================================================
// CHANNEL EXPANSION
// ==========================================================

enum ChannelSource {
    SRC_NONE = 0,
    SRC_AUX_1,
    SRC_AUX_2,
    SRC_AUX_3,
    SRC_AUX_4,
    SRC_AUX_5,
    SRC_AUX_6,
    SRC_AUX_7,
    SRC_AUX_8,
    SRC_LOGICAL_MIX
};

constexpr uint8_t RADIO_INPUT_SLOT_COUNT = 8;

constexpr uint8_t TOUCH_CONTROL_COUNT = 8;

enum TouchControlType : uint8_t {
    TOUCH_CONTROL_MOMENTARY = 0,
    TOUCH_CONTROL_TOGGLE_2POS,
    TOUCH_CONTROL_TOGGLE_3POS
};

struct TouchControlConfig {
    bool enabled = false;
    uint8_t inputSlot = 0;
    TouchControlType type = TOUCH_CONTROL_MOMENTARY;
};

struct TouchControlLayout {
    TouchControlConfig controls[TOUCH_CONTROL_COUNT];
};

enum RadioInputFunction : uint8_t {
    RADIO_INPUT_DISABLED = 0,
    RADIO_INPUT_STEERING,
    RADIO_INPUT_THROTTLE,
    RADIO_INPUT_ANALOG,
    RADIO_INPUT_SWITCH_2POS,
    RADIO_INPUT_SWITCH_3POS,
    RADIO_INPUT_BUTTON
};

struct RadioInputSlotSettings {
    int8_t gpio = -1;
    RadioInputFunction function = RADIO_INPUT_DISABLED;
    int minimum = 0;
    int center = ADC_MAX_VALUE / 2;
    int maximum = ADC_MAX_VALUE;
    uint8_t deadZonePercent = 2;
    // Set by guided calibration when physical positive travel produces a
    // numerically lower ADC value. This keeps LEFT/RIGHT and
    // BRAKE/FORWARD semantics independent of potentiometer wiring.
    bool calibratedInverted = false;
};

struct ChannelConfig {
    ChannelSource source = SRC_NONE;

    bool reversed = false;

    uint16_t minOut = CRSF_CHANNEL_MIN;
    uint16_t midOut = CRSF_CHANNEL_MID;
    uint16_t maxOut = CRSF_CHANNEL_MAX;

    int8_t trim = 0;
    int8_t expo = 0;
    uint8_t rate = 100;
};

// ==========================================================
// ADVANCED MODEL CONTROL
// ==========================================================

enum FailsafeMode : uint8_t {
    FAILSAFE_HOLD = 0,
    FAILSAFE_NEUTRAL,
    FAILSAFE_CUSTOM
};

struct FailsafeConfig {
    FailsafeMode mode = FAILSAFE_HOLD;
    // Stored as signed percentages for a future receiver-sync stage.
    // This profile is never injected into live output by the editor.
    int8_t channelPercent[CRSF_CHANNEL_COUNT] = {0};
};

struct ThrottleCurveSideConfig {
    bool enabled = false;
    // Power at 0, 25, 50, 75, and 100 percent trigger travel.
    int8_t points[5] = {0, 25, 50, 75, 100};
};

struct ThrottleCurveConfig {
    // Calibrated center -> maximum is the physical forward side. Calibrated
    // center -> minimum is the physical brake/reverse side.
    ThrottleCurveSideConfig forward;
    ThrottleCurveSideConfig brakeReverse;
};

enum ModelMixSource : uint8_t {
    MODEL_MIX_STEERING = 0,
    MODEL_MIX_THROTTLE
};

struct ModelMixConfig {
    bool enabled = false;
    ModelMixSource source = MODEL_MIX_STEERING;
    uint8_t destinationChannel = 0;  // 0-based CH1..CH16
    int8_t weightPercent = 0;
};

constexpr uint8_t MODEL_MIX_COUNT = 4;

struct ThrottleHoldConfig {
    // Enables the dedicated action button and the Advanced Settings control.
    // Active/inactive is runtime safety state, not persistent model data.
    bool enabled = false;
    int8_t holdPercent = 0;
};

struct SteeringSpeedConfig {
    // 100% is direct response. Lower values progressively limit how quickly
    // steering can move, with independent outward and center-return rates.
    bool enabled = false;
    uint8_t turnPercent = 100;
    uint8_t returnPercent = 100;
};

struct BrakeAbsConfig {
    // Pulses only the physical brake/reverse half of the throttle input.
    bool enabled = false;
    uint8_t triggerPercent = 30;
    // Percentage released toward neutral during the off half of each pulse.
    uint8_t releasePercent = 50;
    uint8_t pulseRateHz = 10;
};

constexpr uint8_t DRIVE_PROFILE_COUNT = 3;

struct DriveProfileConfig {
    // Profiles are an additional response layer over the model's base tune.
    // 100/0 is transparent, which keeps migrated models bit-for-bit familiar.
    uint8_t steeringRatePercent = 100;
    int8_t steeringExpoPercent = 0;
    uint8_t throttleRatePercent = 100;
    int8_t throttleExpoPercent = 0;
};

struct DriveProfileSet {
    uint8_t activeProfile = 0;
    DriveProfileConfig profiles[DRIVE_PROFILE_COUNT];
};

enum FourWheelSteerMode : uint8_t {
    FOUR_WS_COUNTER_PHASE = 0,
    FOUR_WS_CRAB,
    FOUR_WS_FRONT_ONLY,
    FOUR_WS_REAR_ONLY
};

struct FourWheelSteerConfig {
    bool enabled = false;
    FourWheelSteerMode mode = FOUR_WS_COUNTER_PHASE;
    uint8_t frontChannel = 0;  // 0-based CH1..CH16
    uint8_t rearChannel = 2;   // 0-based CH1..CH16
    uint8_t rearRatePercent = 100;
};

enum ModelTimerMode : uint8_t {
    MODEL_TIMER_COUNT_UP = 0,
    MODEL_TIMER_COUNT_DOWN
};

struct ModelTimerConfig {
    ModelTimerMode mode = MODEL_TIMER_COUNT_UP;
    uint16_t durationSeconds = 300;
    bool throttleAutoStart = false;
};

enum ModelImageId : uint8_t {
    MODEL_IMAGE_BUGGY = 0,
    MODEL_IMAGE_TOURING,
    MODEL_IMAGE_SHORT_COURSE,
    MODEL_IMAGE_MONSTER,
    MODEL_IMAGE_CRAWLER,
    MODEL_IMAGE_BOAT,
    MODEL_IMAGE_COUNT
};

// ==========================================================
// MODEL CONFIG
// ==========================================================

struct ModelConfig {
    char name[16];

    ChannelConfig channels[CRSF_CHANNEL_COUNT];

    StickCalibration calibration;

    // Center dead zone as a percentage of each calibrated half-travel.
    // 0 = disabled. Typical useful range is 1-4%. Saved per model.
    uint8_t steeringDeadZonePercent = 2;
    uint8_t throttleDeadZonePercent = 2;

    FailsafeConfig failsafe;
    ThrottleCurveConfig throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;

    // Runtime mirror of the transmitter-wide physical control layout. This is
    // never inferred from receiver output routing. ModelManager applies the
    // global radio control profile whenever a model is loaded.
    bool inputAxesSwapped = false;

    BrakeAbsConfig brakeAbs;
    DriveProfileSet driveProfiles;
    FourWheelSteerConfig fourWheelSteer;

    // Pilot-facing model identity shown beneath the model name. Kept
    // independent from the name so useful setup notes survive renaming.
    char vehicleDescription[32] = "ACTIVE PROFILE";

    // `timer` remains Timer 1 for storage migration compatibility. Timer 2
    // is independent and defaults to the common surface-radio countdown.
    ModelTimerConfig timer2 = {
        MODEL_TIMER_COUNT_DOWN,
        300,
        false
    };

    ModelImageId imageId = MODEL_IMAGE_BUGGY;
};

// Hardware control identity is transmitter-wide. Receiver output routing
// remains in ModelConfig because different vehicles need different channels.
struct RadioControlSettings {
    RadioInputSlotSettings inputs[RADIO_INPUT_SLOT_COUNT];
};

// ==========================================================
// TRANSMITTER SETTINGS (GLOBAL, NOT PER-MODEL)
//
// Added in Stage 1 (model memory / settings storage).
// This holds settings that apply across all models rather than
// being saved per-model inside ModelConfig. A later stage
// (transmitter settings UI) will extend this struct with more
// fields (theme, alarms, boot behavior, etc); Stage 1 only adds
// what's needed so ModelManager has somewhere durable to keep
// the active model index and a battery type, both of which
// existing modules (BatteryMonitor) can already make use of.
//
// Kept deliberately small and flat: every field here is a plain value type.
// ModelManager never stores this payload naked; it wraps it in a record-
// specific schema version, magic value, and checksum, and legacy layouts are
// migrated explicitly.
// ==========================================================

enum BatteryType {
    BATTERY_TYPE_1S = 0,
    BATTERY_TYPE_2S,
    BATTERY_TYPE_3S,
    BATTERY_TYPE_AUTO
};

enum UnitSystem : uint8_t {
    UNIT_SYSTEM_METRIC = 0,
    UNIT_SYSTEM_IMPERIAL
};

enum UiThemeMode : uint8_t {
    UI_THEME_DARK = 0,
    UI_THEME_MIDNIGHT,
    UI_THEME_HIGH_CONTRAST,
    UI_THEME_LIGHT
};

enum UiAccentColor : uint8_t {
    UI_ACCENT_BLUE = 0,
    UI_ACCENT_PURPLE,
    UI_ACCENT_TEAL,
    UI_ACCENT_ORANGE,
    UI_ACCENT_RED,
    UI_ACCENT_PINK,
    UI_ACCENT_CYAN,
    UI_ACCENT_GREEN,
    UI_ACCENT_YELLOW,
    UI_ACCENT_MINT,
    UI_ACCENT_AMBER,
    UI_ACCENT_CRIMSON,
    UI_ACCENT_INDIGO,
    UI_ACCENT_VIOLET,
    UI_ACCENT_SLATE,
    UI_ACCENT_ROSE,
    UI_ACCENT_EMERALD,
    UI_ACCENT_COUNT
};

enum SwitchFunction : uint8_t {
    SWITCH_FUNCTION_NONE = 0,
    SWITCH_FUNCTION_AUX_1,
    SWITCH_FUNCTION_AUX_2,
    SWITCH_FUNCTION_TIMER,
    SWITCH_FUNCTION_THROTTLE_HOLD,
    SWITCH_FUNCTION_DRIVE_PROFILE
};

struct TransmitterSettings {
    // Which model index (1..MODEL_COUNT_MAX) should be loaded on boot.
    uint8_t activeModelIndex = 1;

    // Battery chemistry/cell-count. Not yet consumed by
    // BatteryMonitor -- reserved here so a later stage can wire
    // it up without changing the storage format again.
    BatteryType batteryType = BATTERY_TYPE_AUTO;

    bool batteryWarningsEnabled = true;

    // Alarm thresholds are stored per cell so the same values work for
    // explicit 1S/2S/3S selection and Auto detection.
    uint16_t batteryLowMvPerCell = 3550;
    uint16_t batteryCriticalMvPerCell = 3400;

    // Display brightness and inactivity timeout. A timeout of zero keeps the
    // display on. These reuse the two v0.13 reserved bytes, preserving the
    // transmitter-settings blob size.
    uint8_t displayBrightnessPercent = 80;
    uint8_t displayTimeoutMinutes = 5;

    UnitSystem unitSystem = UNIT_SYSTEM_METRIC;

    // The dark panel-initialization interval remains fixed in Config.h. These
    // settings affect only the branded animation shown after that safe delay.
    bool bootSplashEnabled = true;
    uint8_t bootSplashSeconds = 2;
    UiThemeMode themeMode = UI_THEME_DARK;

    // Alarm policy. Critical control/calibration faults are always shown and
    // are intentionally not controlled by these user preferences.
    bool timerAlarmEnabled = true;
    bool telemetryAlarmsEnabled = true;
    uint8_t inactivityAlarmMinutes = 10;

    // Hardware feedback profile. The current board has no sound/vibration
    // output fitted; values are persisted now for the future driver module.
    bool soundEnabled = true;
    uint8_t soundVolumePercent = 70;
    bool vibrationEnabled = true;
    uint8_t vibrationStrengthPercent = 70;
    bool keyFeedbackEnabled = true;

    // Future physical switch assignments. They have no runtime effect until
    // the corresponding pins are fitted and enabled in hardware config.
    SwitchFunction switchAFunction = SWITCH_FUNCTION_NONE;
    SwitchFunction switchBFunction = SWITCH_FUNCTION_NONE;
};

#endif
