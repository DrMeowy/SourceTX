#ifndef CRSF_PARAMETER_POLICY_H
#define CRSF_PARAMETER_POLICY_H

#include <stdint.h>

bool CrsfParameterPolicy_isEditable(uint8_t type);
bool CrsfParameterPolicy_isBrowsable(uint8_t type);

#endif
