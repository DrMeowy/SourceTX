#ifndef RECOVERY_UPDATE_SESSION_H
#define RECOVERY_UPDATE_SESSION_H

#include <stddef.h>

bool RecoveryUpdateSession_saveCurrentVersion(const char *version);
bool RecoveryUpdateSession_loadCurrentVersion(char *version, size_t capacity);
bool RecoveryUpdateSession_clear();

#endif
