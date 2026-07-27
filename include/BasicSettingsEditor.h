#ifndef BASIC_SETTINGS_EDITOR_H
#define BASIC_SETTINGS_EDITOR_H

#include <Arduino.h>
#include "Types.h"

// ==========================================================
// BASIC SETTINGS EDITOR
//
// Extracted from MenuManager.cpp (originally Stage 2's addition)
// into its own file, at the point MenuManager.cpp had grown to
// ~1500 lines and the project's own guidance says to avoid
// monolithic files.
//
// Owns everything under the "Basic Settings" menu:
// - Per-channel editors: Reverse, End Points, Trim, combined DR / Expo,
//   Channel Map.
// - The stick calibration wizard.
// - The in-RAM "working copy" of the model being edited, and its
//   commit/discard lifecycle (nothing touches NVS or the live
//   active model until an edit is explicitly confirmed).
//
// This file owns the legacy SCREEN_BASIC_CHANNEL_PICK, all six
// SCREEN_BASIC_EDIT_* screens, and SCREEN_BASIC_CALIBRATION
// (all declared in Types.h, shared with MenuManager.cpp) end to
// end: their rendering AND their input handling both live here,
// not split across two files.
//
// ==========================================================
// INTERFACE CONTRACT WITH MenuManager.cpp
// ==========================================================
//
// MenuManager.cpp calls into this file at these points:
//
// 1. Once from MenuManager_begin(), via BasicSettingsEditor_begin(),
//    passing two small callbacks so this file can change the
//    current screen and trigger a redraw without needing to
//    #include MenuManager.h itself (which would create a circular
//    #include, since MenuManager.cpp needs THIS file's header
//    already). Also call BasicSettingsEditor_setActiveModelIndex()
//    whenever MenuManager.cpp's own activeModelIndex changes (model
//    select, boot), so this file's commit step always saves to the
//    right NVS slot without needing to read a shared global.
//
// 2. showCurrentScreen(): if BasicSettingsEditor_ownsScreen(screen)
//    is true, call BasicSettingsEditor_render(screen) instead of
//    handling it locally.
//
// 3. enterCurrentSelection(), when currentScreen ==
//    SCREEN_SETTINGS_BASIC: call
//    BasicSettingsEditor_handleEnterFromBasicList(selectedIndex) to
//    start an edit flow (the dead-zone editor, or the calibration wizard).
//
// 4. handlePageNavigation(): if BasicSettingsEditor_ownsScreen(
//    currentScreen) is true, call BasicSettingsEditor_handleInput()
//    instead of the generic list-scroll logic. After the call,
//    check BasicSettingsEditor_wasCalibrationJustFinished() --if
//    true, MenuManager.cpp should set its own selectedIndex = 6 (to
//    land back on "Calibration" in the Basic Settings list), since
//    selectedIndex is owned by MenuManager.cpp, not this file.
//
// 5. goBack(): if BasicSettingsEditor_ownsScreen(currentScreen) is
//    true, call BasicSettingsEditor_handleBack(currentScreen)
//    instead of the switch there. Check the returned
//    BasicSettingsEditor_BackResult -- if it's
//    BASIC_SETTINGS_BACK_TO_BASIC_LIST, MenuManager.cpp should set
//    its own selectedIndex = 0 (matching how it already resets
//    selectedIndex when returning to SCREEN_SETTINGS_ROOT from its
//    other settings screens).
// ==========================================================

// ---------------- SHARED ENUMS ----------------
// Moved here from MenuManager.cpp during the split, since both
// this file and (transiently, via BasicSettingsEditor_
// handleEnterFromBasicList's kindForIndex table) the calling code
// need them.

enum BasicEditKind {
    BASIC_EDIT_NONE = 0,
    BASIC_EDIT_REVERSE,
    BASIC_EDIT_ENDPOINTS,
    BASIC_EDIT_TRIM,
    BASIC_EDIT_EXPO,
    BASIC_EDIT_RATE,
    BASIC_EDIT_CHANNEL_MAP
};

enum CalibrationStep {
    CAL_STEP_STEERING_MIN = 0,
    CAL_STEP_STEERING_CENTER,
    CAL_STEP_STEERING_MAX,
    CAL_STEP_THROTTLE_MIN,
    CAL_STEP_THROTTLE_CENTER,
    CAL_STEP_THROTTLE_MAX,
    CAL_STEP_DONE
};

// Result of BasicSettingsEditor_handleBack(), telling
// MenuManager.cpp whether selectedIndex needs resetting (see point
// 5 above).
enum BasicSettingsEditor_BackResult {
    BASIC_SETTINGS_BACK_STAYED_IN_EDITOR,  // editor -> channel pick
    BASIC_SETTINGS_BACK_TO_BASIC_LIST      // channel pick or calibration -> Basic Settings list
};

// ---------------- CALLBACKS ----------------

typedef void (*BasicSettingsEditor_SetScreenFn)(UiScreen screen);
typedef void (*BasicSettingsEditor_RedrawFn)();

// ---------------- LIFECYCLE ----------------

// Must be called once from MenuManager_begin(), before any other
// function in this file is used. Also resets all editor state --
// matches the explicit-reset convention MenuManager_begin() already
// uses for its own state.
void BasicSettingsEditor_begin(
    BasicSettingsEditor_SetScreenFn setScreenFn,
    BasicSettingsEditor_RedrawFn redrawFn
);

// Call whenever MenuManager.cpp's own activeModelIndex changes, so
// this file's commit step always saves to the right NVS slot.
void BasicSettingsEditor_setActiveModelIndex(uint8_t index);

// ---------------- SCREEN OWNERSHIP ----------------

// True if `screen` is one this file owns (the channel picker, per-channel
// editors, the dead-zone editor, or the calibration wizard).
bool BasicSettingsEditor_ownsScreen(UiScreen screen);

// ---------------- RENDERING ----------------

void BasicSettingsEditor_render(UiScreen currentScreen);

// ---------------- ENTRY / INPUT / BACK ----------------

// Called when the person is on SCREEN_SETTINGS_BASIC and presses
// MID/RIGHT. `selectedIndex` is the 0-6 index into the Basic
// Settings list (0=Reverse, 1=End Points, 2=Trims, 3=DR / Expo,
// 4=Channel Map, 5=Dead Zone, 6=Calibration).
void BasicSettingsEditor_handleEnterFromBasicList(int selectedIndex);

// Called whenever currentScreen is one of the screens this file
// owns. Same up/down/left/right/mid semantics as MenuManager.cpp's
// own input handling.
void BasicSettingsEditor_handleInput(
    UiScreen currentScreen,
    bool up,
    bool down,
    bool left,
    bool right,
    bool mid
);

// Touch companion to handleInput. Field indices select rows; value-editor
// action constants perform decrement, save/capture, or increment.
void BasicSettingsEditor_handleTouch(UiScreen currentScreen, int actionOrFieldIndex);
void BasicSettingsEditor_handleFocus(UiScreen currentScreen, int fieldIndex);

// True exactly once, immediately after the calibration wizard
// completes (successfully saved or rejected) as a result of the
// most recent BasicSettingsEditor_handleInput() call. Consumes the
// flag on read -- returns false on every subsequent call until the
// wizard completes again.
bool BasicSettingsEditor_wasCalibrationJustFinished();

// Called whenever currentScreen is one of the screens this file owns and the
// person presses LEFT. Combined channel editors save on exit and return to
// Basic Settings; Reverse retains its compact overview flow.
BasicSettingsEditor_BackResult BasicSettingsEditor_handleBack(UiScreen currentScreen);

#endif
