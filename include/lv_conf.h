#ifndef LV_CONF_H

#define LV_CONF_H

#define LV_COLOR_DEPTH 16

// RGB565 output with ARGB8888 temporary layers.
#define LV_DRAW_SW_SUPPORT_RGB565 1
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED 0
#define LV_DRAW_SW_SUPPORT_RGB565A8 0
#define LV_DRAW_SW_SUPPORT_RGB888 0
#define LV_DRAW_SW_SUPPORT_XRGB8888 0
#define LV_DRAW_SW_SUPPORT_ARGB8888 1
#define LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED 0
#define LV_DRAW_SW_SUPPORT_L8 0
#define LV_DRAW_SW_SUPPORT_AL88 0
#define LV_DRAW_SW_SUPPORT_A8 0
#define LV_DRAW_SW_SUPPORT_I1 0

#define LV_USE_PERF_MONITOR 0

#define LV_USE_MEM_MONITOR 0

#define LV_USE_LOG 0

#if defined(SOURCETX_BURN_IN_TEST) && SOURCETX_BURN_IN_TEST
#define LV_USE_MONKEY 1
#else
#define LV_USE_MONKEY 0
#endif

#define LV_USE_ASSERT_NULL 1

#define LV_USE_ASSERT_MALLOC 1

#define LV_USE_ASSERT_STYLE 0

#define LV_USE_USER_DATA 1

#define LV_USE_THEME_DEFAULT 1

#define LV_USE_THEME_MONO 0

#define LV_USE_THEME_BASIC 0

#define LV_USE_THEME_SIMPLE 0

#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_36 0

// Keep the enabled widget set explicit. SourceTX builds its buttons and cards
// from base objects; only the widgets below are linked into the firmware.
#define LV_USE_ANIMIMG 0
#define LV_USE_ARC 1
#define LV_USE_ARCLABEL 0
#define LV_USE_BAR 1
#define LV_USE_BUTTON 0
#define LV_USE_BUTTONMATRIX 1
#define LV_USE_CALENDAR 0
#define LV_USE_CANVAS 0
#define LV_USE_CHART 1
#define LV_USE_CHECKBOX 0
#define LV_USE_DROPDOWN 1
#define LV_USE_IMAGE 1
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LABEL 1
#define LV_USE_LED 0
#define LV_USE_LINE 0
#define LV_USE_LIST 0
#define LV_USE_LOTTIE 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_ROLLER 0
#define LV_USE_SCALE 0
#define LV_USE_SLIDER 1
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_SPINNER 1
#define LV_USE_SWITCH 0
#define LV_USE_TABLE 0
#define LV_USE_TABVIEW 0
#define LV_USE_TEXTAREA 0
#define LV_USE_TILEVIEW 0
#define LV_USE_WIN 0

#define LV_USE_FLEX 1
#define LV_USE_GRID 0

// Allocate LVGL's heap in PSRAM.
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (384U * 1024U)
#define LV_MEM_POOL_INCLUDE "LvglMemory.h"
#define LV_MEM_POOL_ALLOC(size) SourceTx_lvglPoolAlloc(size)

#endif
