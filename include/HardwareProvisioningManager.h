#ifndef HARDWARE_PROVISIONING_MANAGER_H
#define HARDWARE_PROVISIONING_MANAGER_H

#include <stdint.h>

#include "CoreHardwareSettings.h"
#include "CrsfHardwareSettings.h"
#include "FeedbackHardwareSettings.h"
#include "StatusIndicatorSettings.h"
#include "Types.h"

struct HardwareProvisioningProfile {
    CoreHardwareSettings core;
    CrsfHardwareSettings crsf;
    StatusIndicatorSettings status;
    FeedbackHardwareSettings feedback;
    RadioControlSettings radio;
};

// Recovers an interrupted Companion write before any configurable GPIO is
// initialized. Native USB remains fixed and is always available for recovery.
bool HardwareProvisioningManager_begin();

HardwareProvisioningProfile HardwareProvisioningManager_defaults();
bool HardwareProvisioningManager_load(HardwareProvisioningProfile &out);
bool HardwareProvisioningManager_validate(
    const HardwareProvisioningProfile &profile,
    char *error,
    uint16_t errorCapacity
);
bool HardwareProvisioningManager_save(
    const HardwareProvisioningProfile &profile
);
bool HardwareProvisioningManager_isCoreOrCrsfPin(int8_t gpio);

// Handles SOURCETX_HW protocol lines in-place. Returns true only when the line
// belongs to hardware provisioning; model transfer remains separately gated.
bool HardwareProvisioningManager_handleSerialLine(char *line);

#endif
