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
    uint32_t rxFifoOverflows = 0;
    uint32_t rxBufferOverflows = 0;
    uint32_t rxRecoveryFlushes = 0;
    uint16_t maximumBufferedBytes = 0;
    uint32_t lastValidFrameMs = 0;
    uint32_t lastModuleFrameMs = 0;
    uint32_t moduleConnections = 0;
    uint32_t moduleReconnects = 0;
    bool moduleAlive = false;
};

// Wrap-safe freshness check used when a cached device response is allowed to
// open a new transport epoch. Zero is reserved for "never seen".
inline bool CrsfTransportHealth_responseAtOrAfter(
    uint32_t responseMs,
    uint32_t epochMs
) {
    return responseMs != 0 && (int32_t)(responseMs - epochMs) >= 0;
}

void CrsfTransportHealth_reset();
void CrsfTransportHealth_noteTx(bool success);
void CrsfTransportHealth_noteRxBytes(uint32_t count);
void CrsfTransportHealth_noteRxFrame(bool fromModule);
void CrsfTransportHealth_noteCrcError();
void CrsfTransportHealth_noteInvalidLength();
void CrsfTransportHealth_noteRxReadError();
void CrsfTransportHealth_noteRxFifoOverflow();
void CrsfTransportHealth_noteRxBufferOverflow();
void CrsfTransportHealth_noteRxRecoveryFlush();
void CrsfTransportHealth_noteBufferedBytes(uint32_t count);
CrsfTransportHealthSnapshot CrsfTransportHealth_snapshot();

#endif
