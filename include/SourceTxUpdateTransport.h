#ifndef SOURCE_TX_UPDATE_TRANSPORT_H
#define SOURCE_TX_UPDATE_TRANSPORT_H

#include <Arduino.h>

struct SourceTxUpdateManifest {
    char version[16] = {0};
    char firmwareUrl[224] = {0};
    char signatureUrl[224] = {0};
    char sha256[65] = {0};
    size_t firmwareSize = 0;
};

typedef void (*SourceTxUpdateStatusFn)(const char *message);
typedef void (*SourceTxUpdateProgressFn)(uint8_t percent);

bool SourceTxUpdateTransport_check(
    SourceTxUpdateManifest &manifest,
    SourceTxUpdateStatusFn status,
    char *error,
    size_t errorSize
);

bool SourceTxUpdateTransport_install(
    const SourceTxUpdateManifest &manifest,
    SourceTxUpdateStatusFn status,
    SourceTxUpdateProgressFn progress,
    char *error,
    size_t errorSize
);

#endif
