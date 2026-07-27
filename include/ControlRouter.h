#ifndef CONTROL_ROUTER_H
#define CONTROL_ROUTER_H

#include <stdint.h>

#include "InputManager.h"
#include "Types.h"

enum ControlRouteIssue : uint16_t {
    CONTROL_ROUTE_ISSUE_NONE = 0,
    CONTROL_ROUTE_STEERING_MISSING = 1U << 0,
    CONTROL_ROUTE_THROTTLE_MISSING = 1U << 1,
    CONTROL_ROUTE_STEERING_DUPLICATE = 1U << 2,
    CONTROL_ROUTE_THROTTLE_DUPLICATE = 1U << 3,
    CONTROL_ROUTE_CALIBRATION_INVALID = 1U << 4,
    CONTROL_ROUTE_ENDPOINTS_INVALID = 1U << 5,
    // At least one receiver output references an input that cannot produce a
    // valid control value (disabled/unassigned/bad calibration), or a source
    // type that the channel pipeline does not implement.
    CONTROL_ROUTE_SOURCE_INVALID = 1U << 6
};

struct ControlRouteValidation {
    uint16_t issues = CONTROL_ROUTE_ISSUE_NONE;
    uint8_t steeringAssignments = 0;
    uint8_t throttleAssignments = 0;
    uint8_t invalidSourceAssignments = 0;
    int8_t steeringOutputChannel = -1;
    int8_t throttleOutputChannel = -1;
    int8_t firstInvalidOutputChannel = -1;
};

struct ControlRouteSnapshot {
    int8_t steeringInputSlot = -1;
    int8_t throttleInputSlot = -1;
    int8_t steeringGpio = -1;
    int8_t throttleGpio = -1;

    int rawSteeringPin = 0;
    int rawThrottlePin = 0;
    int filteredSteeringPin = 0;
    int filteredThrottlePin = 0;

    int logicalSteeringRaw = 0;
    int logicalThrottleRaw = 0;
    int logicalSteeringFiltered = 0;
    int logicalThrottleFiltered = 0;

    int steeringCalibratedPercent = 0;
    int throttleCalibratedPercent = 0;
    int steeringFinalPercent = 0;
    int throttleFinalPercent = 0;

    ControlRouteValidation validation;
};

int ControlRouter_rawForFunction(
    const InputSnapshot &inputs,
    const RadioControlSettings &inputMap,
    RadioInputFunction function
);

ControlRouteValidation ControlRouter_validateModel(const ModelConfig &model);
ControlRouteValidation ControlRouter_validateModel(
    const ModelConfig &model,
    const RadioControlSettings &inputMap
);

ControlRouteSnapshot ControlRouter_buildSnapshot(
    const ModelConfig &model,
    const RcChannelState &channels
);
ControlRouteSnapshot ControlRouter_buildSnapshot(
    const ModelConfig &model,
    const RcChannelState &channels,
    const RadioControlSettings &inputMap
);

#endif
