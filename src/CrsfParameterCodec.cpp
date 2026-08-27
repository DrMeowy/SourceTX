#include "CrsfParameterCodec.h"

#include <stdio.h>
#include <string.h>
#include <limits.h>

namespace {

constexpr uint8_t PARAMETER_HIDDEN = 0x80U;
constexpr uint8_t PARAMETER_ELRS_HIDDEN = 0x40U;
constexpr uint8_t PARAMETER_TYPE_MASK = 0x3FU;

uint32_t readBe32(const uint8_t *data) {
    return
        ((uint32_t)data[0] << 24) |
        ((uint32_t)data[1] << 16) |
        ((uint32_t)data[2] << 8) |
        data[3];
}

int32_t readSignedBe(const uint8_t *data, uint8_t bytes) {
    if (bytes == 1) return (int8_t)data[0];
    if (bytes == 2) {
        return (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    }
    return (int32_t)readBe32(data);
}

int32_t readUnsignedBe(const uint8_t *data, uint8_t bytes) {
    if (bytes == 1) return data[0];
    if (bytes == 2) return ((uint16_t)data[0] << 8) | data[1];
    const uint32_t value = readBe32(data);
    return value > INT32_MAX ? INT32_MAX : (int32_t)value;
}

const uint8_t *consumeString(
    const uint8_t *cursor,
    const uint8_t *end,
    char *destination,
    size_t destinationSize
) {
    if (cursor >= end) return nullptr;

    size_t length = 0;
    while (cursor + length < end && cursor[length] != 0) length++;
    if (cursor + length >= end) return nullptr;

    if (destination != nullptr && destinationSize > 0) {
        const size_t copyLength =
            length < destinationSize - 1 ? length : destinationSize - 1;
        memcpy(destination, cursor, copyLength);
        destination[copyLength] = '\0';
    }
    return cursor + length + 1;
}

void formatSelection(
    CrsfParameterSnapshot &parameter,
    const char *options
) {
    if (options == nullptr || options[0] == '\0') {
        snprintf(
            parameter.valueText,
            sizeof(parameter.valueText),
            "%ld",
            (long)parameter.value
        );
        return;
    }
    const char *cursor = options;
    int32_t index = 0;
    while (*cursor != '\0') {
        const char *end = strchr(cursor, ';');
        const size_t length = end == nullptr
            ? strlen(cursor)
            : (size_t)(end - cursor);
        if (index == parameter.value) {
            const size_t copyLength = length < sizeof(parameter.valueText) - 1
                ? length
                : sizeof(parameter.valueText) - 1;
            memcpy(parameter.valueText, cursor, copyLength);
            parameter.valueText[copyLength] = '\0';
            return;
        }
        if (end == nullptr) break;
        cursor = end + 1;
        index++;
    }
    snprintf(
        parameter.valueText,
        sizeof(parameter.valueText),
        "%ld",
        (long)parameter.value
    );
}

void formatNumeric(CrsfParameterSnapshot &parameter) {
    if (parameter.type == CRSF_PARAMETER_FLOAT && parameter.decimalPlaces > 0) {
        const uint8_t decimalPlaces = parameter.decimalPlaces > 6
            ? 6
            : parameter.decimalPlaces;
        int64_t divisor = 1;
        for (uint8_t i = 0; i < decimalPlaces; i++) {
            divisor *= 10;
        }
        const int64_t signedValue = parameter.value;
        const int64_t absoluteValue = signedValue < 0
            ? -signedValue
            : signedValue;
        snprintf(
            parameter.valueText,
            sizeof(parameter.valueText),
            "%s%lld.%0*lld%s%.10s",
            parameter.value < 0 ? "-" : "",
            (long long)(absoluteValue / divisor),
            (int)decimalPlaces,
            (long long)(absoluteValue % divisor),
            parameter.unit[0] == '\0' ? "" : " ",
            parameter.unit
        );
        return;
    }

    snprintf(
        parameter.valueText,
        sizeof(parameter.valueText),
        "%ld%s%s",
        (long)parameter.value,
        parameter.unit[0] == '\0' ? "" : " ",
        parameter.unit
    );
}

}  // namespace

bool CrsfParameterCodec_parse(
    uint8_t parameterId,
    const uint8_t *data,
    uint16_t dataLength,
    CrsfParameterSnapshot &out,
    char *selectionOptions,
    size_t selectionOptionsSize
) {
    if (parameterId == 0 || data == nullptr || dataLength < 2) return false;
    if (selectionOptions != nullptr && selectionOptionsSize > 0) {
        selectionOptions[0] = '\0';
    }

    const uint8_t *cursor = data;
    const uint8_t *end = data + dataLength;
    CrsfParameterSnapshot parsed;
    parsed.id = parameterId;
    parsed.parentId = *cursor++;
    const uint8_t rawType = *cursor++;
    parsed.hidden =
        (rawType & (PARAMETER_HIDDEN | PARAMETER_ELRS_HIDDEN)) != 0;
    parsed.type = rawType & PARAMETER_TYPE_MASK;

    cursor = consumeString(cursor, end, parsed.name, sizeof(parsed.name));
    if (cursor == nullptr) return false;

    switch (parsed.type) {
        case CRSF_PARAMETER_TEXT_SELECTION:
            cursor = consumeString(
                cursor,
                end,
                selectionOptions,
                selectionOptionsSize
            );
            if (cursor == nullptr || end - cursor < 4) return false;
            parsed.value = cursor[0];
            parsed.minimum = cursor[1];
            parsed.maximum = cursor[2];
            cursor += 4;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatSelection(parsed, selectionOptions);
            break;

        case CRSF_PARAMETER_UINT8:
            if (end - cursor < 4) return false;
            parsed.value = readUnsignedBe(cursor, 1);
            parsed.minimum = readUnsignedBe(cursor + 1, 1);
            parsed.maximum = readUnsignedBe(cursor + 2, 1);
            cursor += 4;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_INT8:
            if (end - cursor < 4) return false;
            parsed.value = readSignedBe(cursor, 1);
            parsed.minimum = readSignedBe(cursor + 1, 1);
            parsed.maximum = readSignedBe(cursor + 2, 1);
            cursor += 4;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_UINT16:
            if (end - cursor < 8) return false;
            parsed.value = readUnsignedBe(cursor, 2);
            parsed.minimum = readUnsignedBe(cursor + 2, 2);
            parsed.maximum = readUnsignedBe(cursor + 4, 2);
            cursor += 8;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_INT16:
            if (end - cursor < 8) return false;
            parsed.value = readSignedBe(cursor, 2);
            parsed.minimum = readSignedBe(cursor + 2, 2);
            parsed.maximum = readSignedBe(cursor + 4, 2);
            cursor += 8;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_UINT32:
            if (end - cursor < 16) return false;
            parsed.value = readUnsignedBe(cursor, 4);
            parsed.minimum = readUnsignedBe(cursor + 4, 4);
            parsed.maximum = readUnsignedBe(cursor + 8, 4);
            cursor += 16;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_INT32:
            if (end - cursor < 16) return false;
            parsed.value = readSignedBe(cursor, 4);
            parsed.minimum = readSignedBe(cursor + 4, 4);
            parsed.maximum = readSignedBe(cursor + 8, 4);
            cursor += 16;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_FLOAT:
            if (end - cursor < 21) return false;
            parsed.value = readSignedBe(cursor, 4);
            parsed.minimum = readSignedBe(cursor + 4, 4);
            parsed.maximum = readSignedBe(cursor + 8, 4);
            parsed.decimalPlaces = cursor[16];
            parsed.step = readSignedBe(cursor + 17, 4);
            cursor += 21;
            cursor = consumeString(cursor, end, parsed.unit, sizeof(parsed.unit));
            if (cursor == nullptr) return false;
            formatNumeric(parsed);
            break;

        case CRSF_PARAMETER_STRING:
        case CRSF_PARAMETER_INFO:
            cursor = consumeString(
                cursor,
                end,
                parsed.valueText,
                sizeof(parsed.valueText)
            );
            if (cursor == nullptr) return false;
            break;

        case CRSF_PARAMETER_COMMAND:
            if (end - cursor < 2) return false;
            parsed.commandStatus = cursor[0];
            parsed.commandTimeout10Ms = cursor[1];
            cursor += 2;
            cursor = consumeString(
                cursor,
                end,
                parsed.valueText,
                sizeof(parsed.valueText)
            );
            if (cursor == nullptr) return false;
            if (parsed.valueText[0] == '\0') {
                strncpy(parsed.valueText, "READY", sizeof(parsed.valueText) - 1);
            }
            break;

        case CRSF_PARAMETER_FOLDER:
            break;

        case CRSF_PARAMETER_OUT_OF_RANGE:
        default:
            return false;
    }

    parsed.valid = true;
    parsed.step = parsed.step == 0 ? 1 : parsed.step;
    out = parsed;
    return true;
}
