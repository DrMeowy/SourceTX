#include "RecoveryUpdateSession.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr char SESSION_NAMESPACE[] = "stxRecovery";
constexpr char VERSION_KEY[] = "fromVersion";

}  // namespace

bool RecoveryUpdateSession_saveCurrentVersion(const char *version) {
    if (version == nullptr || version[0] == '\0' || strlen(version) >= 16) {
        return false;
    }
    Preferences preferences;
    if (!preferences.begin(SESSION_NAMESPACE, false)) return false;
    const size_t saved = preferences.putString(VERSION_KEY, version);
    preferences.end();
    return saved == strlen(version);
}

bool RecoveryUpdateSession_loadCurrentVersion(char *version, size_t capacity) {
    if (version == nullptr || capacity == 0) return false;
    version[0] = '\0';
    Preferences preferences;
    if (!preferences.begin(SESSION_NAMESPACE, true)) return false;
    const size_t stored = preferences.getString(VERSION_KEY, version, capacity);
    preferences.end();
    return stored > 0 && stored < capacity;
}

bool RecoveryUpdateSession_clear() {
    Preferences preferences;
    if (!preferences.begin(SESSION_NAMESPACE, false)) return false;
    const bool cleared = !preferences.isKey(VERSION_KEY) ||
        preferences.remove(VERSION_KEY);
    preferences.end();
    return cleared;
}
