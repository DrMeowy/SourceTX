#include "InputDiscoveryScanner.h"

#include <Arduino.h>

#include "AnalogInputDiscovery.h"
#include "HardwareGpioMap.h"
#include "HardwareProvisioningManager.h"
#include "InputManager.h"
#include "RadioInputMap.h"
#include "StatusIndicatorController.h"
#include "FeedbackController.h"

namespace {

constexpr uint8_t MAX_CANDIDATES = 16;
constexpr uint8_t ANALOG_SAMPLE_COUNT = 7;
constexpr uint8_t DIGITAL_SAMPLE_COUNT = 5;
constexpr uint32_t DIGITAL_SAMPLE_SETTLE_US = 40;
constexpr uint32_t INPUT_MODE_SETTLE_MS = 3;
constexpr uint32_t ANALOG_PULL_SETTLE_MS = 2;

struct Candidate {
    int8_t gpio = -1;
    int baseline = 0;
    AnalogInputDiscoveryCandidate analog;
};

Candidate candidates[MAX_CANDIDATES];
AnalogInputDiscoveryCandidate analogTraceScratch[MAX_CANDIDATES];
uint8_t candidateCount = 0;
bool analogScan = false;
bool baselineReady = false;

int8_t ownerOf(
    const RadioControlSettings &settings,
    int8_t gpio
) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio == gpio || input.secondaryGpio == gpio) return slot;
    }
    return -1;
}

int readAnalogStable(int8_t gpio) {
    (void)analogRead(gpio);
    int minimum = ADC_MAX_VALUE;
    int maximum = 0;
    int32_t sum = 0;
    for (uint8_t sample = 0; sample < ANALOG_SAMPLE_COUNT; sample++) {
        const int value = analogRead(gpio);
        minimum = value < minimum ? value : minimum;
        maximum = value > maximum ? value : maximum;
        sum += value;
    }
    return (int)((sum - minimum - maximum) /
        (ANALOG_SAMPLE_COUNT - 2));
}

int readCandidate(int8_t gpio) {
    if (analogScan) return readAnalogStable(gpio);
    uint8_t lowSamples = 0;
    for (uint8_t sample = 0; sample < DIGITAL_SAMPLE_COUNT; sample++) {
        if (digitalRead(gpio) == LOW) lowSamples++;
        delayMicroseconds(DIGITAL_SAMPLE_SETTLE_US);
    }
    return lowSamples > DIGITAL_SAMPLE_COUNT / 2 ? 1 : 0;
}

}  // namespace

bool InputDiscoveryScanner_begin(
    const RadioControlSettings &settings,
    int8_t currentSlot,
    bool analogOnly
) {
    candidateCount = 0;
    analogScan = analogOnly;
    baselineReady = false;

    for (uint8_t index = 0;
         index < HardwareGpioMap_inputOptionCount();
         index++) {
        const int8_t gpio = HardwareGpioMap_inputOptionAt(index);
        if (gpio < 0 ||
            HardwareProvisioningManager_isCoreOrCrsfPin(gpio) ||
            StatusIndicatorController_usesPin(gpio) ||
            FeedbackController_usesPin(gpio)) continue;
        if (analogOnly && !HardwareGpioMap_isAnalogInput(gpio)) continue;

        const int8_t owner = ownerOf(settings, gpio);
        if (owner >= 0 && owner != currentSlot) {
            // Reuse compatible global controls without changing their pin mode.
            const bool ownerIsAnalog = RadioInputMap_isAnalog(
                settings.inputs[owner].function
            );
            if (ownerIsAnalog != analogOnly) continue;
        }
        if (candidateCount >= MAX_CANDIDATES) break;

        candidates[candidateCount++].gpio = gpio;
        pinMode(gpio, analogOnly ? INPUT : INPUT_PULLUP);
    }

    // Give newly enabled pull-ups and ADC input muxes a short settling window.
    delay(INPUT_MODE_SETTLE_MS);
    return candidateCount > 0;
}

void InputDiscoveryScanner_end(
    const RadioControlSettings &restoreSettings
) {
    for (uint8_t index = 0; index < candidateCount; index++) {
        if (candidates[index].gpio >= 0) {
            pinMode(candidates[index].gpio, INPUT);
        }
    }
    candidateCount = 0;
    baselineReady = false;
    InputManager_configureRadioInputs(restoreSettings);
}

bool InputDiscoveryScanner_captureBaseline() {
    if (candidateCount == 0) return false;
    for (uint8_t index = 0; index < candidateCount; index++) {
        Candidate &candidate = candidates[index];
        if (!analogScan) {
            candidate.baseline = readCandidate(candidate.gpio);
            continue;
        }

        AnalogInputDiscoveryCandidate &analog = candidate.analog;
        analog = AnalogInputDiscoveryCandidate();
        analog.gpio = candidate.gpio;
        pinMode(candidate.gpio, INPUT);
        delay(ANALOG_PULL_SETTLE_MS);
        analog.baseline = readAnalogStable(candidate.gpio);
        pinMode(candidate.gpio, INPUT_PULLUP);
        delay(ANALOG_PULL_SETTLE_MS);
        analog.pulledUp = readAnalogStable(candidate.gpio);
        pinMode(candidate.gpio, INPUT_PULLDOWN);
        delay(ANALOG_PULL_SETTLE_MS);
        analog.pulledDown = readAnalogStable(candidate.gpio);
        pinMode(candidate.gpio, INPUT);
        delay(ANALOG_PULL_SETTLE_MS);
        analog.restored = readAnalogStable(candidate.gpio);
        candidate.baseline = analog.restored;
    }
    baselineReady = true;
    return true;
}

bool InputDiscoveryScanner_captureAnalogPosition(uint8_t position) {
    if (!analogScan || !baselineReady ||
        position >= ANALOG_INPUT_DISCOVERY_POSITION_COUNT) return false;
    for (uint8_t index = 0; index < candidateCount; index++) {
        Candidate &candidate = candidates[index];
        candidate.analog.positions[position] = readAnalogStable(
            candidate.gpio
        );
    }
    return true;
}

InputDiscoveryResult InputDiscoveryScanner_resolveAnalogMotion() {
    InputDiscoveryResult result;
    if (!analogScan || !baselineReady || candidateCount == 0) return result;

    for (uint8_t index = 0; index < candidateCount; index++) {
        analogTraceScratch[index] = candidates[index].analog;
    }
    const AnalogInputDiscoveryOutcome outcome = AnalogInputDiscovery_select(
        analogTraceScratch,
        candidateCount,
        ADC_MAX_VALUE
    );
    if (outcome.code == ANALOG_INPUT_DISCOVERY_AMBIGUOUS) {
        result.code = INPUT_DISCOVERY_AMBIGUOUS;
    } else if (outcome.code != ANALOG_INPUT_DISCOVERY_FOUND) {
        result.code = INPUT_DISCOVERY_INVALID_SEQUENCE;
    } else {
        result.code = INPUT_DISCOVERY_FOUND;
        result.gpio = outcome.gpio;
        result.value = outcome.captures[0];
    }
    return result;
}

bool InputDiscoveryScanner_readAnalogCapture(
    int8_t gpio,
    uint8_t position,
    int &value
) {
    if (!analogScan || position >= ANALOG_INPUT_DISCOVERY_POSITION_COUNT) {
        return false;
    }
    for (uint8_t index = 0; index < candidateCount; index++) {
        if (candidates[index].gpio != gpio) continue;
        value = candidates[index].analog.positions[position];
        return true;
    }
    return false;
}

InputDiscoveryResult InputDiscoveryScanner_detectChange(
    int8_t excludedGpio
) {
    InputDiscoveryResult result;
    if (!baselineReady || candidateCount == 0) return result;

    // Analog discovery is resolved only after the wizard has captured every candidate at both endpoints and
    // center. A one-position winner cannot distinguish a connected control from a floating ADC pin.
    if (analogScan) {
        result.code = INPUT_DISCOVERY_INVALID_SEQUENCE;
        return result;
    }

    int bestScore = 0;
    int8_t bestGpio = -1;
    int bestValue = 0;
    uint8_t digitalChanges = 0;

    for (uint8_t index = 0; index < candidateCount; index++) {
        const Candidate &candidate = candidates[index];
        if (candidate.gpio == excludedGpio) continue;
        const int value = readCandidate(candidate.gpio);
        const int delta = value >= candidate.baseline
            ? value - candidate.baseline
            : candidate.baseline - value;
        if (delta > 0) digitalChanges++;
        if (delta > bestScore) {
            bestScore = delta;
            bestGpio = candidate.gpio;
            bestValue = value;
        }
    }

    if (digitalChanges == 0) {
        result.code = INPUT_DISCOVERY_NO_CHANGE;
        return result;
    }
    if (digitalChanges > 1) {
        result.code = INPUT_DISCOVERY_AMBIGUOUS;
        return result;
    }

    result.code = INPUT_DISCOVERY_FOUND;
    result.gpio = bestGpio;
    result.value = bestValue;
    return result;
}

bool InputDiscoveryScanner_read(int8_t gpio, int &value) {
    for (uint8_t index = 0; index < candidateCount; index++) {
        if (candidates[index].gpio != gpio) continue;
        value = readCandidate(gpio);
        return true;
    }
    return false;
}

uint8_t InputDiscoveryScanner_candidateCount() {
    return candidateCount;
}
