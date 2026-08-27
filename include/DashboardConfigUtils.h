#ifndef DASHBOARD_CONFIG_UTILS_H
#define DASHBOARD_CONFIG_UTILS_H

#include <stdint.h>

#include "Types.h"

enum DashboardPreset : uint8_t {
    DASHBOARD_PRESET_CLASSIC = 0,
    DASHBOARD_PRESET_RACING,
    DASHBOARD_PRESET_TELEMETRY,
    DASHBOARD_PRESET_CRAWLING,
    DASHBOARD_PRESET_BASHING,
    DASHBOARD_PRESET_BOATING,
    DASHBOARD_PRESET_CUSTOM,
    DASHBOARD_PRESET_COUNT
};

const char *DashboardConfig_cardLabel(DashboardCardType type);
const char *DashboardConfig_shortcutLabel(DashboardShortcutType type);
int DashboardConfig_cardAction(DashboardCardType type);
int DashboardConfig_shortcutAction(DashboardShortcutType type);
bool DashboardConfig_setCard(
    DashboardConfig &config,
    uint8_t index,
    DashboardCardType type
);
bool DashboardConfig_setShortcut(
    DashboardConfig &config,
    uint8_t index,
    DashboardShortcutType type
);
void DashboardConfig_applyPreset(DashboardConfig &config, DashboardPreset preset);
DashboardPreset DashboardConfig_detectPreset(const DashboardConfig &config);

#endif
