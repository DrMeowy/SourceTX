#include "CrsfTelemetryDecoder.h"

#include <string.h>

#include "CrsfProtocol.h"
#include "SharedState.h"

namespace {

// SourceTX supports receiver battery profiles through 8S. Values above 40 V are therefore not a plausible
// surface-model battery reading and are treated like the receiver's "sensor unavailable" sentinel.
constexpr uint16_t MAX_RECEIVER_BATTERY_RAW_DECI_VOLTS = 400;
constexpr uint8_t CRSF_TYPE_RPM = 0x0C;
constexpr uint8_t CRSF_TYPE_TEMPERATURE = 0x0D;
constexpr uint8_t CRSF_TEMPERATURE_SOURCE_TX = 0xEE;
constexpr uint8_t CRSF_TEMPERATURE_SOURCE_RX = 0xEC;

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

int32_t readBeI24(const uint8_t *data) {
    uint32_t value = readBe24(data);
    if ((value & 0x00800000UL) != 0) value |= 0xFF000000UL;
    return (int32_t)value;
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

void decodeElrsStatus(
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (payload == nullptr) return;

    // CRSF extended frames carry destination and origin before the vendor payload. Keep a small fallback for
    // modules that expose the same status payload without those two bytes.
    const uint8_t *data = payload;
    uint8_t dataLength = payloadLength;
    if (
        payloadLength >= 6 &&
        payload[0] == CRSF_ADDRESS_RADIO_TRANSMITTER &&
        payload[1] == CRSF_ADDRESS_CRSF_TRANSMITTER
    ) {
        data += 2;
        dataLength -= 2;
    }
    if (dataLength < 4) return;

    const uint16_t packetsGood =
        ((uint16_t)data[1] << 8) | data[2];
    char message[32];
    const uint8_t messageLength = dataLength - 4;
    const uint8_t copyLength = messageLength < sizeof(message) - 1
        ? messageLength
        : sizeof(message) - 1;
    if (copyLength > 0) memcpy(message, data + 4, copyLength);
    message[copyLength] = '\0';

    SharedState_updateCrsfModuleStatus(
        data[3],
        data[0],
        packetsGood,
        message,
        0
    );
}

}  // namespace

void CrsfTelemetryDecoder_handleFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (payload == nullptr) return;

    if (frameType == CRSF_TYPE_ELRS_STATUS) {
        decodeElrsStatus(payload, payloadLength);
        return;
    }

    if (frameType == CRSF_TYPE_LINK_STATS && payloadLength >= 10) {
        // Ignore ELRS disconnected-link placeholders with zero uplink LQ.
        if (payload[2] == 0) {
            return;
        }

        // Keep the signed RSSI representation verified on this hardware.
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
        const uint16_t rawVoltage = readBe16(payload);
        const uint16_t rawCurrent = readBe16(payload + 2);
        const uint32_t rawCapacity = readBe24(payload + 4);
        const uint8_t rawRemaining = payload[7];
        // Reject CRSF battery sentinel values before unit conversion.
        const bool voltageValid =
            rawVoltage != 0 &&
            rawVoltage != UINT16_MAX &&
            rawVoltage <= MAX_RECEIVER_BATTERY_RAW_DECI_VOLTS;
        SharedState_updateReceiverBatteryTelemetry(
            voltageValid ? (uint32_t)rawVoltage * 100U : 0U,
            rawCurrent != UINT16_MAX ? (uint32_t)rawCurrent * 100U : 0U,
            rawCapacity != 0xFFFFFFUL ? rawCapacity : 0U,
            rawRemaining <= 100 ? rawRemaining : 0U,
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_GPS && payloadLength >= 15) {
        const int32_t latitude = readBeI32(payload);
        const int32_t longitude = readBeI32(payload + 4);
        // Reject malformed coordinates without disturbing the last good fix.
        // SharedState will age that fix out if no valid frame follows.
        if (latitude < -900000000L || latitude > 900000000L ||
            longitude < -1800000000L || longitude > 1800000000L) {
            return;
        }
        const int32_t encodedAltitude = (int32_t)readBe16(payload + 12) - 1000;
        const uint16_t heading = readBe16(payload + 10);
        SharedState_updateGpsTelemetry(
            latitude,
            longitude,
            readBe16(payload + 8),
            heading >= 36000U ? (uint16_t)(heading % 36000U) : heading,
            (int16_t)constrain(encodedAltitude, -32768L, 32767L),
            payload[14],
            0
        );
        return;
    }

    if (frameType == CRSF_TYPE_RPM && payloadLength >= 4) {
        // The standard frame carries a source ID followed by one or more signed big-endian 24-bit RPM values.
        // SourceTX currently exposes the first motor/propeller value and reports magnitude in the UI.
        const int32_t signedRpm = readBeI24(payload + 1);
        const uint32_t rpm = signedRpm < 0
            ? (uint32_t)(-(int64_t)signedRpm)
            : (uint32_t)signedRpm;
        SharedState_updateRpmTelemetry(rpm, 0);
        return;
    }

    if (frameType == CRSF_TYPE_TEMPERATURE && payloadLength >= 3) {
        // TX/RX device-temperature frames are useful diagnostics but must not drive vehicle thermal protection. For
        // vehicle sources, retain the hottest value in the frame (values are deci-degrees Celsius).
        const uint8_t source = payload[0];
        if (source == CRSF_TEMPERATURE_SOURCE_TX ||
            source == CRSF_TEMPERATURE_SOURCE_RX) return;
        int16_t hottest = readBeI16(payload + 1);
        for (uint8_t offset = 3; offset + 1 < payloadLength; offset += 2) {
            const int16_t value = readBeI16(payload + offset);
            if (value > hottest) hottest = value;
        }
        SharedState_updateTemperatureTelemetry(hottest, 0);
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
