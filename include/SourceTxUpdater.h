#ifndef SOURCE_TX_UPDATER_H
#define SOURCE_TX_UPDATER_H

#include <Arduino.h>

enum SourceTxUpdateState : uint8_t {
    SOURCE_UPDATE_OFF = 0,
    SOURCE_UPDATE_SCANNING,
    SOURCE_UPDATE_NETWORKS_READY,
    SOURCE_UPDATE_CONNECTING,
    SOURCE_UPDATE_CONNECTED,
    SOURCE_UPDATE_CHECKING,
    SOURCE_UPDATE_AVAILABLE,
    SOURCE_UPDATE_CURRENT,
    SOURCE_UPDATE_DOWNLOADING,
    SOURCE_UPDATE_VERIFYING,
    SOURCE_UPDATE_SUCCESS,
    SOURCE_UPDATE_FAILED
};

struct SourceTxUpdateSnapshot {
    SourceTxUpdateState state = SOURCE_UPDATE_OFF;
    bool active = false;
    bool keyProvisioned = false;
    bool connected = false;
    uint8_t networkCount = 0;
    uint8_t progressPercent = 0;
    char installedVersion[16] = {0};
    char ssid[33] = {0};
    char availableVersion[16] = {0};
    char message[72] = {0};
};

struct SourceTxWifiNetwork {
    char ssid[33] = {0};
    int32_t rssi = -127;
    bool secured = true;
};

void SourceTxUpdater_begin();
bool SourceTxUpdater_keyProvisioned();
bool SourceTxUpdater_start();
void SourceTxUpdater_stop();
bool SourceTxUpdater_scan();
bool SourceTxUpdater_connect(
    uint8_t networkIndex,
    const char *password,
    bool rememberPassword = false
);
bool SourceTxUpdater_savedPassword(
    uint8_t networkIndex,
    char *password,
    size_t passwordSize
);
bool SourceTxUpdater_check();
bool SourceTxUpdater_install();
void SourceTxUpdater_update();
SourceTxUpdateSnapshot SourceTxUpdater_snapshot();
bool SourceTxUpdater_network(uint8_t index, SourceTxWifiNetwork &network);

#endif
