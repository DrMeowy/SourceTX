#include "FirmwareSelfTest.h"

#include <string.h>

#include "Config.h"
#include "ChannelManager.h"
#include "ControlRouter.h"
#include "CrsfProtocol.h"
#include "Debug.h"
#include "ModelSignalProcessor.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"

namespace {

bool crcKnownAnswer() {
    static const char CHECK[] = "123456789";
    uint8_t crc = 0;
    for (size_t index = 0; index < sizeof(CHECK) - 1; index++) {
        crc = CrsfProtocol_crc8DvbS2(crc, (uint8_t)CHECK[index]);
    }
    return crc == 0xBC;
}

bool channelPackingRoundTrip() {
    uint16_t input[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        input[channel] = CRSF_CHANNEL_MIN +
            ((CRSF_CHANNEL_MAX - CRSF_CHANNEL_MIN) * channel) /
            (CRSF_CHANNEL_COUNT - 1);
    }
    uint8_t packed[22];
    CrsfProtocol_packChannels(input, packed);

    uint32_t bits = 0;
    uint8_t available = 0;
    uint8_t byteIndex = 0;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        while (available < 11) {
            bits |= (uint32_t)packed[byteIndex++] << available;
            available += 8;
        }
        const uint16_t decoded = bits & 0x07FF;
        bits >>= 11;
        available -= 11;
        if (decoded != input[channel]) return false;
    }
    return true;
}

bool driveProfilePassThrough() {
    DriveProfileSet profiles;
    profiles.activeProfile = 0;
    for (uint8_t profile = 0; profile < DRIVE_PROFILE_COUNT; profile++) {
        profiles.profiles[profile].steeringRatePercent = 100;
        profiles.profiles[profile].steeringExpoPercent = 0;
        profiles.profiles[profile].throttleRatePercent = 100;
        profiles.profiles[profile].throttleExpoPercent = 0;
    }
    return
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MIN, profiles, true) == CRSF_CHANNEL_MIN &&
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MID, profiles, false) == CRSF_CHANNEL_MID &&
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MAX, profiles, true) == CRSF_CHANNEL_MAX;
}

bool throttleCurveKnownAnswer() {
    ThrottleCurveConfig curve;
    curve.forward.enabled = true;
    curve.brakeReverse.enabled = false;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = 0;
        curve.brakeReverse.points[index] = (int8_t)(index * 25);
    }

    // Curves are independent: zero forward power reaches neutral while the
    // disabled brake/reverse side remains transparent.
    if (
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) !=
            CRSF_CHANNEL_MIN
    ) {
        return false;
    }

    curve.forward.enabled = false;
    curve.brakeReverse.enabled = true;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = (int8_t)(index * 25);
        curve.brakeReverse.points[index] = 0;
    }
    if (
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MID, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) !=
            CRSF_CHANNEL_MAX
    ) {
        return false;
    }

    // With both conventional straight lines enabled, the entire range is
    // transparent and neutral remains neutral.
    curve.forward.enabled = true;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = (int8_t)(index * 25);
        curve.brakeReverse.points[index] = (int8_t)(index * 25);
    }
    return
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) ==
            CRSF_CHANNEL_MIN &&
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MID, curve) ==
            CRSF_CHANNEL_MID &&
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) ==
            CRSF_CHANNEL_MAX;
}

bool fourWheelSteerKnownAnswer() {
    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    FourWheelSteerConfig config;
    config.enabled = true;
    config.mode = FOUR_WS_COUNTER_PHASE;
    config.frontChannel = 0;
    config.rearChannel = 2;
    config.rearRatePercent = 100;
    ModelSignalProcessor_applyFourWheelSteer(
        CRSF_CHANNEL_MAX,
        config,
        channels
    );
    return channels[0] == CRSF_CHANNEL_MAX &&
        channels[2] == CRSF_CHANNEL_MIN;
}

RadioInputSlotSettings analogInput(
    int8_t gpio,
    RadioInputFunction function
) {
    RadioInputSlotSettings input;
    input.gpio = gpio;
    input.function = function;
    input.minimum = 0;
    input.center = ADC_MAX_VALUE / 2;
    input.maximum = ADC_MAX_VALUE;
    input.deadZonePercent = 0;
    return input;
}

bool semanticRouteKnownAnswer() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    // Deliberately avoid AUX1/AUX2 and CH1/CH2. This guards against
    // accidentally reintroducing the old hard-coded surface-radio layout.
    inputs.inputs[4] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[6] = analogInput(5, RADIO_INPUT_THROTTLE);

    ModelConfig model = {};
    model.channels[6].source = RadioInputMap_slotToSource(4);  // CH7 <- AUX5
    model.channels[2].source = RadioInputMap_slotToSource(6);  // CH3 <- AUX7

    const ControlRouteValidation route =
        ControlRouter_validateModel(model, inputs);
    if (route.issues != CONTROL_ROUTE_ISSUE_NONE ||
        route.steeringOutputChannel != 6 ||
        route.throttleOutputChannel != 2) {
        return false;
    }

    RcChannelState channels = {};
    channels.rawInputs[4] = 1200;
    channels.filteredInputs[4] = 1300;
    channels.rawInputs[6] = 2800;
    channels.filteredInputs[6] = 2900;
    channels.channels[6] = CRSF_CHANNEL_MAX;
    channels.channels[2] = CRSF_CHANNEL_MIN;
    const ControlRouteSnapshot snapshot =
        ControlRouter_buildSnapshot(model, channels, inputs);
    return snapshot.steeringInputSlot == 4 &&
        snapshot.throttleInputSlot == 6 &&
        snapshot.steeringGpio == 6 && snapshot.throttleGpio == 5 &&
        snapshot.logicalSteeringRaw == 1200 &&
        snapshot.logicalThrottleRaw == 2800 &&
        snapshot.steeringFinalPercent == 100 &&
        snapshot.throttleFinalPercent == -100;
}

bool invalidSourceIsRejected() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[4] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[6] = analogInput(5, RADIO_INPUT_THROTTLE);
    ModelConfig model = {};
    model.channels[6].source = RadioInputMap_slotToSource(4);
    model.channels[2].source = RadioInputMap_slotToSource(6);
    model.channels[9].source = RadioInputMap_slotToSource(1);

    const ControlRouteValidation route =
        ControlRouter_validateModel(model, inputs);
    return (route.issues & CONTROL_ROUTE_SOURCE_INVALID) != 0 &&
        route.invalidSourceAssignments == 1 &&
        route.firstInvalidOutputChannel == 9;
}

bool channelRouteKnownAnswer() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[5] = analogInput(6, RADIO_INPUT_ANALOG);
    ModelConfig model = {};
    model.channels[9].source = RadioInputMap_slotToSource(5);  // CH10 <- AUX6

    int raw[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        raw[slot] = ADC_MAX_VALUE / 2;
    }
    raw[5] = ADC_MAX_VALUE;
    uint16_t output[CRSF_CHANNEL_COUNT];
    ChannelManager_buildChannels(raw, inputs, model, output);
    if (output[9] != CRSF_CHANNEL_MAX) return false;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (channel != 9 && output[channel] != CRSF_CHANNEL_MID) return false;
    }
    return true;
}

bool inputMapSanitizationKnownAnswer() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[0] = analogInput(5, RADIO_INPUT_STEERING);
    inputs.inputs[1] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[2] = analogInput(5, RADIO_INPUT_ANALOG);
    inputs.inputs[3] = analogInput(17, RADIO_INPUT_ANALOG);
    inputs.inputs[3].center = inputs.inputs[3].maximum;
    inputs.inputs[3].deadZonePercent = 99;
    RadioControlSettingsStore_sanitize(inputs);

    return inputs.inputs[0].function == RADIO_INPUT_STEERING &&
        inputs.inputs[1].function == RADIO_INPUT_ANALOG &&
        inputs.inputs[2].function == RADIO_INPUT_DISABLED &&
        inputs.inputs[2].gpio == -1 &&
        inputs.inputs[3].minimum == 0 &&
        inputs.inputs[3].center == ADC_MAX_VALUE / 2 &&
        inputs.inputs[3].maximum == ADC_MAX_VALUE &&
        inputs.inputs[3].deadZonePercent == 2;
}

}  // namespace

bool FirmwareSelfTest_run() {
    const bool crc = crcKnownAnswer();
    const bool packing = channelPackingRoundTrip();
    const bool profiles = driveProfilePassThrough();
    const bool throttleCurve = throttleCurveKnownAnswer();
    const bool fourWs = fourWheelSteerKnownAnswer();
    const bool route = semanticRouteKnownAnswer();
    const bool invalid = invalidSourceIsRejected();
    const bool pipeline = channelRouteKnownAnswer();
    const bool sanitize = inputMapSanitizationKnownAnswer();
    DEBUG_PRINTF(
        "[SELFTEST] CRC %s, packing %s, profiles %s, curve %s, 4WS %s\n",
        crc ? "OK" : "FAIL",
        packing ? "OK" : "FAIL",
        profiles ? "OK" : "FAIL",
        throttleCurve ? "OK" : "FAIL",
        fourWs ? "OK" : "FAIL"
    );
    DEBUG_PRINTF(
        "[SELFTEST] routing %s, invalid-map %s, pipeline %s, sanitize %s\n",
        route ? "OK" : "FAIL",
        invalid ? "OK" : "FAIL",
        pipeline ? "OK" : "FAIL",
        sanitize ? "OK" : "FAIL"
    );
    return crc && packing && profiles && throttleCurve && fourWs && route &&
        invalid && pipeline && sanitize;
}
