#ifndef TOUCH_CONTROL_MANAGER_H
#define TOUCH_CONTROL_MANAGER_H

#include "Types.h"

void TouchControlManager_begin();
void TouchControlManager_setActiveModel(uint8_t modelIndex);

TouchControlLayout TouchControlManager_layout();
uint8_t TouchControlManager_count();
bool TouchControlManager_add(TouchControlType type);
bool TouchControlManager_addAtInputSlot(
    TouchControlType type,
    uint8_t inputSlot
);
bool TouchControlManager_canUseInputSlot(uint8_t inputSlot);
bool TouchControlManager_remove(uint8_t controlIndex);
bool TouchControlManager_clear();
void TouchControlManager_reconcile();

void TouchControlManager_setMomentary(uint8_t controlIndex, bool pressed);
void TouchControlManager_releaseMomentary();
void TouchControlManager_toggle2Pos(uint8_t controlIndex);
void TouchControlManager_set3Pos(uint8_t controlIndex, uint8_t position);
uint8_t TouchControlManager_state(uint8_t controlIndex);

int TouchControlManager_rawForInputSlot(uint8_t inputSlot);
const char *TouchControlManager_typeName(TouchControlType type);

#endif
