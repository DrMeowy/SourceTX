#ifndef DASHBOARD_WIDGET_REGISTRY_H
#define DASHBOARD_WIDGET_REGISTRY_H

#include <stddef.h>
#include <stdint.h>

#include "DashboardSchema.h"

enum DashboardWidgetPresentation : uint8_t {
    DASHBOARD_WIDGET_PRESENTATION_SMALL = 0,
    DASHBOARD_WIDGET_PRESENTATION_MEDIUM,
    DASHBOARD_WIDGET_PRESENTATION_LARGE
};

enum DashboardNavigationDirection : uint8_t {
    DASHBOARD_NAV_LEFT = 0,
    DASHBOARD_NAV_RIGHT,
    DASHBOARD_NAV_UP,
    DASHBOARD_NAV_DOWN
};

struct DashboardWidgetDefinition {
    DashboardWidgetType id = DASHBOARD_WIDGET_NONE;
    const char *label = "";
    uint8_t minimumWidth = DASHBOARD_GRID_MIN_WIDGET_WIDTH;
    uint8_t minimumHeight = DASHBOARD_GRID_MIN_WIDGET_HEIGHT;
    uint8_t maximumWidth = DASHBOARD_GRID_COLUMNS;
    uint8_t maximumHeight = DASHBOARD_GRID_ROWS;
    bool usesDataSource = false;
};

const DashboardWidgetDefinition *DashboardWidget_definition(
    DashboardWidgetType type
);
size_t DashboardWidget_definitionCount();
DashboardWidgetPresentation DashboardWidget_presentation(
    const DashboardWidget &widget
);
uint8_t DashboardWidget_channelCount(const DashboardWidget &widget);
uint8_t DashboardWidget_minimumWidth(const DashboardWidget &widget);
uint8_t DashboardWidget_preferredChannelWidth(uint8_t channelCount);
int DashboardWidget_actionId(DashboardActionType action);
int8_t DashboardWidget_firstFocusIndex(const DashboardPage &page);
int8_t DashboardWidget_moveFocus(
    const DashboardPage &page,
    int8_t currentIndex,
    DashboardNavigationDirection direction
);

#endif
