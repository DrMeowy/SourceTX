#include "CrsfPacketRateLabel.h"

#include <stdio.h>
#include <string.h>

bool CrsfPacketRateLabel_normalize(
    const char *source,
    char *output,
    size_t outputSize
) {
    if (source == nullptr || source[0] == '\0' ||
        output == nullptr || outputSize == 0) return false;

    snprintf(output, outputSize, "%s", source);
    char *suffix = strchr(output, '(');
    if (suffix != nullptr) *suffix = '\0';
    size_t length = strlen(output);
    while (length > 0 &&
        (output[length - 1] == ' ' || output[length - 1] == '\t')) {
        output[--length] = '\0';
    }
    return output[0] != '\0';
}

void CrsfPacketRateLabel_fromRfMode(
    uint8_t rfMode,
    char *output,
    size_t outputSize
) {
    if (output == nullptr || outputSize == 0) return;
    static const char *const ratesV3[] = {
        "4Hz", "25Hz", "50Hz", "100Hz", "100Hz F",
        "150Hz", "200Hz", "250Hz", "333Hz F", "500Hz",
        "D250", "D500", "F500", "F1000", "D50"
    };

    const char *label = rfMode < sizeof(ratesV3) / sizeof(ratesV3[0])
        ? ratesV3[rfMode]
        : nullptr;
    if (label == nullptr) {
        switch (rfMode) {
            case 20: label = "25Hz"; break;
            case 21: label = "50Hz"; break;
            case 22: label = "100Hz"; break;
            case 23: label = "100Hz F"; break;
            case 24: label = "150Hz"; break;
            case 25: label = "200Hz"; break;
            case 26: label = "200Hz F"; break;
            case 27: label = "250Hz"; break;
            case 28: label = "333Hz F"; break;
            case 29: label = "500Hz"; break;
            case 30: label = "D250"; break;
            case 31: label = "D500"; break;
            case 32: label = "F500"; break;
            case 33: label = "F1000"; break;
            case 34: label = "D250"; break;
            case 35: label = "D500"; break;
            case 36: label = "F1000"; break;
            case 100: label = "100Hz F"; break;
            case 101: label = "150Hz"; break;
            default: break;
        }
    }

    if (label != nullptr) snprintf(output, outputSize, "%s", label);
    else snprintf(output, outputSize, "MODE %u", rfMode);
}
