#include "CrsfDeviceMenuView.h"

#include <stdio.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfParameterPolicy.h"
#include "UiManager.h"

namespace {

bool containsVersionNumber(const char *text) {
    if (text == nullptr) return false;
    for (size_t index = 0; text[index] != '\0'; index++) {
        if (
            text[index] >= '0' && text[index] <= '9' &&
            text[index + 1] == '.' &&
            text[index + 2] >= '0' && text[index + 2] <= '9'
        ) {
            size_t cursor = index + 3;
            while (text[cursor] >= '0' && text[cursor] <= '9') cursor++;
            if (
                text[cursor] == '.' &&
                text[cursor + 1] >= '0' && text[cursor + 1] <= '9'
            ) {
                return true;
            }
        }
    }
    return false;
}

bool isVersionLabel(const char *text) {
    if (text == nullptr) return false;
    static const char LABEL[] = "VERSION";
    size_t index = 0;
    while (LABEL[index] != '\0' && text[index] != '\0') {
        char value = text[index];
        if (value >= 'a' && value <= 'z') value -= 'a' - 'A';
        if (value != LABEL[index]) return false;
        index++;
    }
    return LABEL[index] == '\0' && text[index] == '\0';
}

bool formatVersionInfo(
    const CrsfParameterSnapshot &parameter,
    char *out,
    size_t outSize
) {
    if (out == nullptr || outSize == 0) return false;
    out[0] = '\0';
    if (
        parameter.type != CRSF_PARAMETER_INFO &&
        parameter.type != CRSF_PARAMETER_STRING
    ) {
        return false;
    }
    const bool valueHasVersion = containsVersionNumber(parameter.valueText);
    const bool nameHasVersion = containsVersionNumber(parameter.name);
    if (!valueHasVersion && !nameHasVersion) return false;

    const char *version = valueHasVersion
        ? parameter.valueText
        : parameter.name;
    const char *detail = valueHasVersion
        ? parameter.name
        : parameter.valueText;
    if (detail[0] == '\0' || isVersionLabel(detail)) {
        snprintf(out, outSize, "VERSION: %.38s", version);
    } else {
        snprintf(out, outSize, "VERSION: %.30s  %.12s", version, detail);
    }
    return true;
}

const char *readOnlyKind(uint8_t type) {
    switch (type) {
        case CRSF_PARAMETER_FOLDER: return "GROUP";
        case CRSF_PARAMETER_COMMAND: return "COMMAND LOCKED";
        case CRSF_PARAMETER_INFO: return "INFORMATION";
        case CRSF_PARAMETER_STRING: return "READ ONLY";
        default: return "UNSUPPORTED";
    }
}

void selectionText(
    const char *options,
    int32_t value,
    char *out,
    size_t outSize
) {
    if (out == nullptr || outSize == 0) return;
    if (options == nullptr || options[0] == '\0') {
        snprintf(out, outSize, "%ld", (long)value);
        return;
    }
    const char *cursor = options;
    int32_t index = 0;
    while (*cursor != '\0') {
        const char *separator = strchr(cursor, ';');
        const size_t length = separator == nullptr
            ? strlen(cursor)
            : (size_t)(separator - cursor);
        if (index == value) {
            const size_t copyLength = length < outSize - 1
                ? length
                : outSize - 1;
            memcpy(out, cursor, copyLength);
            out[copyLength] = '\0';
            return;
        }
        if (separator == nullptr) break;
        cursor = separator + 1;
        index++;
    }
    snprintf(out, outSize, "%ld", (long)value);
}

void formatEditValue(
    const CrsfParameterSnapshot &parameter,
    const char *selectionOptions,
    int32_t value,
    char *out,
    size_t outSize
) {
    if (parameter.type == CRSF_PARAMETER_TEXT_SELECTION) {
        selectionText(selectionOptions, value, out, outSize);
        return;
    }

    if (parameter.type == CRSF_PARAMETER_FLOAT && parameter.decimalPlaces > 0) {
        const uint8_t decimalPlaces = parameter.decimalPlaces > 6
            ? 6
            : parameter.decimalPlaces;
        int64_t divisor = 1;
        for (uint8_t i = 0; i < decimalPlaces; i++) {
            divisor *= 10;
        }
        const int64_t signedValue = value;
        const int64_t absoluteValue = signedValue < 0
            ? -signedValue
            : signedValue;
        snprintf(
            out,
            outSize,
            "%s%lld.%0*lld%s%.10s",
            value < 0 ? "-" : "",
            (long long)(absoluteValue / divisor),
            (int)decimalPlaces,
            (long long)(absoluteValue % divisor),
            parameter.unit[0] == '\0' ? "" : " ",
            parameter.unit
        );
        return;
    }

    snprintf(
        out,
        outSize,
        "%ld%s%s",
        (long)value,
        parameter.unit[0] == '\0' ? "" : " ",
        parameter.unit
    );
}

}  // namespace

void CrsfDeviceMenuView_showDevices(int selectedIndex) {
    static char labels[CRSF_DEVICE_CACHE_MAX][48];
    static const char *items[CRSF_DEVICE_CACHE_MAX];
    static char emptyLabel[32];
    static const char *emptyItems[] = {emptyLabel};

    CrsfDeviceManagerStatus status;
    CrsfDeviceManager_getStatus(status);
    uint8_t rowCount = 0;
    for (uint8_t slot = 0; slot < CRSF_DEVICE_CACHE_MAX; slot++) {
        CrsfDeviceSnapshot device;
        if (!CrsfDeviceManager_getDevice(slot, device)) continue;
        snprintf(
            labels[rowCount],
            sizeof(labels[rowCount]),
            "%s",
            device.name[0] == '\0' ? "CRSF DEVICE" : device.name
        );
        items[rowCount] = labels[rowCount];
        rowCount++;
    }

    if (rowCount == 0) {
        snprintf(
            emptyLabel,
            sizeof(emptyLabel),
            "%s",
            status.scanning ? "SCANNING CRSF BUS..." : "NO DEVICE - RESCAN"
        );
    }

    char subtitle[24];
    if (status.scanning) {
        snprintf(subtitle, sizeof(subtitle), "DISCOVERING");
    } else {
        snprintf(subtitle, sizeof(subtitle), "%u FOUND", status.deviceCount);
    }

    UiManager_showMenuList(
        "ELRS MODULES",
        subtitle,
        rowCount > 0 ? items : emptyItems,
        rowCount > 0 ? rowCount : 1,
        rowCount > 0 ? selectedIndex : 0,
        status.scanning ? "WAIT  |  LEFT BACK" : "MID OPEN  |  RIGHT RESCAN"
    );
}

void CrsfDeviceMenuView_showParameters(int selectedIndex, uint8_t folderId) {
    static char labels[CRSF_PARAMETER_CACHE_MAX][58];
    static const char *items[CRSF_PARAMETER_CACHE_MAX];
    static char loadingLabel[32];
    static const char *loadingItems[] = {loadingLabel};

    CrsfDeviceManagerStatus status;
    CrsfDeviceManager_getStatus(status);
    uint8_t rowCount = 0;
    char versionFooter[64] = {0};
    bool hasVersion = false;
    for (uint8_t id = 1; id <= CRSF_PARAMETER_CACHE_MAX; id++) {
        CrsfParameterSnapshot parameter;
        if (
            !CrsfDeviceManager_getParameter(id, parameter) ||
            parameter.hidden ||
            parameter.parentId != folderId
        ) {
            continue;
        }
        if (!hasVersion) {
            hasVersion = formatVersionInfo(
                parameter,
                versionFooter,
                sizeof(versionFooter)
            );
        }
        if (!CrsfParameterPolicy_isBrowsable(parameter.type)) continue;
        if (parameter.type == CRSF_PARAMETER_FOLDER) {
            snprintf(
                labels[rowCount],
                sizeof(labels[rowCount]),
                "[GROUP] %s",
                parameter.name
            );
        } else {
            snprintf(
                labels[rowCount],
                sizeof(labels[rowCount]),
                "%.20s  %s%.22s",
                parameter.name,
                parameter.writePending ? "VERIFYING " : "",
                parameter.valueText
            );
        }
        items[rowCount] = labels[rowCount];
        rowCount++;
    }

    if (rowCount == 0) {
        snprintf(
            loadingLabel,
            sizeof(loadingLabel),
            "%s",
            status.loadingParameters ? "LOADING PARAMETERS..." : "NO PARAMETERS"
        );
    }

    char subtitle[24];
    if (folderId != 0) {
        CrsfParameterSnapshot folder;
        if (CrsfDeviceManager_getParameter(folderId, folder)) {
            snprintf(subtitle, sizeof(subtitle), "%.20s", folder.name);
        } else {
            snprintf(subtitle, sizeof(subtitle), "FOLDER %u", folderId);
        }
    } else {
        snprintf(
            subtitle,
            sizeof(subtitle),
            "%u/%u%s",
            status.parametersLoaded,
            status.parametersExpected,
            status.loadingParameters ? " LOAD" : ""
        );
    }
    UiManager_showMenuList(
        "ELRS PARAMETERS",
        subtitle,
        rowCount > 0 ? items : loadingItems,
        rowCount > 0 ? rowCount : 1,
        rowCount > 0 ? selectedIndex : 0,
        hasVersion
            ? versionFooter
            : (status.parametersTruncated
            ? "FIRST 48  |  MID OPEN"
            : (folderId == 0
                ? "LEFT MODULES  |  MID OPEN"
                : "LEFT PARENT  |  MID OPEN"))
    );
}

void CrsfDeviceMenuView_showEdit(
    uint8_t parameterId,
    int32_t editValue,
    CrsfDeviceMenuEditState state
) {
    CrsfParameterSnapshot parameter;
    if (!CrsfDeviceManager_getParameter(parameterId, parameter)) {
        UiManager_showPage(
            "ELRS PARAMETERS",
            "#FF6673 PARAMETER UNAVAILABLE#\n#718099 USE BACK TO RETURN#"
        );
        return;
    }

    const bool editable = CrsfParameterPolicy_isEditable(parameter.type);
    char selectionOptions[CRSF_PARAMETER_OPTIONS_MAX];
    selectionOptions[0] = '\0';
    if (parameter.type == CRSF_PARAMETER_TEXT_SELECTION) {
        CrsfDeviceManager_getParameterOptions(
            parameterId,
            selectionOptions,
            sizeof(selectionOptions)
        );
    }
    static char valueText[48];
    formatEditValue(
        parameter,
        selectionOptions,
        editable ? editValue : parameter.value,
        valueText,
        sizeof(valueText)
    );

    const char *context = readOnlyKind(parameter.type);
    if (editable) {
        if (state == CRSF_EDIT_VERIFYING) context = "VERIFYING";
        else if (state == CRSF_EDIT_VERIFIED) context = "VERIFIED";
        else if (state == CRSF_EDIT_REJECTED) context = "NOT ACCEPTED";
        else context = "EDIT VALUE";
    }

    int meter = 0;
    if (editable && parameter.maximum > parameter.minimum) {
        const int64_t numerator =
            (int64_t)(editValue - parameter.minimum) * 200;
        meter = (int)(numerator / (parameter.maximum - parameter.minimum)) - 100;
    }

    UiValueEditorField field = {
        parameter.name,
        valueText,
        meter,
        editable
    };
    const UiValueEditorActions editableActions = {"-", "APPLY", "+"};
    const UiValueEditorActions readOnlyActions = {"", "BACK", ""};
    UiManager_showValueEditor(
        "ELRS PARAMETER",
        context,
        &field,
        1,
        0,
        editable ? editableActions : readOnlyActions
    );
}
