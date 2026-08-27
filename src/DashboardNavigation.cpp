#include "DashboardNavigation.h"

#include "UiGlobalActions.h"

DashboardFocus DashboardNavigation_move(
    DashboardFocus current,
    bool left,
    bool right,
    bool up,
    bool down
) {
    static const DashboardFocus rows[2][4] = {
        {
            DASH_FOCUS_MODEL,
            DASH_FOCUS_TX,
            DASH_FOCUS_TIMER,
            DASH_FOCUS_SETTINGS
        },
        {
            DASH_FOCUS_TRIM,
            DASH_FOCUS_SERVO,
            DASH_FOCUS_EXPO,
            DASH_FOCUS_MIXERS
        }
    };

    int row = 1;
    int column = 0;
    bool found = false;
    for (int candidateRow = 0; candidateRow < 2 && !found; candidateRow++) {
        for (int candidateColumn = 0; candidateColumn < 4; candidateColumn++) {
            if (current == rows[candidateRow][candidateColumn]) {
                row = candidateRow;
                column = candidateColumn;
                found = true;
                break;
            }
        }
    }

    if (left || right) column = (column + (right ? 1 : 3)) % 4;
    if (up) row = 0;
    if (down) row = 1;
    return rows[row][column];
}

int DashboardNavigation_actionForFocus(DashboardFocus focus) {
    switch (focus) {
        case DASH_FOCUS_MODEL: return UI_GLOBAL_ACTION_DASHBOARD_MODEL;
        case DASH_FOCUS_BATTERY: return UI_GLOBAL_ACTION_DASHBOARD_BATTERY;
        case DASH_FOCUS_TX: return UI_GLOBAL_ACTION_DASHBOARD_TX;
        case DASH_FOCUS_TIMER: return UI_GLOBAL_ACTION_DASHBOARD_CARD_1;
        case DASH_FOCUS_TRIM: return UI_GLOBAL_ACTION_DASHBOARD_QUICK_1;
        case DASH_FOCUS_SERVO: return UI_GLOBAL_ACTION_DASHBOARD_QUICK_2;
        case DASH_FOCUS_EXPO: return UI_GLOBAL_ACTION_DASHBOARD_QUICK_3;
        case DASH_FOCUS_MIXERS: return UI_GLOBAL_ACTION_DASHBOARD_QUICK_4;
        case DASH_FOCUS_CHANNEL_MONITOR:
            return UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR;
        case DASH_FOCUS_SETTINGS:
            return UI_GLOBAL_ACTION_DASHBOARD_SETTINGS;
        default:
            return -1;
    }
}
