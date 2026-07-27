#include "CrsfTelemetryDecoder.h"

#include <string.h>

#include "CrsfProtocol.h"
#include "SharedState.h"

namespace {

uint16_t readBe16(const uint8_t *data) {
    return ((uint16_t)data[0] << 8) | data[1];
}

uint32_t readBe24(const uint8_t *data) {
    return
        ((uint32_t)data[0] << 16) |
        ((uint32_t)data[1] << 8) |
        data[2];
}

int16_t readBeI16(const uint8_t *data) {
    return (int16_t)readBe16(data);
}

int32_t readBeI32(const uint8_t *data) {
    return (int32_t)(
        ((uint32_t)data[0] << 24) |
        ((uint32_t)data[1] << 16) |
        ((uint32_t)data[2] << 8) |
        data[3]
    );
}

uint16_t powerIndexToMw(uint8_t index) {
    static constexpr uint16_t POWER_MW[] = {
        0, 10, 25, 100, 500, 1000, 2000, 250, 50
    };
    return index < sizeof(POWER_MW) / sizeof(POWER_MW[0])
        ? POWER_MW[index]
        : 0;
}

}  // namespace

void CrsfTelemetryDecoder_handleFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (payload == nullptr) return;

    if (frameType == CRSF_TYPE_LINK_STATS && payloadLength >= 10) {
        // Preserve the signed RSSI representation verified on this hardware.
        SharedState_updateLinkTelemetry(
            (int8_t)payload[0],
            (int8_t)payload[1],
            payload[2],
            (int8_t)payload[3],
            payload[4],
            payload[5],
            payload[6],
            powerIndexToMw(payload[6]),
            (int8_t)payload[7],
            payload[8],
            (int8_t)payload[9],
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_BATTERY && payloadLength >= 8) {
        SharedState_updateReceiverBatteryTelemetry(
            (uint32_t)readBe16(payload) * 100U,
            (uint32_t)readBe16(payload + 2) * 100U,
            readBe24(payload + 4),
            payload[7],
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_GPS && payloadLength >= 15) {
        const int32_t encodedAltitude = (int32_t)readBe16(payload + 12) - 1000;
        SharedState_updateGpsTelemetry(
            readBeI32(payload),
            readBeI32(payload + 4),
            readBe16(payload + 8),
            readBe16(payload + 10),
            (int16_t)constrain(encodedAltitude, -32768L, 32767L),
            payload[14],
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_VARIO && payloadLength >= 2) {
        SharedState_updateVarioTelemetry(readBeI16(payload), 0);
        return;
    }

    if (frameType == CRSF_TYPE_ATTITUDE && payloadLength >= 6) {
        SharedState_updateAttitudeTelemetry(
            readBeI16(payload),
            readBeI16(payload + 2),
            readBeI16(payload + 4),
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_FLIGHT_MODE && payloadLength > 0) {
        char mode[20];
        const uint8_t count = payloadLength < sizeof(mode) - 1
            ? payloadLength
            : sizeof(mode) - 1;
        memcpy(mode, payload, count);
        mode[count] = '\0';
        SharedState_updateFlightModeTelemetry(mode, 0);
    }
}
