#ifndef DASHBOARD_WIDGET_RUNTIME_H
#define DASHBOARD_WIDGET_RUNTIME_H

#include <lvgl.h>

#include "DashboardDataSourceRegistry.h"
#include "DashboardLayoutValidation.h"
#include "DashboardWidgetRegistry.h"

typedef void (*DashboardWidgetRuntime_ActivateFn)(int actionId);
typedef void (*DashboardWidgetRuntime_NoticeFn)(
    const char *title,
    const char *detail
);
typedef void (*DashboardWidgetRuntime_SelectFn)(uint8_t widgetIndex);
typedef void (*DashboardWidgetRuntime_MoveFn)(
    uint8_t widgetIndex,
    uint8_t x,
    uint8_t y,
    bool finished
);

struct DashboardWidgetRuntimeSnapshot {
    const DashboardDataContext *data = nullptr;
    const char *modelName = nullptr;
    const char *modelDescription = nullptr;
    const lv_image_dsc_t *modelImage = nullptr;
    uint8_t modelIndex = 1;
    const char *timeText = nullptr;
    const char *dateText = nullptr;
};

void DashboardWidgetRuntime_begin(
    lv_obj_t *parent,
    DashboardWidgetRuntime_ActivateFn activate,
    DashboardWidgetRuntime_NoticeFn notice
);
void DashboardWidgetRuntime_setSelectionCallback(
    DashboardWidgetRuntime_SelectFn callback
);
void DashboardWidgetRuntime_setMoveCallback(
    DashboardWidgetRuntime_MoveFn callback
);
DashboardLayoutValidationResult DashboardWidgetRuntime_setLayout(
    const DashboardLayoutSchema1 &layout
);
void DashboardWidgetRuntime_show();
void DashboardWidgetRuntime_hide();
void DashboardWidgetRuntime_destroy();
bool DashboardWidgetRuntime_isVisible();
uint8_t DashboardWidgetRuntime_page();
uint8_t DashboardWidgetRuntime_pageCount();
int8_t DashboardWidgetRuntime_focusedWidget();
bool DashboardWidgetRuntime_setFocusedWidget(uint8_t widgetIndex);
bool DashboardWidgetRuntime_setPage(uint8_t page);
void DashboardWidgetRuntime_update(
    const DashboardWidgetRuntimeSnapshot &snapshot
);
bool DashboardWidgetRuntime_handleNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool activate
);
void DashboardWidgetRuntime_applyTheme();

#endif
