#ifndef MODEL_VALIDATION_H
#define MODEL_VALIDATION_H

#include "Types.h"

enum ModelValidationResult : uint8_t {
    MODEL_VALIDATION_VALID = 0,
    MODEL_VALIDATION_NORMALIZED,
    MODEL_VALIDATION_INVALID
};

// Repairs bounded, recoverable fields and rejects channel layouts that could
// produce invalid output. Callers can persist a normalized record if needed.
ModelValidationResult ModelValidation_normalize(ModelConfig &model);

#endif
