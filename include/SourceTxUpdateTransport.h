#ifndef SOURCE_TX_UPDATE_TRANSPORT_H
#define SOURCE_TX_UPDATE_TRANSPORT_H

#include <Arduino.h>

struct SourceTxUpdateManifest {
    uint8_t schema = 0;
    char version[16] = {0};
    char firmwareUrl[224] = {0};
    char signatureUrl[224] = {0};
    char sha256[65] = {0};
    size_t firmwareSize = 0;
};

typedef void (*SourceTxUpdateStatusFn)(const char *message);
typedef void (*SourceTxUpdateProgressFn)(uint8_t percent);

// Start SNTP as soon as Wi-Fi is connected so certificate validation is
// normally ready before the operator presses CHECK FOR UPDATES.
void SourceTxUpdateTransport_prepareSecureClock();
// Clears a stalled SNTP attempt without weakening TLS validation. The next
// prepare/check call starts a fresh synchronization cycle on the same Wi-Fi.
void SourceTxUpdateTransport_resetSecureClockSync();

bool SourceTxUpdateTransport_check(
    SourceTxUpdateManifest &manifest,
    const char *installedVersion,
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
