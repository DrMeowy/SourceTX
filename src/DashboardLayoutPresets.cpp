#include "DashboardLayoutPresets.h"

#include <string.h>

#include "DashboardLegacyAdapter.h"

const char *DashboardLayout_presetLabel(DashboardPreset preset) {
    switch (preset) {
        case DASHBOARD_PRESET_CLASSIC: return "CLASSIC";
        case DASHBOARD_PRESET_RACING: return "RACING";
        case DASHBOARD_PRESET_TELEMETRY: return "TELEMETRY";
        case DASHBOARD_PRESET_CRAWLING: return "CRAWLING";
        case DASHBOARD_PRESET_BASHING: return "BASHING";
        case DASHBOARD_PRESET_BOATING: return "BOATING";
        default: return "CUSTOM";
    }
}

bool DashboardLayout_applyPreset(
    DashboardPage &page,
    DashboardPreset preset
) {
    if (preset >= DASHBOARD_PRESET_CUSTOM) return false;

    DashboardConfig configuration;
    DashboardConfig_applyPreset(configuration, preset);
    DashboardLayoutSchema1 presetLayout;
    DashboardLegacyAdapter_make(configuration, presetLayout);

    char title[DASHBOARD_PAGE_TITLE_CAPACITY] = {};
    memcpy(title, page.title, sizeof(title));
    page = presetLayout.pages[DASHBOARD_CLASSIC_PAGE_INDEX];
    memcpy(page.title, title, sizeof(page.title));
    page.title[sizeof(page.title) - 1] = '\0';
    return true;
}
