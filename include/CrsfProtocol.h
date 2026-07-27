#ifndef CRSF_PROTOCOL_H
#define CRSF_PROTOCOL_H

#include <Arduino.h>
#include "Types.h"

// ==========================================================
// CRSF CONSTANTS
// ==========================================================

#define CRSF_SYNC                 0xC8
#define CRSF_TYPE_GPS             0x02
#define CRSF_TYPE_VARIO           0x07
#define CRSF_TYPE_BATTERY         0x08
#define CRSF_TYPE_RC_CHANNELS     0x16
#define CRSF_TYPE_LINK_STATS      0x14
#define CRSF_TYPE_ATTITUDE        0x1E
#define CRSF_TYPE_FLIGHT_MODE     0x21
#define CRSF_TYPE_DEVICE_PING     0x28
#define CRSF_TYPE_DEVICE_INFO     0x29
#define CRSF_TYPE_PARAMETER_ENTRY 0x2B
#define CRSF_TYPE_PARAMETER_READ  0x2C
#define CRSF_TYPE_PARAMETER_WRITE 0x2D

#define CRSF_ADDRESS_BROADCAST         0x00
#define CRSF_ADDRESS_RADIO_TRANSMITTER 0xEA
#define CRSF_ADDRESS_CRSF_RECEIVER     0xEC
#define CRSF_ADDRESS_CRSF_TRANSMITTER  0xEE

// ==========================================================
// INIT / IO
// ==========================================================

bool CrsfProtocol_begin();

void CrsfProtocol_sendChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT]
);

void CrsfProtocol_sendExtendedFrame(
    uint8_t type,
    uint8_t destination,
    uint8_t origin,
    const uint8_t *payload,
    uint8_t payloadLength
);

void CrsfProtocol_pollRx();

void CrsfProtocol_processRxByte(uint8_t b);

// ==========================================================
// PURE HELPERS
// ==========================================================

uint8_t CrsfProtocol_crc8DvbS2(uint8_t crc, uint8_t data);

void CrsfProtocol_packChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    uint8_t payload[22]
);

#endif
