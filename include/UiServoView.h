#ifndef UI_SERVO_VIEW_H
#define UI_SERVO_VIEW_H

#include <lvgl.h>

#include "Types.h"

void UiServoView_begin(lv_obj_t *parent);
void UiServoView_show();
void UiServoView_hide();
bool UiServoView_isVisible();
void UiServoView_update(const ModelConfig &model, const RcChannelState &channels);

#endif
