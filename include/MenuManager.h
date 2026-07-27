#ifndef MENU_MANAGER_H
#define MENU_MANAGER_H

#include <Arduino.h>

// ==========================================================
// MENU MANAGER
//
// Owns:
// - dashboard focus
// - bottom dock selection
// - model select
// - settings page navigation
// - timer state
// ==========================================================

void MenuManager_begin();
void MenuManager_update();

#endif
