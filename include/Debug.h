#ifndef DEBUG_H
#define DEBUG_H

#include <Arduino.h>
#include "Config.h"

#if DEBUG_ENABLED
    // Native USB CDC can remain logically connected while PlatformIO closes
    // its upload endpoint. Its default 250 ms TX timeout then turns harmless
    // startup diagnostics into multi-second stalls and can starve the UI until
    // the host reopens the port. Diagnostics must never be allowed to block a
    // transmitter, so use the framework's explicit non-blocking CDC mode.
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
