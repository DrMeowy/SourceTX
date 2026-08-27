#include "CrsfHardwareSettings.h"

#include "HardwareGpioMap.h"
#include "SettingsRecordStore.h"

namespace {

constexpr uint32_t MAGIC = 0x53544352UL;  // 'STCR'
constexpr uint8_t VERSION = 1;
constexpr char NAMESPACE[] = "rctx";
constexpr char KEY[] = "crsfHw";

static_assert(sizeof(CrsfHardwareSettings) == 1, "crsf hardware schema-1 layout");

bool validPin(int8_t pin) {
    return pin == -1 || HardwareGpioMap_isSafePeripheralPin(pin);
}

}  // namespace

CrsfHardwareSettings CrsfHardwareSettings_defaults() {
    return CrsfHardwareSettings();
}

void CrsfHardwareSettings_sanitize(CrsfHardwareSettings &settings) {
    if (!validPin(settings.crsfPin)) settings.crsfPin = -1;
}

bool CrsfHardwareSettings_load(CrsfHardwareSettings &out) {
    if (!SettingsRecordStore_load(
            NAMESPACE, KEY, MAGIC, VERSION, out)) return false;
    CrsfHardwareSettings_sanitize(out);
    return true;
}

bool CrsfHardwareSettings_save(const CrsfHardwareSettings &settings) {
    CrsfHardwareSettings sanitized = settings;
    CrsfHardwareSettings_sanitize(sanitized);
    return SettingsRecordStore_save(
        NAMESPACE, KEY, MAGIC, VERSION, sanitized);
}
