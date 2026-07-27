#ifndef FIRMWARE_UPDATE_MANAGER_H
#define FIRMWARE_UPDATE_MANAGER_H

struct FirmwareUpdateCapabilities {
    bool usbPlatformIo = true;
    bool wifiUpdateCompiled = false;
    bool wireless = false;
    bool dualSlotLayout = false;
    bool rollback = false;
    bool pendingBootValidation = false;
    bool bootValidated = false;
    bool signingKeyProvisioned = false;
};

void FirmwareUpdateManager_begin();
void FirmwareUpdateManager_update();
FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities();

#endif
