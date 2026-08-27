#ifndef UI_INLINE_DROPDOWN_H
#define UI_INLINE_DROPDOWN_H

// Inline dropdown; emits actionBase plus the selected option index.
struct UiInlineDropdownSpec {
    int itemIndex;
    const char *options;
    int selectedOption;
    int actionBase;
    int width;
    // Optional absolute X coordinate inside the settings viewport. This lets
    // compact compound rows (date and time) host multiple dropdowns.
    int x = -1;
};

#endif
