#include "CrsfDeviceMenuView.h"

#include <stdio.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfParameterPolicy.h"
#include "UiManager.h"
#include "UiMenuView.h"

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

bool buildInlineOptions(
    const CrsfParameterSnapshot &parameter,
    char *out,
    size_t outSize,
    int &selectedOption
) {
    if (out == nullptr || outSize == 0) return false;
    out[0] = '\0';
    selectedOption = 0;

    if (parameter.type == CRSF_PARAMETER_TEXT_SELECTION) {
        if (!CrsfDeviceManager_getParameterOptions(
                parameter.id, out, outSize)) return false;
        int optionCount = 1;
        for (size_t index = 0; out[index] != '\0'; index++) {
            if (out[index] == ';') {
                out[index] = '\n';
                optionCount++;
            }
        }
        if (parameter.value < 0 || parameter.value >= optionCount) return false;
        selectedOption = (int)parameter.value;
        return true;
    }

    if (!CrsfParameterPolicy_isEditable(parameter.type) ||
        parameter.maximum < parameter.minimum) return false;
    const int32_t step = parameter.step > 0 ? parameter.step : 1;
    const int64_t span =
        (int64_t)parameter.maximum - (int64_t)parameter.minimum;
    const int64_t optionCount = span / step + 1;
    // Very large numeric ranges remain in the compact advanced-value overlay; constructing hundreds of dropdown
    // entries would waste RAM and be worse to use than +/- adjustment.
    if (optionCount <= 0 || optionCount > 32) return false;

    size_t used = 0;
    for (int64_t option = 0; option < optionCount; option++) {
        const int32_t value = (int32_t)(
            (int64_t)parameter.minimum + option * step);
        char valueText[48];
        formatEditValue(parameter, nullptr, value, valueText, sizeof(valueText));
        const int written = snprintf(
            out + used,
            outSize - used,
            "%s%s",
            option == 0 ? "" : "\n",
            valueText
        );
        if (written < 0 || (size_t)written >= outSize - used) {
            out[0] = '\0';
            return false;
        }
        used += (size_t)written;
    }
    int64_t selected =
        ((int64_t)parameter.value - parameter.minimum) / step;
    if (selected < 0) selected = 0;
    if (selected >= optionCount) selected = optionCount - 1;
    selectedOption = (int)selected;
    return out[0] != '\0';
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
        status.scanning ? "DISCOVERING MODULES" : "TAP MODULE  |  RESCAN"
    );
}

void CrsfDeviceMenuView_showParameters(int selectedIndex, uint8_t folderId) {
    static char labels[CRSF_PARAMETER_CACHE_MAX][58];
    static const char *items[CRSF_PARAMETER_CACHE_MAX];
    static char loadingLabel[32];
    static const char *loadingItems[] = {loadingLabel};
    static char dropdownOptions
        [UI_CRSF_PARAMETER_INLINE_MAX][CRSF_PARAMETER_OPTIONS_MAX];
    UiInlineDropdownSpec dropdowns[UI_CRSF_PARAMETER_INLINE_MAX];

    CrsfDeviceManagerStatus status;
    CrsfDeviceManager_getStatus(status);
    uint8_t rowCount = 0;
    uint8_t dropdownCount = 0;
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
        const int row = rowCount;
        int selectedOption = 0;
        const bool inlineEditable =
            dropdownCount < UI_CRSF_PARAMETER_INLINE_MAX &&
            buildInlineOptions(
                parameter,
                dropdownOptions[dropdownCount],
                sizeof(dropdownOptions[dropdownCount]),
                selectedOption
            );
        if (parameter.type == CRSF_PARAMETER_FOLDER) {
            snprintf(
                labels[rowCount],
                sizeof(labels[rowCount]),
                "%s",
                parameter.name
            );
        } else if (inlineEditable) {
            snprintf(
                labels[rowCount],
                sizeof(labels[rowCount]),
                "%s",
                parameter.name
            );
            dropdowns[dropdownCount] = {
                row,
                dropdownOptions[dropdownCount],
                selectedOption,
                UI_CRSF_PARAMETER_DROPDOWN_BASE +
                    parameter.id * UI_CRSF_PARAMETER_DROPDOWN_STRIDE,
                190
            };
            dropdownCount++;
        } else if (parameter.type == CRSF_PARAMETER_COMMAND) {
            snprintf(
                labels[rowCount],
                sizeof(labels[rowCount]),
                "%.34s  SEND",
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
    UiManager_showMenuListWithDropdowns(
        "ELRS PARAMETERS",
        subtitle,
        rowCount > 0 ? items : loadingItems,
        rowCount > 0 ? rowCount : 1,
        rowCount > 0 ? selectedIndex : 0,
        hasVersion
            ? versionFooter
            : (status.parametersTruncated
            ? "PARAMETER CACHE FULL"
            : (folderId == 0
                ? "SELECT A PARAMETER"
                : "SELECT A PARAMETER")),
        dropdowns,
        dropdownCount
    );
}

void CrsfDeviceMenuView_showFolder(int selectedIndex, uint8_t folderId) {
    if (folderId == 0) return;
    CrsfParameterSnapshot folder;
    if (!CrsfDeviceManager_getParameter(folderId, folder)) return;

    static UiCrsfParameterDialogRow rows[UI_CRSF_DIALOG_MAX_ROWS];
    static char names[UI_CRSF_DIALOG_MAX_ROWS][40];
    static char values[UI_CRSF_DIALOG_MAX_ROWS][40];
    static char options
        [UI_CRSF_DIALOG_MAX_ROWS][CRSF_PARAMETER_OPTIONS_MAX];
    int rowCount = 0;

    for (uint8_t id = 1;
         id <= CRSF_PARAMETER_CACHE_MAX &&
            rowCount < UI_CRSF_DIALOG_MAX_ROWS;
         id++) {
        CrsfParameterSnapshot parameter;
        if (!CrsfDeviceManager_getParameter(id, parameter) ||
            parameter.hidden || parameter.parentId != folderId ||
            !CrsfParameterPolicy_isBrowsable(parameter.type)) continue;

        snprintf(names[rowCount], sizeof(names[rowCount]), "%s", parameter.name);
        values[rowCount][0] = '\0';
        options[rowCount][0] = '\0';
        int selectedOption = 0;
        const bool inlineEditable = buildInlineOptions(
            parameter,
            options[rowCount],
            sizeof(options[rowCount]),
            selectedOption
        );

        if (parameter.type == CRSF_PARAMETER_COMMAND) {
            snprintf(values[rowCount], sizeof(values[rowCount]), "SEND");
        } else if (!inlineEditable &&
            parameter.type != CRSF_PARAMETER_FOLDER) {
            snprintf(
                values[rowCount],
                sizeof(values[rowCount]),
                "%s%.29s",
                parameter.writePending ? "VERIFYING " : "",
                parameter.valueText
            );
        }

        rows[rowCount] = {
            parameter.id,
            names[rowCount],
            values[rowCount],
            inlineEditable ? options[rowCount] : nullptr,
            selectedOption,
            inlineEditable
                ? UI_CRSF_PARAMETER_DROPDOWN_BASE +
                    parameter.id * UI_CRSF_PARAMETER_DROPDOWN_STRIDE
                : 0,
            parameter.type == CRSF_PARAMETER_COMMAND
        };
        rowCount++;
    }

    UiManager_showCrsfFolderDialog(
        folder.name[0] == '\0' ? "ELRS OPTIONS" : folder.name,
        rows,
        rowCount,
        selectedIndex
    );
}

bool CrsfDeviceMenuView_openInlineDropdown(int row) {
    return UiMenuView_openDropdownForItem(row);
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

    UiManager_showCrsfValueDialog(
        parameter.name,
        context,
        valueText,
        editable
    );
}
