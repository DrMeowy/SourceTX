#include "DeveloperMode.h"

#include <Preferences.h>

namespace {

constexpr char NAMESPACE[] = "stx_dev";
constexpr char ENABLED_KEY[] = "enabled";
bool enabled = false;

}  // namespace

void DeveloperMode_begin() {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) {
        enabled = false;
        return;
    }
    enabled = preferences.isKey(ENABLED_KEY) &&
        preferences.getBool(ENABLED_KEY, false);
    preferences.end();
}

bool DeveloperMode_isEnabled() {
    return enabled;
}

bool DeveloperMode_enable() {
    if (enabled) return true;
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool saved = preferences.putBool(ENABLED_KEY, true) > 0;
    preferences.end();
    if (saved) enabled = true;
    return saved;
}

bool DeveloperMode_clear() {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool cleared = preferences.clear();
    preferences.end();
    if (cleared) enabled = false;
    return cleared;
}
