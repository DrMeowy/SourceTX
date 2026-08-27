#ifndef TOUCH_CONTROL_MANAGER_H
#define TOUCH_CONTROL_MANAGER_H

#include "Types.h"

void TouchControlManager_begin();
void TouchControlManager_setActiveModel(uint8_t modelIndex);

TouchControlLayout TouchControlManager_layout();
uint8_t TouchControlManager_count();
bool TouchControlManager_add(TouchControlType type);
bool TouchControlManager_addAtOutputChannel(
    TouchControlType type,
    uint8_t outputChannel
);
bool TouchControlManager_canUseOutputChannel(uint8_t outputChannel);
int8_t TouchControlManager_outputChannel(uint8_t controlIndex);
bool TouchControlManager_remove(uint8_t controlIndex);
bool TouchControlManager_clear();
void TouchControlManager_reconcile();
bool TouchControlManager_applyModelDeletion(
    uint8_t deletedIndex,
    uint8_t previousCount,
    uint32_t transactionId
);
bool TouchControlManager_onModelReplaced(uint8_t modelIndex);

void TouchControlManager_setMomentary(uint8_t controlIndex, bool pressed);
void TouchControlManager_releaseMomentary();
void TouchControlManager_toggle2Pos(uint8_t controlIndex);
void TouchControlManager_set3Pos(uint8_t controlIndex, uint8_t position);
uint8_t TouchControlManager_state(uint8_t controlIndex);

int TouchControlManager_rawForInputSlot(uint8_t inputSlot);
const char *TouchControlManager_typeName(TouchControlType type);

#endif
