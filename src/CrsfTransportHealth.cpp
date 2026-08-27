#include "CrsfTransportHealth.h"

#include <Arduino.h>

namespace {

constexpr uint32_t MODULE_ALIVE_TIMEOUT_MS = 1000;

uint32_t txFrames = 0;
uint32_t txErrors = 0;
uint32_t rxBytes = 0;
uint32_t validRxFrames = 0;
uint32_t crcErrors = 0;
uint32_t invalidLengths = 0;
uint32_t rxReadErrors = 0;
uint32_t rxFifoOverflows = 0;
uint32_t rxBufferOverflows = 0;
uint32_t rxRecoveryFlushes = 0;
uint32_t maximumBufferedBytes = 0;
uint32_t lastValidFrameMs = 0;
uint32_t lastModuleFrameMs = 0;
uint32_t moduleConnections = 0;
uint32_t moduleReconnects = 0;

uint32_t load(const uint32_t &value) {
    return __atomic_load_n(&value, __ATOMIC_RELAXED);
}

void increment(uint32_t &value) {
    __atomic_add_fetch(&value, 1U, __ATOMIC_RELAXED);
}

}  // namespace

void CrsfTransportHealth_reset() {
    __atomic_store_n(&txFrames, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&txErrors, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&rxBytes, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&validRxFrames, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&crcErrors, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&invalidLengths, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&rxReadErrors, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&rxFifoOverflows, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&rxBufferOverflows, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&rxRecoveryFlushes, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&maximumBufferedBytes, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&lastValidFrameMs, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&lastModuleFrameMs, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&moduleConnections, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&moduleReconnects, 0U, __ATOMIC_RELAXED);
}

void CrsfTransportHealth_noteTx(bool success) {
    increment(success ? txFrames : txErrors);
}

void CrsfTransportHealth_noteRxBytes(uint32_t count) {
    __atomic_add_fetch(&rxBytes, count, __ATOMIC_RELAXED);
}

void CrsfTransportHealth_noteRxFrame(bool fromModule) {
    const uint32_t now = millis();
    increment(validRxFrames);
    __atomic_store_n(&lastValidFrameMs, now, __ATOMIC_RELAXED);
    if (!fromModule) return;

    const uint32_t previous = load(lastModuleFrameMs);
    if (previous == 0) {
        increment(moduleConnections);
    } else if (now - previous >= MODULE_ALIVE_TIMEOUT_MS) {
        increment(moduleReconnects);
        increment(moduleConnections);
    }
    __atomic_store_n(&lastModuleFrameMs, now, __ATOMIC_RELAXED);
}

void CrsfTransportHealth_noteCrcError() {
    increment(crcErrors);
}

void CrsfTransportHealth_noteInvalidLength() {
    increment(invalidLengths);
}

void CrsfTransportHealth_noteRxReadError() {
    increment(rxReadErrors);
}

void CrsfTransportHealth_noteRxFifoOverflow() {
    increment(rxFifoOverflows);
}

void CrsfTransportHealth_noteRxBufferOverflow() {
    increment(rxBufferOverflows);
}

void CrsfTransportHealth_noteRxRecoveryFlush() {
    increment(rxRecoveryFlushes);
}

void CrsfTransportHealth_noteBufferedBytes(uint32_t count) {
    const uint32_t previous = load(maximumBufferedBytes);
    if (count > previous) {
        __atomic_store_n(&maximumBufferedBytes, count, __ATOMIC_RELAXED);
    }
}

CrsfTransportHealthSnapshot CrsfTransportHealth_snapshot() {
    CrsfTransportHealthSnapshot result;
    result.txFrames = load(txFrames);
    result.txErrors = load(txErrors);
    result.rxBytes = load(rxBytes);
    result.validRxFrames = load(validRxFrames);
    result.crcErrors = load(crcErrors);
    result.invalidLengths = load(invalidLengths);
    result.rxReadErrors = load(rxReadErrors);
    result.rxFifoOverflows = load(rxFifoOverflows);
    result.rxBufferOverflows = load(rxBufferOverflows);
    result.rxRecoveryFlushes = load(rxRecoveryFlushes);
    result.maximumBufferedBytes = (uint16_t)load(maximumBufferedBytes);
    result.lastValidFrameMs = load(lastValidFrameMs);
    result.lastModuleFrameMs = load(lastModuleFrameMs);
    result.moduleConnections = load(moduleConnections);
    result.moduleReconnects = load(moduleReconnects);
    result.moduleAlive = result.lastModuleFrameMs != 0 &&
        millis() - result.lastModuleFrameMs < MODULE_ALIVE_TIMEOUT_MS;
    return result;
}
