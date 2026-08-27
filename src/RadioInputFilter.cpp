#include "RadioInputFilter.h"

#include "Config.h"
#include "RadioInputMap.h"

namespace {

constexpr float TWO_PI_F = 6.28318530718f;
constexpr float SAMPLE_RATE_HZ = (float)CRSF_SEND_RATE_HZ;
constexpr float SAMPLE_PERIOD_SECONDS = 1.0f / SAMPLE_RATE_HZ;

struct FilterState {
    float filtered = 0.0f;
    float filteredDerivative = 0.0f;
    int previousSample = 0;
    int reported = 0;
    int8_t gpio = -1;
    RadioInputFunction function = RADIO_INPUT_DISABLED;
    bool initialized = false;
};

FilterState states[RADIO_INPUT_SLOT_COUNT];

float alphaForCutoff(float cutoffHz) {
    const float timeConstant = 1.0f / (TWO_PI_F * cutoffHz);
    return 1.0f / (1.0f + timeConstant / SAMPLE_PERIOD_SECONDS);
}

void initialize(
    FilterState &state,
    int sample,
    const RadioInputSlotSettings &settings
) {
    state.filtered = (float)sample;
    state.filteredDerivative = 0.0f;
    state.previousSample = sample;
    state.reported = sample;
    state.gpio = settings.gpio;
    state.function = settings.function;
    state.initialized = true;
}

}  // namespace

void RadioInputFilter_reset() {
    for (FilterState &state : states) state = FilterState();
}

int RadioInputFilter_update(
    uint8_t slot,
    int sample,
    const RadioInputSlotSettings &settings
) {
    if (slot >= RADIO_INPUT_SLOT_COUNT ||
        !RadioInputMap_isAnalog(settings.function)) {
        return sample;
    }

    FilterState &state = states[slot];
    if (!state.initialized || state.gpio != settings.gpio ||
        state.function != settings.function) {
        initialize(state, sample, settings);
        return sample;
    }

    const float derivative =
        ((float)sample - (float)state.previousSample) * SAMPLE_RATE_HZ;
    const float derivativeAlpha = alphaForCutoff(
        STICK_FILTER_DERIVATIVE_CUTOFF_HZ
    );
    state.filteredDerivative += derivativeAlpha *
        (derivative - state.filteredDerivative);

    const float speed = state.filteredDerivative >= 0.0f
        ? state.filteredDerivative
        : -state.filteredDerivative;
    float cutoff = STICK_FILTER_MIN_CUTOFF_HZ +
        STICK_FILTER_SPEED_BETA * speed;
    if (abs(sample - (int)state.filtered) >= STICK_FILTER_FAST_DELTA_RAW &&
        cutoff < STICK_FILTER_FAST_CUTOFF_HZ) {
        cutoff = STICK_FILTER_FAST_CUTOFF_HZ;
    }

    const float positionAlpha = alphaForCutoff(cutoff);
    state.filtered += positionAlpha * ((float)sample - state.filtered);
    state.previousSample = sample;

    const int candidate = (int)(state.filtered + 0.5f);
    if (abs(candidate - state.reported) >= STICK_OUTPUT_HYSTERESIS) {
        state.reported = candidate;
    }
    return state.reported;
}
