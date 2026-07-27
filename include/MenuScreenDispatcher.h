#ifndef MENU_SCREEN_DISPATCHER_H
#define MENU_SCREEN_DISPATCHER_H

#include <stdint.h>

#include "Types.h"

// Renders the requested top-level screen. `screen` is only changed when an
// unknown screen must safely fall back to the dashboard.
void MenuScreenDispatcher_show(
    UiScreen &screen,
    DashboardFocus dashboardFocus,
    BottomNavItem bottomNav,
    int selectedIndex,
    uint8_t channelMonitorBank,
    bool settingsCategoryFocused
);

int MenuScreenDispatcher_itemCount(UiScreen screen);
void MenuScreenDispatcher_refreshElrs();

#endif
