#ifndef DASHBOARD_LAYOUT_STORE_H
#define DASHBOARD_LAYOUT_STORE_H

#include <stdint.h>

#include "DashboardSchema.h"

bool DashboardLayoutStore_load(
    DashboardLayoutSchema1 &layout
);
bool DashboardLayoutStore_save(
    const DashboardLayoutSchema1 &layout
);
bool DashboardLayoutStore_clearAll();

#endif
