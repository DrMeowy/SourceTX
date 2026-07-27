#include "SecureUpdatePortal.h"

#include "Config.h"

#if !SOURCETX_WIFI_UPDATE

#include <stdio.h>

namespace {

SecureUpdateSnapshot portal;

}  // namespace

void SecureUpdatePortal_begin() {
    portal = SecureUpdateSnapshot();
    snprintf(
        portal.message,
        sizeof(portal.message),
        "%s",
        "Wi-Fi disabled; update by USB"
    );
}

bool SecureUpdatePortal_keyProvisioned() {
    return false;
}

bool SecureUpdatePortal_start() {
    return false;
}

void SecureUpdatePortal_stop() {
}

void SecureUpdatePortal_update() {
}

SecureUpdateSnapshot SecureUpdatePortal_snapshot() {
    return portal;
}

#endif
