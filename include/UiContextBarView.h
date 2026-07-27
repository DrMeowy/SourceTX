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
    bool pasteAvailable,
    bool deleteAvailable
);
void UiContextBarView_hide();

#endif
