#include "DfPlayerDriver.h"

#include <driver/uart.h>
#include <string.h>

#include "Debug.h"

namespace {

constexpr uart_port_t PORT = UART_NUM_2;
constexpr uint32_t BAUD = 9600;
constexpr uint32_t PLAYBACK_TIMEOUT_MS = 20000;
DfPlayerDriverSnapshot state;
uint8_t receiveFrame[10] = {};
uint8_t receiveCount = 0;
uint8_t initStage = 0;
uint8_t requestedVolume = 21;
uint32_t nextInitMs = 0;
uint32_t playbackStartedMs = 0;

void sendCommand(uint8_t command, uint16_t parameter) {
    if (!state.configured) return;
    uint8_t frame[10] = {
        0x7E, 0xFF, 0x06, command, 0x00,
        (uint8_t)(parameter >> 8), (uint8_t)parameter, 0, 0, 0xEF
    };
    const uint16_t checksum = (uint16_t)(0U - (
        frame[1] + frame[2] + frame[3] + frame[4] +
        frame[5] + frame[6]));
    frame[7] = (uint8_t)(checksum >> 8);
    frame[8] = (uint8_t)checksum;
    uart_write_bytes(PORT, frame, sizeof(frame));
}

void handleFrame() {
    if (receiveFrame[0] != 0x7E || receiveFrame[9] != 0xEF) return;
    const uint16_t expected = (uint16_t)(0U - (
        receiveFrame[1] + receiveFrame[2] + receiveFrame[3] +
        receiveFrame[4] + receiveFrame[5] + receiveFrame[6]));
    const uint16_t actual = ((uint16_t)receiveFrame[7] << 8) | receiveFrame[8];
    if (actual != expected) return;
    if (receiveFrame[3] == 0x3D) state.playing = false;
    if (receiveFrame[3] == 0x40) {
        state.errorCount++;
        state.playing = false;
    }
}

void release() {
    if (state.configured) uart_driver_delete(PORT);
    state = DfPlayerDriverSnapshot();
    receiveCount = 0;
    initStage = 0;
    nextInitMs = 0;
    playbackStartedMs = 0;
}

}  // namespace

void DfPlayerDriver_configure(
    int8_t txPin,
    int8_t rxPin,
    uint8_t volumePercent
) {
    release();
    if (txPin < 0 || rxPin < 0 || txPin == rxPin) return;
    uart_config_t config = {};
    config.baud_rate = BAUD;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(PORT, 256, 0, 0, nullptr, 0) != ESP_OK ||
        uart_param_config(PORT, &config) != ESP_OK ||
        uart_set_pin(PORT, txPin, rxPin,
            UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        uart_driver_delete(PORT);
        return;
    }
    state.configured = true;
    requestedVolume = (uint8_t)constrain(
        map(volumePercent, 0, 100, 0, 30), 0, 30);
    sendCommand(0x0C, 0);  // Reset.
    initStage = 1;
    nextInitMs = millis() + 1000;
}

void DfPlayerDriver_setVolume(uint8_t volumePercent) {
    requestedVolume = (uint8_t)constrain(
        map(volumePercent, 0, 100, 0, 30), 0, 30);
    if (state.ready) sendCommand(0x06, requestedVolume);
}

bool DfPlayerDriver_playTrack(uint16_t track) {
    if (!state.ready || track == 0 || track > 255) return false;
    sendCommand(0x0F, (uint16_t)(0x0100U | track));
    state.playing = true;
    state.lastTrack = track;
    playbackStartedMs = millis();
    return true;
}

void DfPlayerDriver_stop() {
    if (state.ready) sendCommand(0x16, 0);
    state.playing = false;
    playbackStartedMs = 0;
}

void DfPlayerDriver_update() {
    if (!state.configured) return;
    uint8_t byte = 0;
    while (uart_read_bytes(PORT, &byte, 1, 0) == 1) {
        if (receiveCount == 0 && byte != 0x7E) continue;
        receiveFrame[receiveCount++] = byte;
        if (receiveCount == sizeof(receiveFrame)) {
            handleFrame();
            receiveCount = 0;
        }
    }
    const uint32_t now = millis();
    if (initStage != 0 && (int32_t)(now - nextInitMs) >= 0) {
        if (initStage == 1) {
            sendCommand(0x09, 2);  // TF/microSD source.
            initStage = 2;
            nextInitMs = now + 250;
        } else {
            sendCommand(0x06, requestedVolume);
            state.ready = true;
            initStage = 0;
            DEBUG_PRINTLN("[AUDIO] DFPlayer UART ready");
        }
    }
    if (state.playing && now - playbackStartedMs > PLAYBACK_TIMEOUT_MS) {
        state.errorCount++;
        state.playing = false;
    }
}

DfPlayerDriverSnapshot DfPlayerDriver_snapshot() {
    return state;
}
