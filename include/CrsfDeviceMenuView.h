#ifndef CRSF_DEVICE_MENU_VIEW_H
#define CRSF_DEVICE_MENU_VIEW_H

#include <Arduino.h>

enum CrsfDeviceMenuEditState : uint8_t {
    CRSF_EDIT_IDLE = 0,
    CRSF_EDIT_VERIFYING,
    CRSF_EDIT_VERIFIED,
    CRSF_EDIT_REJECTED
};

// Each ELRS dropdown action encodes its CRSF parameter id and selected option.
// Keeping this generic avoids module/version-specific parameter-name tables.
static constexpr int UI_CRSF_PARAMETER_DROPDOWN_BASE = 8000;
static constexpr int UI_CRSF_PARAMETER_DROPDOWN_STRIDE = 256;
static constexpr int UI_CRSF_PARAMETER_INLINE_MAX = 12;

void CrsfDeviceMenuView_showDevices(int selectedIndex);
void CrsfDeviceMenuView_showParameters(int selectedIndex, uint8_t folderId);
void CrsfDeviceMenuView_showFolder(int selectedIndex, uint8_t folderId);
void CrsfDeviceMenuView_showEdit(
    uint8_t parameterId,
    int32_t editValue,
    CrsfDeviceMenuEditState state
);
bool CrsfDeviceMenuView_openInlineDropdown(int row);

#endif
