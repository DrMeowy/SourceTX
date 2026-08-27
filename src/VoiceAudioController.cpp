#include "VoiceAudioController.h"

#include <Arduino.h>

#include "BatterySafety.h"
#include "DfPlayerDriver.h"
#include "EmbeddedVoiceDriver.h"
#include "ModelTimer.h"
#include "SharedState.h"

namespace {

constexpr uint8_t QUEUE_CAPACITY = 64;
constexpr uint16_t TRACK_STARTUP = 1;
constexpr uint16_t TRACK_MODEL = 2;
constexpr uint16_t TRACK_TIMER_1 = 3;
constexpr uint16_t TRACK_TIMER_2 = 4;
constexpr uint16_t TRACK_MINUTES = 5;
constexpr uint16_t TRACK_SECONDS = 6;
constexpr uint16_t TRACK_LINK_QUALITY = 7;
constexpr uint16_t TRACK_PERCENT = 8;
constexpr uint16_t TRACK_TX_BATTERY = 9;
constexpr uint16_t TRACK_RX_BATTERY = 10;
constexpr uint16_t TRACK_VOLTS = 11;
constexpr uint16_t TRACK_SPEED = 12;
constexpr uint16_t TRACK_KMH = 13;
constexpr uint16_t TRACK_TEMPERATURE = 14;
constexpr uint16_t TRACK_DEGREES = 15;
constexpr uint16_t TRACK_RPM = 16;
constexpr uint16_t TRACK_MPH = 17;
constexpr uint16_t TRACK_KEY = 18;
constexpr uint16_t TRACK_TEST = 19;
constexpr uint16_t TRACK_ALERT_BASE = 20;
constexpr uint16_t TRACK_NUMBER_BASE = 100;
constexpr uint16_t TRACK_TENS_BASE = 118;
constexpr uint16_t TRACK_HUNDRED = 128;
constexpr uint16_t TRACK_THOUSAND = 129;
constexpr uint16_t TRACK_MINUS = 130;
constexpr uint16_t TRACK_POINT = 131;

VoiceAudioControllerSnapshot state;
uint16_t queue[QUEUE_CAPACITY] = {};
EmbeddedVoiceClip embeddedQueue[QUEUE_CAPACITY] = {};
uint8_t queueCount = 0;
uint8_t activePriority = 0;
bool wasPlaying = false;
bool startupIssued = false;
uint8_t lastModelIndex = 0;
uint32_t lastModelGeneration = UINT32_MAX;
ModelConfig modelScratch;
uint32_t lastTimerSeconds[MODEL_TIMER_COUNT] = {UINT32_MAX, UINT32_MAX};
uint32_t lastTelemetryMs = 0;
uint8_t telemetryMetric = 0;
uint8_t volumePercent = 70;
int8_t txPin = -1;
int8_t rxPin = -1;
SoundOutputMode outputMode = SOUND_OUTPUT_DISABLED;
uint32_t nextTrackMs = 0;
EmbeddedVoiceClip lastDirectClip = EMBEDDED_VOICE_NONE;
uint32_t lastDirectClipMs = 0;

void clearQueue() {
    queueCount = 0;
    activePriority = 0;
}

bool driverPlaying() {
    return outputMode == SOUND_OUTPUT_I2S_VOICE
        ? EmbeddedVoiceDriver_snapshot().playing
        : DfPlayerDriver_snapshot().playing;
}

void stopDriver() {
    if (outputMode == SOUND_OUTPUT_I2S_VOICE) {
        EmbeddedVoiceDriver_stop();
    } else {
        DfPlayerDriver_stop();
    }
}

void preparePriority(uint8_t priority) {
    if (priority <= activePriority) return;
    if (driverPlaying()) stopDriver();
    clearQueue();
    activePriority = priority;
}

void enqueue(
    uint16_t track,
    EmbeddedVoiceClip embeddedClip,
    uint8_t priority
) {
    if (track == 0 || track > 255 || queueCount >= QUEUE_CAPACITY) return;
    if (outputMode == SOUND_OUTPUT_I2S_VOICE &&
        embeddedClip == EMBEDDED_VOICE_NONE) return;
    preparePriority(priority);
    queue[queueCount] = track;
    embeddedQueue[queueCount++] = embeddedClip;
    if (priority > activePriority) activePriority = priority;
}

void enqueue(uint16_t track, uint8_t priority) {
    enqueue(track, EMBEDDED_VOICE_NONE, priority);
}

EmbeddedVoiceClip clipForAlert(AlertId id, AlertSeverity severity) {
    switch (id) {
        case ALERT_BATTERY_LOW:
            return EMBEDDED_VOICE_TX_BATTERY_LOW;
        case ALERT_BATTERY_CRITICAL:
            return EMBEDDED_VOICE_TX_BATTERY_CRITICAL;
        case ALERT_RX_BATTERY_LOW:
            return EMBEDDED_VOICE_VEHICLE_BATTERY_LOW;
        case ALERT_RX_BATTERY_CRITICAL:
            return EMBEDDED_VOICE_VEHICLE_BATTERY_CRITICAL;
        case ALERT_LINK_QUALITY:
            return EMBEDDED_VOICE_LINK_QUALITY_LOW;
        case ALERT_TELEMETRY_LOST:
            return EMBEDDED_VOICE_TELEMETRY_LOST;
        case ALERT_RECEIVER_MODEL_MISMATCH:
            return EMBEDDED_VOICE_RECEIVER_MODEL_MISMATCH;
        case ALERT_RECEIVER_DISCONNECTED:
            return EMBEDDED_VOICE_RECEIVER_DISCONNECTED;
        case ALERT_THROTTLE_UNSAFE:
            return EMBEDDED_VOICE_CENTER_THROTTLE;
        case ALERT_THROTTLE_HOLD_STARTUP:
            return EMBEDDED_VOICE_THROTTLE_HOLD_ACTIVE;
        case ALERT_ARM_SWITCH_STARTUP:
            return EMBEDDED_VOICE_VEHICLE_ARMED;
        case ALERT_TIMER_COMPLETE:
            return EMBEDDED_VOICE_TIMER_COMPLETE;
        case ALERT_TELEMETRY_TEMPERATURE:
            return severity == ALERT_SEVERITY_CRITICAL
                ? EMBEDDED_VOICE_TEMPERATURE_CRITICAL
                : EMBEDDED_VOICE_TEMPERATURE_HIGH;
        case ALERT_UPDATE_SUCCESS:
            return EMBEDDED_VOICE_UPDATE_COMPLETE;
        case ALERT_UPDATE_ROLLBACK:
            return EMBEDDED_VOICE_UPDATE_FAILED;
        case ALERT_INACTIVITY:
            return EMBEDDED_VOICE_INACTIVITY_WARNING;
        case ALERT_CALIBRATION_INVALID:
        case ALERT_MODEL_INVALID:
        case ALERT_STORAGE_RECOVERED:
        case ALERT_CONTROL_PIPELINE:
        case ALERT_LOW_MEMORY:
            return EMBEDDED_VOICE_SYSTEM_FAULT;
        case ALERT_CONTROL_TIMING:
            return EMBEDDED_VOICE_OUTPUT_LOCKED;
        default:
            return EMBEDDED_VOICE_NONE;
    }
}

void enqueueNumber(uint32_t value, uint8_t priority) {
    value = min(value, 999999UL);
    if (value >= 1000) {
        enqueueNumber(value / 1000, priority);
        enqueue(TRACK_THOUSAND, priority);
        value %= 1000;
        if (value == 0) return;
    }
    if (value >= 100) {
        enqueue(TRACK_NUMBER_BASE + value / 100, priority);
        enqueue(TRACK_HUNDRED, priority);
        value %= 100;
        if (value == 0) return;
    }
    if (value < 20) {
        enqueue(TRACK_NUMBER_BASE + value, priority);
        return;
    }
    enqueue(TRACK_TENS_BASE + value / 10, priority);
    if (value % 10 != 0) enqueue(TRACK_NUMBER_BASE + value % 10, priority);
}

void enqueueTenths(int32_t value, uint8_t priority) {
    if (value < 0) {
        enqueue(TRACK_MINUS, priority);
        value = -value;
    }
    enqueueNumber((uint32_t)value / 10U, priority);
    if (value % 10 != 0) {
        enqueue(TRACK_POINT, priority);
        enqueue(TRACK_NUMBER_BASE + value % 10, priority);
    }
}

bool timerCalloutValue(uint32_t seconds) {
    return seconds == 60 || seconds == 30 || seconds == 20 ||
        seconds == 10 || (seconds >= 1 && seconds <= 5);
}

void updateTimers() {
    if (!state.settings.timerAnnouncementsEnabled) return;
    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        const ModelTimerSnapshot timer = ModelTimer_snapshot(index);
        const uint32_t seconds = timer.displaySeconds;
        if (!timer.running) {
            lastTimerSeconds[index] = seconds;
            continue;
        }
        if (seconds == lastTimerSeconds[index]) continue;
        lastTimerSeconds[index] = seconds;
        bool announce = false;
        bool minutes = false;
        uint32_t value = seconds;
        if (timer.mode == MODEL_TIMER_COUNT_DOWN) {
            announce = timerCalloutValue(seconds);
            if (seconds == 60) {
                minutes = true;
                value = 1;
            }
        } else if (seconds > 0 && seconds % 60 == 0) {
            announce = true;
            minutes = true;
            value = seconds / 60;
        }
        if (!announce) continue;
        enqueue(index == 0 ? TRACK_TIMER_1 : TRACK_TIMER_2, 1);
        enqueueNumber(value, 1);
        enqueue(minutes ? TRACK_MINUTES : TRACK_SECONDS, 1);
    }
}

bool enqueueTelemetry(uint8_t metric, uint32_t now) {
    TelemetryState telemetry;
    const bool haveTelemetry = SharedState_getTelemetry(telemetry, 0);
    if (metric == 0 && haveTelemetry && telemetry.online) {
        enqueue(TRACK_LINK_QUALITY, 1);
        enqueueNumber(telemetry.lq, 1);
        enqueue(TRACK_PERCENT, 1);
        return true;
    }
    if (metric == 1 && haveTelemetry && telemetry.online &&
        telemetry.receiverBatteryValid &&
        now - telemetry.receiverBatteryUpdateMs < 3000U) {
        enqueue(TRACK_RX_BATTERY, 1);
        enqueueTenths((int32_t)(telemetry.receiverVoltageMv + 50) / 100, 1);
        enqueue(TRACK_VOLTS, 1);
        return true;
    }
    if (metric == 2 && haveTelemetry && telemetry.online && telemetry.gpsSeen &&
        now - telemetry.gpsUpdateMs < 5000U) {
        const bool imperial =
            BatterySafety_settings().unitSystem == UNIT_SYSTEM_IMPERIAL;
        uint32_t speed = telemetry.groundSpeedDeciKph;
        if (imperial) speed = (speed * 621U + 500U) / 1000U;
        enqueue(TRACK_SPEED, 1);
        enqueueNumber((speed + 5U) / 10U, 1);
        enqueue(imperial ? TRACK_MPH : TRACK_KMH, 1);
        return true;
    }
    if (metric == 3 && haveTelemetry && telemetry.online &&
        telemetry.temperatureSeen &&
        now - telemetry.temperatureUpdateMs < 3000U) {
        enqueue(TRACK_TEMPERATURE, 1);
        enqueueTenths(telemetry.temperatureDeciC, 1);
        enqueue(TRACK_DEGREES, 1);
        return true;
    }
    if (metric == 4 && haveTelemetry && telemetry.online && telemetry.rpmSeen &&
        now - telemetry.rpmUpdateMs < 3000U) {
        enqueue(TRACK_RPM, 1);
        enqueueNumber(telemetry.motorRpm, 1);
        return true;
    }
    if (metric == 5) {
        const BatterySafetySnapshot battery = BatterySafety_snapshot();
        if (!battery.sensorOk) return false;
        enqueue(TRACK_TX_BATTERY, 1);
        enqueueTenths((int32_t)(battery.voltage * 10.0f + 0.5f), 1);
        enqueue(TRACK_VOLTS, 1);
        return true;
    }
    return false;
}

void updateTelemetry(uint32_t now) {
    const uint16_t interval = state.settings.telemetryIntervalSeconds;
    if (interval == 0) {
        lastTelemetryMs = now;
        return;
    }
    if (lastTelemetryMs == 0) lastTelemetryMs = now;
    if (now - lastTelemetryMs < (uint32_t)interval * 1000UL) return;
    lastTelemetryMs = now;
    for (uint8_t attempt = 0; attempt < 6; attempt++) {
        const uint8_t metric = telemetryMetric++ % 6;
        if (enqueueTelemetry(metric, now)) break;
    }
}

void updateModel() {
    const uint32_t generation =
        SharedState_controlConfigurationGeneration();
    if (generation == lastModelGeneration) return;
    uint8_t modelIndex = 0;
    if (!SharedState_getActiveModel(modelScratch, modelIndex, 0)) return;
    lastModelGeneration = generation;
    if (lastModelIndex == 0) {
        lastModelIndex = modelIndex;
        return;
    }
    if (modelIndex == lastModelIndex) return;
    lastModelIndex = modelIndex;
    if (!state.settings.modelConfirmationEnabled) return;
    enqueue(TRACK_MODEL, 1);
    enqueueNumber(modelIndex, 1);
}

}  // namespace

void VoiceAudioController_begin(const VoiceAudioSettings &settings) {
    state = VoiceAudioControllerSnapshot();
    state.settings = settings;
    VoiceAudioSettings_sanitize(state.settings);
    clearQueue();
    startupIssued = false;
    lastModelIndex = 0;
    lastModelGeneration = UINT32_MAX;
    lastTelemetryMs = millis();
    lastDirectClip = EMBEDDED_VOICE_NONE;
    lastDirectClipMs = 0;
    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        lastTimerSeconds[index] = UINT32_MAX;
    }
}

void VoiceAudioController_configurePolicy(
    const VoiceAudioSettings &settings,
    bool enabled,
    uint8_t levelPercent
) {
    state.settings = settings;
    VoiceAudioSettings_sanitize(state.settings);
    state.enabled = enabled;
    volumePercent = (uint8_t)constrain(levelPercent, 0, 100);
    DfPlayerDriver_setVolume(volumePercent);
    EmbeddedVoiceDriver_setVolume(volumePercent);
    if (!enabled) {
        DfPlayerDriver_stop();
        EmbeddedVoiceDriver_stop();
        clearQueue();
    }
}

void VoiceAudioController_configureHardware(
    SoundOutputMode mode,
    int8_t newTxPin,
    int8_t newRxPin,
    int8_t i2sBclkPin,
    int8_t i2sWordSelectPin,
    int8_t i2sDataPin
) {
    txPin = newTxPin;
    rxPin = newRxPin;
    outputMode = mode;
    state.hardwareConfigured =
        (outputMode == SOUND_OUTPUT_DFPLAYER &&
         txPin >= 0 && rxPin >= 0 && txPin != rxPin) ||
        (outputMode == SOUND_OUTPUT_I2S_VOICE &&
         i2sBclkPin >= 0 && i2sWordSelectPin >= 0 && i2sDataPin >= 0 &&
         i2sBclkPin != i2sWordSelectPin &&
         i2sBclkPin != i2sDataPin &&
         i2sWordSelectPin != i2sDataPin);
    state.ready = false;
    clearQueue();
    startupIssued = false;
    wasPlaying = false;
    DfPlayerDriver_configure(
        state.hardwareConfigured && outputMode == SOUND_OUTPUT_DFPLAYER
            ? txPin : -1,
        state.hardwareConfigured && outputMode == SOUND_OUTPUT_DFPLAYER
            ? rxPin : -1,
        volumePercent
    );
    EmbeddedVoiceDriver_configure(
        state.hardwareConfigured && outputMode == SOUND_OUTPUT_I2S_VOICE
            ? i2sBclkPin : -1,
        state.hardwareConfigured && outputMode == SOUND_OUTPUT_I2S_VOICE
            ? i2sWordSelectPin : -1,
        state.hardwareConfigured && outputMode == SOUND_OUTPUT_I2S_VOICE
            ? i2sDataPin : -1,
        volumePercent
    );
}

void VoiceAudioController_requestAlert(
    AlertId id,
    AlertSeverity severity
) {
    if (!state.enabled || !state.hardwareConfigured ||
        !state.settings.systemAlertsEnabled || id >= ALERT_ID_COUNT) return;
    const uint8_t priority = severity == ALERT_SEVERITY_CRITICAL ? 3 : 2;
    enqueue(
        TRACK_ALERT_BASE + (uint8_t)id,
        clipForAlert(id, severity),
        priority
    );
    if (id == ALERT_INACTIVITY && outputMode == SOUND_OUTPUT_I2S_VOICE) {
        TelemetryState telemetry;
        const bool vehicleConnected = SharedState_getTelemetry(telemetry, 0) &&
            (telemetry.online ||
             (telemetry.moduleStatusSeen &&
              (telemetry.moduleStatus == CRSF_MODULE_STATUS_CONNECTED ||
               telemetry.moduleStatus == CRSF_MODULE_STATUS_ARMED ||
               telemetry.moduleStatus == CRSF_MODULE_STATUS_MODEL_MISMATCH)));
        if (vehicleConnected) {
            enqueue(TRACK_TEST, EMBEDDED_VOICE_VEHICLE_STILL_CONNECTED,
                priority);
        }
    }
}

void VoiceAudioController_requestTest() {
    if (!state.hardwareConfigured) return;
    enqueue(TRACK_TEST, EMBEDDED_VOICE_SOURCE_TX, 2);
}

void VoiceAudioController_requestKey() {
    if (!state.enabled || !state.hardwareConfigured || queueCount > 2) return;
    enqueue(TRACK_KEY, EMBEDDED_VOICE_KEY_CLICK, 1);
}

void VoiceAudioController_update() {
    DfPlayerDriver_update();
    const DfPlayerDriverSnapshot dfPlayer = DfPlayerDriver_snapshot();
    const EmbeddedVoiceDriverSnapshot embedded =
        EmbeddedVoiceDriver_snapshot();
    const bool embeddedMode = outputMode == SOUND_OUTPUT_I2S_VOICE;
    state.ready = embeddedMode ? embedded.ready : dfPlayer.ready;
    state.driverErrors = embeddedMode
        ? embedded.errorCount : dfPlayer.errorCount;
    state.queuedTracks = queueCount;
    if (!state.ready) return;
    const uint32_t now = millis();
    if (state.enabled) {
        if (!startupIssued) {
            startupIssued = true;
            if (state.settings.startupPromptEnabled) {
                enqueue(TRACK_STARTUP, EMBEDDED_VOICE_SOURCE_TX, 1);
            }
        }
        if (!embeddedMode) {
            updateModel();
            updateTimers();
            updateTelemetry(now);
        }
    }
    const bool playing = embeddedMode ? embedded.playing : dfPlayer.playing;
    if (wasPlaying && !playing) nextTrackMs = now + 80;
    wasPlaying = playing;
    if (!playing && queueCount == 0) activePriority = 0;
    if (playing || queueCount == 0 ||
        (int32_t)(now - nextTrackMs) < 0) return;
    const uint16_t track = queue[0];
    const EmbeddedVoiceClip embeddedClip = embeddedQueue[0];
    for (uint8_t index = 1; index < queueCount; index++) {
        queue[index - 1] = queue[index];
        embeddedQueue[index - 1] = embeddedQueue[index];
    }
    queueCount--;
    const bool started = embeddedMode
        ? EmbeddedVoiceDriver_play(embeddedClip)
        : DfPlayerDriver_playTrack(track);
    if (started) wasPlaying = true;
    if (queueCount == 0 && !wasPlaying) activePriority = 0;
    state.queuedTracks = queueCount;
}

void VoiceAudioController_requestPrompt(
    EmbeddedVoiceClip clip,
    AlertSeverity severity
) {
    if (!state.enabled || !state.hardwareConfigured ||
        !state.settings.systemAlertsEnabled ||
        outputMode != SOUND_OUTPUT_I2S_VOICE ||
        clip == EMBEDDED_VOICE_NONE) return;
    const uint32_t now = millis();
    if (clip == lastDirectClip && now - lastDirectClipMs < 3000U) return;
    lastDirectClip = clip;
    lastDirectClipMs = now;
    const uint8_t priority = severity == ALERT_SEVERITY_CRITICAL ? 3 :
        (severity == ALERT_SEVERITY_WARNING ? 2 : 1);
    enqueue(TRACK_TEST, clip, priority);
}

VoiceAudioControllerSnapshot VoiceAudioController_snapshot() {
    return state;
}
