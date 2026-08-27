#include "CrsfProtocol.h"

#include <string.h>
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_timer.h"
#include <freertos/queue.h>

#include "Config.h"
#include "CrsfHardwareSettings.h"
#include "CrsfDeviceManager.h"
#include "CrsfCommandManager.h"
#include "CrsfTelemetryDecoder.h"
#include "CrsfTransportHealth.h"
#include "Debug.h"

static const uart_port_t CRSF_UART_PORT = UART_NUM_1;
static constexpr uint32_t FIRST_FRAME_TX_TIMEOUT_MS = 20;
static constexpr size_t CRSF_RX_BUFFER_BYTES = 1024;
static constexpr size_t CRSF_TX_BUFFER_BYTES = 512;
static constexpr uint8_t CRSF_UART_EVENT_QUEUE_LENGTH = 16;
static constexpr size_t CRSF_RX_DRAIN_MAX_BYTES = 256;
static constexpr int64_t CRSF_RX_DRAIN_BUDGET_US = 750;
static QueueHandle_t crsfUartEventQueue = nullptr;

enum RxState : uint8_t {
    WAIT_SYNC,
    WAIT_LENGTH,
    WAIT_TYPE,
    WAIT_PAYLOAD,
    WAIT_CRC
};

static RxState rxState = WAIT_SYNC;
static uint8_t rxLength = 0;
static uint8_t rxType = 0;
static uint8_t rxPayload[64];
static uint8_t rxPayloadIndex = 0;
static_assert(
    CRSF_CHANNEL_COUNT == 16,
    "CRSF packed channel frames require exactly 16 channels"
);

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

// Uart init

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

static void releaseUartDriver() {
    uart_driver_delete(CRSF_UART_PORT);
    crsfUartEventQueue = nullptr;
    CrsfProtocol_resetRxParser();
}

bool CrsfProtocol_begin() {
    CrsfTransportHealth_reset();
    CrsfHardwareSettings hardware = CrsfHardwareSettings_defaults();
    CrsfHardwareSettings_load(hardware);
    if (hardware.crsfPin < 0) {
        DEBUG_PRINTLN("[CRSF] No CRSF GPIO configured");
        return false;
    }
    uart_config_t uartConfig;
    memset(&uartConfig, 0, sizeof(uart_config_t));

    uartConfig.baud_rate = CRSF_BAUDRATE;
    uartConfig.data_bits = UART_DATA_8_BITS;
    uartConfig.parity = UART_PARITY_DISABLE;
    uartConfig.stop_bits = UART_STOP_BITS_1;
    uartConfig.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uartConfig.rx_flow_ctrl_thresh = 122;

    // Let ESP-IDF select the stable UART clock for 400 kbaud.
    uartConfig.source_clk = UART_SCLK_DEFAULT;

    // ESP-IDF requires UART mode configuration after driver installation.
    if (!uartStepSucceeded(
        "driver install",
        uart_driver_install(
            CRSF_UART_PORT,
            CRSF_RX_BUFFER_BYTES,
            CRSF_TX_BUFFER_BYTES,
            CRSF_UART_EVENT_QUEUE_LENGTH,
            &crsfUartEventQueue,
            0
        )
    )) {
        return false;
    }

    if (!uartStepSucceeded(
        "parameter config",
        uart_param_config(CRSF_UART_PORT, &uartConfig)
    )) {
        releaseUartDriver();
        return false;
    }

    // Half duplex CRSF on one pin
    if (!uartStepSucceeded(
        "pin routing",
        uart_set_pin(
            CRSF_UART_PORT,
            hardware.crsfPin,
            hardware.crsfPin,
            UART_PIN_NO_CHANGE,
            UART_PIN_NO_CHANGE
        )
    )) {
        releaseUartDriver();
        return false;
    }

    if (!uartStepSucceeded(
        "half-duplex mode",
        uart_set_mode(CRSF_UART_PORT, UART_MODE_RS485_HALF_DUPLEX)
    )) {
        releaseUartDriver();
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
        releaseUartDriver();
        return false;
    }

    uint32_t actualBaud = 0;
    if (!uartStepSucceeded(
        "baud verification",
        uart_get_baudrate(CRSF_UART_PORT, &actualBaud)
    )) {
        releaseUartDriver();
        return false;
    }

    DEBUG_PRINTF(
        "[SYSTEM] CRSF UART ready: GPIO %d, requested %u, actual %u baud\n",
        hardware.crsfPin,
        (unsigned)CRSF_BAUDRATE,
        (unsigned)actualBaud
    );

    return true;
}

void CrsfProtocol_prepareRuntimeRx() {
    size_t bufferedBytes = 0;
    uart_get_buffered_data_len(CRSF_UART_PORT, &bufferedBytes);
    const esp_err_t result = uart_flush_input(CRSF_UART_PORT);
    if (result != ESP_OK) {
        DEBUG_PRINTF(
            "[CRSF] Startup RX flush failed: %s (%d)\n",
            esp_err_to_name(result),
            (int)result
        );
        return;
    }
    CrsfProtocol_resetRxParser();
    if (crsfUartEventQueue != nullptr) xQueueReset(crsfUartEventQueue);

    // Health begins when the core-0 task starts active discovery. Bytes queued before that ownership boundary
    // are initialization noise; subsequent probe responses and UART errors are runtime diagnostics.
    CrsfTransportHealth_reset();
    if (bufferedBytes > 0) {
        DEBUG_PRINTF(
            "[CRSF] Discarded %u stale startup RX bytes\n",
            (unsigned)bufferedBytes
        );
    }
}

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

    // One-time confirmation that a complete frame reached the UART.
    static bool firstFrameReported = false;
    if (!firstFrameReported) {
        firstFrameReported = true;
        const esp_err_t txResult = uart_wait_tx_done(
            CRSF_UART_PORT,
            pdMS_TO_TICKS(FIRST_FRAME_TX_TIMEOUT_MS)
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

void CrsfProtocol_processRxByte(uint8_t b) {
    switch (rxState) {
        case WAIT_SYNC:
            if (
                b == 0xC8 ||
                b == 0x00 ||
                b == 0xEA ||
                b == 0xEC ||
                b == 0xEE
            ) {
                rxState = WAIT_LENGTH;
            }
            break;

        case WAIT_LENGTH:
            if (b > 1 && b <= 62) {
                rxLength = b;
                rxState = WAIT_TYPE;
            } else {
                CrsfTransportHealth_noteInvalidLength();
                rxState = WAIT_SYNC;
            }
            break;

        case WAIT_TYPE:
            rxType = b;
            rxPayloadIndex = 0;

            if (rxLength > 2) {
                rxState = WAIT_PAYLOAD;
            } else {
                rxState = WAIT_CRC;
            }
            break;

        case WAIT_PAYLOAD:
            if (rxPayloadIndex >= sizeof(rxPayload)) {
                rxState = WAIT_SYNC;
                break;
            }

            rxPayload[rxPayloadIndex++] = b;

            if (rxPayloadIndex >= (rxLength - 2)) {
                rxState = WAIT_CRC;
            }
            break;

        case WAIT_CRC: {
            uint8_t calculatedCrc = CrsfProtocol_crc8DvbS2(0, rxType);

            for (int i = 0; i < rxPayloadIndex; i++) {
                calculatedCrc = CrsfProtocol_crc8DvbS2(
                    calculatedCrc,
                    rxPayload[i]
                );
            }

            if (calculatedCrc == b) {
                const bool echoedRadioFrame =
                    rxType >= CRSF_TYPE_DEVICE_PING &&
                    rxPayloadIndex >= 2 &&
                    rxPayload[1] == CRSF_ADDRESS_RADIO_TRANSMITTER;
                CrsfTransportHealth_noteRxFrame(
                    rxType != CRSF_TYPE_RC_CHANNELS && !echoedRadioFrame
                );
                CrsfTelemetryDecoder_handleFrame(
                    rxType,
                    rxPayload,
                    rxPayloadIndex
                );
                if (
                    rxType >= CRSF_TYPE_DEVICE_PING &&
                    rxPayloadIndex >= 2
                ) {
                    CrsfDeviceManager_handleExtendedFrame(
                        rxType,
                        rxPayload,
                        rxPayloadIndex
                    );
                    CrsfCommandManager_handleExtendedFrame(
                        rxType,
                        rxPayload,
                        rxPayloadIndex
                    );
                }

            } else {
                CrsfTransportHealth_noteCrcError();
            }

            rxState = WAIT_SYNC;
            break;
        }
    }
}

void CrsfProtocol_resetRxParser() {
    rxState = WAIT_SYNC;
    rxLength = 0;
    rxType = 0;
    rxPayloadIndex = 0;
}

static void serviceUartErrors() {
    if (crsfUartEventQueue == nullptr) return;
    uart_event_t event;
    bool recover = false;
    while (xQueueReceive(crsfUartEventQueue, &event, 0) == pdTRUE) {
        if (event.type == UART_FIFO_OVF) {
            CrsfTransportHealth_noteRxFifoOverflow();
            recover = true;
        } else if (event.type == UART_BUFFER_FULL) {
            CrsfTransportHealth_noteRxBufferOverflow();
            recover = true;
        } else if (event.type == UART_FRAME_ERR ||
                   event.type == UART_PARITY_ERR) {
            CrsfTransportHealth_noteRxReadError();
        }
        if (recover) break;
    }
    if (!recover) return;

    const esp_err_t flushResult = uart_flush_input(CRSF_UART_PORT);
    xQueueReset(crsfUartEventQueue);
    CrsfProtocol_resetRxParser();
    if (flushResult == ESP_OK) {
        CrsfTransportHealth_noteRxRecoveryFlush();
    } else {
        CrsfTransportHealth_noteRxReadError();
        DEBUG_PRINTF(
            "[CRSF] RX overflow flush failed: %s (%d)\n",
            esp_err_to_name(flushResult),
            (int)flushResult
        );
    }
}

void CrsfProtocol_pollRx() {
    uint8_t rxBuffer[64];
    serviceUartErrors();
    const int64_t startedUs = esp_timer_get_time();
    size_t drained = 0;

    while (drained < CRSF_RX_DRAIN_MAX_BYTES &&
           esp_timer_get_time() - startedUs < CRSF_RX_DRAIN_BUDGET_US) {
        size_t availableBytes = 0;
        if (uart_get_buffered_data_len(
                CRSF_UART_PORT,
                &availableBytes
            ) != ESP_OK) {
            CrsfTransportHealth_noteRxReadError();
            return;
        }
        CrsfTransportHealth_noteBufferedBytes(availableBytes);
        if (availableBytes == 0) break;

        size_t toRead = availableBytes;
        if (toRead > sizeof(rxBuffer)) toRead = sizeof(rxBuffer);
        const size_t budgetRemaining = CRSF_RX_DRAIN_MAX_BYTES - drained;
        if (toRead > budgetRemaining) toRead = budgetRemaining;
        const int len = uart_read_bytes(
            CRSF_UART_PORT,
            rxBuffer,
            toRead,
            0
        );
        if (len <= 0) {
            if (len < 0) CrsfTransportHealth_noteRxReadError();
            break;
        }
        drained += (size_t)len;
        CrsfTransportHealth_noteRxBytes((uint32_t)len);
        for (int i = 0; i < len; i++) {
            CrsfProtocol_processRxByte(rxBuffer[i]);
        }
    }
}
