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

// Rebuilds the model's control setup from a safe default while preserving the
// slot name, physical-control calibration/dead zones, and timer preferences.
// Applying a template is deliberately separate from persistence so the caller
// can require confirmation before saving it.
bool ModelTemplates_apply(ModelConfig &model, ModelTemplateId templateId);

#endif
