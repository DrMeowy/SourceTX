#ifndef DASHBOARD_NAVIGATION_H
#define DASHBOARD_NAVIGATION_H

#include "Types.h"

DashboardFocus DashboardNavigation_move(
    DashboardFocus current,
    bool left,
    bool right,
    bool up,
    bool down
);
int DashboardNavigation_actionForFocus(DashboardFocus focus);

#endif
