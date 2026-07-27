#include "CrsfProtocol.h"

#include <string.h>
#include "driver/uart.h"
#include "esp_err.h"

#include "Config.h"
#include "CrsfDeviceManager.h"
#include "CrsfCommandManager.h"
#include "CrsfTelemetryDecoder.h"
#include "CrsfTransportHealth.h"
#include "Debug.h"

static const uart_port_t CRSF_UART_PORT = UART_NUM_1;
static_assert(
    CRSF_CHANNEL_COUNT == 16,
    "CRSF packed channel frames require exactly 16 channels"
);

// ==========================================================
// CRC
// ==========================================================

uint8_t CrsfProtocol_crc8DvbS2(uint8_t crc, uint8_t data) {
    crc ^= data;

    for (int i = 0; i < 8; ++i) {
        if (crc & 0x80) {
            crc = (crc << 1) ^ 0xD5;
        } else {
            crc = crc << 1;
        }
    }

    return crc;
}

// ==========================================================
// UART INIT
// ==========================================================

static bool uartStepSucceeded(const char *step, esp_err_t result) {
    if (result == ESP_OK) {
        return true;
    }

    DEBUG_PRINTF(
        "[CRSF] UART %s failed: %s (%d)\n",
        step,
        esp_err_to_name(result),
        (int)result
    );
    return false;
}

bool CrsfProtocol_begin() {
    CrsfTransportHealth_reset();
    uart_config_t uartConfig;
    memset(&uartConfig, 0, sizeof(uart_config_t));

    uartConfig.baud_rate = CRSF_BAUDRATE;
    uartConfig.data_bits = UART_DATA_8_BITS;
    uartConfig.parity = UART_PARITY_DISABLE;
    uartConfig.stop_bits = UART_STOP_BITS_1;
    uartConfig.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uartConfig.rx_flow_ctrl_thresh = 122;

    // Match the working ArduinoDroid implementation. UART_SCLK_DEFAULT is
    // provided by Arduino 3 / ESP-IDF 5 and lets the S3 UART driver select
    // the correct stable clock source for 400 kbaud.
    uartConfig.source_clk = UART_SCLK_DEFAULT;

    // ESP-IDF 4.4 installs the driver before configuring parameters and
    // explicitly requires uart_set_mode() to run after driver installation.
    // The ArduinoDroid core tolerated the old ordering; this PlatformIO core
    // does not, which can leave the link outside CRSF's 400 kbaud half-duplex
    // configuration.
    if (!uartStepSucceeded(
        "driver install",
        uart_driver_install(
            CRSF_UART_PORT,
            512,
            512,
            0,
            NULL,
            0
        )
    )) {
        return false;
    }

    if (!uartStepSucceeded(
        "parameter config",
        uart_param_config(CRSF_UART_PORT, &uartConfig)
    )) {
        uart_driver_delete(CRSF_UART_PORT);
        return false;
    }

    // Half duplex CRSF on one pin
    if (!uartStepSucceeded(
        "pin routing",
        uart_set_pin(
            CRSF_UART_PORT,
            CRSF_PIN,
            CRSF_PIN,
            UART_PIN_NO_CHANGE,
            UART_PIN_NO_CHANGE
        )
    )) {
        uart_driver_delete(CRSF_UART_PORT);
        return false;
    }

    if (!uartStepSucceeded(
        "half-duplex mode",
        uart_set_mode(CRSF_UART_PORT, UART_MODE_RS485_HALF_DUPLEX)
    )) {
        uart_driver_delete(CRSF_UART_PORT);
        return false;
    }

    // ELRS CRSF commonly needs inverted UART on ESP32
    if (!uartStepSucceeded(
        "signal inversion",
        uart_set_line_inverse(
            CRSF_UART_PORT,
            UART_SIGNAL_TXD_INV | UART_SIGNAL_RXD_INV
        )
    )) {
        uart_driver_delete(CRSF_UART_PORT);
        return false;
    }

    uint32_t actualBaud = 0;
    if (!uartStepSucceeded(
        "baud verification",
        uart_get_baudrate(CRSF_UART_PORT, &actualBaud)
    )) {
        uart_driver_delete(CRSF_UART_PORT);
        return false;
    }

    DEBUG_PRINTF(
        "[SYSTEM] CRSF UART ready: GPIO %d, requested %u, actual %u baud\n",
        CRSF_PIN,
        (unsigned)CRSF_BAUDRATE,
        (unsigned)actualBaud
    );

    return true;
}

// ==========================================================
// CHANNEL PACKING
// ==========================================================

void CrsfProtocol_packChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    uint8_t payload[22]
) {
    memset(payload, 0, 22);

    uint32_t bits = 0;
    uint8_t bitsAvailable = 0;
    uint8_t byteIndex = 0;

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        const uint16_t safeChannel = constrain(
            channels[i],
            CRSF_CHANNEL_MIN,
            CRSF_CHANNEL_MAX
        );
        bits |= ((uint32_t)safeChannel & 0x07FF) << bitsAvailable;
        bitsAvailable += 11;

        while (bitsAvailable >= 8) {
            if (byteIndex < 22) {
                payload[byteIndex++] = bits & 0xFF;
            }

            bits >>= 8;
            bitsAvailable -= 8;
        }
    }
}

// ==========================================================
// FRAME SEND
// ==========================================================

static void sendFrame(uint8_t type, const uint8_t *payload, uint8_t len) {
    if (len > 60 || (len > 0 && payload == nullptr)) return;

    uint8_t frame[64];

    frame[0] = CRSF_SYNC;
    frame[1] = len + 2;
    frame[2] = type;

    memcpy(&frame[3], payload, len);

    uint8_t crc = 0;
    for (int i = 2; i < len + 3; i++) {
        crc = CrsfProtocol_crc8DvbS2(crc, frame[i]);
    }

    frame[len + 3] = crc;

    const int frameLength = len + 4;
    const int bytesQueued = uart_write_bytes(
        CRSF_UART_PORT,
        reinterpret_cast<const char *>(frame),
        frameLength
    );
    CrsfTransportHealth_noteTx(bytesQueued == frameLength);

    // One-time transport diagnostic. A successful UART init only proves the
    // peripheral is configured; this confirms that the CRSF task ran and a
    // complete frame was handed to and shifted out by the UART peripheral.
    static bool firstFrameReported = false;
    if (!firstFrameReported) {
        firstFrameReported = true;
        const esp_err_t txResult = uart_wait_tx_done(
            CRSF_UART_PORT,
            pdMS_TO_TICKS(20)
        );

        DEBUG_PRINTF(
            "[CRSF] First frame: %d/%d bytes queued, TX %s\n",
            bytesQueued,
            frameLength,
            txResult == ESP_OK ? "complete" : esp_err_to_name(txResult)
        );
    }
}

void CrsfProtocol_sendChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT]
) {
    uint8_t payload[22];

    CrsfProtocol_packChannels(channels, payload);
    sendFrame(CRSF_TYPE_RC_CHANNELS, payload, 22);
}

void CrsfProtocol_sendExtendedFrame(
    uint8_t type,
    uint8_t destination,
    uint8_t origin,
    const uint8_t *payload,
    uint8_t payloadLength
) {
    if (payloadLength > 58 || (payloadLength > 0 && payload == nullptr)) {
        return;
    }

    uint8_t extendedPayload[60];
    extendedPayload[0] = destination;
    extendedPayload[1] = origin;
    if (payloadLength > 0) {
        memcpy(extendedPayload + 2, payload, payloadLength);
    }
    sendFrame(type, extendedPayload, payloadLength + 2);
}

// ==========================================================
// RX PARSER
// ==========================================================

void CrsfProtocol_processRxByte(uint8_t b) {
    enum RxState {
        WAIT_SYNC,
        WAIT_LENGTH,
        WAIT_TYPE,
        WAIT_PAYLOAD,
        WAIT_CRC
    };

    static RxState state = WAIT_SYNC;
    static uint8_t length = 0;
    static uint8_t type = 0;
    static uint8_t payload[64];
    static uint8_t payloadIndex = 0;

    switch (state) {
        case WAIT_SYNC:
            if (
                b == 0xC8 ||
                b == 0x00 ||
                b == 0xEA ||
                b == 0xEC ||
                b == 0xEE
            ) {
                state = WAIT_LENGTH;
            }
            break;

        case WAIT_LENGTH:
            if (b > 1 && b <= 62) {
                length = b;
                state = WAIT_TYPE;
            } else {
                CrsfTransportHealth_noteInvalidLength();
                state = WAIT_SYNC;
            }
            break;

        case WAIT_TYPE:
            type = b;
            payloadIndex = 0;

            if (length > 2) {
                state = WAIT_PAYLOAD;
            } else {
                state = WAIT_CRC;
            }
            break;

        case WAIT_PAYLOAD:
            if (payloadIndex >= sizeof(payload)) {
                state = WAIT_SYNC;
                break;
            }

            payload[payloadIndex++] = b;

            if (payloadIndex >= (length - 2)) {
                state = WAIT_CRC;
            }
            break;

        case WAIT_CRC: {
            uint8_t calculatedCrc = CrsfProtocol_crc8DvbS2(0, type);

            for (int i = 0; i < payloadIndex; i++) {
                calculatedCrc = CrsfProtocol_crc8DvbS2(calculatedCrc, payload[i]);
            }

            if (calculatedCrc == b) {
                const bool echoedRadioFrame =
                    type >= CRSF_TYPE_DEVICE_PING &&
                    payloadIndex >= 2 &&
                    payload[1] == CRSF_ADDRESS_RADIO_TRANSMITTER;
                CrsfTransportHealth_noteRxFrame(
                    type != CRSF_TYPE_RC_CHANNELS && !echoedRadioFrame
                );
                CrsfTelemetryDecoder_handleFrame(type, payload, payloadIndex);
                if (
                    type >= CRSF_TYPE_DEVICE_PING &&
                    payloadIndex >= 2
                ) {
                    CrsfDeviceManager_handleExtendedFrame(
                        type,
                        payload,
                        payloadIndex
                    );
                    CrsfCommandManager_handleExtendedFrame(
                        type,
                        payload,
                        payloadIndex
                    );
                }

            } else {
                CrsfTransportHealth_noteCrcError();
            }

            state = WAIT_SYNC;
            break;
        }
    }
}

// ==========================================================
// RX POLL
// ==========================================================

void CrsfProtocol_pollRx() {
    uint8_t rxBuffer[64];
    size_t availableBytes = 0;

    if (
        uart_get_buffered_data_len(CRSF_UART_PORT, &availableBytes) != ESP_OK
    ) {
        CrsfTransportHealth_noteRxReadError();
        return;
    }
    CrsfTransportHealth_noteBufferedBytes(availableBytes);

    if (availableBytes == 0) {
        return;
    }

    size_t toRead = availableBytes;
    if (toRead > sizeof(rxBuffer)) {
        toRead = sizeof(rxBuffer);
    }

    int len = uart_read_bytes(
        CRSF_UART_PORT,
        rxBuffer,
        toRead,
        0
    );

    if (len <= 0) {
        if (len < 0) CrsfTransportHealth_noteRxReadError();
        return;
    }
    CrsfTransportHealth_noteRxBytes((uint32_t)len);

    for (int i = 0; i < len; i++) {
        CrsfProtocol_processRxByte(rxBuffer[i]);
    }
}
