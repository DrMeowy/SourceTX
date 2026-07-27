#include "CrsfParameterPolicy.h"

#include "CrsfDeviceManager.h"

bool CrsfParameterPolicy_isEditable(uint8_t type) {
    return
        type == CRSF_PARAMETER_UINT8 ||
        type == CRSF_PARAMETER_INT8 ||
        type == CRSF_PARAMETER_UINT16 ||
        type == CRSF_PARAMETER_INT16 ||
        type == CRSF_PARAMETER_UINT32 ||
        type == CRSF_PARAMETER_INT32 ||
        type == CRSF_PARAMETER_FLOAT ||
        type == CRSF_PARAMETER_TEXT_SELECTION;
}

bool CrsfParameterPolicy_isBrowsable(uint8_t type) {
    return
        CrsfParameterPolicy_isEditable(type) ||
        type == CRSF_PARAMETER_FOLDER ||
        type == CRSF_PARAMETER_COMMAND;
}
