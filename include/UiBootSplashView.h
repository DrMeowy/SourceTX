#ifndef UI_BOOT_SPLASH_VIEW_H
#define UI_BOOT_SPLASH_VIEW_H

#include <lvgl.h>

void UiBootSplashView_begin(lv_obj_t *parent);
void UiBootSplashView_show();
void UiBootSplashView_raise();
void UiBootSplashView_hide();
bool UiBootSplashView_isVisible();
bool UiBootSplashView_animationComplete();
uint16_t UiBootSplashView_animationDurationMs();
void UiBootSplashView_release();

#endif
