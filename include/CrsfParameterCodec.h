#ifndef CRSF_PARAMETER_CODEC_H
#define CRSF_PARAMETER_CODEC_H

#include <stdint.h>

#include "CrsfDeviceManager.h"

bool CrsfParameterCodec_parse(
    uint8_t parameterId,
    const uint8_t *data,
    uint16_t dataLength,
    CrsfParameterSnapshot &out,
    char *selectionOptions = nullptr,
    size_t selectionOptionsSize = 0
);

#endif
