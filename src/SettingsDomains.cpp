#include "SettingsDomains.h"

#include <Preferences.h>
#include <string.h>
#include "DeveloperMode.h"

namespace {

const char *const CATEGORIES[SETTINGS_DOMAIN_COUNT] = {
    "MODEL", "LINK", "RADIO", "SYSTEM", "TOOLS"
};

const char *const MODEL_ITEMS[] = {
    "Reverse",
    "Trim / Subtrim",
    "Endpoints",
    "Rate & Expo",
    "Throttle Curve",
    "Throttle Hold",
    "Steering Speed",
    "Throttle Speed",
    "Brake ABS",
    "Mixing",
    "Drive Modes",
    "4-Wheel Steering",
    "Dual ESC",
    "Throttle Punch",
    "Idle-Up & Engine Cut",
    "Neutral Drag Brake",
    "Speed Steering",
    "Brake Bias",
    "Winch & Aux Lights",
    "Cruise Control",
    "Thermal Protection",
    "Gyro Gain",
    "Timers",
    "Failsafe",
    "Control Assignments"
};

const SettingsRoute MODEL_ROUTES[] = {
    {SETTINGS_ROUTE_BASIC_EDITOR, 0},
    {SETTINGS_ROUTE_BASIC_EDITOR, 2},
    {SETTINGS_ROUTE_BASIC_EDITOR, 1},
    {SETTINGS_ROUTE_BASIC_EDITOR, 3},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 0},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 1},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 2},
    {SETTINGS_ROUTE_PROFESSIONAL_EDITOR, 9},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 3},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 5},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 6},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 7},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 8},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 9},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 10},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 11},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 12},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 13},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 14},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 15},
    {SETTINGS_ROUTE_SURFACE_EDITOR, 16},
    {SETTINGS_ROUTE_PROFESSIONAL_EDITOR, 10},
    {SETTINGS_ROUTE_MODEL_TIMERS, 0},
    {SETTINGS_ROUTE_ADVANCED_EDITOR, 4},
    {SETTINGS_ROUTE_PROFESSIONAL_EDITOR, 8}
};

const char *const LINK_ITEMS[] = {
    "Link & Telemetry",
    "Discovered Sensors",
    "RF Module & Receiver",
    "Receiver Battery",
    "Telemetry Alerts",
    "Custom Alarms"
};

const SettingsRoute LINK_ROUTES[] = {
    {SETTINGS_ROUTE_TELEMETRY_OVERVIEW, 0},
    {SETTINGS_ROUTE_TELEMETRY_SENSORS, 0},
    {SETTINGS_ROUTE_CRSF_DEVICES, 0},
    {SETTINGS_ROUTE_RX_BATTERY, 0},
    {SETTINGS_ROUTE_TELEMETRY_ALERTS, 0},
    {SETTINGS_ROUTE_TELEMETRY_CUSTOM_ALARMS, 0}
};

const char *const RADIO_ITEMS[] = {
    "Control Setup",
    "Center Dead Zone",
    "Display",
    "Sound & Vibration",
    "LED Indicator",
    "Date & Time",
    "Theme",
    "Transmitter Battery",
    "Home Screen & Bottom Bar"
};

const SettingsRoute RADIO_ROUTES[] = {
    {SETTINGS_ROUTE_BASIC_EDITOR, 4},
    {SETTINGS_ROUTE_BASIC_EDITOR, 5},
    {SETTINGS_ROUTE_RADIO_SYSTEM, 0},
    {SETTINGS_ROUTE_RADIO_SYSTEM, 1},
    {SETTINGS_ROUTE_RADIO_SYSTEM, 3},
    {SETTINGS_ROUTE_RADIO_SYSTEM, 4},
    {SETTINGS_ROUTE_THEME, 0},
    {SETTINGS_ROUTE_RADIO_BATTERY, 0},
    {SETTINGS_ROUTE_DASHBOARD, 0}
};

const char *const SYSTEM_ITEMS[] = {
    "Model Transfer",
    "Information",
    "Firmware Update",
    "Factory Reset"
};

const SettingsRoute SYSTEM_ROUTES[] = {
    {SETTINGS_ROUTE_MODEL_TRANSFER, 0},
    {SETTINGS_ROUTE_ABOUT, 0},
    {SETTINGS_ROUTE_FIRMWARE_UPDATE, 0},
    {SETTINGS_ROUTE_FACTORY_RESET, 0}
};

const char *const TOOL_ITEMS[] = {
    "Channel Monitor",
    "Steering / Throttle Monitor",
    "Experimental",
    "Developer Options"
};

const SettingsRoute TOOL_ROUTES[] = {
    {SETTINGS_ROUTE_CHANNEL_MONITOR, 0},
    {SETTINGS_ROUTE_SERVO_MONITOR, 0},
    {SETTINGS_ROUTE_EXPERIMENTAL, 0},
    {SETTINGS_ROUTE_DEVELOPER_OPTIONS, 0}
};

template <typename T, size_t Size>
constexpr int countOf(const T (&)[Size]) {
    return (int)Size;
}

template <size_t ItemCount, size_t RouteCount>
constexpr bool matchingCounts(
    const char *const (&)[ItemCount],
    const SettingsRoute (&)[RouteCount]
) {
    return ItemCount == RouteCount;
}

static_assert(matchingCounts(MODEL_ITEMS, MODEL_ROUTES));
static_assert(matchingCounts(LINK_ITEMS, LINK_ROUTES));
static_assert(matchingCounts(RADIO_ITEMS, RADIO_ROUTES));
static_assert(matchingCounts(SYSTEM_ITEMS, SYSTEM_ROUTES));
static_assert(matchingCounts(TOOL_ITEMS, TOOL_ROUTES));

static constexpr int MAX_ITEMS_PER_DOMAIN = 32;
static uint8_t domainFavorites[SETTINGS_DOMAIN_COUNT][MAX_ITEMS_PER_DOMAIN];
static uint8_t domainFavoriteCount[SETTINGS_DOMAIN_COUNT] = {0};

static char formattedItems[SETTINGS_DOMAIN_COUNT][MAX_ITEMS_PER_DOMAIN][48];
static const char *formattedItemPointers[SETTINGS_DOMAIN_COUNT][MAX_ITEMS_PER_DOMAIN];
static uint8_t visibleToOriginalMap[SETTINGS_DOMAIN_COUNT][MAX_ITEMS_PER_DOMAIN];
static uint8_t originalToVisibleMap[SETTINGS_DOMAIN_COUNT][MAX_ITEMS_PER_DOMAIN];
static bool favoritesLoaded = false;

static const char *const *getRawItems(SettingsDomain domain, int &count) {
    switch (domain) {
        case SETTINGS_DOMAIN_MODEL:
            count = countOf(MODEL_ITEMS);
            return MODEL_ITEMS;
        case SETTINGS_DOMAIN_LINK:
            count = countOf(LINK_ITEMS);
            return LINK_ITEMS;
        case SETTINGS_DOMAIN_RADIO:
            count = countOf(RADIO_ITEMS);
            return RADIO_ITEMS;
        case SETTINGS_DOMAIN_SYSTEM:
            count = countOf(SYSTEM_ITEMS);
            return SYSTEM_ITEMS;
        case SETTINGS_DOMAIN_TOOLS:
            count = DeveloperMode_isEnabled()
                ? countOf(TOOL_ITEMS)
                : countOf(TOOL_ITEMS) - 1;
            return TOOL_ITEMS;
        default:
            count = 0;
            return nullptr;
    }
}

static void rebuildDomain(SettingsDomain domain) {
    if (domain >= SETTINGS_DOMAIN_COUNT) return;
    int rawCount = 0;
    const char *const *raw = getRawItems(domain, rawCount);
    if (raw == nullptr || rawCount <= 0) return;

    int visibleIdx = 0;

    for (uint8_t f = 0; f < domainFavoriteCount[domain]; f++) {
        uint8_t orig = domainFavorites[domain][f];
        if (orig < rawCount) {
            snprintf(formattedItems[domain][visibleIdx], sizeof(formattedItems[domain][visibleIdx]),
                     "* %s", raw[orig]);
            formattedItemPointers[domain][visibleIdx] = formattedItems[domain][visibleIdx];
            visibleToOriginalMap[domain][visibleIdx] = orig;
            originalToVisibleMap[domain][orig] = visibleIdx;
            visibleIdx++;
        }
    }

    for (int j = 0; j < rawCount; j++) {
        bool isFav = false;
        for (uint8_t f = 0; f < domainFavoriteCount[domain]; f++) {
            if (domainFavorites[domain][f] == j) {
                isFav = true;
                break;
            }
        }
        if (!isFav) {
            snprintf(formattedItems[domain][visibleIdx], sizeof(formattedItems[domain][visibleIdx]),
                     "%s", raw[j]);
            formattedItemPointers[domain][visibleIdx] = formattedItems[domain][visibleIdx];
            visibleToOriginalMap[domain][visibleIdx] = (uint8_t)j;
            originalToVisibleMap[domain][j] = visibleIdx;
            visibleIdx++;
        }
    }
}

static void rebuildAllDomains() {
    for (int d = 0; d < SETTINGS_DOMAIN_COUNT; d++) {
        rebuildDomain((SettingsDomain)d);
    }
}

}  // namespace

void SettingsDomains_loadFavorites() {
    if (favoritesLoaded) return;
    favoritesLoaded = true;

    Preferences preferences;
    if (preferences.begin("stxFavs", true)) {
        for (int d = 0; d < SETTINGS_DOMAIN_COUNT; d++) {
            int rawCount = 0;
            getRawItems((SettingsDomain)d, rawCount);
            char key[16];
            snprintf(key, sizeof(key), "cnt%d", d);
            const uint8_t storedCount = preferences.getUChar(key, 0);
            domainFavoriteCount[d] = 0;
            if (storedCount > 0 && storedCount <= MAX_ITEMS_PER_DOMAIN) {
                char listKey[16];
                snprintf(listKey, sizeof(listKey), "lst%d", d);
                uint8_t stored[MAX_ITEMS_PER_DOMAIN] = {0};
                if (preferences.isKey(listKey) &&
                    preferences.getBytesLength(listKey) == storedCount &&
                    preferences.getBytes(listKey, stored, storedCount) == storedCount) {
                    for (uint8_t i = 0; i < storedCount; i++) {
                        const uint8_t candidate = stored[i];
                        if (candidate >= rawCount) continue;
                        bool duplicate = false;
                        for (uint8_t f = 0; f < domainFavoriteCount[d]; f++) {
                            duplicate = duplicate ||
                                domainFavorites[d][f] == candidate;
                        }
                        if (!duplicate) {
                            domainFavorites[d][domainFavoriteCount[d]++] = candidate;
                        }
                    }
                }
            }
        }
        preferences.end();
    }

    rebuildAllDomains();
}

bool SettingsDomains_saveFavorites() {
    Preferences preferences;
    if (!preferences.begin("stxFavs", false)) return false;
    bool ok = true;
    for (int d = 0; d < SETTINGS_DOMAIN_COUNT; d++) {
        char key[16];
        snprintf(key, sizeof(key), "cnt%d", d);
        ok = preferences.putUChar(key, domainFavoriteCount[d]) == 1 && ok;
        if (domainFavoriteCount[d] > 0) {
            char listKey[16];
            snprintf(listKey, sizeof(listKey), "lst%d", d);
            ok = preferences.putBytes(
                    listKey,
                    domainFavorites[d],
                    domainFavoriteCount[d]
                ) == domainFavoriteCount[d] && ok;
        }
    }
    preferences.end();
    return ok;
}

bool SettingsDomains_clearFavorites() {
    Preferences preferences;
    if (!preferences.begin("stxFavs", false)) return false;
    const bool cleared = preferences.clear();
    preferences.end();
    if (!cleared) return false;

    memset(domainFavorites, 0, sizeof(domainFavorites));
    memset(domainFavoriteCount, 0, sizeof(domainFavoriteCount));
    favoritesLoaded = true;
    rebuildAllDomains();
    return true;
}

void SettingsDomains_refresh() {
    if (!favoritesLoaded) {
        SettingsDomains_loadFavorites();
        return;
    }
    rebuildAllDomains();
}

bool SettingsDomains_isFavorite(SettingsDomain domain, int visibleIndex) {
    if (domain >= SETTINGS_DOMAIN_COUNT) return false;
    if (!favoritesLoaded) SettingsDomains_loadFavorites();
    return visibleIndex < domainFavoriteCount[domain];
}

bool SettingsDomains_toggleFavorite(
    SettingsDomain domain,
    int visibleIndex,
    bool &outIsFavorite
) {
    outIsFavorite = false;
    if (domain >= SETTINGS_DOMAIN_COUNT) return false;
    if (!favoritesLoaded) SettingsDomains_loadFavorites();

    const int total = SettingsDomains_itemCount(domain);
    if (visibleIndex < 0 || visibleIndex >= total) return false;

    const uint8_t orig = visibleToOriginalMap[domain][visibleIndex];
    uint8_t previousFavorites[MAX_ITEMS_PER_DOMAIN] = {0};
    memcpy(
        previousFavorites,
        domainFavorites[domain],
        sizeof(previousFavorites)
    );
    const uint8_t previousCount = domainFavoriteCount[domain];
    int foundPos = -1;
    for (uint8_t f = 0; f < domainFavoriteCount[domain]; f++) {
        if (domainFavorites[domain][f] == orig) {
            foundPos = f;
            break;
        }
    }

    bool isNowFav = false;
    if (foundPos >= 0) {
        for (uint8_t k = foundPos; k < domainFavoriteCount[domain] - 1; k++) {
            domainFavorites[domain][k] = domainFavorites[domain][k + 1];
        }
        domainFavoriteCount[domain]--;
        isNowFav = false;
    } else {
        if (domainFavoriteCount[domain] < MAX_ITEMS_PER_DOMAIN) {
            domainFavorites[domain][domainFavoriteCount[domain]++] = orig;
            isNowFav = true;
        }
    }

    rebuildDomain(domain);
    if (!SettingsDomains_saveFavorites()) {
        memcpy(
            domainFavorites[domain],
            previousFavorites,
            sizeof(previousFavorites)
        );
        domainFavoriteCount[domain] = previousCount;
        rebuildDomain(domain);
        outIsFavorite = foundPos >= 0;
        return false;
    }
    outIsFavorite = isNowFav;
    return true;
}

int SettingsDomains_visibleToOriginal(SettingsDomain domain, int visibleIndex) {
    if (domain >= SETTINGS_DOMAIN_COUNT) return visibleIndex;
    if (!favoritesLoaded) SettingsDomains_loadFavorites();
    if (visibleIndex < 0 || visibleIndex >= MAX_ITEMS_PER_DOMAIN) return 0;
    return visibleToOriginalMap[domain][visibleIndex];
}

int SettingsDomains_originalToVisible(SettingsDomain domain, int originalIndex) {
    if (domain >= SETTINGS_DOMAIN_COUNT) return originalIndex;
    if (!favoritesLoaded) SettingsDomains_loadFavorites();
    if (originalIndex < 0 || originalIndex >= MAX_ITEMS_PER_DOMAIN) return 0;
    return originalToVisibleMap[domain][originalIndex];
}

const char *const *SettingsDomains_categories() { return CATEGORIES; }

int SettingsDomains_categoryCount() { return SETTINGS_DOMAIN_COUNT; }

const char *SettingsDomains_title(SettingsDomain domain) {
    return domain < SETTINGS_DOMAIN_COUNT ? CATEGORIES[domain] : "SETTINGS";
}

const char *const *SettingsDomains_items(SettingsDomain domain) {
    if (!favoritesLoaded) SettingsDomains_loadFavorites();
    if (domain < SETTINGS_DOMAIN_COUNT) {
        return (const char *const *)formattedItemPointers[domain];
    }
    return nullptr;
}

int SettingsDomains_itemCount(SettingsDomain domain) {
    switch (domain) {
        case SETTINGS_DOMAIN_MODEL: return countOf(MODEL_ITEMS);
        case SETTINGS_DOMAIN_LINK: return countOf(LINK_ITEMS);
        case SETTINGS_DOMAIN_RADIO: return countOf(RADIO_ITEMS);
        case SETTINGS_DOMAIN_SYSTEM: return countOf(SYSTEM_ITEMS);
        case SETTINGS_DOMAIN_TOOLS:
            return DeveloperMode_isEnabled()
                ? countOf(TOOL_ITEMS)
                : countOf(TOOL_ITEMS) - 1;
        default: return 0;
    }
}

SettingsRoute SettingsDomains_route(SettingsDomain domain, int visibleIndex) {
    const int count = SettingsDomains_itemCount(domain);
    if (visibleIndex < 0 || visibleIndex >= count) return {};
    if (!favoritesLoaded) SettingsDomains_loadFavorites();
    const int origIdx = visibleToOriginalMap[domain][visibleIndex];
    switch (domain) {
        case SETTINGS_DOMAIN_MODEL: return MODEL_ROUTES[origIdx];
        case SETTINGS_DOMAIN_LINK: return LINK_ROUTES[origIdx];
        case SETTINGS_DOMAIN_RADIO: return RADIO_ROUTES[origIdx];
        case SETTINGS_DOMAIN_SYSTEM: return SYSTEM_ROUTES[origIdx];
        case SETTINGS_DOMAIN_TOOLS: return TOOL_ROUTES[origIdx];
        default: return {};
    }
}

UiScreen SettingsDomains_screen(SettingsDomain domain) {
    switch (domain) {
        case SETTINGS_DOMAIN_MODEL: return SCREEN_SETTINGS_MODEL;
        case SETTINGS_DOMAIN_LINK: return SCREEN_SETTINGS_LINK;
        case SETTINGS_DOMAIN_RADIO: return SCREEN_SETTINGS_RADIO;
        case SETTINGS_DOMAIN_SYSTEM: return SCREEN_SETTINGS_SYSTEM;
        case SETTINGS_DOMAIN_TOOLS: return SCREEN_SETTINGS_TOOLS;
        default: return SCREEN_SETTINGS_MODEL;
    }
}

int SettingsDomains_forScreen(UiScreen screen) {
    switch (screen) {
        case SCREEN_SETTINGS_MODEL: return SETTINGS_DOMAIN_MODEL;
        case SCREEN_SETTINGS_LINK: return SETTINGS_DOMAIN_LINK;
        case SCREEN_SETTINGS_RADIO: return SETTINGS_DOMAIN_RADIO;
        case SCREEN_SETTINGS_SYSTEM: return SETTINGS_DOMAIN_SYSTEM;
        case SCREEN_SETTINGS_TOOLS: return SETTINGS_DOMAIN_TOOLS;
        default: return -1;
    }
}
