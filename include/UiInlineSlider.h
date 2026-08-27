#ifndef UI_INLINE_SLIDER_H
#define UI_INLINE_SLIDER_H

// Description for a slider embedded in an ordinary settings row. The emitted
// action is actionBase plus the slider's actual value, not its step index.
struct UiInlineSliderSpec {
    int itemIndex;
    int minimum;
    int maximum;
    int value;
    int step;
    int actionBase;
    int width;
};

#endif
