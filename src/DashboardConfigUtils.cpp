#include "DashboardConfigUtils.h"

#include <lvgl.h>
#include <string.h>

#include "UiGlobalActions.h"

const char *DashboardConfig_cardLabel(DashboardCardType type) {
    switch (type) {
        case DASHBOARD_CARD_TIMER_1: return "TIMER 1";
        case DASHBOARD_CARD_TIMER_2: return "TIMER 2";
        case DASHBOARD_CARD_GPS_SPEED: return "GPS SPD";
        case DASHBOARD_CARD_MAX_SPEED: return "MAX SPD";
        case DASHBOARD_CARD_VEHICLE_VOLTAGE: return "RX VOLT";
        case DASHBOARD_CARD_LINK_QUALITY: return "LINK LQ";
        case DASHBOARD_CARD_TEMPERATURE: return "TEMP";
        case DASHBOARD_CARD_RPM: return "MTR RPM";
        case DASHBOARD_CARD_CURRENT: return "CURRENT";
        case DASHBOARD_CARD_CAPACITY: return "CAPACITY";
        case DASHBOARD_CARD_BEST_LAP: return "BEST LAP";
        default: return "TIMER";
    }
}

const char *DashboardConfig_shortcutLabel(DashboardShortcutType type) {
    switch (type) {
        case DASHBOARD_SHORTCUT_TRIM: return "+ TRIM";
        case DASHBOARD_SHORTCUT_SERVO_VIEW:
            return LV_SYMBOL_EYE_OPEN " SERVO VIEW";
        case DASHBOARD_SHORTCUT_RATE_EXPO:
            return LV_SYMBOL_REFRESH " RATE / EXPO";
        case DASHBOARD_SHORTCUT_MIXERS:
            return LV_SYMBOL_LIST " MIXERS";
        case DASHBOARD_SHORTCUT_MODEL_SELECT: return "MODELS";
        case DASHBOARD_SHORTCUT_CHANNEL_MONITOR: return "CHANNELS";
        case DASHBOARD_SHORTCUT_TELEMETRY: return "TELEMETRY";
        case DASHBOARD_SHORTCUT_SPEED_RUN: return "SPEED RUN";
        case DASHBOARD_SHORTCUT_LAP_TIMER: return "LAP TIMER";
        case DASHBOARD_SHORTCUT_TIMERS: return "TIMERS";
        case DASHBOARD_SHORTCUT_RECEIVER: return "ELRS / RX";
        case DASHBOARD_SHORTCUT_SETTINGS: return "SETTINGS";
        case DASHBOARD_SHORTCUT_ENDPOINTS: return "ENDPOINTS";
        case DASHBOARD_SHORTCUT_THROTTLE_HOLD: return "TH HOLD";
        case DASHBOARD_SHORTCUT_DRIVE_MODES: return "DRIVE MODE";
        case DASHBOARD_SHORTCUT_ABS: return "ABS";
        case DASHBOARD_SHORTCUT_4WS: return "4WS";
        case DASHBOARD_SHORTCUT_FAILSAFE: return "FAILSAFE";
        case DASHBOARD_SHORTCUT_CONTROL_ASSIGNMENTS: return "CONTROLS";
        case DASHBOARD_SHORTCUT_RX_BATTERY: return "RX BATTERY";
        case DASHBOARD_SHORTCUT_TELEMETRY_SENSORS: return "SENSORS";
        case DASHBOARD_SHORTCUT_TELEMETRY_ALERTS: return "ALARMS";
        case DASHBOARD_SHORTCUT_CONTROL_SETUP: return "SETUP";
        case DASHBOARD_SHORTCUT_HOME_EDITOR: return "EDIT HOME";
        case DASHBOARD_SHORTCUT_REVERSE: return "REVERSE";
        case DASHBOARD_SHORTCUT_THROTTLE_CURVE: return "TH CURVE";
        case DASHBOARD_SHORTCUT_STEERING_SPEED: return "ST SPEED";
        case DASHBOARD_SHORTCUT_THROTTLE_SPEED: return "TH SPEED";
        case DASHBOARD_SHORTCUT_DUAL_ESC: return "DUAL ESC";
        case DASHBOARD_SHORTCUT_THROTTLE_PUNCH: return "TH PUNCH";
        case DASHBOARD_SHORTCUT_ENGINE_CUT: return "ENGINE CUT";
        case DASHBOARD_SHORTCUT_DRAG_BRAKE: return "DRAG BRAKE";
        case DASHBOARD_SHORTCUT_SPEED_STEERING: return "SPD STEER";
        case DASHBOARD_SHORTCUT_BRAKE_BIAS: return "BRAKE BIAS";
        case DASHBOARD_SHORTCUT_WINCH_LIGHTS: return "WINCH/LIGHT";
        case DASHBOARD_SHORTCUT_CRUISE_CONTROL: return "CRUISE";
        case DASHBOARD_SHORTCUT_THERMAL_PROTECTION: return "THERMAL";
        case DASHBOARD_SHORTCUT_GYRO_GAIN: return "GYRO GAIN";
        case DASHBOARD_SHORTCUT_CUSTOM_ALARMS: return "CUSTOM ALARM";
        case DASHBOARD_SHORTCUT_DEAD_ZONE: return "DEAD ZONE";
        case DASHBOARD_SHORTCUT_DISPLAY: return "DISPLAY";
        case DASHBOARD_SHORTCUT_SOUND_VIBRATION: return "SOUND";
        case DASHBOARD_SHORTCUT_LED_INDICATOR: return "LED";
        case DASHBOARD_SHORTCUT_DATE_TIME: return "DATE / TIME";
        case DASHBOARD_SHORTCUT_THEME: return "THEME";
        case DASHBOARD_SHORTCUT_TX_BATTERY: return "TX BATTERY";
        case DASHBOARD_SHORTCUT_MODEL_TRANSFER: return "TRANSFER";
        case DASHBOARD_SHORTCUT_INFORMATION: return "INFO";
        case DASHBOARD_SHORTCUT_FIRMWARE_UPDATE: return "UPDATE";
        default: return "SHORTCUT";
    }
}

int DashboardConfig_cardAction(DashboardCardType type) {
    switch (type) {
        case DASHBOARD_CARD_TIMER_1:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER;
        case DASHBOARD_CARD_TIMER_2:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER_2;
        case DASHBOARD_CARD_GPS_SPEED:
        case DASHBOARD_CARD_MAX_SPEED:
            return UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN;
        case DASHBOARD_CARD_BEST_LAP:
            return UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER;
        case DASHBOARD_CARD_VEHICLE_VOLTAGE:
            return UI_GLOBAL_ACTION_DASHBOARD_BATTERY;
        default:
            return UI_GLOBAL_ACTION_DASHBOARD_TX;
    }
}

int DashboardConfig_shortcutAction(DashboardShortcutType type) {
    switch (type) {
        case DASHBOARD_SHORTCUT_TRIM:
            return UI_GLOBAL_ACTION_DASHBOARD_TRIM;
        case DASHBOARD_SHORTCUT_SERVO_VIEW:
            return UI_GLOBAL_ACTION_DASHBOARD_SERVO;
        case DASHBOARD_SHORTCUT_RATE_EXPO:
            return UI_GLOBAL_ACTION_DASHBOARD_EXPO;
        case DASHBOARD_SHORTCUT_MIXERS:
            return UI_GLOBAL_ACTION_DASHBOARD_MIXERS;
        case DASHBOARD_SHORTCUT_MODEL_SELECT:
            return UI_GLOBAL_ACTION_DASHBOARD_MODEL;
        case DASHBOARD_SHORTCUT_CHANNEL_MONITOR:
            return UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR;
        case DASHBOARD_SHORTCUT_TELEMETRY:
            return UI_GLOBAL_ACTION_DASHBOARD_TX;
        case DASHBOARD_SHORTCUT_SPEED_RUN:
            return UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN;
        case DASHBOARD_SHORTCUT_LAP_TIMER:
            return UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER;
        case DASHBOARD_SHORTCUT_TIMERS:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS;
        case DASHBOARD_SHORTCUT_RECEIVER:
            return UI_GLOBAL_ACTION_DASHBOARD_RECEIVER;
        case DASHBOARD_SHORTCUT_SETTINGS:
            return UI_GLOBAL_ACTION_DASHBOARD_SETTINGS;
        case DASHBOARD_SHORTCUT_ENDPOINTS:
            return UI_GLOBAL_ACTION_DASHBOARD_ENDPOINTS;
        case DASHBOARD_SHORTCUT_THROTTLE_HOLD:
            return UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_HOLD;
        case DASHBOARD_SHORTCUT_DRIVE_MODES:
            return UI_GLOBAL_ACTION_DASHBOARD_DRIVE_MODES;
        case DASHBOARD_SHORTCUT_ABS:
            return UI_GLOBAL_ACTION_DASHBOARD_ABS;
        case DASHBOARD_SHORTCUT_4WS:
            return UI_GLOBAL_ACTION_DASHBOARD_4WS;
        case DASHBOARD_SHORTCUT_FAILSAFE:
            return UI_GLOBAL_ACTION_DASHBOARD_FAILSAFE;
        case DASHBOARD_SHORTCUT_CONTROL_ASSIGNMENTS:
            return UI_GLOBAL_ACTION_DASHBOARD_CONTROL_ASSIGNMENTS;
        case DASHBOARD_SHORTCUT_RX_BATTERY:
            return UI_GLOBAL_ACTION_DASHBOARD_BATTERY;
        case DASHBOARD_SHORTCUT_TELEMETRY_SENSORS:
            return UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_SENSORS;
        case DASHBOARD_SHORTCUT_TELEMETRY_ALERTS:
            return UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_ALERTS;
        case DASHBOARD_SHORTCUT_CONTROL_SETUP:
            return UI_GLOBAL_ACTION_DASHBOARD_CONTROL_SETUP;
        case DASHBOARD_SHORTCUT_HOME_EDITOR:
            return UI_GLOBAL_ACTION_DASHBOARD_HOME_EDITOR;
        case DASHBOARD_SHORTCUT_REVERSE:
            return UI_GLOBAL_ACTION_DASHBOARD_REVERSE;
        case DASHBOARD_SHORTCUT_THROTTLE_CURVE:
            return UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_CURVE;
        case DASHBOARD_SHORTCUT_STEERING_SPEED:
            return UI_GLOBAL_ACTION_DASHBOARD_STEERING_SPEED;
        case DASHBOARD_SHORTCUT_THROTTLE_SPEED:
            return UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_SPEED;
        case DASHBOARD_SHORTCUT_DUAL_ESC:
            return UI_GLOBAL_ACTION_DASHBOARD_DUAL_ESC;
        case DASHBOARD_SHORTCUT_THROTTLE_PUNCH:
            return UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_PUNCH;
        case DASHBOARD_SHORTCUT_ENGINE_CUT:
            return UI_GLOBAL_ACTION_DASHBOARD_ENGINE_CUT;
        case DASHBOARD_SHORTCUT_DRAG_BRAKE:
            return UI_GLOBAL_ACTION_DASHBOARD_DRAG_BRAKE;
        case DASHBOARD_SHORTCUT_SPEED_STEERING:
            return UI_GLOBAL_ACTION_DASHBOARD_SPEED_STEERING;
        case DASHBOARD_SHORTCUT_BRAKE_BIAS:
            return UI_GLOBAL_ACTION_DASHBOARD_BRAKE_BIAS;
        case DASHBOARD_SHORTCUT_WINCH_LIGHTS:
            return UI_GLOBAL_ACTION_DASHBOARD_WINCH_LIGHTS;
        case DASHBOARD_SHORTCUT_CRUISE_CONTROL:
            return UI_GLOBAL_ACTION_DASHBOARD_CRUISE_CONTROL;
        case DASHBOARD_SHORTCUT_THERMAL_PROTECTION:
            return UI_GLOBAL_ACTION_DASHBOARD_THERMAL_PROTECTION;
        case DASHBOARD_SHORTCUT_GYRO_GAIN:
            return UI_GLOBAL_ACTION_DASHBOARD_GYRO_GAIN;
        case DASHBOARD_SHORTCUT_CUSTOM_ALARMS:
            return UI_GLOBAL_ACTION_DASHBOARD_CUSTOM_ALARMS;
        case DASHBOARD_SHORTCUT_DEAD_ZONE:
            return UI_GLOBAL_ACTION_DASHBOARD_DEAD_ZONE;
        case DASHBOARD_SHORTCUT_DISPLAY:
            return UI_GLOBAL_ACTION_DASHBOARD_DISPLAY;
        case DASHBOARD_SHORTCUT_SOUND_VIBRATION:
            return UI_GLOBAL_ACTION_DASHBOARD_SOUND_VIBRATION;
        case DASHBOARD_SHORTCUT_LED_INDICATOR:
            return UI_GLOBAL_ACTION_DASHBOARD_LED_INDICATOR;
        case DASHBOARD_SHORTCUT_DATE_TIME:
            return UI_GLOBAL_ACTION_DASHBOARD_DATE_TIME;
        case DASHBOARD_SHORTCUT_THEME:
            return UI_GLOBAL_ACTION_DASHBOARD_THEME;
        case DASHBOARD_SHORTCUT_TX_BATTERY:
            return UI_GLOBAL_ACTION_DASHBOARD_TX_BATTERY;
        case DASHBOARD_SHORTCUT_MODEL_TRANSFER:
            return UI_GLOBAL_ACTION_DASHBOARD_MODEL_TRANSFER;
        case DASHBOARD_SHORTCUT_INFORMATION:
            return UI_GLOBAL_ACTION_DASHBOARD_INFORMATION;
        case DASHBOARD_SHORTCUT_FIRMWARE_UPDATE:
            return UI_GLOBAL_ACTION_DASHBOARD_FIRMWARE_UPDATE;
        default:
            return UI_GLOBAL_ACTION_DASHBOARD_SETTINGS;
    }
}

bool DashboardConfig_setCard(
    DashboardConfig &config,
    uint8_t index,
    DashboardCardType type
) {
    if (index >= 2 || type >= DASHBOARD_CARD_COUNT ||
        config.cards[index] == type) return false;
    const DashboardCardType previous = config.cards[index];
    const uint8_t other = index == 0 ? 1 : 0;
    if (config.cards[other] == type) config.cards[other] = previous;
    config.cards[index] = type;
    return true;
}

bool DashboardConfig_setShortcut(
    DashboardConfig &config,
    uint8_t index,
    DashboardShortcutType type
) {
    if (index >= 4 || type >= DASHBOARD_SHORTCUT_COUNT ||
        config.shortcuts[index] == type) return false;
    const DashboardShortcutType previous = config.shortcuts[index];
    for (uint8_t slot = 0; slot < 4; slot++) {
        if (slot != index && config.shortcuts[slot] == type) {
            config.shortcuts[slot] = previous;
            break;
        }
    }
    config.shortcuts[index] = type;
    return true;
}

void DashboardConfig_applyPreset(DashboardConfig &config, DashboardPreset preset) {
    const uint8_t activeDashboard = config.activeDashboard;
    if (preset == DASHBOARD_PRESET_RACING) {
        config.cards[0] = DASHBOARD_CARD_GPS_SPEED;
        config.cards[1] = DASHBOARD_CARD_MAX_SPEED;
        config.shortcuts[0] = DASHBOARD_SHORTCUT_SPEED_RUN;
        config.shortcuts[1] = DASHBOARD_SHORTCUT_LAP_TIMER;
        config.shortcuts[2] = DASHBOARD_SHORTCUT_RATE_EXPO;
        config.shortcuts[3] = DASHBOARD_SHORTCUT_TELEMETRY;
    } else if (preset == DASHBOARD_PRESET_TELEMETRY) {
        config.cards[0] = DASHBOARD_CARD_VEHICLE_VOLTAGE;
        config.cards[1] = DASHBOARD_CARD_LINK_QUALITY;
        config.shortcuts[0] = DASHBOARD_SHORTCUT_TELEMETRY;
        config.shortcuts[1] = DASHBOARD_SHORTCUT_CHANNEL_MONITOR;
        config.shortcuts[2] = DASHBOARD_SHORTCUT_RECEIVER;
        config.shortcuts[3] = DASHBOARD_SHORTCUT_SETTINGS;
    } else if (preset == DASHBOARD_PRESET_CRAWLING) {
        config.cards[0] = DASHBOARD_CARD_VEHICLE_VOLTAGE;
        config.cards[1] = DASHBOARD_CARD_TIMER_1;
        config.shortcuts[0] = DASHBOARD_SHORTCUT_TRIM;
        config.shortcuts[1] = DASHBOARD_SHORTCUT_SERVO_VIEW;
        config.shortcuts[2] = DASHBOARD_SHORTCUT_MIXERS;
        config.shortcuts[3] = DASHBOARD_SHORTCUT_CHANNEL_MONITOR;
    } else if (preset == DASHBOARD_PRESET_BASHING) {
        config.cards[0] = DASHBOARD_CARD_VEHICLE_VOLTAGE;
        config.cards[1] = DASHBOARD_CARD_TEMPERATURE;
        config.shortcuts[0] = DASHBOARD_SHORTCUT_TRIM;
        config.shortcuts[1] = DASHBOARD_SHORTCUT_RATE_EXPO;
        config.shortcuts[2] = DASHBOARD_SHORTCUT_SERVO_VIEW;
        config.shortcuts[3] = DASHBOARD_SHORTCUT_TELEMETRY;
    } else if (preset == DASHBOARD_PRESET_BOATING) {
        config.cards[0] = DASHBOARD_CARD_GPS_SPEED;
        config.cards[1] = DASHBOARD_CARD_VEHICLE_VOLTAGE;
        config.shortcuts[0] = DASHBOARD_SHORTCUT_SPEED_RUN;
        config.shortcuts[1] = DASHBOARD_SHORTCUT_TIMERS;
        config.shortcuts[2] = DASHBOARD_SHORTCUT_TELEMETRY;
        config.shortcuts[3] = DASHBOARD_SHORTCUT_RECEIVER;
    } else {
        config = DashboardConfig{};
    }
    config.activeDashboard = activeDashboard;
}

DashboardPreset DashboardConfig_detectPreset(const DashboardConfig &config) {
    for (uint8_t value = DASHBOARD_PRESET_CLASSIC;
         value < DASHBOARD_PRESET_CUSTOM;
         value++) {
        DashboardConfig candidate;
        DashboardConfig_applyPreset(candidate, (DashboardPreset)value);
        if (memcmp(candidate.cards, config.cards, sizeof(config.cards)) == 0 &&
            memcmp(candidate.shortcuts, config.shortcuts,
                sizeof(config.shortcuts)) == 0) {
            return (DashboardPreset)value;
        }
    }
    return DASHBOARD_PRESET_CUSTOM;
}
