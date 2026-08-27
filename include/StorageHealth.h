#ifndef STORAGE_HEALTH_H
#define STORAGE_HEALTH_H

#include <stdint.h>

struct StorageHealthSnapshot {
    uint32_t successfulReads = 0;
    uint32_t successfulWrites = 0;
    uint32_t validationFailures = 0;
    uint32_t writeFailures = 0;
    uint32_t recoveries = 0;
    uint32_t lastErrorMs = 0;
};

void StorageHealth_noteRead();
void StorageHealth_noteWrite();
void StorageHealth_noteValidationFailure();
void StorageHealth_noteWriteFailure();
void StorageHealth_noteRecovery();
StorageHealthSnapshot StorageHealth_snapshot();
void StorageHealth_reset();

#endif
