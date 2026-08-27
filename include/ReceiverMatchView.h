#ifndef RECEIVER_MATCH_VIEW_H
#define RECEIVER_MATCH_VIEW_H

#include <stdint.h>
#include <lvgl.h>

typedef void (*ReceiverMatchView_ActivateFn)(int action);

struct ReceiverMatchViewButton {
    const char *label = nullptr;
    int action = -1;
    bool success = false;
    bool danger = false;
};

void ReceiverMatchView_begin(lv_obj_t *parent);
void ReceiverMatchView_setActivateCallback(
    ReceiverMatchView_ActivateFn callback
);
void ReceiverMatchView_show(
    const char *title,
    const char *message,
    const ReceiverMatchViewButton buttons[],
    uint8_t buttonCount
);
void ReceiverMatchView_hide();
void ReceiverMatchView_release();
bool ReceiverMatchView_isVisible();
void ReceiverMatchView_bringToFront();

#endif
