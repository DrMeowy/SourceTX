#ifndef SOURCETX_DISPLAY_HARDWARE_H
#define SOURCETX_DISPLAY_HARDWARE_H

#include <stdint.h>
#include <stddef.h>

enum class DisplayPanelType : uint8_t {
    ST7796
};

struct DisplayHardwareConfig {
    int8_t mosiPin = 7;
    int8_t sclkPin = 2;
    int8_t misoPin = -1;
    int8_t csPin = 14;
    int8_t dcPin = 13;
    int8_t rstPin = 10;
    uint32_t spiFrequencyHz = 40000000;
    uint16_t panelWidth = 320;
    uint16_t panelHeight = 480;
    uint8_t rotation = 3;
    bool invertColors = true;
    bool bgrOrder = true;
    DisplayPanelType panelType = DisplayPanelType::ST7796;
};

class DisplayDriver {
public:
    DisplayDriver() = default;

    bool init(const DisplayHardwareConfig &config = DisplayHardwareConfig());
    void setRotation(uint8_t rotation);
    void fillScreen(uint16_t color);

    int32_t width() const { return _currentWidth; }
    int32_t height() const { return _currentHeight; }

    void startWrite();
    void setAddrWindow(int32_t x, int32_t y, int32_t w, int32_t h);
    void writePixels(const uint16_t *data, uint32_t length);
    void endWrite();

private:
    void writeCommand(uint8_t cmd);
    void writeData8(uint8_t data);
    void writeData16(uint16_t data);
    void writeDataBuffer(const uint8_t *data, size_t length);
    void initST7796();
    void applyRotation();

    DisplayHardwareConfig _config;
    int32_t _currentWidth = 480;
    int32_t _currentHeight = 320;
    uint8_t _rotation = 3;
    bool _inTransaction = false;
};

// Global display instance
extern DisplayDriver DisplayHardware;

#endif // SOURCETX_DISPLAY_HARDWARE_H
