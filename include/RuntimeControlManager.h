#ifndef RUNTIME_CONTROL_MANAGER_H
#define RUNTIME_CONTROL_MANAGER_H

#include <stdint.h>

struct RuntimeControlNotice {
    uint32_t sequence = 0;
    char title[24] = {0};
    char detail[24] = {0};
    bool active = false;
};

// Core-1 interpreter for transmitter actions from the published input snapshot.
void RuntimeControlManager_begin();
void RuntimeControlManager_update();
void RuntimeControlManager_resetForModel();
RuntimeControlNotice RuntimeControlManager_notice();

#endif
