#ifndef MENU_TIMER_UI_H
#define MENU_TIMER_UI_H

// Publishes changed timer snapshots to the dashboard. The comparison cache is
// owned here so MenuManager only coordinates navigation and lifecycle.
void MenuTimerUi_update();

#endif
