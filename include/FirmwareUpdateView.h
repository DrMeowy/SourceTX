#ifndef FIRMWARE_UPDATE_VIEW_H
#define FIRMWARE_UPDATE_VIEW_H

#include <lvgl.h>

#include "SourceTxUpdater.h"

typedef void (*FirmwareUpdateView_ActivateFn)(int action);

void FirmwareUpdateView_begin(lv_obj_t *parent);
void FirmwareUpdateView_setActivateCallback(
    FirmwareUpdateView_ActivateFn callback
);

void FirmwareUpdateView_showFlow(
    const SourceTxUpdateSnapshot &snapshot,
    int selected
);
void FirmwareUpdateView_showPassword(
    const char *ssid,
    const char *password,
    uint8_t cursor,
    bool revealPassword
);
void FirmwareUpdateView_hide();
void FirmwareUpdateView_release();

#endif
