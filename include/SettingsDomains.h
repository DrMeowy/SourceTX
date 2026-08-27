#ifndef SETTINGS_DOMAINS_H
#define SETTINGS_DOMAINS_H

#include <stdint.h>

#include "Types.h"

// User-facing settings ownership. These domains describe what a setting affects; they are independent from
// the older Basic/Advanced editor modules that still implement individual feature screens.
enum SettingsDomain : uint8_t {
    SETTINGS_DOMAIN_MODEL = 0,
    SETTINGS_DOMAIN_LINK,
    SETTINGS_DOMAIN_RADIO,
    SETTINGS_DOMAIN_SYSTEM,
    SETTINGS_DOMAIN_TOOLS,
    SETTINGS_DOMAIN_COUNT
};

enum SettingsRouteKind : uint8_t {
    SETTINGS_ROUTE_NONE = 0,
    SETTINGS_ROUTE_BASIC_EDITOR,
    SETTINGS_ROUTE_ADVANCED_EDITOR,
    SETTINGS_ROUTE_PROFESSIONAL_EDITOR,
    SETTINGS_ROUTE_SURFACE_EDITOR,
    SETTINGS_ROUTE_MODEL_TIMERS,
    SETTINGS_ROUTE_TELEMETRY_OVERVIEW,
    SETTINGS_ROUTE_CRSF_DEVICES,
    SETTINGS_ROUTE_RX_BATTERY,
    SETTINGS_ROUTE_TELEMETRY_ALERTS,
    SETTINGS_ROUTE_RADIO_SYSTEM,
    SETTINGS_ROUTE_THEME,
    SETTINGS_ROUTE_RADIO_BATTERY,
    SETTINGS_ROUTE_MODEL_TRANSFER,
    SETTINGS_ROUTE_ABOUT,
    SETTINGS_ROUTE_FIRMWARE_UPDATE,
    SETTINGS_ROUTE_FACTORY_RESET,
    SETTINGS_ROUTE_CHANNEL_MONITOR,
    SETTINGS_ROUTE_SERVO_MONITOR,
    SETTINGS_ROUTE_DEVELOPER_OPTIONS,
    SETTINGS_ROUTE_TELEMETRY_SENSORS,
    SETTINGS_ROUTE_TELEMETRY_CUSTOM_ALARMS,
    SETTINGS_ROUTE_DASHBOARD,
    SETTINGS_ROUTE_COUNT,
    SETTINGS_ROUTE_EXPERIMENTAL
};

struct SettingsRoute {
    SettingsRouteKind kind = SETTINGS_ROUTE_NONE;
    int16_t argument = 0;
};

const char *const *SettingsDomains_categories();
int SettingsDomains_categoryCount();
const char *SettingsDomains_title(SettingsDomain domain);
const char *const *SettingsDomains_items(SettingsDomain domain);
int SettingsDomains_itemCount(SettingsDomain domain);
SettingsRoute SettingsDomains_route(SettingsDomain domain, int visibleIndex);

bool SettingsDomains_isFavorite(SettingsDomain domain, int visibleIndex);
bool SettingsDomains_toggleFavorite(
    SettingsDomain domain,
    int visibleIndex,
    bool &outIsFavorite
);
int SettingsDomains_visibleToOriginal(SettingsDomain domain, int visibleIndex);
int SettingsDomains_originalToVisible(SettingsDomain domain, int originalIndex);
void SettingsDomains_loadFavorites();
bool SettingsDomains_saveFavorites();
// Erases persisted favorites and immediately restores the default ordering.
// Used by Factory Reset; returns false when the NVS namespace cannot be reset.
bool SettingsDomains_clearFavorites();
// Rebuilds labels/routes after runtime visibility changes such as unlocking
// Developer Options. Persisted favorite ordering is retained.
void SettingsDomains_refresh();

UiScreen SettingsDomains_screen(SettingsDomain domain);
int SettingsDomains_forScreen(UiScreen screen);

#endif
