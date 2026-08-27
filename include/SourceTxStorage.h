#ifndef SOURCE_TX_STORAGE_H
#define SOURCE_TX_STORAGE_H

#include <Preferences.h>

// Opens the dedicated model NVS partition when present.
void SourceTxStorage_begin();
bool SourceTxStorage_recoveryRequired();

bool SourceTxStorage_openModelPreferences(
    Preferences &preferences,
    const char *nameSpace,
    bool readOnly
);

#endif
