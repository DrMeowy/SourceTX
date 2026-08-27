#ifndef DEBUG_H
#define DEBUG_H

#include <Arduino.h>
#include "Config.h"

#if DEBUG_ENABLED
    // Use non-blocking USB diagnostics so a closed host port cannot stall UI.
    #if ARDUINO_USB_CDC_ON_BOOT
        #define DEBUG_BEGIN(baud) do { \
            Serial.begin(baud); \
            Serial.setTxTimeoutMs(0); \
        } while (0)
    #else
        #define DEBUG_BEGIN(baud) Serial.begin(baud)
    #endif
    #define DEBUG_PRINT(x)    Serial.print(x)
    #define DEBUG_PRINTLN(x)  Serial.println(x)
    #define DEBUG_PRINTF(...) Serial.printf(__VA_ARGS__)
#else
    #define DEBUG_BEGIN(baud)
    #define DEBUG_PRINT(x)
    #define DEBUG_PRINTLN(x)
    #define DEBUG_PRINTF(...)
#endif

#endif
