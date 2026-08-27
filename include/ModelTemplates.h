#ifndef MODEL_TEMPLATES_H
#define MODEL_TEMPLATES_H

#include <Arduino.h>

#include "Types.h"

enum ModelTemplateId : uint8_t {
    MODEL_TEMPLATE_STANDARD_SURFACE = 0,
    MODEL_TEMPLATE_FOUR_WHEEL_STEER,
    MODEL_TEMPLATE_DUAL_MOTOR,
    MODEL_TEMPLATE_COUNT
};

const char *ModelTemplates_name(ModelTemplateId templateId);
const char *ModelTemplates_detail(ModelTemplateId templateId);

// Rebuilds controls while retaining identity, calibration and timers.
bool ModelTemplates_apply(ModelConfig &model, ModelTemplateId templateId);

#endif
