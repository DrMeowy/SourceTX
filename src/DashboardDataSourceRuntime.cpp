#include "DashboardDataSourceRuntime.h"

#include <Arduino.h>
#include <stdio.h>

#include "BatterySafety.h"
#include "ChannelValueUtils.h"
#include "ControlRouter.h"
#include "CrsfPacketRateLabel.h"
#include "GpsLapTimer.h"
#include "ModelInputReferences.h"
#include "ModelSignalProcessor.h"
#include "ModelTimer.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "RxBatteryCalibration.h"
#include "SharedState.h"
#include "TelemetrySessionLogger.h"

namespace {

void setReading(
    DashboardDataReading &reading,
    bool configured,
    bool valid,
    uint32_t updatedAtMs,
    int32_t value,
    const char *text = nullptr
) {
    reading.configured = configured;
    reading.valid = valid;
    reading.updatedAtMs = updatedAtMs;
    reading.value = value;
    if (text != nullptr) {
        snprintf(reading.text, sizeof(reading.text), "%s", text);
    }
}

const char *fourWheelSteerName(FourWheelSteerMode mode) {
    switch (mode) {
        case FOUR_WS_COUNTER_PHASE: return "COUNTER";
        case FOUR_WS_CRAB: return "CRAB";
        case FOUR_WS_FRONT_ONLY: return "FRONT";
        case FOUR_WS_REAR_ONLY: return "REAR";
        default: return "--";
    }
}

void collectModelSources(
    DashboardDataContext &context,
    const ModelConfig &model,
    const RadioControlSettings *inputMap,
    const RcChannelState *channels,
    bool channelsFresh
) {
    char profileName[16];
    const uint8_t profile = model.driveProfiles.activeProfile <
        DRIVE_PROFILE_COUNT ? model.driveProfiles.activeProfile : 0;
    const char *storedName = model.driveProfileNames[profile];
    if (storedName[0] != '\0') {
        snprintf(profileName, sizeof(profileName), "%.*s",
            (int)sizeof(profileName) - 1, storedName);
    } else {
        snprintf(profileName, sizeof(profileName), "MODE %u", profile + 1U);
    }
    setReading(context.sources[DASHBOARD_SOURCE_DRIVE_MODE],
        true, true, context.nowMs, profile + 1U, profileName);
    const bool absActive = model.brakeAbs.enabled &&
        (model.brakeAbsControlSlot < 0 ||
         (channelsFresh && channels != nullptr &&
          model.brakeAbsControlSlot < RADIO_INPUT_SLOT_COUNT &&
          channels->filteredInputs[model.brakeAbsControlSlot] >=
              ADC_MAX_VALUE / 2));
    setReading(context.sources[DASHBOARD_SOURCE_ABS_STATE],
        true, true, context.nowMs, absActive ? 1 : 0,
        absActive ? "ACTIVE" : "OFF");
    setReading(context.sources[DASHBOARD_SOURCE_4WS_MODE],
        model.fourWheelSteer.enabled,
        model.fourWheelSteer.enabled,
        context.nowMs,
        model.fourWheelSteer.mode,
        fourWheelSteerName(model.fourWheelSteer.mode));

    const RuntimeSafetySnapshot safety = RuntimeSafety_snapshot();
    setReading(context.sources[DASHBOARD_SOURCE_THROTTLE_HOLD],
        safety.throttleHoldEnabled,
        safety.throttleHoldEnabled,
        context.nowMs,
        safety.throttleHoldActive ? 1 : 0,
        safety.throttleHoldActive ? "ACTIVE" : "OFF");

    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const bool configured =
            ModelSignalProcessor_configuresChannel(model, channel);
        setReading(context.digitalTrims[channel], configured, configured,
            context.nowMs, model.digitalTrimPercent[channel]);
        if (channels != nullptr) {
            setReading(context.outputChannels[channel],
                configured,
                configured && channelsFresh,
                channels->lastUpdateMs,
                ChannelValueUtils_toSignedPercent(channels->channels[channel]));
        }
    }

    if (inputMap == nullptr || channels == nullptr) return;
    const int8_t armSlot = RadioInputMap_findFunction(
        *inputMap, RADIO_INPUT_ARM_SWITCH);
    const bool armConfigured = armSlot >= 0 &&
        ModelInputReferences_routesSlot(model, (uint8_t)armSlot);
    const bool armed = armConfigured && channelsFresh &&
        channels->filteredInputs[armSlot] >= ADC_MAX_VALUE / 2;
    const bool cutConfigured = model.engineCut.enabled &&
        model.engineCut.controlSlot >= 0 &&
        model.engineCut.controlSlot < RADIO_INPUT_SLOT_COUNT &&
        ModelInputReferences_routesSlot(
            model, (uint8_t)model.engineCut.controlSlot);
    const bool cutActive = cutConfigured && channelsFresh &&
        channels->filteredInputs[model.engineCut.controlSlot] >=
            ADC_MAX_VALUE / 2;
    setReading(context.sources[DASHBOARD_SOURCE_ARM_STATE],
        armConfigured || cutConfigured,
        (armConfigured || cutConfigured) && channelsFresh,
        channels->lastUpdateMs,
        cutActive ? 0 : armed ? 1 : 0,
        cutActive ? "CUT ACTIVE" :
            armConfigured ? (armed ? "ARMED" : "DISARMED") : "READY");

    const ControlRouteSnapshot controls = ControlRouter_buildSnapshot(
        model, *channels, *inputMap);
    const bool steeringConfigured =
        controls.validation.steeringOutputChannel >= 0;
    const bool throttleConfigured =
        controls.validation.throttleOutputChannel >= 0;
    setReading(context.sources[DASHBOARD_SOURCE_STEERING],
        steeringConfigured,
        steeringConfigured && channelsFresh,
        channels->lastUpdateMs,
        controls.steeringFinalPercent);
    setReading(context.sources[DASHBOARD_SOURCE_THROTTLE],
        throttleConfigured,
        throttleConfigured && channelsFresh,
        channels->lastUpdateMs,
        controls.throttleFinalPercent);
}

void collectTelemetrySources(
    DashboardDataContext &context,
    const TelemetryState &telemetry,
    const ModelConfig *model
) {
    const char *receiverState = telemetry.online ? "CONNECTED" : "DISCONNECTED";
    if (telemetry.moduleStatus == CRSF_MODULE_STATUS_MODEL_MISMATCH) {
        receiverState = "MISMATCH";
    } else if (telemetry.moduleStatus == CRSF_MODULE_STATUS_ARMED) {
        receiverState = "ARMED";
    }
    setReading(context.sources[DASHBOARD_SOURCE_RX_CONNECTION],
        true, true, context.nowMs, telemetry.online ? 1 : 0, receiverState);

    const bool linkValid = telemetry.online && telemetry.linkSampleSeen;
    setReading(context.sources[DASHBOARD_SOURCE_LINK_QUALITY],
        true, linkValid, telemetry.lastUpdateMs, telemetry.lq);
    setReading(context.sources[DASHBOARD_SOURCE_RSSI],
        true, linkValid, telemetry.lastUpdateMs, telemetry.rssi);
    setReading(context.sources[DASHBOARD_SOURCE_SNR],
        true, linkValid, telemetry.lastUpdateMs, telemetry.snr);
    setReading(context.sources[DASHBOARD_SOURCE_RF_POWER],
        true, linkValid && telemetry.txPowerMw > 0,
        telemetry.lastUpdateMs, telemetry.txPowerMw);

    char packetRate[16] = {0};
    if (linkValid) {
        CrsfPacketRateLabel_fromRfMode(
            telemetry.rfMode, packetRate, sizeof(packetRate));
    }
    setReading(context.sources[DASHBOARD_SOURCE_PACKET_RATE],
        true, linkValid, telemetry.lastUpdateMs, 0, packetRate);

    uint32_t receiverMillivolts = telemetry.receiverVoltageMv;
    uint8_t receiverPercent = telemetry.receiverRemainingPercent;
    if (telemetry.receiverBatteryValid && model != nullptr) {
        receiverMillivolts = RxBatteryCalibration::correctedMillivolts(
            receiverMillivolts, model->rxBattery);
        if (model->rxBattery.cellCount != RX_BATTERY_CELLS_AUTO) {
            receiverPercent = RxBatteryCalibration::estimatedPercent(
                receiverMillivolts, model->rxBattery);
        }
    }
    const bool batteryValid = telemetry.online &&
        telemetry.receiverBatteryValid;
    const int32_t receiverDecivolts =
        (int32_t)((receiverMillivolts + 50U) / 100U);
    char receiverBatteryState[16] = {0};
    if (batteryValid && model != nullptr) {
        const uint8_t cells = RxBatteryCalibration::resolvedCellCount(
            receiverMillivolts, model->rxBattery);
        const uint16_t perCell = RxBatteryCalibration::millivoltsPerCell(
            receiverMillivolts, model->rxBattery);
        if (model->rxBattery.warningsEnabled && cells > 0 &&
            perCell <= model->rxBattery.criticalMvPerCell) {
            snprintf(receiverBatteryState, sizeof(receiverBatteryState),
                "CRITICAL");
        } else if (model->rxBattery.warningsEnabled && cells > 0 &&
            perCell <= model->rxBattery.lowMvPerCell) {
            snprintf(receiverBatteryState, sizeof(receiverBatteryState),
                "LOW");
        } else if (cells > 0) {
            snprintf(receiverBatteryState, sizeof(receiverBatteryState),
                "%u%% %uS", receiverPercent, cells);
        } else {
            snprintf(receiverBatteryState, sizeof(receiverBatteryState),
                "%u%%", receiverPercent);
        }
    }
    setReading(context.sources[DASHBOARD_SOURCE_RX_BATTERY],
        true, batteryValid, telemetry.receiverBatteryUpdateMs,
        receiverDecivolts, receiverBatteryState);
    setReading(context.sources[DASHBOARD_SOURCE_RX_BATTERY_PERCENT],
        true, batteryValid, telemetry.receiverBatteryUpdateMs,
        receiverPercent, receiverBatteryState);
    setReading(context.sources[DASHBOARD_SOURCE_VEHICLE_VOLTAGE],
        true, batteryValid, telemetry.receiverBatteryUpdateMs,
        receiverDecivolts, receiverBatteryState);
    setReading(context.sources[DASHBOARD_SOURCE_CURRENT],
        true, batteryValid, telemetry.receiverBatteryUpdateMs,
        (int32_t)((telemetry.receiverCurrentMa + 50U) / 100U));
    setReading(context.sources[DASHBOARD_SOURCE_CAPACITY],
        true, batteryValid, telemetry.receiverBatteryUpdateMs,
        (int32_t)telemetry.receiverCapacityMah);

    const bool gpsValid = telemetry.online && telemetry.gpsSeen &&
        telemetry.satellites > 0;
    char gpsState[16] = "NO FIX";
    if (gpsValid) {
        snprintf(gpsState, sizeof(gpsState), "FIX %u SAT",
            telemetry.satellites);
    }
    setReading(context.sources[DASHBOARD_SOURCE_GPS_FIX],
        true, telemetry.online,
        telemetry.gpsUpdateMs != 0
            ? telemetry.gpsUpdateMs : telemetry.lastUpdateMs,
        gpsValid ? 1 : 0, gpsState);
    setReading(context.sources[DASHBOARD_SOURCE_GPS_SPEED],
        true, gpsValid, telemetry.gpsUpdateMs,
        telemetry.groundSpeedDeciKph);
    setReading(context.sources[DASHBOARD_SOURCE_RPM],
        true, telemetry.online && telemetry.rpmSeen,
        telemetry.rpmUpdateMs,
        telemetry.motorRpm > (uint32_t)INT32_MAX
            ? INT32_MAX : (int32_t)telemetry.motorRpm);
    char temperatureState[16] = {0};
    if (telemetry.temperatureSeen && model != nullptr &&
        model->thermalProtection.enabled) {
        if (telemetry.temperatureDeciC >=
            model->thermalProtection.limitTempC * 10) {
            snprintf(temperatureState, sizeof(temperatureState), "CRITICAL");
        } else if (telemetry.temperatureDeciC >=
            model->thermalProtection.warningTempC * 10) {
            snprintf(temperatureState, sizeof(temperatureState), "HIGH");
        }
    }
    setReading(context.sources[DASHBOARD_SOURCE_TEMPERATURE],
        true, telemetry.online && telemetry.temperatureSeen,
        telemetry.temperatureUpdateMs,
        telemetry.temperatureDeciC, temperatureState);
}

}  // namespace

bool DashboardDataSourceRuntime_capture(DashboardDataContext &context) {
    context = DashboardDataContext();
    context.nowMs = millis();
    context.imperialUnits =
        BatterySafety_settings().unitSystem == UNIT_SYSTEM_IMPERIAL;

    const BatterySafetySnapshot transmitterBattery = BatterySafety_snapshot();
    char transmitterBatteryState[16];
    if (transmitterBattery.level == BATTERY_ALARM_CRITICAL) {
        snprintf(transmitterBatteryState, sizeof(transmitterBatteryState),
            "CRITICAL");
    } else if (transmitterBattery.level == BATTERY_ALARM_LOW) {
        snprintf(transmitterBatteryState, sizeof(transmitterBatteryState),
            "LOW");
    } else {
        snprintf(transmitterBatteryState, sizeof(transmitterBatteryState),
            "%u%%", transmitterBattery.percent);
    }
    setReading(context.sources[DASHBOARD_SOURCE_TX_BATTERY],
        true,
        transmitterBattery.sensorOk,
        context.nowMs,
        (int32_t)(transmitterBattery.voltage * 10.0f + 0.5f),
        transmitterBatteryState);
    setReading(context.sources[DASHBOARD_SOURCE_TX_BATTERY_PERCENT],
        true,
        transmitterBattery.sensorOk,
        context.nowMs,
        transmitterBattery.percent,
        transmitterBatteryState);

    ModelConfig model;
    uint8_t modelIndex = 1;
    const bool modelReady = SharedState_getActiveModel(model, modelIndex, 0);
    (void)modelIndex;

    RcChannelState channels;
    const bool channelsReady = SharedState_getRcSnapshot(channels, 0);
    const uint32_t channelAge = channelsReady
        ? SharedState_rcSnapshotAgeMs(channels)
        : UINT32_MAX;
    const bool channelsFresh = channelsReady && channelAge < 250U;

    RadioControlSettings inputMap;
    const bool inputMapReady =
        SharedState_getRadioControlSettings(inputMap, 0);
    if (modelReady) {
        collectModelSources(
            context,
            model,
            inputMapReady ? &inputMap : nullptr,
            channelsReady ? &channels : nullptr,
            channelsFresh
        );
    }

    for (uint8_t index = 0; index < MODEL_TIMER_COUNT; index++) {
        const ModelTimerSnapshot timer = ModelTimer_snapshot(index);
        setReading(context.sources[
                index == 0 ? DASHBOARD_SOURCE_TIMER_1
                           : DASHBOARD_SOURCE_TIMER_2],
            modelReady, modelReady, context.nowMs,
            (int32_t)timer.displaySeconds,
            timer.running ? "RUNNING" : timer.expired ? "DONE" : "STOPPED");
    }

    TelemetryState telemetry;
    const bool telemetryReady = SharedState_getTelemetry(telemetry, 0);
    if (telemetryReady) {
        collectTelemetrySources(context, telemetry, modelReady ? &model : nullptr);
    }

    const GpsLapTimerSnapshot laps = GpsLapTimer_snapshot();
    setReading(context.sources[DASHBOARD_SOURCE_CURRENT_LAP],
        laps.gateSet,
        laps.gateSet && laps.timing && laps.gpsReady,
        telemetryReady ? telemetry.gpsUpdateMs : 0,
        laps.currentLapMs);
    setReading(context.sources[DASHBOARD_SOURCE_LAP_COUNT],
        laps.gateSet, laps.gateSet, context.nowMs, laps.lapCount);
    setReading(context.sources[DASHBOARD_SOURCE_BEST_LAP],
        laps.gateSet, laps.gateSet && laps.bestLapMs > 0,
        context.nowMs, laps.bestLapMs);

    const TelemetrySessionSnapshot session =
        TelemetrySessionLogger_snapshot();
    const bool sessionHasData = session.sampleCount > 0;
    setReading(context.sources[DASHBOARD_SOURCE_MAX_SPEED],
        true, sessionHasData, context.nowMs,
        session.maximumSpeedDeciKph);
    setReading(context.sources[DASHBOARD_SOURCE_TRIP_DISTANCE],
        true, sessionHasData, context.nowMs,
        session.distanceM > (uint32_t)INT32_MAX
            ? INT32_MAX : (int32_t)session.distanceM);
    setReading(context.sources[DASHBOARD_SOURCE_SESSION_DURATION],
        true, sessionHasData, context.nowMs,
        session.durationSeconds > (uint32_t)INT32_MAX
            ? INT32_MAX : (int32_t)session.durationSeconds);
    setReading(context.sources[DASHBOARD_SOURCE_ZERO_TO_50],
        true, session.zeroTo50Ms > 0, context.nowMs,
        session.zeroTo50Ms > (uint32_t)INT32_MAX
            ? INT32_MAX : (int32_t)session.zeroTo50Ms);
    setReading(context.sources[DASHBOARD_SOURCE_ZERO_TO_100],
        true, session.zeroTo100Ms > 0, context.nowMs,
        session.zeroTo100Ms > (uint32_t)INT32_MAX
            ? INT32_MAX : (int32_t)session.zeroTo100Ms);

    return true;
}
