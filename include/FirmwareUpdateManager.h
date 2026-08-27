#ifndef FIRMWARE_UPDATE_MANAGER_H
#define FIRMWARE_UPDATE_MANAGER_H

#include <stdint.h>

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

enum FirmwareUpdateResult : uint8_t {
    FIRMWARE_UPDATE_RESULT_NONE = 0,
    FIRMWARE_UPDATE_RESULT_INSTALLED,
    FIRMWARE_UPDATE_RESULT_ROLLED_BACK
};

struct FirmwareUpdateNotice {
    FirmwareUpdateResult result = FIRMWARE_UPDATE_RESULT_NONE;
    char previousVersion[16] = {0};
    char currentVersion[16] = {0};
};

void FirmwareUpdateManager_begin();
void FirmwareUpdateManager_update();
bool FirmwareUpdateManager_recordPending(const char *targetVersion);
bool FirmwareUpdateManager_cancelPending();
FirmwareUpdateCapabilities FirmwareUpdateManager_capabilities();
FirmwareUpdateNotice FirmwareUpdateManager_notice();

#endif
