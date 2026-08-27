#ifndef CRSF_TELEMETRY_DECODER_H
#define CRSF_TELEMETRY_DECODER_H

#include <stdint.h>

void CrsfTelemetryDecoder_handleFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
);

#endif
