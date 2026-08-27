#ifndef INPUT_DISCOVERY_SCANNER_H
#define INPUT_DISCOVERY_SCANNER_H

#include "Types.h"

enum InputDiscoveryResultCode : uint8_t {
    INPUT_DISCOVERY_FOUND = 0,
    INPUT_DISCOVERY_NO_CHANGE,
    INPUT_DISCOVERY_AMBIGUOUS,
    INPUT_DISCOVERY_NO_CANDIDATES,
    INPUT_DISCOVERY_INVALID_SEQUENCE
};

struct InputDiscoveryResult {
    InputDiscoveryResultCode code = INPUT_DISCOVERY_NO_CANDIDATES;
    int8_t gpio = -1;
    int value = 0;
};

// Temporarily prepares free GPIOs plus compatible configured controls. The latter allows another model to
// discover and reuse the transmitter-wide physical input instead of allocating a duplicate slot.
bool InputDiscoveryScanner_begin(
    const RadioControlSettings &settings,
    int8_t currentSlot,
    bool analogOnly
);
void InputDiscoveryScanner_end(const RadioControlSettings &restoreSettings);

bool InputDiscoveryScanner_captureBaseline();
bool InputDiscoveryScanner_captureAnalogPosition(uint8_t position);
InputDiscoveryResult InputDiscoveryScanner_resolveAnalogMotion();
bool InputDiscoveryScanner_readAnalogCapture(
    int8_t gpio,
    uint8_t position,
    int &value
);
InputDiscoveryResult InputDiscoveryScanner_detectChange(
    int8_t excludedGpio = -1
);
bool InputDiscoveryScanner_read(int8_t gpio, int &value);
uint8_t InputDiscoveryScanner_candidateCount();

#endif
