#include "ModelDefaults.h"

#include <string.h>

namespace ModelDefaults {

ModelConfig model() {
    // Default member initializers in Types.h own scalar policy. This factory
    // only fills fields whose defaults depend on an array index or text.
    ModelConfig result{};
    strncpy(result.name, "BASHER", sizeof(result.name) - 1);

    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        result.mixes[index].destinationChannel = index;
    }

    strncpy(
        result.driveProfileNames[0],
        "TRACK",
        DRIVE_PROFILE_NAME_LENGTH - 1
    );
    strncpy(
        result.driveProfileNames[1],
        "RAIN",
        DRIVE_PROFILE_NAME_LENGTH - 1
    );
    strncpy(
        result.driveProfileNames[2],
        "SPEED LIMIT",
        DRIVE_PROFILE_NAME_LENGTH - 1
    );
    result.driveProfiles.profiles[2].throttleRatePercent = 50;
    return result;
}

TransmitterSettings transmitter() {
    return TransmitterSettings{};
}

}  // namespace ModelDefaults
