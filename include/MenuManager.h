#ifndef MENU_MANAGER_H
#define MENU_MANAGER_H

#include <Arduino.h>
#include "Types.h"

// Owns dashboard focus, model selection, settings navigation, and timer state.

void MenuManager_begin();
// Starts splash timing after the first visible frame.
void MenuManager_noteBootSplashVisible();
void MenuManager_update();

// Hardware soak hooks; injection uses the normal UI event path.
UiScreen MenuManager_currentScreen();
void MenuManager_injectTestTouch(int itemOrAction);
void MenuManager_injectTestNavigation(
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);

#endif
