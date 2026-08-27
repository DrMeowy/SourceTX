#ifndef UI_SETTINGS_SPLIT_LAYOUT_H
#define UI_SETTINGS_SPLIT_LAYOUT_H

#include <lvgl.h>

#include "DisplayConfig.h"

namespace UiSettingsSplitLayout {

constexpr int CATEGORY_CAPACITY = 5;
constexpr int ITEM_CAPACITY = 32;
// Portrait shows eleven partial/full rows at once.
constexpr int ROW_POOL_SIZE = 12;

#if DISPLAY_CLASS_SMALL
constexpr int LANDSCAPE_RAIL_WIDTH = 54;
constexpr int PORTRAIT_RAIL_WIDTH = 54;
constexpr int WORKSPACE_MARGIN = 4;
constexpr int WORKSPACE_GAP = 3;
constexpr int WORKSPACE_TITLE_HEIGHT = 18;
constexpr int CATEGORY_TITLE_HEIGHT = 18;
constexpr int ROW_HEIGHT = 28;
#else
constexpr int LANDSCAPE_RAIL_WIDTH = 144;
constexpr int PORTRAIT_RAIL_WIDTH = 100;
constexpr int WORKSPACE_MARGIN = 8;
constexpr int WORKSPACE_GAP = 6;
constexpr int WORKSPACE_TITLE_HEIGHT = 30;
constexpr int CATEGORY_TITLE_HEIGHT = 36;
constexpr int ROW_HEIGHT = 38;
#endif

#define RAIL_WIDTH (DisplayConfig_isPortrait() \
    ? PORTRAIT_RAIL_WIDTH : LANDSCAPE_RAIL_WIDTH)
#define DRAWER_X (DisplayConfig_width() - RAIL_WIDTH)
#define WORKSPACE_HEIGHT (DisplayConfig_height() - UI_CONTENT_Y)
#define LIST_WIDTH (DRAWER_X - WORKSPACE_MARGIN - WORKSPACE_GAP)
#define LIST_VIEWPORT_HEIGHT (WORKSPACE_HEIGHT - \
    (WORKSPACE_MARGIN * 2) - WORKSPACE_TITLE_HEIGHT)

extern lv_obj_t *drawerOverlay;
extern lv_obj_t *drawerClip;
extern lv_obj_t *drawerPanel;
extern lv_obj_t *drawerRows[CATEGORY_CAPACITY];
extern lv_obj_t *drawerLabels[CATEGORY_CAPACITY];

extern lv_obj_t *workspace;
extern lv_obj_t *workspaceTitle;
extern lv_obj_t *workspaceViewport;
extern lv_obj_t *workspaceSpacer;
extern lv_obj_t *workspaceRows[ROW_POOL_SIZE];
extern lv_obj_t *workspaceLabels[ROW_POOL_SIZE];
extern lv_obj_t *workspaceStars[ROW_POOL_SIZE];
extern lv_obj_t *workspaceChevrons[ROW_POOL_SIZE];
extern lv_obj_t *workspaceCategoryRows[CATEGORY_CAPACITY];
extern lv_obj_t *workspaceCategoryLabels[CATEGORY_CAPACITY];

void begin(
    lv_obj_t *parent,
    lv_event_cb_t shadeInput,
    lv_event_cb_t categoryInput,
    lv_event_cb_t itemInput
);
void release();

}  // namespace UiSettingsSplitLayout

#endif
