#ifndef ANALOG_INPUT_DISCOVERY_H
#define ANALOG_INPUT_DISCOVERY_H

#include <stddef.h>
#include <stdint.h>

constexpr uint8_t ANALOG_INPUT_DISCOVERY_POSITION_COUNT = 3;

struct AnalogInputDiscoveryCandidate {
    int8_t gpio = -1;
    int baseline = 0;
    int pulledUp = 0;
    int pulledDown = 0;
    int restored = 0;
    int positions[ANALOG_INPUT_DISCOVERY_POSITION_COUNT] = {0, 0, 0};
};

enum AnalogInputDiscoveryCode : uint8_t {
    ANALOG_INPUT_DISCOVERY_FOUND = 0,
    ANALOG_INPUT_DISCOVERY_NO_MATCH,
    ANALOG_INPUT_DISCOVERY_AMBIGUOUS
};

struct AnalogInputDiscoveryOutcome {
    AnalogInputDiscoveryCode code = ANALOG_INPUT_DISCOVERY_NO_MATCH;
    int8_t gpio = -1;
    int captures[ANALOG_INPUT_DISCOVERY_POSITION_COUNT] = {0, 0, 0};
};

// Reject inputs that follow weak internal pulls or fail to return to baseline.
bool AnalogInputDiscovery_isElectricallyStable(
    const AnalogInputDiscoveryCandidate &candidate,
    int adcMaximum
);

// Selects a GPIO after coherent endpoint-center-endpoint travel.
AnalogInputDiscoveryOutcome AnalogInputDiscovery_select(
    const AnalogInputDiscoveryCandidate *candidates,
    size_t candidateCount,
    int adcMaximum
);

#endif
