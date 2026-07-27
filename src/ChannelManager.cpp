#include "ChannelManager.h"
#include "AxisCalibration.h"
#include "Config.h"
#include "Debug.h"
#include "ModelSignalProcessor.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"

void ChannelManager_begin() {
    DEBUG_PRINTLN("[SYSTEM] ChannelManager ready");
}

// ==========================================================
// ADC -> CRSF WITH CALIBRATION
// ==========================================================

uint16_t ChannelManager_adcToCrsfCalibrated(
    int value,
    int minVal,
    int centerVal,
    int maxVal,
    uint8_t deadZonePercent
) {
    return AxisCalibration_toCrsf(
        value,
        minVal,
        centerVal,
        maxVal,
        deadZonePercent
    );
}

// ==========================================================
// CHANNEL CONFIG PROCESSING
// ==========================================================

static int32_t normalizeCrsf(uint16_t value) {
    // Converts CRSF value into approx -1000 to +1000
    if (value >= CRSF_CHANNEL_MID) {
        return map(value, CRSF_CHANNEL_MID, CRSF_CHANNEL_MAX, 0, 1000);
    }

    return map(value, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID, -1000, 0);
}

static uint16_t denormalizeCrsf(int32_t value, const ChannelConfig &config) {
    value = constrain(value, -1000, 1000);

    if (value >= 0) {
        return constrain(
            map(value, 0, 1000, config.midOut, config.maxOut),
            config.midOut,
            config.maxOut
        );
    }

    return constrain(
        map(value, -1000, 0, config.minOut, config.midOut),
        config.minOut,
        config.midOut
    );
}

// ==========================================================
// EXPO (Stage 2)
//
// Symmetric cubic blend, the same convention documented for
// EdgeTX/OpenTX's "Expo" curve type: 0% is linear, 100% softens
// the response near center while endpoints (+-1000) always pass
// through unchanged. Implemented as:
//
//   y = x*(1-e) + x^3*e            (x, y in [-1,1], e in [0,1])
//
// rescaled to integer math on the -1000..1000 range this file
// already uses. x^3 with x up to 1000 needs a 64-bit intermediate
// (1000^3 = 1e9, which does not fit int32_t safely once multiplied
// by e and summed) -- this is done explicitly below rather than
// left to implicit promotion, since silent int32_t overflow here
// would only show up as a glitch at full stick deflection, which
// is exactly the case most likely to go unnoticed in normal test
// driving and most likely to matter if it's ever wrong.
//
// Verified before shipping: symmetric to within rounding, endpoints
// exact, monotonic across the full x/e space, and a fast-path
// return when e==0 so the common "no expo on this channel" case
// skips the multiply/divide chain entirely.
// ==========================================================

static int32_t roundDivSigned(int64_t numerator, int64_t denominator) {
    // Round-to-nearest-integer division, symmetric for negative
    // numerator (plain integer division truncates toward zero on
    // one side and away from it on the other, which would make
    // applyExpo's output asymmetric around center).
    if (numerator >= 0) {
        return (int32_t)((numerator + denominator / 2) / denominator);
    }
    return (int32_t)(-((-numerator + denominator / 2) / denominator));
}

int32_t ChannelManager_applyExpo(int32_t x, int8_t expoPercent) {
    int32_t e = expoPercent;
    if (e < 0) e = 0;
    if (e > 100) e = 100;

    if (e == 0) {
        return x; // fast path: most channels won't use expo
    }

    int64_t x64 = x;

    int64_t termLinear = x64 * (int64_t)(100 - e);

    int64_t xCubed = x64 * x64 * x64; // max 1000^3 = 1e9, needs int64_t
    int64_t termCubicNumerator = xCubed * (int64_t)e; // max ~1e11

    int32_t termCubic = roundDivSigned(termCubicNumerator, 1000LL * 1000LL);

    int64_t total = termLinear + (int64_t)termCubic;

    return roundDivSigned(total, 100);
}

uint16_t ChannelManager_applyChannelConfig(
    uint16_t baseValue,
    const ChannelConfig &config
) {
    int32_t normalized = normalizeCrsf(baseValue);

    if (config.reversed) {
        normalized = -normalized;
    }

    // Trim is intentionally small for now.
    // Later this can become per-model trim with UI controls.
    normalized += ((int32_t)config.trim * 10);

    // Rate limits total travel.
    // 100 = full travel, 50 = half travel.
    uint8_t rate = config.rate;
    if (rate > 100) rate = 100;
    normalized = (normalized * rate) / 100;

    // Expo (Stage 2): softens response near center without changing
    // endpoint travel. Placed after trim/rate rather than reordered
    // to match the documented EdgeTX "curve before weight" convention,
    // since reordering would change the already-shipped, already-
    // tested trim/rate behavior on the CRSF hot path -- out of scope
    // for what Stage 2 was asked to add.
    normalized = ChannelManager_applyExpo(normalized, config.expo);

    return denormalizeCrsf(normalized, config);
}

// ==========================================================
// BUILD ALL 16 CHANNELS
// ==========================================================

void ChannelManager_buildChannels(
    const int inputValues[RADIO_INPUT_SLOT_COUNT],
    const RadioControlSettings &inputMap,
    const ModelConfig &model,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
) {
    uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT];
    uint16_t steeringCrsf = CRSF_CHANNEL_MID;
    uint16_t throttleCrsf = CRSF_CHANNEL_MID;

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = inputMap.inputs[slot];
        uint16_t value = CRSF_CHANNEL_MID;

        if (input.function == RADIO_INPUT_SWITCH_2POS ||
            input.function == RADIO_INPUT_BUTTON) {
            value = inputValues[slot] >= ADC_MAX_VALUE / 2
                ? CRSF_CHANNEL_MAX
                : CRSF_CHANNEL_MIN;
        } else if (input.function == RADIO_INPUT_SWITCH_3POS) {
            const int lower = (input.minimum + input.center) / 2;
            const int upper = (input.center + input.maximum) / 2;
            if (inputValues[slot] < lower) value = CRSF_CHANNEL_MIN;
            else if (inputValues[slot] > upper) value = CRSF_CHANNEL_MAX;
            else value = CRSF_CHANNEL_MID;
        } else if (input.function != RADIO_INPUT_DISABLED) {
            value = ChannelManager_adcToCrsfCalibrated(
                inputValues[slot],
                input.minimum,
                input.center,
                input.maximum,
                input.deadZonePercent
            );
            value = AxisCalibration_applyDirection(
                value,
                input.calibratedInverted
            );
        }

        if (input.function == RADIO_INPUT_STEERING) {
            value = ModelSignalProcessor_applyDriveProfile(
                value,
                model.driveProfiles,
                true
            );
            value = ModelSignalProcessor_applySteeringSpeed(
                value,
                model.steeringSpeed
            );
            steeringCrsf = value;
        } else if (input.function == RADIO_INPUT_THROTTLE) {
            value = ModelSignalProcessor_applyDriveProfile(
                value,
                model.driveProfiles,
                false
            );
            value = ModelSignalProcessor_applyThrottleCurve(
                value,
                model.throttleCurve
            );
            value = ModelSignalProcessor_applyBrakeAbs(value, model.brakeAbs);
            value = RuntimeSafety_applyThrottle(value);
            throttleCrsf = value;
        }
        inputCrsf[slot] = value;
    }

    uint16_t baseValues[CRSF_CHANNEL_COUNT];
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        uint16_t baseValue = CRSF_CHANNEL_MID;

        const int8_t slot = RadioInputMap_sourceToSlot(
            model.channels[i].source
        );
        if (slot >= 0) baseValue = inputCrsf[slot];

        baseValues[i] = baseValue;
    }

    ModelSignalProcessor_applyMixes(
        steeringCrsf,
        throttleCrsf,
        model,
        baseValues
    );
    ModelSignalProcessor_applyFourWheelSteer(
        steeringCrsf,
        model.fourWheelSteer,
        baseValues
    );

    // A direct throttle output may also receive a steering mix (for example,
    // differential drive). Throttle hold and the startup/fault inhibits must
    // dominate that mix or steering alone could still drive a motor while the
    // transmitter reports HOLD. The already-computed throttleCrsf contains
    // the requested neutral/hold value; only direct throttle outputs are
    // replaced so steering channels with an additive throttle mix keep their
    // independent steering function.
    if (RuntimeSafety_isThrottleOverrideActive()) {
        for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
            const int8_t slot = RadioInputMap_sourceToSlot(
                model.channels[i].source
            );
            if (slot >= 0 &&
                inputMap.inputs[slot].function == RADIO_INPUT_THROTTLE) {
                baseValues[i] = throttleCrsf;
            }
        }
    }

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        outChannels[i] = ChannelManager_applyChannelConfig(
            baseValues[i],
            model.channels[i]
        );
    }
}
