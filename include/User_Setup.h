#ifndef SOURCETX_TFT_USER_SETUP_H
#define SOURCETX_TFT_USER_SETUP_H

// Minimal TFT_eSPI configuration for the SourceTX display. Rendering and all
// fonts are owned by LVGL, so TFT_eSPI font/filesystem features stay disabled.
#define USER_SETUP_INFO "SourceTX ST7796U"
#define DISABLE_ALL_LIBRARY_WARNINGS
#define USE_HSPI_PORT

#define ST7796_DRIVER
#define TFT_RGB_ORDER TFT_BGR
#define TFT_INVERSION_ON

#define TFT_MISO -1
#define TFT_MOSI 7
#define TFT_SCLK 2
#define TFT_CS   14
#define TFT_DC   13
#define TFT_RST  10

#define SPI_FREQUENCY      40000000
#define SPI_READ_FREQUENCY 20000000

#endif
