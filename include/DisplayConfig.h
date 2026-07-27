#ifndef DISPLAY_CONFIG_H
#define DISPLAY_CONFIG_H

// ==========================================================
// DISPLAY ABSTRACTION
// Current display: 3.5 inch ST7796U TFT, 480x320 landscape.
// Capacitive touch: FocalTech FT6x36 family on the shared I2C bus.
// ==========================================================

#define DISPLAY_WIDTH       480
#define DISPLAY_HEIGHT      320
#define DISPLAY_ROTATION    3
#define DISPLAY_HAS_TOUCH   1

// The sensor reports portrait-native coordinates. Rotation 3 maps them to
// landscape by swapping axes and reversing the resulting X coordinate.
#define TOUCH_RAW_WIDTH     320
#define TOUCH_RAW_HEIGHT    480
#define TOUCH_SWAP_XY       1
#define TOUCH_INVERT_X      1
#define TOUCH_INVERT_Y      0

// Small screen mode for compact dashboard/menu layout
#if DISPLAY_WIDTH <= 160
    #define DISPLAY_CLASS_SMALL 1
#else
    #define DISPLAY_CLASS_SMALL 0
#endif

// Shared chrome stays compact enough to preserve useful vertical room while
// providing substantially larger button and text targets on the 3.5" panel.
#if DISPLAY_CLASS_SMALL
    #define UI_HEADER_HEIGHT 18
    #define UI_DOCK_HEIGHT   18
#else
    // Match the dashboard's 36-pixel status bar exactly.
    #define UI_HEADER_HEIGHT 36
    #define UI_DOCK_HEIGHT   40
#endif

#define UI_CONTENT_Y        UI_HEADER_HEIGHT
#define UI_CONTENT_HEIGHT   (DISPLAY_HEIGHT - UI_HEADER_HEIGHT - UI_DOCK_HEIGHT)
#define UI_DOCK_Y           (DISPLAY_HEIGHT - UI_DOCK_HEIGHT)

#endif
