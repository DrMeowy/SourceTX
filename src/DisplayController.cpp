#include "DisplayController.h"

#include <Arduino.h>

#include "Config.h"
#include "Debug.h"

namespace {

uint8_t brightnessPercent = 80;
uint8_t timeoutMinutes = 5;
uint32_t lastActivityMs = 0;
bool backlightOn = false;
bool pwmAttached = false;

uint8_t brightnessDuty() {
    return (uint8_t)((uint16_t)brightnessPercent * 255U / 100U);
}

void applyBacklight() {
    const uint8_t duty = backlightOn ? brightnessDuty() : 0;
    if (pwmAttached) ledcWrite(TFT_LED, duty);
    else digitalWrite(TFT_LED, duty == 0 ? LOW : HIGH);
}

bool timeoutIsValid(uint8_t minutes) {
    return minutes == 0 || minutes == 1 || minutes == 2 ||
        minutes == 5 || minutes == 10;
}

}  // namespace

void DisplayController_prepareBoot() {
    pinMode(TFT_LED, OUTPUT);
    digitalWrite(TFT_LED, LOW);
    backlightOn = false;
}

void DisplayController_begin(const TransmitterSettings &settings) {
    brightnessPercent = constrain(
        settings.displayBrightnessPercent,
        20,
        100
    );
    timeoutMinutes = timeoutIsValid(settings.displayTimeoutMinutes)
        ? settings.displayTimeoutMinutes
        : 5;
    pwmAttached = ledcAttach(
        TFT_LED,
        DISPLAY_PWM_FREQUENCY_HZ,
        DISPLAY_PWM_RESOLUTION_BITS
    );
    backlightOn = false;
    lastActivityMs = millis();
    applyBacklight();
    DEBUG_PRINTF(
        "[SYSTEM] Display controller ready: %u%%, timeout %umin\n",
        brightnessPercent,
        timeoutMinutes
    );
}

void DisplayController_configure(const TransmitterSettings &settings) {
    brightnessPercent = constrain(
        settings.displayBrightnessPercent,
        20,
        100
    );
    timeoutMinutes = timeoutIsValid(settings.displayTimeoutMinutes)
        ? settings.displayTimeoutMinutes
        : 5;
    lastActivityMs = millis();
    applyBacklight();
}

void DisplayController_turnOn() {
    backlightOn = true;
    lastActivityMs = millis();
    applyBacklight();
}

void DisplayController_update() {
    if (!backlightOn || timeoutMinutes == 0) return;
    const uint32_t timeoutMs = (uint32_t)timeoutMinutes * 60000UL;
    if (millis() - lastActivityMs >= timeoutMs) {
        backlightOn = false;
        applyBacklight();
    }
}

void DisplayController_keepAwake() {
    lastActivityMs = millis();
    if (!backlightOn) {
        backlightOn = true;
        applyBacklight();
    }
}

bool DisplayController_wakeForInput() {
    const bool wasOff = !backlightOn;
    DisplayController_keepAwake();
    return wasOff;
}

bool DisplayController_isOn() {
    return backlightOn;
}
