#ifndef DASHBOARD_CLASSIC_WIDGET_VIEW_H
#define DASHBOARD_CLASSIC_WIDGET_VIEW_H

#include <lvgl.h>

constexpr uint8_t DASHBOARD_CLASSIC_MAX_CHANNELS = 12;

struct DashboardClassicWidgetObjects {
    lv_obj_t *panel = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *value = nullptr;
    lv_obj_t *unit = nullptr;
    lv_obj_t *state = nullptr;
    lv_obj_t *image = nullptr;
    lv_obj_t *button = nullptr;
    lv_obj_t *labels[6] = {};
    lv_obj_t *bars[DASHBOARD_CLASSIC_MAX_CHANNELS] = {};
    lv_obj_t *channelLabels[DASHBOARD_CLASSIC_MAX_CHANNELS] = {};
};

bool DashboardClassicWidget_buildData(
    lv_obj_t *parent, int x, int y, int width, int height,
    const char *title, DashboardClassicWidgetObjects &objects);
bool DashboardClassicWidget_buildModel(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects);
bool DashboardClassicWidget_buildBattery(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects);
bool DashboardClassicWidget_buildSignal(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects);
bool DashboardClassicWidget_buildRf(
    lv_obj_t *parent, int x, int y, int width, int height,
    DashboardClassicWidgetObjects &objects);
bool DashboardClassicWidget_buildChannels(
    lv_obj_t *parent, int x, int y, int width, int height,
    uint8_t channelCount, DashboardClassicWidgetObjects &objects);

void DashboardClassicWidget_styleCard(lv_obj_t *panel, bool selected);
void DashboardClassicWidget_styleBatteryBar(lv_obj_t *bar);
void DashboardClassicWidget_stylePositionBar(lv_obj_t *bar);

#endif
