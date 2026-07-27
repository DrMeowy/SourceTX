#ifndef FIRMWARE_UPDATE_VIEW_H
#define FIRMWARE_UPDATE_VIEW_H

#include "SourceTxUpdater.h"

void FirmwareUpdateView_showHome(int selected);
void FirmwareUpdateView_showFlow(
    const SourceTxUpdateSnapshot &snapshot,
    int selected
);
void FirmwareUpdateView_showPassword(
    const char *ssid,
    const char *password,
    uint8_t cursor
);

#endif
