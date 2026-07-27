#ifndef CRSF_DEVICE_MANAGER_H
#define CRSF_DEVICE_MANAGER_H

#include <Arduino.h>

constexpr uint8_t CRSF_DEVICE_CACHE_MAX = 4;
constexpr uint8_t CRSF_PARAMETER_CACHE_MAX = 48;
constexpr size_t CRSF_PARAMETER_OPTIONS_MAX = 256;

enum CrsfParameterType : uint8_t {
    CRSF_PARAMETER_UINT8 = 0,
    CRSF_PARAMETER_INT8 = 1,
    CRSF_PARAMETER_UINT16 = 2,
    CRSF_PARAMETER_INT16 = 3,
    CRSF_PARAMETER_UINT32 = 4,
    CRSF_PARAMETER_INT32 = 5,
    CRSF_PARAMETER_FLOAT = 8,
    CRSF_PARAMETER_TEXT_SELECTION = 9,
    CRSF_PARAMETER_STRING = 10,
    CRSF_PARAMETER_FOLDER = 11,
    CRSF_PARAMETER_INFO = 12,
    CRSF_PARAMETER_COMMAND = 13,
    CRSF_PARAMETER_OUT_OF_RANGE = 127
};

struct CrsfDeviceSnapshot {
    bool valid = false;
    uint8_t address = 0;
    char name[28] = {0};
    uint32_t serialNumber = 0;
    uint32_t hardwareId = 0;
    uint32_t firmwareId = 0;
    uint8_t parameterCount = 0;
    uint8_t parameterVersion = 0;
    uint32_t lastSeenMs = 0;
};

struct CrsfParameterSnapshot {
    bool valid = false;
    bool hidden = false;
    bool writePending = false;
    uint8_t id = 0;
    uint8_t parentId = 0;
    uint8_t type = CRSF_PARAMETER_OUT_OF_RANGE;
    char name[28] = {0};
    char unit[12] = {0};
    char valueText[40] = {0};
    int32_t value = 0;
    int32_t minimum = 0;
    int32_t maximum = 0;
    int32_t step = 1;
    uint8_t decimalPlaces = 0;
    uint8_t commandStatus = 0;
    uint8_t commandTimeout10Ms = 0;
};

struct CrsfDeviceManagerStatus {
    bool scanning = false;
    bool loadingParameters = false;
    bool parametersTruncated = false;
    uint8_t deviceCount = 0;
    uint8_t activeDeviceAddress = 0;
    uint8_t parametersExpected = 0;
    uint8_t parametersLoaded = 0;
    uint8_t lastRequestedParameter = 0;
    uint32_t validExtendedFrames = 0;
    uint32_t requestTimeouts = 0;
};

bool CrsfDeviceManager_begin();

void CrsfDeviceManager_requestScan();
bool CrsfDeviceManager_requestParameterLoad(uint8_t deviceAddress);
bool CrsfDeviceManager_requestWriteInt(uint8_t parameterId, int32_t value);
bool CrsfDeviceManager_requestCommandStep(uint8_t parameterId, uint8_t step);

bool CrsfDeviceManager_getStatus(CrsfDeviceManagerStatus &out);
bool CrsfDeviceManager_getDevice(uint8_t index, CrsfDeviceSnapshot &out);
bool CrsfDeviceManager_getParameter(uint8_t id, CrsfParameterSnapshot &out);
bool CrsfDeviceManager_getParameterOptions(
    uint8_t id,
    char *out,
    size_t outSize
);

// Core-0 integration points. serviceTx() sends at most one management frame
// and returns true only when that frame consumed the current 4 ms CRSF slot.
bool CrsfDeviceManager_serviceTx(uint32_t nowMs);
void CrsfDeviceManager_handleExtendedFrame(
    uint8_t frameType,
    const uint8_t *payload,
    uint8_t payloadLength
);

#endif
