#ifndef DASHBOARD_LAYOUT_PRESETS_H
#define DASHBOARD_LAYOUT_PRESETS_H

#include "DashboardConfigUtils.h"
#include "DashboardSchema.h"

const char *DashboardLayout_presetLabel(DashboardPreset preset);
bool DashboardLayout_applyPreset(
    DashboardPage &page,
    DashboardPreset preset
);

#endif
