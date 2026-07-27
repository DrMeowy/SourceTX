#ifndef CRSF_DEVICE_MENU_VIEW_H
#define CRSF_DEVICE_MENU_VIEW_H

#include <Arduino.h>

enum CrsfDeviceMenuEditState : uint8_t {
    CRSF_EDIT_IDLE = 0,
    CRSF_EDIT_VERIFYING,
    CRSF_EDIT_VERIFIED,
    CRSF_EDIT_REJECTED
};

void CrsfDeviceMenuView_showDevices(int selectedIndex);
void CrsfDeviceMenuView_showParameters(int selectedIndex, uint8_t folderId);
void CrsfDeviceMenuView_showEdit(
    uint8_t parameterId,
    int32_t editValue,
    CrsfDeviceMenuEditState state
);

#endif
