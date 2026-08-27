#ifndef UI_BOOT_SPLASH_RENDERER_H
#define UI_BOOT_SPLASH_RENDERER_H

// Services the splash on core 1 until the main LVGL tree is created.
bool UiBootSplashRenderer_begin();
void UiBootSplashRenderer_finishAndStop();
bool UiBootSplashRenderer_isRunning();

#endif
