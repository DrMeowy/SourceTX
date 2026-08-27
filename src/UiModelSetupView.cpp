#include "UiModelSetupView.h"

#include <stdint.h>

#include "DisplayConfig.h"
#include "ModelImageCatalog.h"
#include "UiTheme.h"

namespace {

constexpr int LEFT_X = 8;
constexpr int TOP_Y = 8;
constexpr int GAP = 6;
int leftWidth() { return DisplayConfig_isPortrait() ? 142 : 278; }
int rightX() { return LEFT_X + leftWidth() + GAP; }
int rightWidth() { return DisplayConfig_width() - rightX() - 8; }
int viewHeight() { return DisplayConfig_height() - UI_CONTENT_Y; }
int panelHeight() { return viewHeight() - 16; }
constexpr int ROW_COUNT = 7;
constexpr int ROW_HEIGHT = 38;

// Model Image is represented by the dedicated preview button on the right.
// The remaining actions form one continuous divided settings list.
constexpr int ACTIONS[ROW_COUNT] = {0, 1, 2, 4, 5, 6, 7};
const char *const LABELS[ROW_COUNT] = {
    "SELECT MODEL",
    "RENAME",
    "VEHICLE DESCRIPTION",
    "MODEL SETTINGS",
    "ADVANCED CONTROLS",
    "MODEL TEMPLATE",
    "RESET MODEL"
};

lv_obj_t *container = nullptr;
lv_obj_t *listPanel = nullptr;
lv_obj_t *rows[ROW_COUNT] = {nullptr};
lv_obj_t *rowLabels[ROW_COUNT] = {nullptr};
lv_obj_t *dividers[ROW_COUNT - 1] = {nullptr};
lv_obj_t *previewPanel = nullptr;
lv_obj_t *nameLabel = nullptr;
lv_obj_t *statusLabel = nullptr;
lv_obj_t *modelImage = nullptr;
lv_obj_t *descriptionLabel = nullptr;
lv_obj_t *imageButton = nullptr;
lv_obj_t *imageButtonLabel = nullptr;
UiModelSetupView_ActivateFn activateCallback = nullptr;
UiModelSetupView_FocusFn focusCallback = nullptr;
int selectedAction = 0;
int pressedAction = -1;
int visibleRowCount = ROW_COUNT;
bool templateMode = false;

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

void refreshSelection() {
    for (int row = 0; row < ROW_COUNT; row++) {
        const int value = templateMode ? row : ACTIONS[row];
        const bool selected = row < visibleRowCount && value == selectedAction;
        lv_obj_set_style_bg_color(
            rows[row],
            selected ? UiTheme::surfaceSelected() : UiTheme::surface(),
            0
        );
        lv_obj_set_style_text_color(
            rowLabels[row],
            selected ? UiTheme::text() : UiTheme::muted(),
            0
        );
    }
    const bool imageSelected = !templateMode && selectedAction == 3;
    UiTheme::styleButton(imageButton, imageSelected, false);
    lv_obj_set_style_text_color(
        imageButtonLabel,
        imageSelected ? UiTheme::text() : UiTheme::muted(),
        0
    );
}

void focusAction(int action) {
    const int nextAction = templateMode
        ? constrain(action, 0, visibleRowCount - 1)
        : constrain(action, 0, 7);
    if (nextAction == selectedAction) return;
    selectedAction = nextAction;
    refreshSelection();
    if (focusCallback != nullptr) focusCallback(selectedAction);
}

void handleAction(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    const int row = (int)(intptr_t)lv_event_get_user_data(event);
    const int action = row == ROW_COUNT
        ? 3
        : (templateMode ? row : ACTIONS[row]);
    lv_obj_t *target = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (code == LV_EVENT_PRESSED) {
        pressedAction = action;
        focusAction(action);
    } else if (code == LV_EVENT_PRESS_LOST) {
        pressedAction = -1;
    } else if (code == LV_EVENT_RELEASED) {
        const bool activate = pressedAction == action && releaseInside(event, target);
        pressedAction = -1;
        if (activate && activateCallback != nullptr) activateCallback(action);
    }
}

lv_obj_t *makeDivider(lv_obj_t *parent, int y) {
    lv_obj_t *divider = UiTheme::createPanel(parent, UiTheme::border());
    lv_obj_set_pos(divider, 10, y);
    lv_obj_set_size(divider, leftWidth() - 20, 1);
    return divider;
}

void configureRows(
    const char *const labels[],
    int count,
    bool showTemplates
) {
    templateMode = showTemplates;
    visibleRowCount = constrain(count, 1, ROW_COUNT);
    const int listTop =
        (panelHeight() - visibleRowCount * ROW_HEIGHT) / 2;

    for (int row = 0; row < ROW_COUNT; row++) {
        const bool visible = row < visibleRowCount;
        UiTheme::setVisible(rows[row], visible);
        if (visible) {
            lv_obj_set_pos(rows[row], 1, listTop + row * ROW_HEIGHT);
            lv_label_set_text(rowLabels[row], labels[row]);
        }
        if (row > 0) {
            UiTheme::setVisible(dividers[row - 1], visible);
            if (visible) {
                lv_obj_set_pos(
                    dividers[row - 1],
                    10,
                    listTop + row * ROW_HEIGHT
                );
            }
        }
    }

    if (templateMode) {
        lv_obj_remove_flag(imageButton, LV_OBJ_FLAG_CLICKABLE);
        UiTheme::setVisible(imageButton, false);
    } else {
        lv_obj_add_flag(imageButton, LV_OBJ_FLAG_CLICKABLE);
        UiTheme::setVisible(imageButton, true);
    }
}

void updatePreview(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active
) {
    lv_label_set_text(nameLabel, modelName != nullptr ? modelName : "UNNAMED");
    lv_label_set_text_fmt(
        statusLabel,
        active ? "MODEL %02u  /  ACTIVE" : "MODEL %02u",
        modelIndex
    );
    lv_obj_set_style_text_color(
        statusLabel,
        active ? UiTheme::success() : UiTheme::muted(),
        0
    );
    lv_image_set_src(modelImage, ModelImageCatalog_image(imageId));
    lv_obj_align(modelImage, LV_ALIGN_TOP_MID, 0, 56);
    lv_label_set_text(
        descriptionLabel,
        description != nullptr && description[0] != '\0'
            ? description
            : "NO DESCRIPTION"
    );
}

}  // namespace

void UiModelSetupView_begin(lv_obj_t *parent) {
    if (parent == nullptr || container != nullptr) return;

    container = UiTheme::createPanel(parent, UiTheme::background());
    UiTheme::styleScreen(container);
    lv_obj_set_pos(container, 0, UI_CONTENT_Y);
    lv_obj_set_size(container, DisplayConfig_width(), viewHeight());

    listPanel = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(listPanel, LEFT_X, TOP_Y);
    lv_obj_set_size(listPanel, leftWidth(), panelHeight());
    UiTheme::styleCard(listPanel, false);
    lv_obj_set_style_clip_corner(listPanel, true, 0);

    const int listTop = (panelHeight() - ROW_COUNT * ROW_HEIGHT) / 2;
    for (int row = 0; row < ROW_COUNT; row++) {
        rows[row] = UiTheme::createPanel(listPanel, UiTheme::surface());
        lv_obj_set_pos(rows[row], 1, listTop + row * ROW_HEIGHT);
        lv_obj_set_size(rows[row], leftWidth() - 2, ROW_HEIGHT);
        lv_obj_add_flag(rows[row], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(
            rows[row],
            handleAction,
            LV_EVENT_ALL,
            reinterpret_cast<void *>((intptr_t)row)
        );

        rowLabels[row] = lv_label_create(rows[row]);
        lv_obj_set_style_text_font(rowLabels[row], UiTheme::bodyFont(), 0);
        lv_label_set_text(rowLabels[row], LABELS[row]);
        lv_obj_align(rowLabels[row], LV_ALIGN_LEFT_MID, 12, 0);

        if (row > 0) {
            dividers[row - 1] = makeDivider(
                listPanel,
                listTop + row * ROW_HEIGHT
            );
        }
    }

    previewPanel = UiTheme::createPanel(container, UiTheme::surface());
    lv_obj_set_pos(previewPanel, rightX(), TOP_Y);
    lv_obj_set_size(previewPanel, rightWidth(), panelHeight());
    UiTheme::styleCard(previewPanel, false);

    nameLabel = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(nameLabel, UiTheme::titleFont(), 0);
    lv_obj_set_style_text_color(nameLabel, UiTheme::text(), 0);
    lv_obj_set_width(nameLabel, rightWidth() - 20);
    lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(nameLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(nameLabel, LV_ALIGN_TOP_MID, 0, 10);

    statusLabel = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(statusLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(statusLabel, UiTheme::success(), 0);
    lv_obj_align(statusLabel, LV_ALIGN_TOP_MID, 0, 29);

    modelImage = lv_image_create(previewPanel);
    lv_obj_align(modelImage, LV_ALIGN_TOP_MID, 0, 56);

    lv_obj_t *descriptionTitle = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(descriptionTitle, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(descriptionTitle, UiTheme::muted(), 0);
    lv_label_set_text(descriptionTitle, "DESCRIPTION");
    lv_obj_set_pos(descriptionTitle, 12, 140);

    descriptionLabel = lv_label_create(previewPanel);
    lv_obj_set_style_text_font(descriptionLabel, UiTheme::bodyFont(), 0);
    lv_obj_set_style_text_color(descriptionLabel, UiTheme::text(), 0);
    lv_obj_set_size(descriptionLabel, rightWidth() - 24, 36);
    lv_label_set_long_mode(descriptionLabel, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(descriptionLabel, 12, 157);

    imageButton = UiTheme::createPanel(previewPanel, UiTheme::button());
    lv_obj_set_pos(imageButton, 12, panelHeight() - 40);
    lv_obj_set_size(imageButton, rightWidth() - 24, 28);
    UiTheme::styleButton(imageButton, false, false);
    lv_obj_add_flag(imageButton, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        imageButton,
        handleAction,
        LV_EVENT_ALL,
        reinterpret_cast<void *>((intptr_t)ROW_COUNT)
    );

    imageButtonLabel = lv_label_create(imageButton);
    lv_obj_set_style_text_font(imageButtonLabel, UiTheme::bodyFont(), 0);
    lv_label_set_text(imageButtonLabel, "CHANGE IMAGE");
    lv_obj_center(imageButtonLabel);

    UiModelSetupView_hide();
}

void UiModelSetupView_setActivateCallback(
    UiModelSetupView_ActivateFn callback
) {
    activateCallback = callback;
}

void UiModelSetupView_setFocusCallback(UiModelSetupView_FocusFn callback) {
    focusCallback = callback;
}

void UiModelSetupView_show(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    int action
) {
    if (container == nullptr) return;
    configureRows(LABELS, ROW_COUNT, false);
    selectedAction = constrain(action, 0, 7);
    pressedAction = -1;
    updatePreview(modelIndex, modelName, description, imageId, active);
    lv_label_set_text(
        rowLabels[0],
        active ? "SELECTED / LIVE" : "SELECT MODEL"
    );
    refreshSelection();
    UiTheme::setVisible(container, true);
}

void UiModelSetupView_showTemplates(
    uint8_t modelIndex,
    const char *modelName,
    const char *description,
    ModelImageId imageId,
    bool active,
    const char *const templateNames[],
    int templateCount,
    int selectedTemplate
) {
    if (
        container == nullptr || templateNames == nullptr ||
        templateCount <= 0
    ) return;
    configureRows(templateNames, templateCount, true);
    selectedAction = constrain(selectedTemplate, 0, visibleRowCount - 1);
    pressedAction = -1;
    updatePreview(modelIndex, modelName, description, imageId, active);
    refreshSelection();
    UiTheme::setVisible(container, true);
}

void UiModelSetupView_hide() {
    pressedAction = -1;
    UiTheme::setVisible(container, false);
}

void UiModelSetupView_release() {
    if (container != nullptr) lv_obj_delete_async(container);
    container = nullptr;
}
