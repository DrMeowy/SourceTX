#include "StorageHealth.h"

#include <Arduino.h>

namespace {

uint32_t successfulReads = 0;
uint32_t successfulWrites = 0;
uint32_t validationFailures = 0;
uint32_t writeFailures = 0;
uint32_t recoveries = 0;
uint32_t lastErrorMs = 0;

uint32_t load(const uint32_t &value) {
    return __atomic_load_n(&value, __ATOMIC_RELAXED);
}

void increment(uint32_t &value) {
    __atomic_add_fetch(&value, 1U, __ATOMIC_RELAXED);
}

void markError() {
    __atomic_store_n(&lastErrorMs, millis(), __ATOMIC_RELAXED);
}

}  // namespace

void StorageHealth_noteRead() {
    increment(successfulReads);
}

void StorageHealth_noteWrite() {
    increment(successfulWrites);
}

void StorageHealth_noteValidationFailure() {
    increment(validationFailures);
    markError();
}

void StorageHealth_noteWriteFailure() {
    increment(writeFailures);
    markError();
}

void StorageHealth_noteRecovery() {
    increment(recoveries);
}

StorageHealthSnapshot StorageHealth_snapshot() {
    StorageHealthSnapshot result;
    result.successfulReads = load(successfulReads);
    result.successfulWrites = load(successfulWrites);
    result.validationFailures = load(validationFailures);
    result.writeFailures = load(writeFailures);
    result.recoveries = load(recoveries);
    result.lastErrorMs = load(lastErrorMs);
    return result;
}

void StorageHealth_reset() {
    __atomic_store_n(&successfulReads, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&successfulWrites, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&validationFailures, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&writeFailures, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&recoveries, 0U, __ATOMIC_RELAXED);
    __atomic_store_n(&lastErrorMs, 0U, __ATOMIC_RELAXED);
}
