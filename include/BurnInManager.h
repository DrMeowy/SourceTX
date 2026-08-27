#ifndef BURN_IN_MANAGER_H
#define BURN_IN_MANAGER_H

#include "Config.h"

#if SOURCETX_BURN_IN_TEST
void BurnInManager_prepareSafety();
void BurnInManager_begin();
void BurnInManager_update();
#else
inline void BurnInManager_prepareSafety() {}
inline void BurnInManager_begin() {}
inline void BurnInManager_update() {}
#endif

#endif
