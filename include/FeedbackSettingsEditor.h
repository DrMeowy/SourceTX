#ifndef FEEDBACK_SETTINGS_EDITOR_H
#define FEEDBACK_SETTINGS_EDITOR_H

#include "Types.h"

typedef void (*FeedbackSettingsEditor_NavigateFn)(UiScreen destination);
typedef void (*FeedbackSettingsEditor_RedrawFn)();

enum FeedbackSettingsSection : uint8_t {
    FEEDBACK_SECTION_DISPLAY = 0,
    FEEDBACK_SECTION_VIBRATION,
    FEEDBACK_SECTION_SOUND,
    FEEDBACK_SECTION_LED,
    FEEDBACK_SECTION_TIME
};

void FeedbackSettingsEditor_begin(
    FeedbackSettingsEditor_NavigateFn navigate,
    FeedbackSettingsEditor_RedrawFn redraw
);
bool FeedbackSettingsEditor_openFromList(int itemIndex);
void FeedbackSettingsEditor_openSection(FeedbackSettingsSection section);
bool FeedbackSettingsEditor_ownsScreen(UiScreen screen);
void FeedbackSettingsEditor_render(UiScreen screen);
void FeedbackSettingsEditor_handleBack(UiScreen screen);
void FeedbackSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
);
void FeedbackSettingsEditor_handleTouch(UiScreen screen, int itemOrAction);
void FeedbackSettingsEditor_handleFocus(UiScreen screen, int itemIndex);
void FeedbackSettingsEditor_update(UiScreen screen);
int FeedbackSettingsEditor_lastListIndex();

#endif
