#include "UiModelGarageView.h"

#include <stdint.h>

#include "Config.h"
#include "DisplayConfig.h"
#include "ModelImageCatalog.h"
#include "UiGlobalActions.h"
#include "UiTheme.h"
#include "UiStarIcon.h"

namespace {

constexpr int MODEL_ROW_COUNT = MODEL_COUNT_MAX;
constexpr int MARGIN = 8;
constexpr int GAP = 6;
constexpr int PANEL_Y = 6;
int panelHeight() {
    return DisplayConfig_contentHeight() - PANEL_Y - 10;
}
int leftWidth() { return DisplayConfig_isPortrait() ? 138 : 260; }
int rightX() { return MARGIN + leftWidth() + GAP; }
int rightWidth() { return DisplayConfig_width() - rightX() - MARGIN; }
constexpr int MODEL_ROW_HEIGHT = 34;

int previewImageY() { return DisplayConfig_isPortrait() ? 49 : 47; }
int arrowWidth() { return DisplayConfig_isPortrait() ? 28 : 40; }

lv_obj_t *container = nullptr;
lv_obj_t *listPanel = nullptr;
lv_obj_t *listViewport = nullptr;
lv_obj_t *modelRows[MODEL_ROW_COUNT] = {nullptr};
lv_obj_t *modelLabels[MODEL_ROW_COUNT] = {nullptr};
lv_obj_t *activeModelStar = nullptr;
lv_obj_t *modelDividers[MODEL_ROW_COUNT] = {nullptr};

lv_obj_t *previewPanel = nullptr;
lv_obj_t *previewName = nullptr;
lv_obj_t *renameButton = nullptr;
lv_obj_t *modelImage = nullptr;
lv_obj_t *previousImageButton = nullptr;
lv_obj_t *nextImageButton = nullptr;
lv_obj_t *descriptionTitle = nullptr;
lv_obj_t *descriptionLabel = nullptr;
lv_obj_t *descriptionButton = nullptr;

UiModelGarageView_ActivateFn activateCallback = nullptr;
UiModelGarageView_FocusFn focusCallback = nullptr;
int selectedModel = 0;
int activeModel = 0;
int populatedModels = 0;
int pressedItem = -1;
int pressedOriginalModel = -1;
bool pressScrolled = false;

bool releaseInside(lv_event_t *event, lv_obj_t *object) {
    if (event == nullptr || object == nullptr) return false;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return false;
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(object, &area);
    return point.x >= area.x1 && point.x <= area.x2 &&
        point.y >= area.y1 && point.y <= area.y2;
}

void refreshModelStyles() {
    for (int index = 0; index < populatedModels; index++) {
        const bool active = index == activeModel;
        const bool focused = index == selectedModel;
        lv_obj_set_style_bg_color(
            modelRows[index],
            active ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        // Borders on rows are clipped by the scrolling panel and used to
        // leave a partial accent outline.  Fill plus the star carries state.
        lv_obj_set_style_border_width(modelRows[index], 0, 0);
        lv_obj_set_style_text_color(
            modelLabels[index],
            active ? UiTheme::text() : (focused ? UiTheme::text() : UiTheme::muted()),
            0
        );
    }
    if (activeModelStar != nullptr) {
        lv_obj_set_style_image_recolor(activeModelStar, UiTheme::success(), 0);
        lv_obj_set_style_image_recolor_opa(activeModelStar, LV_OPA_COVER, 0);
    }
}

void handleModelRow(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int index = (int)(intptr_t)lv_event_get_user_data(event);
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == nullptr) return;

    if (code == LV_EVENT_PRESSED) {
        pressedItem = index;
        pressedOriginalModel = selectedModel;
        pressScrolled = false;
        selectedModel = index;
        refreshModelStyles();
    } else if (code == LV_EVENT_PRESSING) {
        if (lv_indev_get_scroll_obj(indev) != nullptr) pressScrolled = true;
    } else if (code == LV_EVENT_PRESS_LOST) {
        if (pressedOriginalModel >= 0) selectedModel = pressedOriginalModel;
        pressedItem = -1;
        pressedOriginalModel = -1;
        pressScrolled = false;
        refreshModelStyles();
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedItem == index && !pressScrolled &&
            lv_indev_get_scroll_obj(indev) == nullptr &&
            releaseInside(event, modelRows[index]);
        if (!activate && pressedOriginalModel >= 0) {
            selectedModel = pressedOriginalModel;
        }
        pressedItem = -1;
        pressedOriginalModel = -1;
        pressScrolled = false;
        refreshModelStyles();
        if (activate) {
            if (focusCallback != nullptr) focusCallback(index);
            if (activateCallback != nullptr) activateCallback(index);
        }
    }
}

void styleTransparentControl(lv_obj_t *object, bool pressed) {
    if (object == nullptr) return;
    lv_obj_set_style_bg_color(object, UiTheme::accent(), 0);
    lv_obj_set_style_bg_opa(object, pressed ? LV_OPA_30 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(object, 0, 0);
    lv_obj_set_style_radius(object, 6, 0);
    lv_obj_set_style_text_color(object, UiTheme::text(), 0);
}

void handlePreviewAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (code == LV_EVENT_PRESSED) {
        pressedItem = action;
        styleTransparentControl(target, true);
    } else if (code == LV_EVENT_PRESS_LOST) {
        pressedItem = -1;
        styleTransparentControl(target, false);
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedItem == action && releaseInside(event, target);
        pressedItem = -1;
        styleTransparentControl(target, false);
        if (activate && activateCallback != nullptr) activateCallback(action);
    }
}

lv_obj_t *makeDivider(lv_obj_t *parent) {
    lv_obj_t *divider = UiTheme::createPanel(parent, UiTheme::border());
    lv_obj_set_size(divider, leftWidth() - 22, 1);
    return divider;
}

void layoutList() {
    int y = 0;
    for (int index = 0; index < MODEL_ROW_COUNT; index++) {
        const bool populated = index < populatedModels;
        UiTheme::setVisible(modelRows[index], populated);
        UiTheme::setVisible(modelDividers[index], populated);
        if (!populated) continue;

        lv_obj_set_pos(modelRows[index], 1, y);
        lv_obj_set_pos(modelDividers[index], 10, y + MODEL_ROW_HEIGHT - 1);
        y += MODEL_ROW_HEIGHT;
    }
    const bool showStar = populatedModels > 0 && activeModel >= 0 &&
        activeModel < populatedModels;
    UiTheme::setVisible(activeModelStar, showStar);
    if (showStar) {
        lv_obj_set_pos(
            activeModelStar,
            leftWidth() - (DisplayConfig_isPortrait() ? 24 : 30),
            activeModel * MODEL_ROW_HEIGHT + 11
        );
        lv_obj_move_foreground(activeModelStar);
    }
    lv_obj_set_height(listViewport,
        y > panelHeight() - 2 ? y : panelHeight() - 2);
}

void ensureSelectedVisible() {
    if (listPanel == nullptr || populatedModels <= 0) return;
    const int top = selectedModel * MODEL_ROW_HEIGHT;
    const int bottom = top + MODEL_ROW_HEIGHT;
    int scrollY = lv_obj_get_scroll_y(listPanel);
    if (scrollY < 0) scrollY = 0;
    if (top < scrollY) lv_obj_scroll_to_y(listPanel, top, LV_ANIM_OFF);
    else if (bottom > scrollY + panelHeight()) {
        lv_obj_scroll_to_y(listPanel, bottom - panelHeight(), LV_ANIM_OFF);
    }
}

lv_obj_t *createArrowButton(lv_obj_t *parent, int x, int action, const char *text) {
    const bool portrait = DisplayConfig_isPortrait();
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(button, x, 61);
    lv_obj_set_size(button, arrowWidth(), portrait ? 48 : 56);
    styleTransparentControl(button, false);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        handlePreviewAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(
        label,
        DISPLAY_CLASS_SMALL ? UiTheme::titleFont() : &lv_font_montserrat_20,
        0
    );
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

lv_obj_t *createEditButton(lv_obj_t *parent, int y, int action) {
    lv_obj_t *button = UiTheme::createPanel(parent, UiTheme::surface());
    lv_obj_set_pos(button, rightWidth() - 39, y);
    lv_obj_set_size(button, 31, 31);
    styleTransparentControl(button, false);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        button,
        handlePreviewAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)action)
    );
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(label, UiTheme::text(), 0);
    lv_label_set_text(label, LV_SYMBOL_EDIT);
    lv_obj_center(label);
    return button;
}

}  // namespace

void UiModelGarageView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;
    const bool portrait = DisplayConfig_isPortrait();

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(),
        DisplayConfig_contentHeight());

    listPanel = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(listPanel, MARGIN, PANEL_Y);
    lv_obj_set_size(listPanel, leftWidth(), panelHeight());
    UiTheme::styleCard(listPanel, false);
    lv_obj_set_style_clip_corner(listPanel, true, 0);
    lv_obj_add_flag(listPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(listPanel, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_clear_flag(listPanel, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(listPanel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(listPanel, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(listPanel, 0, 0);

    listViewport = UiTheme::createPanel(listPanel, UiTheme::surface());
    lv_obj_set_pos(listViewport, 0, 0);
    lv_obj_set_size(listViewport, leftWidth() - 2, panelHeight() - 2);
    lv_obj_set_style_bg_opa(listViewport, LV_OPA_TRANSP, 0);

    for (int index = 0; index < MODEL_ROW_COUNT; index++) {
        modelRows[index] = UiTheme::createPanel(listViewport, UiTheme::surface());
        lv_obj_set_size(modelRows[index], leftWidth() - 2, MODEL_ROW_HEIGHT);
        lv_obj_set_style_radius(modelRows[index], 0, 0);
        lv_obj_add_flag(modelRows[index], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            modelRows[index],
            handleModelRow,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)index)
        );

        modelLabels[index] = lv_label_create(modelRows[index]);
        lv_obj_set_style_text_font(modelLabels[index], UiTheme::bodyFont(), 0);
        lv_obj_set_size(
            modelLabels[index],
            leftWidth() - (portrait ? 36 : 48),
            UiTheme::bodyFont()->line_height + 2
        );
        lv_label_set_long_mode(modelLabels[index], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(modelLabels[index], LV_ALIGN_LEFT_MID, portrait ? 8 : 12, 0);

        modelDividers[index] = makeDivider(listViewport);
    }

    activeModelStar = lv_image_create(listViewport);
    lv_image_set_src(activeModelStar, &UI_STAR_ICON);
    lv_obj_clear_flag(activeModelStar, LV_OBJ_FLAG_CLICKABLE);

    previewPanel = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(previewPanel, rightX(), PANEL_Y);
    lv_obj_set_size(previewPanel, rightWidth(), panelHeight());
    UiTheme::styleCard(previewPanel, false);

    previewName = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(previewName, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(previewName, UiTheme::text(), 0);
    lv_obj_set_style_text_outline_stroke_color(previewName, UiTheme::text(), 0);
    lv_obj_set_style_text_outline_stroke_width(previewName, 1, 0);
    lv_obj_set_style_text_outline_stroke_opa(previewName, LV_OPA_70, 0);
    lv_obj_set_pos(previewName, portrait ? 8 : 40, 8);
    lv_obj_set_size(previewName, rightWidth() - (portrait ? 52 : 80), 28);
    lv_label_set_long_mode(previewName, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(previewName, LV_TEXT_ALIGN_CENTER, 0);

    renameButton = createEditButton(
        previewPanel,
        4,
        UI_GLOBAL_ACTION_MODEL_RENAME
    );

    modelImage = lv_image_create(previewPanel);
    lv_obj_align(modelImage, LV_ALIGN_TOP_MID, 0, previewImageY());

    previousImageButton = createArrowButton(
        previewPanel,
        0,
        UI_GLOBAL_ACTION_MODEL_IMAGE_PREVIOUS,
        LV_SYMBOL_LEFT
    );
    nextImageButton = createArrowButton(
        previewPanel,
        rightWidth() - arrowWidth(),
        UI_GLOBAL_ACTION_MODEL_IMAGE_NEXT,
        LV_SYMBOL_RIGHT
    );

    descriptionTitle = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(descriptionTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(descriptionTitle, UiTheme::muted(), 0);
    lv_label_set_text(descriptionTitle, "DESCRIPTION");
    lv_obj_set_pos(descriptionTitle, portrait ? 8 : 40, portrait ? 151 : 136);
    lv_obj_set_size(
        descriptionTitle,
        rightWidth() - (portrait ? 52 : 80),
        UiTheme::bodyFont()->line_height + 2
    );
    lv_label_set_long_mode(descriptionTitle, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(descriptionTitle, LV_TEXT_ALIGN_CENTER, 0);

    descriptionButton = createEditButton(
        previewPanel,
        portrait ? 143 : 128,
        UI_GLOBAL_ACTION_MODEL_DESCRIPTION
    );

    descriptionLabel = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(descriptionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(descriptionLabel, UiTheme::text(), 0);
    lv_obj_set_size(
        descriptionLabel,
        rightWidth() - (portrait ? 16 : 24),
        portrait ? panelHeight() - 184 : 38
    );
    lv_label_set_long_mode(descriptionLabel, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(descriptionLabel, portrait ? 8 : 12, portrait ? 178 : 157);
    lv_obj_set_style_text_align(descriptionLabel, LV_TEXT_ALIGN_CENTER, 0);

    UiModelGarageView_hide();
}

void UiModelGarageView_setActivateCallback(UiModelGarageView_ActivateFn callback) {
    activateCallback = callback;
}

void UiModelGarageView_setFocusCallback(UiModelGarageView_FocusFn callback) {
    focusCallback = callback;
}

void UiModelGarageView_show(
    const char *const labels[],
    int modelCount,
    int selectedIndex,
    int activeIndex,
    const char *description,
    ModelImageId imageId,
    const char *status
) {
    if (container == nullptr) return;
    populatedModels = constrain(modelCount, 0, MODEL_ROW_COUNT);
    selectedModel = constrain(
        selectedIndex,
        0,
        populatedModels > 0 ? populatedModels - 1 : 0
    );
    activeModel = constrain(
        activeIndex,
        0,
        populatedModels > 0 ? populatedModels - 1 : 0
    );
    pressedItem = -1;
    pressedOriginalModel = -1;
    pressScrolled = false;

    for (int index = 0; index < populatedModels; index++) {
        lv_label_set_text(
            modelLabels[index],
            labels != nullptr && labels[index] != nullptr
                ? labels[index]
                : "UNNAMED"
        );
    }

    const char *name = labels != nullptr && selectedModel < populatedModels
        ? labels[selectedModel]
        : "01: UNNAMED";
    lv_label_set_text(previewName, name);
    lv_image_set_src(modelImage, ModelImageCatalog_image(imageId));
    lv_obj_align(modelImage, LV_ALIGN_TOP_MID, 0, previewImageY());
    lv_label_set_text(
        descriptionLabel,
        description != nullptr && description[0] != '\0'
            ? description
            : "NO DESCRIPTION"
    );
    (void)status;

    layoutList();
    refreshModelStyles();
    ensureSelectedVisible();
    UiTheme::setVisible(container, true);
}

void UiModelGarageView_hide() {
    pressedItem = -1;
    pressedOriginalModel = -1;
    pressScrolled = false;
    UiTheme::setVisible(container, false);
}

void UiModelGarageView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
}
