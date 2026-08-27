#ifndef CRSF_PARAMETER_POLICY_H
#define CRSF_PARAMETER_POLICY_H

#include <stdint.h>

enum CrsfParameterRisk : uint8_t {
    CRSF_PARAMETER_RISK_NORMAL = 0,
    CRSF_PARAMETER_RISK_LINK_DISRUPTING,
    CRSF_PARAMETER_RISK_OUTPUT_SAFETY
};

bool CrsfParameterPolicy_isEditable(uint8_t type);
bool CrsfParameterPolicy_isBrowsable(uint8_t type);
CrsfParameterRisk CrsfParameterPolicy_classify(
    uint8_t type,
    const char *name
);
bool CrsfParameterPolicy_requiresTransportInhibit(
    uint8_t type,
    const char *name
);

#endif
