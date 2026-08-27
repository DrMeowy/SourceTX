#include "CrsfParameterPolicy.h"

#include <ctype.h>
#include <string.h>

#include "CrsfParameterTypes.h"

namespace {

void normalize(const char *input, char *output, size_t outputSize) {
    if (outputSize == 0) return;
    size_t used = 0;
    bool previousSpace = true;
    for (; input != nullptr && *input != '\0' && used + 1 < outputSize; input++) {
        const unsigned char value = (unsigned char)*input;
        if (isalnum(value)) {
            output[used++] = (char)tolower(value);
            previousSpace = false;
        } else if (!previousSpace) {
            output[used++] = ' ';
            previousSpace = true;
        }
    }
    while (used > 0 && output[used - 1] == ' ') used--;
    output[used] = '\0';
}

bool contains(const char *normalized, const char *token) {
    return strstr(normalized, token) != nullptr;
}

}  // namespace

bool CrsfParameterPolicy_isEditable(uint8_t type) {
    return
        type == CRSF_PARAMETER_UINT8 ||
        type == CRSF_PARAMETER_INT8 ||
        type == CRSF_PARAMETER_UINT16 ||
        type == CRSF_PARAMETER_INT16 ||
        type == CRSF_PARAMETER_UINT32 ||
        type == CRSF_PARAMETER_INT32 ||
        type == CRSF_PARAMETER_FLOAT ||
        type == CRSF_PARAMETER_TEXT_SELECTION;
}

bool CrsfParameterPolicy_isBrowsable(uint8_t type) {
    return
        CrsfParameterPolicy_isEditable(type) ||
        type == CRSF_PARAMETER_FOLDER ||
        type == CRSF_PARAMETER_COMMAND;
}

CrsfParameterRisk CrsfParameterPolicy_classify(
    uint8_t type,
    const char *name
) {
    char normalized[48] = {};
    normalize(name, normalized, sizeof(normalized));

    if (contains(normalized, "failsafe") ||
        contains(normalized, "fail safe") ||
        contains(normalized, "model match") ||
        contains(normalized, "modelmatch") ||
        contains(normalized, "receiverid") ||
        contains(normalized, "receiver id")) {
        return CRSF_PARAMETER_RISK_OUTPUT_SAFETY;
    }

    if (contains(normalized, "packet rate") ||
        contains(normalized, "packetrate") ||
        contains(normalized, "telemetry ratio") ||
        contains(normalized, "telemetryratio") ||
        contains(normalized, "telem ratio") ||
        contains(normalized, "telemratio") ||
        contains(normalized, "switch mode") ||
        contains(normalized, "switchmode") ||
        contains(normalized, "link mode") ||
        contains(normalized, "linkmode") ||
        contains(normalized, "tx power") ||
        contains(normalized, "txpower") ||
        contains(normalized, "max power") ||
        contains(normalized, "maxpower") ||
        contains(normalized, "dynamic power") ||
        contains(normalized, "dynamicpower") ||
        contains(normalized, "bind") ||
        contains(normalized, "wifi") ||
        contains(normalized, "wi fi") ||
        contains(normalized, "bluetooth") ||
        contains(normalized, "ble joystick") ||
        contains(normalized, "blejoystick") ||
        contains(normalized, "vtx admin") ||
        contains(normalized, "vtxadmin") ||
        contains(normalized, "bootloader") ||
        contains(normalized, "reboot") ||
        contains(normalized, "factory reset") ||
        contains(normalized, "factoryreset") ||
        contains(normalized, "firmwareupdate") ||
        contains(normalized, "firmware update")) {
        return CRSF_PARAMETER_RISK_LINK_DISRUPTING;
    }

    // Unknown commands require hold confirmation but are not assumed to break the link.
    (void)type;
    return CRSF_PARAMETER_RISK_NORMAL;
}

bool CrsfParameterPolicy_requiresTransportInhibit(
    uint8_t type,
    const char *name
) {
    return CrsfParameterPolicy_classify(type, name) !=
        CRSF_PARAMETER_RISK_NORMAL;
}
