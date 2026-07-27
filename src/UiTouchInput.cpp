#include "UiTouchInput.h"

#include <lvgl.h>

#include "Debug.h"
#include "DisplayConfig.h"
#include "TouchController.h"

namespace {

lv_indev_t *touchInput = nullptr;
lv_point_t lastPoint = {0, 0};

void readTouch(lv_indev_t *, lv_indev_data_t *data) {
    TouchPoint point;
    if (TouchController_read(point) && point.pressed) {
        lastPoint.x = point.x;
        lastPoint.y = point.y;
        data->point = lastPoint;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->point = lastPoint;
        data->state = LV_INDEV_STATE_RELEASED;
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
    // Close to LVGL's natural momentum, but with a little more braking. The
    // former 25% decay made a swipe feel heavy even when rendering kept up.
    lv_indev_set_scroll_throw(touchInput, 12);
    // LVGL's default input period is tied to its 33 ms refresh period. That is
    // unnecessarily slow for a capacitive panel and can miss a short tap's
    // pressed sample before the release arrives. A 10 ms input timer stays
    // responsive while reducing shared-I2C pressure during heavy redraws.
    lv_timer_t *readTimer = lv_indev_get_read_timer(touchInput);
    if (readTimer != nullptr) {
        lv_timer_set_period(readTimer, 10);
        lv_timer_ready(readTimer);
    }
    DEBUG_PRINTLN("[SYSTEM] LVGL capacitive touch input ready");
    return true;
#endif
}
