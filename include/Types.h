#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include "Config.h"
#include "DashboardSchema.h"
#include "SourceTxDefaults.h"

enum SystemMode {
    SYSTEM_MODE_TX = 0,
    SYSTEM_MODE_MAINTENANCE,
    SYSTEM_MODE_ERROR
};

enum DashboardFocus {
    DASH_FOCUS_NONE = 0,
    DASH_FOCUS_TIMER,
    DASH_FOCUS_MODEL,
    DASH_FOCUS_TX,
    DASH_FOCUS_TRIM,
    DASH_FOCUS_SERVO,
    DASH_FOCUS_EXPO,
    DASH_FOCUS_MIXERS,
    DASH_FOCUS_SETTINGS,
    DASH_FOCUS_BATTERY,
    DASH_FOCUS_CHANNEL_MONITOR
};

enum BottomNavItem {
    BOTTOM_TELEMETRY = 0,
    BOTTOM_SETTINGS,
    BOTTOM_COUNT
};

enum UiScreen {
    SCREEN_DASHBOARD = 0,
    SCREEN_MODEL_SELECT,
    SCREEN_RESERVED_LEGACY_ELRS,
    SCREEN_SETTINGS_ROOT,
    SCREEN_SETTINGS_BASIC,
    SCREEN_SETTINGS_ADVANCED,
    SCREEN_SETTINGS_TRANSMITTER,
    SCREEN_SETTINGS_RECEIVER,

    SCREEN_BASIC_CHANNEL_PICK,
    SCREEN_RESERVED_BASIC_EDIT_REVERSE,
    SCREEN_BASIC_EDIT_ENDPOINTS,
    SCREEN_BASIC_EDIT_TRIM,
    SCREEN_BASIC_EDIT_EXPO,
    SCREEN_RESERVED_BASIC_EDIT_RATE,
    SCREEN_RESERVED_BASIC_EDIT_CHANNEL_MAP,
    SCREEN_BASIC_INPUT_MAP,
    SCREEN_BASIC_INPUT_EDIT,

    SCREEN_RESERVED_BASIC_CALIBRATION,
    SCREEN_BASIC_DEAD_ZONE,
    SCREEN_RESERVED_MODEL_ACTIONS,
    SCREEN_MODEL_RENAME,
    SCREEN_MODEL_CONFIRM,

    SCREEN_CHANNEL_MONITOR,
    SCREEN_SERVO_VIEW,
    SCREEN_OUTPUT_TEST_SAFETY_CHECK,
    SCREEN_RESERVED_INPUT_MONITOR,
    SCREEN_CRSF_DEVICES,
    SCREEN_CRSF_PARAMETERS,
    SCREEN_CRSF_PARAMETER_EDIT,
    SCREEN_CRSF_COMMAND,

    SCREEN_ADV_FAILSAFE,
    SCREEN_ADV_THROTTLE_CURVE,
    SCREEN_ADV_MIXES,
    SCREEN_RESERVED_ADV_MIX_EDIT,
    SCREEN_ADV_VALUE_EDIT,
    SCREEN_ADV_THROTTLE_HOLD,
    SCREEN_STARTUP_PREFLIGHT,
    SCREEN_RESERVED_TX_BATTERY_SETTINGS,
    SCREEN_RESERVED_TX_BATTERY_VALUE_EDIT,
    SCREEN_TX_DIAGNOSTICS,
    SCREEN_TX_ABOUT,
    SCREEN_BOOT_SPLASH,
    SCREEN_TX_ALERT_HISTORY,
    SCREEN_ADV_STEERING_SPEED,
    SCREEN_RESERVED_TX_DISPLAY_SETTINGS,
    SCREEN_RESERVED_TX_DISPLAY_VALUE_EDIT,
    SCREEN_MODEL_TIMER_SETTINGS,
    SCREEN_RESERVED_MODEL_TIMER_VALUE_EDIT,

    SCREEN_MODEL_TEMPLATE,
    SCREEN_RESERVED_TX_SYSTEM_SETTINGS,
    SCREEN_RESERVED_TX_SWITCH_SETTINGS,
    SCREEN_RESERVED_TX_BOOT_SETTINGS,
    SCREEN_TX_THEME_SETTINGS,
    SCREEN_RESERVED_TX_ALARM_SETTINGS,
    SCREEN_TX_FEEDBACK_SETTINGS,
    SCREEN_TX_UPDATE,
    SCREEN_RESERVED_TX_SYSTEM_VALUE_EDIT,

    SCREEN_TX_FACTORY_RESET_CONFIRM,
    SCREEN_ADV_BRAKE_ABS,
    SCREEN_ADV_DRIVE_PROFILES,
    SCREEN_RESERVED_ADV_DRIVE_PROFILE_EDIT,
    SCREEN_ADV_4WS,

    SCREEN_TELEMETRY,
    SCREEN_RESERVED_TELEMETRY_PAGE,
    SCREEN_TELEMETRY_LOG,
    SCREEN_RX_FAILSAFE_SYNC,

    SCREEN_MODEL_DESCRIPTION,
    SCREEN_RESERVED_TX_DATE_TIME_SETTINGS,
    SCREEN_RESERVED_TX_DATE_TIME_VALUE_EDIT,
    SCREEN_RESERVED_MODEL_IMAGE_SELECT,

    SCREEN_TX_UPDATE_WIFI,
    SCREEN_TX_UPDATE_PASSWORD,
    SCREEN_BASIC_INPUT_CALIBRATION,
    SCREEN_RESERVED_TX_STATUS_INDICATOR,
    SCREEN_RX_POWER_SETTINGS,
    SCREEN_RX_POWER_VALUE_EDIT,
    SCREEN_ADV_DRIVE_PROFILE_VALUE,
    SCREEN_ADV_DRIVE_PROFILE_RENAME,
    SCREEN_BASIC_INPUT_WIZARD_TYPE,
    SCREEN_BASIC_INPUT_WIZARD_CAPTURE,
    SCREEN_TELEMETRY_LINK_SETTINGS,
    SCREEN_TELEMETRY_SPEED_RUN,
    SCREEN_TELEMETRY_HISTORY,

    SCREEN_TELEMETRY_LAP_TIMER,
    SCREEN_TX_DEVELOPER_OPTIONS,
    SCREEN_TX_CRASH_REPORT,
    SCREEN_ADV_CONTROL_ASSIGNMENTS,
    SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT,
    SCREEN_ADV_THROTTLE_SPEED,
    SCREEN_ADV_GYRO_GAIN,
    SCREEN_ADV_PRO_CONTROL_VALUE,
    SCREEN_TX_TELEMETRY_SETTINGS,
    SCREEN_RESERVED_TX_TELEMETRY_SETTINGS_VALUE,
    SCREEN_TX_MODEL_TRANSFER,

    SCREEN_SETTINGS_MODEL,
    SCREEN_SETTINGS_LINK,
    SCREEN_SETTINGS_RADIO,
    SCREEN_SETTINGS_SYSTEM,
    SCREEN_SETTINGS_TOOLS,
    SCREEN_TX_EXPERIMENTAL_SETTINGS,
    SCREEN_ADV_DUAL_ESC,
    SCREEN_ADV_DUAL_ESC_VALUE,
    SCREEN_ADV_THROTTLE_PUNCH,
    SCREEN_ADV_THROTTLE_PUNCH_VALUE,
    SCREEN_ADV_IDLE_UP_CUT,
    SCREEN_ADV_IDLE_UP_CUT_VALUE,
    SCREEN_ADV_DRAG_BRAKE,
    SCREEN_ADV_DRAG_BRAKE_VALUE,
    SCREEN_ADV_SPEED_STEER,
    SCREEN_ADV_SPEED_STEER_VALUE,
    SCREEN_ADV_BRAKE_BIAS,
    SCREEN_ADV_BRAKE_BIAS_VALUE,
    SCREEN_ADV_AUX_CONTROLS,
    SCREEN_ADV_CRUISE_CONTROL,
    SCREEN_ADV_CRUISE_CONTROL_VALUE,
    SCREEN_ADV_THERMAL_PROT,
    SCREEN_ADV_THERMAL_PROT_VALUE,
    SCREEN_TELEMETRY_SENSORS,
    SCREEN_TELEMETRY_ALARMS,
    SCREEN_TELEMETRY_ALARM_VALUE,

    SCREEN_MODEL_DASHBOARD_SETTINGS,
    SCREEN_RESERVED_DASHBOARD_ACTIONS,
    SCREEN_MODEL_DASHBOARD_EDITOR,
    SCREEN_MODEL_DASHBOARD_FUNCTION,
    SCREEN_MODEL_DASHBOARD_FUNCTION_VALUE,
    SCREEN_RESERVED_DASHBOARD_SHORTCUTS,
    SCREEN_MODEL_DASHBOARD_OPTIONS,
    SCREEN_MODEL_DASHBOARD_RESET_CONFIRM,
    SCREEN_MODEL_DASHBOARD_DELETE_CONFIRM,
    SCREEN_RESERVED_DASHBOARD_EXIT,
    SCREEN_MODEL_DASHBOARD_PRESET
};

struct ButtonState {
    bool isPressed = false;
    unsigned long pressTime = 0;
    unsigned long lastFire = 0;
};

struct StickCalibration {
    int steering_min = 0;
    int steering_center = ADC_CENTER_VALUE;
    int steering_max = ADC_MAX_VALUE;

    int throttle_min = 0;
    int throttle_center = ADC_CENTER_VALUE;
    int throttle_max = ADC_MAX_VALUE;
};

enum CrsfModuleStatusState : uint8_t {
    CRSF_MODULE_STATUS_UNKNOWN = 0,
    CRSF_MODULE_STATUS_DISCONNECTED,
    CRSF_MODULE_STATUS_CONNECTED,
    CRSF_MODULE_STATUS_MODEL_MISMATCH,
    CRSF_MODULE_STATUS_ARMED
};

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

    // Module state and receiver link state have separate lifetimes.
    bool moduleStatusSeen = false;
    uint8_t moduleStatusFlags = 0;
    uint8_t modulePacketsBad = 0;
    uint16_t modulePacketsGood = 0;
    CrsfModuleStatusState moduleStatus = CRSF_MODULE_STATUS_UNKNOWN;
    char moduleStatusMessage[32] = {0};
    uint32_t moduleStatusUpdateMs = 0;

    uint32_t receiverVoltageMv = 0;
    uint32_t receiverCurrentMa = 0;
    uint32_t receiverCapacityMah = 0;
    uint8_t receiverRemainingPercent = 0;
    uint32_t receiverBatteryUpdateMs = 0;
    bool receiverBatteryValid = false;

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

    // Optional ESC/motor sensors.
    bool temperatureSeen = false;
    int16_t temperatureDeciC = 0;
    uint32_t temperatureUpdateMs = 0;
    bool rpmSeen = false;
    uint32_t motorRpm = 0;
    uint32_t rpmUpdateMs = 0;

    uint32_t lastUpdateMs = 0;
    bool online = false;
};

constexpr uint8_t RADIO_INPUT_SLOT_COUNT = CRSF_CHANNEL_COUNT;
constexpr int RADIO_INPUT_INVALID_DIGITAL_STATE = -1;

struct RcChannelState {
    uint16_t channels[CRSF_CHANNEL_COUNT];

    // Transmitter inputs; slot number does not imply output channel.
    int rawInputs[RADIO_INPUT_SLOT_COUNT] = {0};
    int filteredInputs[RADIO_INPUT_SLOT_COUNT] = {0};

    uint32_t lastUpdateMs = 0;
    uint32_t updateCount = 0;
    uint16_t maxUpdateGapMs = 0;
    uint32_t deadlineMissCount = 0;
};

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
    // Stored value 9; append new source values.
    SRC_LOGICAL_MIX,
    SRC_INPUT_9,
    SRC_INPUT_10,
    SRC_INPUT_11,
    SRC_INPUT_12,
    SRC_INPUT_13,
    SRC_INPUT_14,
    SRC_INPUT_15,
    SRC_INPUT_16
};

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
    // Stored value 5 is the analog three-position mode.
    RADIO_INPUT_SWITCH_3POS_ANALOG,
    RADIO_INPUT_BUTTON,
    RADIO_INPUT_SWITCH_3POS_DIGITAL,

    // System actions do not consume a receiver output.
    RADIO_INPUT_THROTTLE_HOLD_BUTTON,
    RADIO_INPUT_DRIVE_MODE_BUTTON,
    RADIO_INPUT_DRIVE_MODE_3POS_ANALOG,
    RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL,
    RADIO_INPUT_BRAKE_ABS_BUTTON,
    // Active-high vehicle arm control.
    RADIO_INPUT_ARM_SWITCH,
    RADIO_INPUT_FUNCTION_COUNT
};

struct RadioInputSlotSettings {
    int8_t gpio = -1;
    // Second contact for a digital three-position switch.
    int8_t secondaryGpio = -1;
    RadioInputFunction function = RADIO_INPUT_DISABLED;
    int minimum = 0;
    int center = ADC_CENTER_VALUE;
    int maximum = ADC_MAX_VALUE;
    uint8_t deadZonePercent = SourceTxDefaults::CONTROL_DEAD_ZONE_PERCENT;
    // True when positive travel lowers the ADC value.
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

enum FailsafeMode : uint8_t {
    FAILSAFE_HOLD = 0,
    FAILSAFE_NEUTRAL,
    FAILSAFE_CUSTOM
};

struct FailsafeConfig {
    FailsafeMode mode = FAILSAFE_HOLD;
    // Signed output percentages.
    int8_t channelPercent[CRSF_CHANNEL_COUNT] = {0};
};

struct ThrottleCurveSideConfig {
    bool enabled = false;
    // Power at 0, 25, 50, 75 and 100 percent trigger travel.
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
    MODEL_MIX_THROTTLE,
    MODEL_MIX_CHANNEL_1,
    MODEL_MIX_CHANNEL_2,
    MODEL_MIX_CHANNEL_3,
    MODEL_MIX_CHANNEL_4,
    MODEL_MIX_CHANNEL_5,
    MODEL_MIX_CHANNEL_6,
    MODEL_MIX_CHANNEL_7,
    MODEL_MIX_CHANNEL_8,
    MODEL_MIX_CHANNEL_9,
    MODEL_MIX_CHANNEL_10,
    MODEL_MIX_CHANNEL_11,
    MODEL_MIX_CHANNEL_12,
    MODEL_MIX_CHANNEL_13,
    MODEL_MIX_CHANNEL_14,
    MODEL_MIX_CHANNEL_15,
    MODEL_MIX_CHANNEL_16,
    MODEL_MIX_SOURCE_COUNT
};

struct ModelMixConfig {
    bool enabled = false;
    ModelMixSource source = MODEL_MIX_STEERING;
    uint8_t destinationChannel = 0;  // 0-based CH1..CH16
    int8_t weightPercent = 0;
};

constexpr uint8_t MODEL_MIX_COUNT = 4;

struct ModelMixAdvancedConfig {
    // Negative and positive source-side rates.
    int8_t negativeWeightPercent = 0;
    int8_t positiveWeightPercent = 0;
    // -1 is always active; other values select an input slot.
    int8_t conditionInputSlot = -1;
};

enum ModelMixMode : uint8_t {
    MODEL_MIX_ADD = 0,
    MODEL_MIX_REPLACE
};

struct ModelMixProfessionalConfig {
    ModelMixMode mode = MODEL_MIX_ADD;
    int8_t offsetPercent = 0;
    uint8_t speedPercent = 100;
    bool conditionInverted = false;
};

struct ThrottleHoldConfig {
    // Runtime active state is not persisted.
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

struct ThrottleSpeedConfig {
    bool enabled = false;
    uint8_t accelerationPercent = 100;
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

struct BrakeAbsProfessionalConfig {
    uint16_t delayMs = 0;
    uint8_t dutyPercent = 50;
    uint8_t steeringMixPercent = 0;
};

struct DirectionalChannelResponse {
    uint8_t negativeRatePercent = 100;
    uint8_t positiveRatePercent = 100;
    int8_t negativeExpoPercent = 0;
    int8_t positiveExpoPercent = 0;
};

constexpr uint8_t MODEL_CONTROL_ASSIGNMENT_COUNT = 12;

enum ModelControlAction : uint8_t {
    MODEL_CONTROL_NONE = 0,
    MODEL_CONTROL_DIGITAL_TRIM_DECREASE,
    MODEL_CONTROL_DIGITAL_TRIM_INCREASE,
    MODEL_CONTROL_RATE_DIAL,
    MODEL_CONTROL_EXPO_DIAL,
    MODEL_CONTROL_THROTTLE_HOLD,
    MODEL_CONTROL_BRAKE_ABS,
    MODEL_CONTROL_DRIVE_MODE,
    MODEL_CONTROL_4WS_MODE,
    MODEL_CONTROL_GYRO_GAIN,
    MODEL_CONTROL_TIMER_1,
    MODEL_CONTROL_TIMER_2,
    MODEL_CONTROL_SUBTRIM_DIAL,
    MODEL_CONTROL_BRAKE_BIAS_DIAL,
    MODEL_CONTROL_DRAG_BRAKE_DIAL,
    MODEL_CONTROL_CRUISE_SPEED_DIAL,
    MODEL_CONTROL_PUNCH_DIAL,
    MODEL_CONTROL_ACTION_COUNT
};

struct ModelControlAssignment {
    int8_t inputSlot = -1;
    ModelControlAction action = MODEL_CONTROL_NONE;
    uint8_t targetChannel = 0;
    uint8_t stepPercent = 1;
    bool reversed = false;
};

struct GyroGainConfig {
    bool enabled = false;
    uint8_t outputChannel = 2;
    int8_t controlSlot = -1;
    int8_t fixedGainPercent = 0;
    int8_t minimumGainPercent = -100;
    int8_t maximumGainPercent = 100;
    bool reversed = false;
};

constexpr uint8_t DRIVE_PROFILE_COUNT = 3;
constexpr uint8_t DRIVE_PROFILE_NAME_LENGTH = 16;

struct DriveProfileConfig {
    // 100/0 leaves the base tune unchanged.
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

enum DualEscMode : uint8_t {
    DUAL_ESC_MOA_CRAWLER = 0,
    DUAL_ESC_TANK_SKID_STEER,
    DUAL_ESC_BOAT_DIFF_THRUST,
    DUAL_ESC_SYNC_TWIN
};

enum CrawlerDigMode : uint8_t {
    DIG_MODE_4WD = 0,
    DIG_MODE_FRONT_ONLY,
    DIG_MODE_REAR_ONLY
};

struct DualEscConfig {
    bool enabled = false;
    DualEscMode mode = DUAL_ESC_MOA_CRAWLER;
    uint8_t primaryChannel = 1;     // 0-based CH2 = Front / Left
    uint8_t secondaryChannel = 2;   // 0-based CH3 = Rear / Right
    int8_t biasPercent = 0;         // -100 (Front 100%, Rear 0%) to +100 (Front 0%, Rear 100%)
    int8_t biasControlSlot = -1;
    int8_t digControlSlot = -1;
    uint8_t diffThrustGainPercent = 50;
};

struct ThrottlePunchConfig {
    bool enabled = false;
    uint8_t punchPercent = 0;             // 0-100% initial throttle step
    uint16_t durationMs = 0;              // 0 = continuous step, >0 = launch pulse window in ms
    uint8_t triggerThresholdPercent = 2;  // trigger % required to engage punch
};

struct IdleUpConfig {
    bool enabled = false;
    int8_t offsetPercent = 10;            // 0 to +50% forward throttle offset
    int8_t controlSlot = -1;              // Assignable switch/button
};

struct EngineCutConfig {
    bool enabled = false;
    int8_t cutPositionPercent = -100;     // Throttle position when active (-100% to 0%)
    int8_t controlSlot = -1;              // Assignable switch/button
};

struct NeutralDragBrakeConfig {
    bool enabled = false;
    uint8_t brakePercent = 0;             // 0 to 100% braking applied at neutral
};

struct SpeedSteeringConfig {
    bool enabled = false;
    uint8_t startSpeedKmH = 20;           // Speed at which rate reduction begins
    uint8_t maxSpeedKmH = 80;             // Speed at which minimum rate is reached
    uint8_t minRatePercent = 40;          // Minimum steering rate % at max speed
};

struct BrakeBiasConfig {
    bool enabled = false;
    uint8_t frontChannel = 2;             // CH3 (0-based)
    uint8_t rearChannel = 3;              // CH4 (0-based)
    int8_t balancePercent = 0;            // -100% (100% Front / 0% Rear) to +100% (0% Front / 100% Rear)
    uint8_t cornerReleasePercent = 0;     // Inside brake attenuation on turns (0 to 100%)
};

struct AuxControlConfig {
    bool winchEnabled = false;
    uint8_t winchChannel = 4;             // CH5 (0-based)
    int8_t winchControlSlot = -1;         // Assignable 3-position control
    uint8_t winchSpeed1Percent = 100;
    uint8_t winchSpeed2Percent = 100;

    bool lightsEnabled = false;
    uint8_t lightsChannel = 5;            // CH6 (0-based)
    int8_t lightsControlSlot = -1;        // Assignable switch
};

struct CruiseControlConfig {
    bool enabled = false;
    int8_t controlSlot = -1;              // Assignable switch / button
    uint8_t targetPercent = 25;           // Set throttle % when engaged (1 to 100%)
    bool cancelOnBrake = true;            // Disengage immediately on brake trigger
};

struct ThermalProtectionConfig {
    bool enabled = false;
    uint8_t warningTempC = 80;            // Early warning threshold in deg C
    uint8_t limitTempC = 95;              // Limp-mode thermal throttle limit threshold
    uint8_t limpThrottlePercent = 35;     // Maximum allowable throttle under thermal overload (10 to 60%)
    uint16_t maxCurrentAmps = 150;        // Max current overload threshold (0 = disabled)
};

enum ModelTimerMode : uint8_t {
    MODEL_TIMER_COUNT_UP = 0,
    MODEL_TIMER_COUNT_DOWN
};

struct ModelTimerConfig {
    ModelTimerMode mode = MODEL_TIMER_COUNT_UP;
    uint16_t durationSeconds = SourceTxDefaults::MODEL_TIMER_DURATION_SECONDS;
    bool throttleAutoStart = false;
};

enum ModelImageId : uint8_t {
    MODEL_IMAGE_BUGGY = 0,
    MODEL_IMAGE_TOURING,
    MODEL_IMAGE_SHORT_COURSE,
    MODEL_IMAGE_MONSTER,
    MODEL_IMAGE_CRAWLER,
    MODEL_IMAGE_BOAT,
    MODEL_IMAGE_DRIFT,
    MODEL_IMAGE_MODERN_BUGGY,
    MODEL_IMAGE_MODERN_MONSTER,
    MODEL_IMAGE_MODERN_SHORT_COURSE,
    MODEL_IMAGE_MODERN_CRAWLER,
    MODEL_IMAGE_MODERN_TOURING,
    MODEL_IMAGE_MODERN_BASH_MONSTER,
    MODEL_IMAGE_MODERN_BLUE_BUGGY,
    MODEL_IMAGE_MODERN_TRAIL_TRUCK,
    MODEL_IMAGE_MODERN_RALLY,
    MODEL_IMAGE_MODERN_BOAT,
    MODEL_IMAGE_BEAST_BLUE,
    MODEL_IMAGE_PREMIUM_DRIFT,
    MODEL_IMAGE_COUNT
};

enum RxBatteryCellCount : uint8_t {
    RX_BATTERY_CELLS_AUTO = 0,
    RX_BATTERY_CELLS_1S = 1,
    RX_BATTERY_CELLS_2S = 2,
    RX_BATTERY_CELLS_3S = 3,
    RX_BATTERY_CELLS_4S = 4,
    RX_BATTERY_CELLS_5S = 5,
    RX_BATTERY_CELLS_6S = 6,
    RX_BATTERY_CELLS_7S = 7,
    RX_BATTERY_CELLS_8S = 8
};

struct RxBatteryConfig {
    // 1000 = no voltage correction.
    uint16_t voltageScalePermille =
        SourceTxDefaults::RX_BATTERY_SCALE_PERMILLE;
    RxBatteryCellCount cellCount = RX_BATTERY_CELLS_AUTO;
    bool warningsEnabled = true;
    uint16_t lowMvPerCell =
        SourceTxDefaults::RX_BATTERY_LOW_MV_PER_CELL;
    uint16_t criticalMvPerCell =
        SourceTxDefaults::RX_BATTERY_CRITICAL_MV_PER_CELL;
};

struct ModelConfig {
    char name[16];

    ChannelConfig channels[CRSF_CHANNEL_COUNT];

    StickCalibration calibration;

    // Runtime mirror of global input dead zones. 0 disables it.
    uint8_t steeringDeadZonePercent =
        SourceTxDefaults::CONTROL_DEAD_ZONE_PERCENT;
    uint8_t throttleDeadZonePercent =
        SourceTxDefaults::CONTROL_DEAD_ZONE_PERCENT;

    FailsafeConfig failsafe;
    ThrottleCurveConfig throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;

    // Runtime mirror of the transmitter-wide control layout.
    bool inputAxesSwapped = false;

    BrakeAbsConfig brakeAbs;
    DriveProfileSet driveProfiles;
    FourWheelSteerConfig fourWheelSteer;

    // Pilot-facing description shown under the model name.
    char vehicleDescription[32] = "NO DESCRIPTION";

    // `timer` is Timer 1.
    ModelTimerConfig timer2 = {
        MODEL_TIMER_COUNT_DOWN,
        SourceTxDefaults::MODEL_TIMER_2_DURATION_SECONDS,
        false
    };

    ModelImageId imageId = MODEL_IMAGE_BUGGY;

    // Per-model receiver power settings.
    RxBatteryConfig rxBattery;

    ModelMixAdvancedConfig mixAdvanced[MODEL_MIX_COUNT];
    char driveProfileNames[DRIVE_PROFILE_COUNT][DRIVE_PROFILE_NAME_LENGTH];
    // Independent brake/reverse limit for drive profiles.
    uint8_t driveProfileBrakeRatePercent[DRIVE_PROFILE_COUNT] = {100, 100, 100};

    int8_t throttleHoldControlSlot = -1;
    int8_t driveModeControlSlot = -1;
    int8_t brakeAbsControlSlot = -1;

    // -1 disables button start; 0..15 select CH1..16.
    int8_t timerButtonStartChannel[2] = {-1, -1};

    DirectionalChannelResponse response[CRSF_CHANNEL_COUNT];
    int8_t digitalTrimPercent[CRSF_CHANNEL_COUNT] = {0};
    uint8_t digitalTrimStepPercent[CRSF_CHANNEL_COUNT] = {
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
    };
    ThrottleSpeedConfig throttleSpeed;
    BrakeAbsProfessionalConfig brakeAbsProfessional;
    ModelMixProfessionalConfig mixProfessional[MODEL_MIX_COUNT];
    int8_t fourWsModeControlSlot = -1;
    GyroGainConfig gyroGain;
    ModelControlAssignment controlAssignments[MODEL_CONTROL_ASSIGNMENT_COUNT];

    DualEscConfig dualEsc;
    ThrottlePunchConfig throttlePunch;
    IdleUpConfig idleUp;
    EngineCutConfig engineCut;
    NeutralDragBrakeConfig dragBrake;
    SpeedSteeringConfig speedSteering;
    BrakeBiasConfig brakeBias;
    AuxControlConfig auxControl;
    CruiseControlConfig cruiseControl;
    ThermalProtectionConfig thermalProtection;

    DashboardConfig dashboard;
};

// Physical controls are global; output routing is per model.
struct RadioControlSettings {
    RadioInputSlotSettings inputs[RADIO_INPUT_SLOT_COUNT];
};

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
    // Light uses stored value 3.
    UI_THEME_LIGHT = 3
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

struct TelemetryThresholdSettings {
    bool temperatureEnabled = false;
    int16_t maximumTemperatureC = 80;
    bool currentEnabled = false;
    uint16_t maximumCurrentDeciA = 100;
    bool capacityEnabled = false;
    uint16_t maximumCapacityMah = 4000;
    bool rpmEnabled = false;
    uint16_t maximumRpmHundreds = 300;
    bool speedEnabled = false;
    uint16_t maximumSpeedDeciKph = 1000;
};

// Global transmitter settings.
struct TransmitterSettings {
    // Boot model index, 1..MODEL_COUNT_MAX.
    uint8_t activeModelIndex = 1;

    // Battery chemistry and cell count.
    BatteryType batteryType = BATTERY_TYPE_AUTO;

    bool batteryWarningsEnabled = true;

    // Per-cell alarm thresholds.
    uint16_t batteryLowMvPerCell =
        SourceTxDefaults::TX_BATTERY_LOW_MV_PER_CELL;
    uint16_t batteryCriticalMvPerCell =
        SourceTxDefaults::TX_BATTERY_CRITICAL_MV_PER_CELL;

    // A zero display timeout keeps the display on.
    uint8_t displayBrightnessPercent =
        SourceTxDefaults::DISPLAY_BRIGHTNESS_PERCENT;
    uint8_t displayTimeoutMinutes =
        SourceTxDefaults::DISPLAY_TIMEOUT_MINUTES;

    UnitSystem unitSystem = UNIT_SYSTEM_METRIC;

    // Splash animation settings.
    bool bootSplashEnabled = true;
    uint8_t bootSplashSeconds = SourceTxDefaults::BOOT_SPLASH_SECONDS;
    UiThemeMode themeMode = UI_THEME_DARK;

    // User-configurable alarm policy.
    bool timerAlarmEnabled = true;
    bool telemetryAlarmsEnabled = true;
    uint8_t inactivityAlarmMinutes =
        SourceTxDefaults::INACTIVITY_ALARM_MINUTES;

    // Hardware feedback profile.
    bool soundEnabled = true;
    uint8_t soundVolumePercent = SourceTxDefaults::FEEDBACK_LEVEL_PERCENT;
    bool vibrationEnabled = true;
    uint8_t vibrationStrengthPercent =
        SourceTxDefaults::FEEDBACK_LEVEL_PERCENT;
    bool keyFeedbackEnabled = true;

    // Reserved storage bytes.
    SwitchFunction switchAFunction = SWITCH_FUNCTION_NONE;
    SwitchFunction switchBFunction = SWITCH_FUNCTION_NONE;

    uint8_t telemetryLqWarningPercent =
        SourceTxDefaults::TELEMETRY_LQ_WARNING_PERCENT;
    uint16_t telemetryLossDelayMs =
        SourceTxDefaults::TELEMETRY_LOSS_DELAY_MS;

    // Optional sensor alarm thresholds.
    TelemetryThresholdSettings telemetryThresholds;

    // Receiver-to-model matching defaults off.
    bool experimentalAutoModelMatch = false;
};

#endif
