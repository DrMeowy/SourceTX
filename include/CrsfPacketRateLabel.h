#ifndef CRSF_PACKET_RATE_LABEL_H
#define CRSF_PACKET_RATE_LABEL_H

#include <stddef.h>
#include <stdint.h>

bool CrsfPacketRateLabel_normalize(
    const char *source,
    char *output,
    size_t outputSize
);
void CrsfPacketRateLabel_fromRfMode(
    uint8_t rfMode,
    char *output,
    size_t outputSize
);

#endif
