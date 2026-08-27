#ifndef SOURCETX_DISPLAY_ORIENTATION_H
#define SOURCETX_DISPLAY_ORIENTATION_H

#include <stdint.h>

enum DisplayOrientation : uint8_t {
    DISPLAY_ORIENTATION_PORTRAIT_RIGHT = 0,
    DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED = 1,
    DISPLAY_ORIENTATION_PORTRAIT_LEFT = 2,
    DISPLAY_ORIENTATION_LANDSCAPE = 3,
    DISPLAY_ORIENTATION_COUNT = 4
};

constexpr DisplayOrientation DISPLAY_ORIENTATION_DEFAULT =
    DISPLAY_ORIENTATION_LANDSCAPE;

constexpr bool DisplayOrientation_isPortrait(DisplayOrientation orientation) {
    return orientation == DISPLAY_ORIENTATION_PORTRAIT_RIGHT ||
        orientation == DISPLAY_ORIENTATION_PORTRAIT_LEFT;
}

constexpr uint16_t DisplayOrientation_width(DisplayOrientation orientation) {
    return DisplayOrientation_isPortrait(orientation) ? 320U : 480U;
}

constexpr uint16_t DisplayOrientation_height(DisplayOrientation orientation) {
    return DisplayOrientation_isPortrait(orientation) ? 480U : 320U;
}

bool DisplayOrientation_begin();
DisplayOrientation DisplayOrientation_current();
DisplayOrientation DisplayOrientation_confirmed();
void DisplayOrientation_applyRuntime(DisplayOrientation orientation);
bool DisplayOrientation_saveConfirmed(DisplayOrientation orientation);
const char *DisplayOrientation_label(DisplayOrientation orientation);

#endif
