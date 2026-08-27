#include "UiTouchInput.h"

#include <lvgl.h>

#include "Debug.h"
#include "Backlight.h"
#include "DisplayConfig.h"
#include "InactivityMonitor.h"
#include "TouchController.h"

namespace {

lv_indev_t *touchInput = nullptr;
lv_point_t lastPoint = {0, 0};
bool touchWasPressed = false;
bool suppressUntilRelease = false;

void readTouch(lv_indev_t *, lv_indev_data_t *data) {
    TouchPoint point;
    const bool readOk = TouchController_read(point);
    if (readOk && point.pressed) {
        lastPoint.x = point.x;
        lastPoint.y = point.y;
        data->point = lastPoint;
        if (!touchWasPressed) {
            touchWasPressed = true;
            InactivityMonitor_noteActivity();
            // Consume the wake gesture through release.
            suppressUntilRelease = Backlight_wakeForInput();
        }
        data->state = suppressUntilRelease
            ? LV_INDEV_STATE_RELEASED
            : LV_INDEV_STATE_PRESSED;
    } else {
        data->point = lastPoint;
        data->state = LV_INDEV_STATE_RELEASED;
        // Do not end a wake-only gesture on an I2C read failure. Waiting for a confirmed controller release
        // prevents a transient bus miss from exposing the tail of that gesture to LVGL as a new press.
        if (readOk) {
            touchWasPressed = false;
            suppressUntilRelease = false;
        }
    }
}

}  // namespace

bool UiTouchInput_begin() {
#if !DISPLAY_HAS_TOUCH
    return false;
#else
    if (touchInput != nullptr) return true;
    if (!TouchController_isReady()) {
        DEBUG_PRINTLN("[WARN] LVGL touch input disabled: controller unavailable");
        return false;
    }

    touchInput = lv_indev_create();
    if (touchInput == nullptr) {
        DEBUG_PRINTLN("[WARN] LVGL touch input allocation failed");
        return false;
    }
    lv_indev_set_type(touchInput, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touchInput, readTouch);
    // Engage a drag promptly, then stop momentum cleanly instead of letting a
    // short swipe coast slowly through the settings list.
    lv_indev_set_scroll_limit(touchInput, 7);
    // Retain a short, natural inertial glide but brake fast throws before they
    // generate a long series of expensive full-width list redraws.
    lv_indev_set_scroll_throw(touchInput, 22);
    // LVGL's default input period is tied to its 33 ms refresh period. That is unnecessarily slow for a
    // capacitive panel and can miss a short tap's pressed sample before the release arrives.
    lv_timer_t *readTimer = lv_indev_get_read_timer(touchInput);
    if (readTimer != nullptr) {
        lv_timer_set_period(readTimer, 10);
        lv_timer_ready(readTimer);
    }
    DEBUG_PRINTLN("[SYSTEM] LVGL capacitive touch input ready");
    return true;
#endif
}
