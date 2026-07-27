#ifndef SECURE_UPDATE_PORTAL_H
#define SECURE_UPDATE_PORTAL_H

#include <Arduino.h>

enum SecureUpdateState : uint8_t {
    SECURE_UPDATE_OFF = 0,
    SECURE_UPDATE_READY,
    SECURE_UPDATE_RECEIVING,
    SECURE_UPDATE_VERIFIED,
    SECURE_UPDATE_FAILED
};

struct SecureUpdateSnapshot {
    SecureUpdateState state = SECURE_UPDATE_OFF;
    bool keyProvisioned = false;
    bool active = false;
    char ssid[28] = {0};
    char password[20] = {0};
    char address[20] = {0};
    char message[48] = {0};
};

void SecureUpdatePortal_begin();
bool SecureUpdatePortal_keyProvisioned();
bool SecureUpdatePortal_start();
void SecureUpdatePortal_stop();
void SecureUpdatePortal_update();
SecureUpdateSnapshot SecureUpdatePortal_snapshot();

#endif
