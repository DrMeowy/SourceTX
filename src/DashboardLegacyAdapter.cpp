#include "DashboardLegacyAdapter.h"

#include <string.h>

#include "DashboardConfigUtils.h"
#include "DashboardLayoutValidation.h"

namespace {

struct CardDefinition {
    DashboardWidgetType type;
    DashboardDataSource source;
    DashboardActionType action;
};

CardDefinition cardDefinition(DashboardCardType card) {
    switch (card) {
        case DASHBOARD_CARD_TIMER_1:
            return {DASHBOARD_WIDGET_TIMER, DASHBOARD_SOURCE_TIMER_1,
                DASHBOARD_ACTION_TIMER_1};
        case DASHBOARD_CARD_TIMER_2:
            return {DASHBOARD_WIDGET_TIMER, DASHBOARD_SOURCE_TIMER_2,
                DASHBOARD_ACTION_TIMER_2};
        case DASHBOARD_CARD_GPS_SPEED:
            return {DASHBOARD_WIDGET_GAUGE, DASHBOARD_SOURCE_GPS_SPEED,
                DASHBOARD_ACTION_SPEED_RUN};
        case DASHBOARD_CARD_MAX_SPEED:
            return {DASHBOARD_WIDGET_VALUE, DASHBOARD_SOURCE_MAX_SPEED,
                DASHBOARD_ACTION_SPEED_RUN};
        case DASHBOARD_CARD_VEHICLE_VOLTAGE:
            return {DASHBOARD_WIDGET_GAUGE,
                DASHBOARD_SOURCE_VEHICLE_VOLTAGE,
                DASHBOARD_ACTION_RX_POWER};
        case DASHBOARD_CARD_LINK_QUALITY:
            return {DASHBOARD_WIDGET_GAUGE,
                DASHBOARD_SOURCE_LINK_QUALITY,
                DASHBOARD_ACTION_TELEMETRY};
        case DASHBOARD_CARD_TEMPERATURE:
            return {DASHBOARD_WIDGET_VALUE, DASHBOARD_SOURCE_TEMPERATURE,
                DASHBOARD_ACTION_TELEMETRY};
        case DASHBOARD_CARD_RPM:
            return {DASHBOARD_WIDGET_VALUE, DASHBOARD_SOURCE_RPM,
                DASHBOARD_ACTION_TELEMETRY};
        case DASHBOARD_CARD_CURRENT:
            return {DASHBOARD_WIDGET_VALUE, DASHBOARD_SOURCE_CURRENT,
                DASHBOARD_ACTION_TELEMETRY};
        case DASHBOARD_CARD_CAPACITY:
            return {DASHBOARD_WIDGET_VALUE, DASHBOARD_SOURCE_CAPACITY,
                DASHBOARD_ACTION_TELEMETRY};
        case DASHBOARD_CARD_BEST_LAP:
            return {DASHBOARD_WIDGET_LAP, DASHBOARD_SOURCE_BEST_LAP,
                DASHBOARD_ACTION_LAP_TIMER};
        default:
            return {DASHBOARD_WIDGET_TIMER, DASHBOARD_SOURCE_TIMER_1,
                DASHBOARD_ACTION_TIMER_1};
    }
}

DashboardActionType shortcutAction(DashboardShortcutType shortcut) {
    switch (shortcut) {
        case DASHBOARD_SHORTCUT_TRIM: return DASHBOARD_ACTION_TRIM;
        case DASHBOARD_SHORTCUT_SERVO_VIEW:
            return DASHBOARD_ACTION_SERVO_VIEW;
        case DASHBOARD_SHORTCUT_RATE_EXPO: return DASHBOARD_ACTION_RATE_EXPO;
        case DASHBOARD_SHORTCUT_MIXERS: return DASHBOARD_ACTION_MIXERS;
        case DASHBOARD_SHORTCUT_MODEL_SELECT:
            return DASHBOARD_ACTION_MODEL_SELECT;
        case DASHBOARD_SHORTCUT_CHANNEL_MONITOR:
            return DASHBOARD_ACTION_CHANNEL_MONITOR;
        case DASHBOARD_SHORTCUT_TELEMETRY:
            return DASHBOARD_ACTION_TELEMETRY;
        case DASHBOARD_SHORTCUT_SPEED_RUN:
            return DASHBOARD_ACTION_SPEED_RUN;
        case DASHBOARD_SHORTCUT_LAP_TIMER:
            return DASHBOARD_ACTION_LAP_TIMER;
        case DASHBOARD_SHORTCUT_TIMERS: return DASHBOARD_ACTION_TIMERS;
        case DASHBOARD_SHORTCUT_RECEIVER: return DASHBOARD_ACTION_RECEIVER;
        case DASHBOARD_SHORTCUT_SETTINGS: return DASHBOARD_ACTION_SETTINGS;
        default: return DASHBOARD_ACTION_SETTINGS;
    }
}

void copyTitle(char destination[DASHBOARD_WIDGET_TITLE_CAPACITY],
               const char *source) {
    const size_t length = strnlen(source, DASHBOARD_WIDGET_TITLE_CAPACITY - 1);
    memcpy(destination, source, length);
    destination[length] = '\0';
}

}  // namespace

void DashboardLegacyAdapter_make(
    const DashboardConfig &configuration,
    DashboardLayoutSchema1 &layout
) {
    DashboardLayout_makeClassic(layout);
    DashboardPage &main = layout.pages[0];
    for (uint8_t index = 0; index < 2; index++) {
        DashboardWidget &widget = main.widgets[4 + index];
        const CardDefinition definition =
            cardDefinition(configuration.cards[index]);
        widget.type = definition.type;
        widget.source = definition.source;
        widget.action = definition.action;
        widget.flags |= DASHBOARD_WIDGET_FLAG_SHOW_UNIT;
        copyTitle(widget.title,
            DashboardConfig_cardLabel(configuration.cards[index]));
    }

    layout.pageCount = 2;
    DashboardPage &tools = layout.pages[1];
    strncpy(tools.title, "TOOLS", sizeof(tools.title) - 1);
    tools.widgetCount = 4;
    for (uint8_t index = 0; index < tools.widgetCount; index++) {
        DashboardWidget &widget = tools.widgets[index];
        widget.id = 20 + index;
        widget.type = DASHBOARD_WIDGET_SHORTCUT;
        widget.x = index % 2 == 0 ? 4 : 122;
        widget.y = index < 2 ? 10 : 68;
        widget.width = 114;
        widget.height = 29;
        widget.style = DASHBOARD_STYLE_ACCENT;
        widget.action = shortcutAction(configuration.shortcuts[index]);
        widget.flags = DASHBOARD_WIDGET_FLAG_HIDE_TITLE |
            DASHBOARD_WIDGET_FLAG_LARGE_VALUE;
        widget.focusOrder = index;
        copyTitle(widget.title,
            DashboardConfig_shortcutLabel(configuration.shortcuts[index]));
    }

    DashboardLayout_validateAndRepair(layout);
}
