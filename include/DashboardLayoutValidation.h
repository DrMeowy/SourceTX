#ifndef DASHBOARD_LAYOUT_VALIDATION_H
#define DASHBOARD_LAYOUT_VALIDATION_H

#include <stddef.h>

#include "DashboardSchema.h"

enum DashboardLayoutValidationResult : uint8_t {
    DASHBOARD_LAYOUT_VALID = 0,
    DASHBOARD_LAYOUT_REPAIRED,
    DASHBOARD_LAYOUT_RESET_TO_CLASSIC,
    DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA,
    DASHBOARD_LAYOUT_INVALID_LENGTH
};

void DashboardLayout_makeClassic(DashboardLayoutSchema1 &layout);
uint8_t DashboardLayout_customCount(const DashboardLayoutSchema1 &layout);
bool DashboardLayout_isPageEnabled(
    const DashboardLayoutSchema1 &layout,
    uint8_t pageIndex
);
bool DashboardLayout_addCustom(
    DashboardLayoutSchema1 &layout,
    uint8_t *outPageIndex = nullptr
);
bool DashboardLayout_removeCustom(
    DashboardLayoutSchema1 &layout,
    uint8_t pageIndex
);

DashboardLayoutValidationResult DashboardLayout_validateAndRepair(
    DashboardLayoutSchema1 &layout
);

DashboardLayoutValidationResult DashboardLayout_loadOrDefault(
    DashboardLayoutSchema1 &layout
);

DashboardLayoutValidationResult DashboardLayout_decode(
    const void *bytes,
    size_t length,
    DashboardLayoutSchema1 &layout
);

#endif
