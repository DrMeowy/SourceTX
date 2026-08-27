#ifndef UI_CONTEXT_BAR_VIEW_H
#define UI_CONTEXT_BAR_VIEW_H

#include <lvgl.h>

typedef void (*UiContextBarView_ActivateFn)(int action);

void UiContextBarView_begin(lv_obj_t *parent);
void UiContextBarView_setActivateCallback(UiContextBarView_ActivateFn callback);
void UiContextBarView_showSave();
void UiContextBarView_showDone();
void UiContextBarView_showModelSelect(
    bool createAvailable,
    bool copyAvailable,
    bool pasteAvailable,
    bool deleteAvailable
);
void UiContextBarView_showDashboardBuilder(
    bool addAvailable,
    bool removeAvailable,
    bool functionAvailable,
    bool sizeAvailable
);
void UiContextBarView_hide();
void UiContextBarView_release();

#endif
