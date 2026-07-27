#ifndef CRSF_TRANSPORT_HEALTH_H
#define CRSF_TRANSPORT_HEALTH_H

#include <stdint.h>

struct CrsfTransportHealthSnapshot {
    uint32_t txFrames = 0;
    uint32_t txErrors = 0;
    uint32_t rxBytes = 0;
    uint32_t validRxFrames = 0;
    uint32_t crcErrors = 0;
    uint32_t invalidLengths = 0;
    uint32_t rxReadErrors = 0;
    uint16_t maximumBufferedBytes = 0;
    uint32_t lastValidFrameMs = 0;
    uint32_t lastModuleFrameMs = 0;
    uint32_t moduleConnections = 0;
    uint32_t moduleReconnects = 0;
    bool moduleAlive = false;
};

void CrsfTransportHealth_reset();
void CrsfTransportHealth_noteTx(bool success);
void CrsfTransportHealth_noteRxBytes(uint32_t count);
void CrsfTransportHealth_noteRxFrame(bool fromModule);
void CrsfTransportHealth_noteCrcError();
void CrsfTransportHealth_noteInvalidLength();
void CrsfTransportHealth_noteRxReadError();
void CrsfTransportHealth_noteBufferedBytes(uint32_t count);
CrsfTransportHealthSnapshot CrsfTransportHealth_snapshot();

#endif
