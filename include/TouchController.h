#ifndef TOUCH_CONTROLLER_H
#define TOUCH_CONTROLLER_H

#include <stdint.h>

struct TouchPoint {
    int16_t x = 0;
    int16_t y = 0;
    bool pressed = false;
};

void TouchController_prepareBoot();
bool TouchController_begin();
bool TouchController_isReady();
bool TouchController_read(TouchPoint &point);

#endif
