#ifndef PROFESSIONAL_CONTROLS_EDITOR_H
#define PROFESSIONAL_CONTROLS_EDITOR_H

#include "Types.h"

typedef void (*ProfessionalControlsEditor_NavigateFn)(UiScreen destination);
typedef void (*ProfessionalControlsEditor_RedrawFn)();

void ProfessionalControlsEditor_begin(
    uint8_t modelIndex,
    ProfessionalControlsEditor_NavigateFn navigate,
    ProfessionalControlsEditor_RedrawFn redraw);
void ProfessionalControlsEditor_setActiveModelIndex(uint8_t modelIndex);
bool ProfessionalControlsEditor_openFromAdvancedList(int itemIndex);
int ProfessionalControlsEditor_lastAdvancedIndex();
bool ProfessionalControlsEditor_ownsScreen(UiScreen screen);
void ProfessionalControlsEditor_render(UiScreen screen);
void ProfessionalControlsEditor_handleBack(UiScreen screen);
void ProfessionalControlsEditor_handleInput(
    UiScreen screen, bool left, bool right, bool up, bool down, bool mid);
void ProfessionalControlsEditor_handleTouch(UiScreen screen, int action);
void ProfessionalControlsEditor_handleFocus(UiScreen screen, int itemIndex);

#endif
