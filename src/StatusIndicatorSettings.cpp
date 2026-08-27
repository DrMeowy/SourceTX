#include "StatusIndicatorSettings.h"

#include "HardwareGpioMap.h"
#include "SettingsRecordStore.h"

namespace {

constexpr uint32_t MAGIC = 0x53544C44UL;  // 'STLD'
constexpr uint8_t VERSION = 1;
constexpr char NAMESPACE[] = "rctx";
constexpr char KEY[] = "statusLed";

bool validPin(int8_t pin) {
    return pin == -1 || HardwareGpioMap_isSafePeripheralPin(pin);
}

}  // namespace

StatusIndicatorSettings StatusIndicatorSettings_defaults() {
    return StatusIndicatorSettings();
}

void StatusIndicatorSettings_sanitize(StatusIndicatorSettings &settings) {
    if ((int)settings.mode < (int)STATUS_INDICATOR_OFF ||
        (int)settings.mode > (int)STATUS_INDICATOR_RGB_ADDRESSABLE) {
        settings.mode = STATUS_INDICATOR_OFF;
    }
    if (!validPin(settings.monoPin)) settings.monoPin = -1;
    if (!validPin(settings.redPin)) settings.redPin = -1;
    if (!validPin(settings.greenPin)) settings.greenPin = -1;
    if (!validPin(settings.bluePin)) settings.bluePin = -1;
    if (settings.brightnessPercent > 100) settings.brightnessPercent = 60;
    if ((settings.mode == STATUS_INDICATOR_MONO ||
         settings.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) &&
        settings.monoPin < 0) {
        settings.mode = STATUS_INDICATOR_OFF;
    }
    if (settings.mode == STATUS_INDICATOR_RGB_PWM) {
        const bool missing = settings.redPin < 0 || settings.greenPin < 0 ||
            settings.bluePin < 0;
        const bool duplicate = settings.redPin == settings.greenPin ||
            settings.redPin == settings.bluePin ||
            settings.greenPin == settings.bluePin;
        if (missing || duplicate) settings.mode = STATUS_INDICATOR_OFF;
    }
}

bool StatusIndicatorSettings_load(StatusIndicatorSettings &out) {
    if (!SettingsRecordStore_load(
            NAMESPACE, KEY, MAGIC, VERSION, out)) return false;
    StatusIndicatorSettings_sanitize(out);
    return true;
}

bool StatusIndicatorSettings_save(const StatusIndicatorSettings &settings) {
    StatusIndicatorSettings sanitized = settings;
    StatusIndicatorSettings_sanitize(sanitized);
    return SettingsRecordStore_save(
        NAMESPACE, KEY, MAGIC, VERSION, sanitized);
}
