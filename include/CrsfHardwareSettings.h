#ifndef CRSF_HARDWARE_SETTINGS_H
#define CRSF_HARDWARE_SETTINGS_H

#include <stdint.h>

struct CrsfHardwareSettings {
    int8_t crsfPin = 42;
};

CrsfHardwareSettings CrsfHardwareSettings_defaults();
void CrsfHardwareSettings_sanitize(CrsfHardwareSettings &settings);
bool CrsfHardwareSettings_load(CrsfHardwareSettings &out);
bool CrsfHardwareSettings_save(const CrsfHardwareSettings &settings);

#endif
