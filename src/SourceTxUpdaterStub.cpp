#include "SourceTxUpdater.h"

#include "Config.h"

#if !SOURCETX_WIFI_UPDATE

#include <stdio.h>

namespace {

SourceTxUpdateSnapshot updater;

}  // namespace

void SourceTxUpdater_begin() {
    updater = SourceTxUpdateSnapshot();
    snprintf(
        updater.message,
        sizeof(updater.message),
        "%s",
        "Wi-Fi disabled; update by USB"
    );
}

bool SourceTxUpdater_keyProvisioned() { return false; }
bool SourceTxUpdater_start() { return false; }
void SourceTxUpdater_stop() {}
bool SourceTxUpdater_scan() { return false; }
bool SourceTxUpdater_connect(uint8_t, const char *, bool) { return false; }
bool SourceTxUpdater_savedPassword(uint8_t, char *, size_t) { return false; }
bool SourceTxUpdater_check() { return false; }
bool SourceTxUpdater_install() { return false; }
void SourceTxUpdater_update() {}
SourceTxUpdateSnapshot SourceTxUpdater_snapshot() { return updater; }
bool SourceTxUpdater_network(uint8_t, SourceTxWifiNetwork &) { return false; }

#endif
