#include "DisplayHardware.h"

#include <Arduino.h>
#include <SPI.h>

#include "Debug.h"

namespace {

// ST7796 command definitions
constexpr uint8_t CMD_NOP     = 0x00;
constexpr uint8_t CMD_SWRESET = 0x01;
constexpr uint8_t CMD_SLPIN   = 0x10;
constexpr uint8_t CMD_SLPOUT  = 0x11;
constexpr uint8_t CMD_INVOFF  = 0x20;
constexpr uint8_t CMD_INVON   = 0x21;
constexpr uint8_t CMD_DISPOFF = 0x28;
constexpr uint8_t CMD_DISPON  = 0x29;
constexpr uint8_t CMD_CASET   = 0x2A;
constexpr uint8_t CMD_RASET   = 0x2B;
constexpr uint8_t CMD_RAMWR   = 0x2C;
constexpr uint8_t CMD_MADCTL  = 0x36;
constexpr uint8_t CMD_COLMOD  = 0x3A;

// MADCTL bit definitions
constexpr uint8_t MADCTL_MY  = 0x80;
constexpr uint8_t MADCTL_MX  = 0x40;
constexpr uint8_t MADCTL_MV  = 0x20;
constexpr uint8_t MADCTL_ML  = 0x10;
constexpr uint8_t MADCTL_BGR = 0x08;
constexpr uint8_t MADCTL_MH  = 0x04;

SPIClass hspi(FSPI);
SPISettings spiSettings;

} // namespace

DisplayDriver DisplayHardware;

bool DisplayDriver::init(const DisplayHardwareConfig &config) {
    _config = config;
    _rotation = config.rotation;

    // Configure GPIOs
    if (_config.csPin >= 0) {
        pinMode(_config.csPin, OUTPUT);
        digitalWrite(_config.csPin, HIGH);
    }
    if (_config.dcPin >= 0) {
        pinMode(_config.dcPin, OUTPUT);
        digitalWrite(_config.dcPin, HIGH);
    }

    // Hardware reset if pin is configured
    if (_config.rstPin >= 0) {
        pinMode(_config.rstPin, OUTPUT);
        digitalWrite(_config.rstPin, HIGH);
        delay(10);
        digitalWrite(_config.rstPin, LOW);
        delay(20);
        digitalWrite(_config.rstPin, HIGH);
        delay(150);
    }

    hspi.begin(_config.sclkPin, _config.misoPin, _config.mosiPin, _config.csPin);
    spiSettings = SPISettings(_config.spiFrequencyHz, MSBFIRST, SPI_MODE0);

    initST7796();

    setRotation(_rotation);
    return true;
}

void DisplayDriver::startWrite() {
    if (!_inTransaction) {
        hspi.beginTransaction(spiSettings);
        if (_config.csPin >= 0) {
            digitalWrite(_config.csPin, LOW);
        }
        _inTransaction = true;
    }
}

void DisplayDriver::endWrite() {
    if (_inTransaction) {
        if (_config.csPin >= 0) {
            digitalWrite(_config.csPin, HIGH);
        }
        hspi.endTransaction();
        _inTransaction = false;
    }
}

void DisplayDriver::writeCommand(uint8_t cmd) {
    if (_config.dcPin >= 0) {
        digitalWrite(_config.dcPin, LOW);
    }
    hspi.transfer(cmd);
    if (_config.dcPin >= 0) {
        digitalWrite(_config.dcPin, HIGH);
    }
}

void DisplayDriver::writeData8(uint8_t data) {
    hspi.transfer(data);
}

void DisplayDriver::writeData16(uint16_t data) {
    hspi.transfer16(data);
}

void DisplayDriver::writeDataBuffer(const uint8_t *data, size_t length) {
    if (data == nullptr || length == 0) return;
    hspi.transferBytes(data, nullptr, length);
}

void DisplayDriver::setAddrWindow(int32_t x, int32_t y, int32_t w, int32_t h) {
    const int32_t x2 = x + w - 1;
    const int32_t y2 = y + h - 1;

    writeCommand(CMD_CASET);
    writeData16((uint16_t)x);
    writeData16((uint16_t)x2);

    writeCommand(CMD_RASET);
    writeData16((uint16_t)y);
    writeData16((uint16_t)y2);

    writeCommand(CMD_RAMWR);
}

void DisplayDriver::writePixels(const uint16_t *data, uint32_t length) {
    if (data == nullptr || length == 0) return;
    // LVGL RGB565 is little-endian on ESP32 while the panel expects the high byte first. Convert limited chunks
    // without modifying LVGL's flush buffer; mutating it can corrupt later partial redraws.
    constexpr uint32_t BLOCK_PIXELS = 128;
    uint16_t swapped[BLOCK_PIXELS];
    while (length > 0) {
        const uint32_t count = length > BLOCK_PIXELS ? BLOCK_PIXELS : length;
        for (uint32_t index = 0; index < count; index++) {
            const uint16_t pixel = data[index];
            swapped[index] = (uint16_t)((pixel >> 8) | (pixel << 8));
        }
        hspi.transferBytes(
            reinterpret_cast<const uint8_t *>(swapped),
            nullptr,
            count * sizeof(uint16_t)
        );
        data += count;
        length -= count;
    }
}

void DisplayDriver::fillScreen(uint16_t color) {
    startWrite();
    setAddrWindow(0, 0, _currentWidth, _currentHeight);

    // Fill in efficient blocks (swapped for SPI MSB-first transmission)
    constexpr size_t BLOCK_PIXELS = 128;
    uint16_t block[BLOCK_PIXELS];
    const uint16_t swappedColor = (color >> 8) | (color << 8);
    for (size_t i = 0; i < BLOCK_PIXELS; i++) {
        block[i] = swappedColor;
    }

    size_t total = (size_t)_currentWidth * (size_t)_currentHeight;
    while (total > 0) {
        size_t chunk = total > BLOCK_PIXELS ? BLOCK_PIXELS : total;
        writeDataBuffer((const uint8_t *)block, chunk * sizeof(uint16_t));
        total -= chunk;
    }
    endWrite();
}

void DisplayDriver::setRotation(uint8_t rotation) {
    _rotation = rotation % 4;
    applyRotation();
}

void DisplayDriver::applyRotation() {
    uint8_t madctl = 0;
    if (_config.bgrOrder) {
        madctl |= MADCTL_BGR;
    }

    switch (_rotation) {
        case 0: // Portrait
            madctl |= MADCTL_MX;
            _currentWidth  = _config.panelWidth;
            _currentHeight = _config.panelHeight;
            break;
        case 1: // Landscape
            madctl |= MADCTL_MV;
            _currentWidth  = _config.panelHeight;
            _currentHeight = _config.panelWidth;
            break;
        case 2: // Inverted Portrait
            madctl |= MADCTL_MY;
            _currentWidth  = _config.panelWidth;
            _currentHeight = _config.panelHeight;
            break;
        case 3: // Inverted Landscape (Default landscape orientation matching ST7796 TFT_eSPI)
            madctl |= (MADCTL_MX | MADCTL_MY | MADCTL_MV);
            _currentWidth  = _config.panelHeight;
            _currentHeight = _config.panelWidth;
            break;
    }

    startWrite();
    writeCommand(CMD_MADCTL);
    writeData8(madctl);
    endWrite();
}

void DisplayDriver::initST7796() {
    startWrite();

    delay(120);

    writeCommand(CMD_SWRESET);
    delay(120);

    writeCommand(CMD_SLPOUT);
    delay(120);

    // Command Set Control: Enable extension commands
    writeCommand(0xF0); writeData8(0xC3);
    writeCommand(0xF0); writeData8(0x96);

    // Memory Data Access Control default
    writeCommand(CMD_MADCTL); writeData8(0x48);

    // Interface Pixel Format: 16-bit RGB565
    writeCommand(CMD_COLMOD); writeData8(0x55);

    // Display Inversion
    writeCommand(_config.invertColors ? CMD_INVON : CMD_INVOFF);

    // Column inversion: 1-dot inversion
    writeCommand(0xB4); writeData8(0x01);

    // Display Function Control
    writeCommand(0xB6);
    writeData8(0x80);
    writeData8(0x02);
    writeData8(0x3B);

    // Display Output Control Adjust
    writeCommand(0xE8);
    writeData8(0x40);
    writeData8(0x8A);
    writeData8(0x00);
    writeData8(0x00);
    writeData8(0x29);
    writeData8(0x19);
    writeData8(0xA5);
    writeData8(0x33);

    // Power Control 2 & 3, VCOM Control (exact TFT_eSPI calibration)
    writeCommand(0xC1); writeData8(0x06);
    writeCommand(0xC2); writeData8(0xA7);
    writeCommand(0xC5); writeData8(0x18);

    delay(120);

    // Positive Gamma (TFT_eSPI natural calibration curve)
    writeCommand(0xE0);
    writeData8(0xF0);
    writeData8(0x09);
    writeData8(0x0B);
    writeData8(0x06);
    writeData8(0x04);
    writeData8(0x15);
    writeData8(0x2F);
    writeData8(0x54);
    writeData8(0x42);
    writeData8(0x3C);
    writeData8(0x17);
    writeData8(0x14);
    writeData8(0x18);
    writeData8(0x1B);

    // Negative Gamma (TFT_eSPI natural calibration curve)
    writeCommand(0xE1);
    writeData8(0xE0);
    writeData8(0x09);
    writeData8(0x0B);
    writeData8(0x06);
    writeData8(0x04);
    writeData8(0x03);
    writeData8(0x2B);
    writeData8(0x43);
    writeData8(0x42);
    writeData8(0x3B);
    writeData8(0x16);
    writeData8(0x14);
    writeData8(0x17);
    writeData8(0x1B);

    delay(120);

    // Command Set Control: Disable extension commands
    writeCommand(0xF0); writeData8(0x3C);
    writeCommand(0xF0); writeData8(0x69);

    delay(120);

    // Display On
    writeCommand(CMD_DISPON);
    delay(20);

    endWrite();
}
