#ifndef UI_PREFLIGHT_VIEW_H
#define UI_PREFLIGHT_VIEW_H

#include <lvgl.h>

#include "StartupPreflight.h"

static constexpr int UI_PREFLIGHT_ACTION_ENTER = 300;
typedef void (*UiPreflightView_ActivateFn)(int action);

void UiPreflightView_begin(lv_obj_t *parent);
void UiPreflightView_setActivateCallback(UiPreflightView_ActivateFn callback);
void UiPreflightView_show();
void UiPreflightView_hide();
void UiPreflightView_release();
void UiPreflightView_update(const StartupPreflightSnapshot &snapshot);

#endif
