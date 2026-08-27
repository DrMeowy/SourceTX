#ifndef INPUT_DISCOVERY_MAPPING_H
#define INPUT_DISCOVERY_MAPPING_H

#include <stddef.h>

#include "Types.h"

enum InputDiscoveryMappingResult : uint8_t {
    INPUT_MAPPING_SAVED = 0,
    INPUT_MAPPING_BLOCKED,
    INPUT_MAPPING_NEEDS_REPLACEMENT_CONFIRMATION
};

struct InputDiscoveryMappingRequest {
    uint8_t modelIndex = 1;
    uint8_t targetChannel = 0;
    int8_t currentSlot = -1;
    RadioInputFunction function = RADIO_INPUT_DISABLED;
    int8_t primaryGpio = -1;
    int8_t secondaryGpio = -1;
    int captures[3] = {0, ADC_MAX_VALUE / 2, ADC_MAX_VALUE};
    bool replacementApproved = false;
};

// Applies a discovered global input and active-model route atomically.
InputDiscoveryMappingResult InputDiscoveryMapping_commit(
    RadioControlSettings &inputs,
    ModelConfig &model,
    const InputDiscoveryMappingRequest &request,
    char *status,
    size_t statusSize
);

#endif
