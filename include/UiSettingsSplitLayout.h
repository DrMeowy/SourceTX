#ifndef UI_SETTINGS_SPLIT_LAYOUT_H
#define UI_SETTINGS_SPLIT_LAYOUT_H

#include <lvgl.h>

#include "DisplayConfig.h"

namespace UiSettingsSplitLayout {

constexpr int CATEGORY_CAPACITY = 4;
constexpr int ITEM_CAPACITY = 16;

#if DISPLAY_CLASS_SMALL
constexpr int RAIL_WIDTH = 54;
constexpr int WORKSPACE_MARGIN = 4;
constexpr int WORKSPACE_GAP = 3;
constexpr int WORKSPACE_TITLE_HEIGHT = 18;
constexpr int CATEGORY_TITLE_HEIGHT = 18;
constexpr int ROW_HEIGHT = 28;
#else
constexpr int RAIL_WIDTH = 144;
constexpr int WORKSPACE_MARGIN = 8;
constexpr int WORKSPACE_GAP = 6;
constexpr int WORKSPACE_TITLE_HEIGHT = 30;
constexpr int CATEGORY_TITLE_HEIGHT = 36;
constexpr int ROW_HEIGHT = 38;
#endif

constexpr int DRAWER_X = DISPLAY_WIDTH - RAIL_WIDTH;
constexpr int WORKSPACE_HEIGHT = DISPLAY_HEIGHT - UI_CONTENT_Y;
constexpr int LIST_WIDTH = DRAWER_X - WORKSPACE_MARGIN - WORKSPACE_GAP;
constexpr int LIST_VIEWPORT_HEIGHT =
    WORKSPACE_HEIGHT - (WORKSPACE_MARGIN * 2) - WORKSPACE_TITLE_HEIGHT;

extern lv_obj_t *drawerOverlay;
extern lv_obj_t *drawerClip;
extern lv_obj_t *drawerPanel;
extern lv_obj_t *drawerRows[CATEGORY_CAPACITY];
extern lv_obj_t *drawerLabels[CATEGORY_CAPACITY];

extern lv_obj_t *workspace;
extern lv_obj_t *workspaceTitle;
extern lv_obj_t *workspaceViewport;
extern lv_obj_t *workspaceSpacer;
extern lv_obj_t *workspaceRows[ITEM_CAPACITY];
extern lv_obj_t *workspaceLabels[ITEM_CAPACITY];
extern lv_obj_t *workspaceChevrons[ITEM_CAPACITY];
extern lv_obj_t *workspaceCategoryRows[CATEGORY_CAPACITY];
extern lv_obj_t *workspaceCategoryLabels[CATEGORY_CAPACITY];

void begin(
    lv_obj_t *parent,
    lv_event_cb_t shadeInput,
    lv_event_cb_t categoryInput,
    lv_event_cb_t itemInput
);

}  // namespace UiSettingsSplitLayout

#endif
