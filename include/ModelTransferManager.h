#ifndef MODEL_TRANSFER_MANAGER_H
#define MODEL_TRANSFER_MANAGER_H

#include "Types.h"

typedef void (*ModelTransferManager_NavigateFn)(UiScreen destination);
typedef void (*ModelTransferManager_RedrawFn)();

void ModelTransferManager_begin(
    ModelTransferManager_NavigateFn navigate,
    ModelTransferManager_RedrawFn redraw);
bool ModelTransferManager_openFromTransmitterList(int itemIndex);
bool ModelTransferManager_ownsScreen(UiScreen screen);
void ModelTransferManager_render();
void ModelTransferManager_update(UiScreen currentScreen);
void ModelTransferManager_handleBack();
void ModelTransferManager_handleInput(
    bool left, bool right, bool up, bool down, bool mid);
void ModelTransferManager_handleTouch(int action);
void ModelTransferManager_handleFocus(int itemIndex);
// Erases the local model-transfer backup retained outside model storage.
bool ModelTransferManager_clearStoredBackup();

#endif
