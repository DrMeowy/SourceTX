#include "DashboardWidgetRegistry.h"

#include <limits.h>

#include "UiGlobalActions.h"

namespace {

const DashboardWidgetDefinition DEFINITIONS[] = {
    {DASHBOARD_WIDGET_NONE, "NONE", 38, 29, 240, 116, false},
    {DASHBOARD_WIDGET_MODEL, "MODEL", 38, 29, 69, 114, false},
    {DASHBOARD_WIDGET_CLOCK, "CLOCK", 38, 29, 80, 60, false},
    {DASHBOARD_WIDGET_VALUE, "VALUE", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_GAUGE, "GAUGE", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_TIMER, "TIMER", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_LAP, "LAP", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_STATUS, "STATUS", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_CHANNEL, "CHANNEL", 38, 29, 80, 60, true},
    {DASHBOARD_WIDGET_CHANNEL_MONITOR, "CHANNELS", 38, 52, 232, 52, false},
    {DASHBOARD_WIDGET_SHORTCUT, "SHORTCUT", 38, 29, 80, 40, false},
    {DASHBOARD_WIDGET_RESERVED_11, "", 0, 0, 0, 0, false},
    {DASHBOARD_WIDGET_BATTERY_SUMMARY, "BATTERY", 38, 60, 69, 114, false},
    {DASHBOARD_WIDGET_SIGNAL_SUMMARY, "SIGNAL", 38, 60, 69, 114, false},
    {DASHBOARD_WIDGET_RF_SUMMARY, "TX", 38, 60, 69, 114, false}
};

static_assert(
    sizeof(DEFINITIONS) / sizeof(DEFINITIONS[0]) == DASHBOARD_WIDGET_COUNT,
    "Every dashboard widget type needs one registry entry"
);

bool inDirection(
    int currentX,
    int currentY,
    int candidateX,
    int candidateY,
    DashboardNavigationDirection direction
) {
    switch (direction) {
        case DASHBOARD_NAV_LEFT: return candidateX < currentX;
        case DASHBOARD_NAV_RIGHT: return candidateX > currentX;
        case DASHBOARD_NAV_UP: return candidateY < currentY;
        case DASHBOARD_NAV_DOWN: return candidateY > currentY;
        default: return false;
    }
}

int navigationScore(
    int currentX,
    int currentY,
    int candidateX,
    int candidateY,
    DashboardNavigationDirection direction
) {
    const int dx = candidateX > currentX
        ? candidateX - currentX : currentX - candidateX;
    const int dy = candidateY > currentY
        ? candidateY - currentY : currentY - candidateY;
    const bool horizontal = direction == DASHBOARD_NAV_LEFT ||
        direction == DASHBOARD_NAV_RIGHT;
    const int primary = horizontal ? dx : dy;
    const int secondary = horizontal ? dy : dx;
    return primary * 256 + secondary;
}

}  // namespace

const DashboardWidgetDefinition *DashboardWidget_definition(
    DashboardWidgetType type
) {
    if (type >= DASHBOARD_WIDGET_COUNT ||
        type == DASHBOARD_WIDGET_RESERVED_11) return nullptr;
    return DEFINITIONS[type].id == type ? &DEFINITIONS[type] : nullptr;
}

size_t DashboardWidget_definitionCount() {
    return sizeof(DEFINITIONS) / sizeof(DEFINITIONS[0]);
}

DashboardWidgetPresentation DashboardWidget_presentation(
    const DashboardWidget &widget
) {
    if (widget.width >= 60 && widget.height >= 50) {
        return DASHBOARD_WIDGET_PRESENTATION_LARGE;
    }
    if (widget.width >= 38 && widget.height >= 45) {
        return DASHBOARD_WIDGET_PRESENTATION_MEDIUM;
    }
    return DASHBOARD_WIDGET_PRESENTATION_SMALL;
}

uint8_t DashboardWidget_channelCount(const DashboardWidget &widget) {
    if (widget.type != DASHBOARD_WIDGET_CHANNEL_MONITOR) return 0;
    return widget.option == 4 || widget.option == 6 ||
        widget.option == 8 || widget.option == 12 ? widget.option : 12;
}

uint8_t DashboardWidget_preferredChannelWidth(uint8_t channelCount) {
    if (channelCount != 4 && channelCount != 6 &&
        channelCount != 8 && channelCount != 12) channelCount = 12;
    return (uint8_t)(channelCount * 13U + 4U);
}

uint8_t DashboardWidget_minimumWidth(const DashboardWidget &widget) {
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(widget.type);
    uint8_t minimum = definition != nullptr
        ? definition->minimumWidth : DASHBOARD_GRID_MIN_WIDGET_WIDTH;
    const uint8_t channels = DashboardWidget_channelCount(widget);
    if (channels == 0) return minimum;

    // Twelve pixels per channel keeps two-digit labels and bars separate.
    const uint8_t channelMinimum = (uint8_t)((20U + channels * 12U +
        DASHBOARD_GRID_CELL_SIZE_PX - 1U) / DASHBOARD_GRID_CELL_SIZE_PX);
    return channelMinimum > minimum ? channelMinimum : minimum;
}

int DashboardWidget_actionId(DashboardActionType action) {
    switch (action) {
        case DASHBOARD_ACTION_MODEL_SELECT:
            return UI_GLOBAL_ACTION_DASHBOARD_MODEL;
        case DASHBOARD_ACTION_TRIM:
            return UI_GLOBAL_ACTION_DASHBOARD_TRIM;
        case DASHBOARD_ACTION_SERVO_VIEW:
            return UI_GLOBAL_ACTION_DASHBOARD_SERVO;
        case DASHBOARD_ACTION_RATE_EXPO:
            return UI_GLOBAL_ACTION_DASHBOARD_EXPO;
        case DASHBOARD_ACTION_MIXERS:
            return UI_GLOBAL_ACTION_DASHBOARD_MIXERS;
        case DASHBOARD_ACTION_CHANNEL_MONITOR:
            return UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR;
        case DASHBOARD_ACTION_TELEMETRY:
            return UI_GLOBAL_ACTION_DASHBOARD_TX;
        case DASHBOARD_ACTION_SPEED_RUN:
            return UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN;
        case DASHBOARD_ACTION_LAP_TIMER:
            return UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER;
        case DASHBOARD_ACTION_TIMERS:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS;
        case DASHBOARD_ACTION_RECEIVER:
            return UI_GLOBAL_ACTION_DASHBOARD_RECEIVER;
        case DASHBOARD_ACTION_SETTINGS:
            return UI_GLOBAL_ACTION_DASHBOARD_SETTINGS;
        case DASHBOARD_ACTION_TIMER_1:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER;
        case DASHBOARD_ACTION_TIMER_2:
            return UI_GLOBAL_ACTION_DASHBOARD_TIMER_2;
        case DASHBOARD_ACTION_RX_POWER:
            return UI_GLOBAL_ACTION_DASHBOARD_BATTERY;
        case DASHBOARD_ACTION_ENDPOINTS:
            return UI_GLOBAL_ACTION_DASHBOARD_ENDPOINTS;
        case DASHBOARD_ACTION_THROTTLE_HOLD:
            return UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_HOLD;
        case DASHBOARD_ACTION_DRIVE_MODES:
            return UI_GLOBAL_ACTION_DASHBOARD_DRIVE_MODES;
        case DASHBOARD_ACTION_ABS:
            return UI_GLOBAL_ACTION_DASHBOARD_ABS;
        case DASHBOARD_ACTION_4WS:
            return UI_GLOBAL_ACTION_DASHBOARD_4WS;
        case DASHBOARD_ACTION_FAILSAFE:
            return UI_GLOBAL_ACTION_DASHBOARD_FAILSAFE;
        case DASHBOARD_ACTION_CONTROL_ASSIGNMENTS:
            return UI_GLOBAL_ACTION_DASHBOARD_CONTROL_ASSIGNMENTS;
        case DASHBOARD_ACTION_TELEMETRY_SENSORS:
            return UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_SENSORS;
        case DASHBOARD_ACTION_TELEMETRY_ALERTS:
            return UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_ALERTS;
        case DASHBOARD_ACTION_CONTROL_SETUP:
            return UI_GLOBAL_ACTION_DASHBOARD_CONTROL_SETUP;
        case DASHBOARD_ACTION_HOME_EDITOR:
            return UI_GLOBAL_ACTION_DASHBOARD_HOME_EDITOR;
        case DASHBOARD_ACTION_TX_POWER:
            return UI_GLOBAL_ACTION_DASHBOARD_TX_BATTERY;
        case DASHBOARD_ACTION_NONE:
        default:
            return -1;
    }
}

int8_t DashboardWidget_firstFocusIndex(const DashboardPage &page) {
    if (page.widgetCount == 0) return -1;
    uint8_t selected = 0;
    for (uint8_t index = 1; index < page.widgetCount; index++) {
        if (page.widgets[index].focusOrder <
            page.widgets[selected].focusOrder) selected = index;
    }
    return (int8_t)selected;
}

int8_t DashboardWidget_moveFocus(
    const DashboardPage &page,
    int8_t currentIndex,
    DashboardNavigationDirection direction
) {
    if (page.widgetCount == 0) return -1;
    if (currentIndex < 0 || currentIndex >= (int8_t)page.widgetCount) {
        return DashboardWidget_firstFocusIndex(page);
    }

    const DashboardWidget &current = page.widgets[currentIndex];
    const int currentX = current.x * 2 + current.width;
    const int currentY = current.y * 2 + current.height;
    int bestScore = INT_MAX;
    int8_t best = -1;
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        if (index == (uint8_t)currentIndex) continue;
        const DashboardWidget &candidate = page.widgets[index];
        const int candidateX = candidate.x * 2 + candidate.width;
        const int candidateY = candidate.y * 2 + candidate.height;
        if (!inDirection(currentX, currentY, candidateX, candidateY,
                direction)) continue;
        const int score = navigationScore(
            currentX, currentY, candidateX, candidateY, direction);
        if (best < 0 || score < bestScore ||
            (score == bestScore && candidate.focusOrder <
             page.widgets[best].focusOrder)) {
            bestScore = score;
            best = (int8_t)index;
        }
    }
    return best;
}
