#include "FirmwareUpdateView.h"

#include <stdio.h>

#include "FirmwareInfo.h"
#include "FirmwareUpdateManager.h"
#include "UiManager.h"

namespace {

const char *signalName(int32_t rssi) {
    if (rssi >= -55) return "EXCELLENT";
    if (rssi >= -67) return "GOOD";
    if (rssi >= -75) return "FAIR";
    return "WEAK";
}

}  // namespace

void FirmwareUpdateView_showHome(int selected) {
    const FirmwareUpdateCapabilities capabilities =
        FirmwareUpdateManager_capabilities();
    static char labels[5][64];
    static const char *items[5];
    snprintf(labels[0], sizeof(labels[0]), "INSTALLED  v%s",
        SOURCETX_FIRMWARE_VERSION);
    snprintf(labels[1], sizeof(labels[1]), "APP STORAGE  %s",
        capabilities.dualSlotLayout ? "DUAL OTA SLOTS" : "USB ONLY");
    snprintf(labels[2], sizeof(labels[2]), "SIGNING KEY  %s",
        capabilities.signingKeyProvisioned ? "PROVISIONED" : "REQUIRED");
    snprintf(labels[3], sizeof(labels[3]), "UPDATE FEED  SOURCETX-UPDATES");
    snprintf(labels[4], sizeof(labels[4]), "%s",
        capabilities.wireless ? "ENTER SAFE UPDATE MODE"
                              : "WIRELESS UPDATE UNAVAILABLE");
    for (int i = 0; i < 5; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "SOFTWARE UPDATE",
        "SIGNED PRODUCTION RELEASES",
        items,
        5,
        selected,
        "UPDATE MODE STOPS RADIO CONTROL OUTPUT"
    );
}

void FirmwareUpdateView_showFlow(
    const SourceTxUpdateSnapshot &snapshot,
    int selected
) {
    static char labels[10][64];
    static const char *items[10];
    int count = 0;
    if (snapshot.state == SOURCE_UPDATE_NETWORKS_READY) {
        for (uint8_t i = 0; i < snapshot.networkCount && i < 8; i++) {
            SourceTxWifiNetwork network;
            if (!SourceTxUpdater_network(i, network)) continue;
            snprintf(
                labels[count],
                sizeof(labels[count]),
                "%s  %s  %s",
                network.ssid,
                signalName(network.rssi),
                network.secured ? "LOCK" : "OPEN"
            );
            items[count] = labels[count];
            count++;
        }
        snprintf(labels[count], sizeof(labels[count]), "RESCAN NETWORKS");
        items[count] = labels[count];
        count++;
    } else if (snapshot.state == SOURCE_UPDATE_CONNECTED) {
        snprintf(labels[0], sizeof(labels[0]), "CHECK FOR UPDATES");
        snprintf(labels[1], sizeof(labels[1]), "CHANGE WI-FI NETWORK");
        items[0] = labels[0];
        items[1] = labels[1];
        count = 2;
    } else if (snapshot.state == SOURCE_UPDATE_AVAILABLE) {
        snprintf(labels[0], sizeof(labels[0]), "INSTALL v%s",
            snapshot.availableVersion);
        snprintf(labels[1], sizeof(labels[1]), "NOT NOW");
        snprintf(labels[2], sizeof(labels[2]), "CHANGE WI-FI NETWORK");
        items[0] = labels[0];
        items[1] = labels[1];
        items[2] = labels[2];
        count = 3;
    } else if (snapshot.state == SOURCE_UPDATE_CURRENT) {
        snprintf(labels[0], sizeof(labels[0]), "CHECK AGAIN");
        snprintf(labels[1], sizeof(labels[1]), "CHANGE WI-FI NETWORK");
        items[0] = labels[0];
        items[1] = labels[1];
        count = 2;
    } else if (snapshot.state == SOURCE_UPDATE_FAILED) {
        snprintf(labels[0], sizeof(labels[0]), "%s",
            snapshot.connected ? "RETRY UPDATE CHECK" : "RESCAN NETWORKS");
        snprintf(labels[1], sizeof(labels[1]), "%s",
            snapshot.connected ? "CHANGE WI-FI NETWORK" : "EXIT UPDATE MODE");
        items[0] = labels[0];
        items[1] = labels[1];
        count = 2;
    } else {
        if (snapshot.state == SOURCE_UPDATE_DOWNLOADING) {
            snprintf(labels[0], sizeof(labels[0]), "DOWNLOADING  %u%%",
                snapshot.progressPercent);
        } else if (snapshot.state == SOURCE_UPDATE_VERIFYING) {
            snprintf(labels[0], sizeof(labels[0]), "VERIFYING SIGNATURE");
        } else if (snapshot.state == SOURCE_UPDATE_SUCCESS) {
            snprintf(labels[0], sizeof(labels[0]), "INSTALLATION COMPLETE");
        } else if (snapshot.state == SOURCE_UPDATE_CONNECTING) {
            snprintf(labels[0], sizeof(labels[0]), "CONNECTING TO %s",
                snapshot.ssid);
        } else if (snapshot.state == SOURCE_UPDATE_CHECKING) {
            snprintf(labels[0], sizeof(labels[0]), "CHECKING RELEASE FEED");
        } else {
            snprintf(labels[0], sizeof(labels[0]), "SCANNING FOR NETWORKS");
        }
        items[0] = labels[0];
        count = 1;
        selected = 0;
    }
    UiManager_showMenuList(
        "SOFTWARE UPDATE",
        snapshot.message,
        items,
        count,
        selected,
        snapshot.state == SOURCE_UPDATE_DOWNLOADING ||
            snapshot.state == SOURCE_UPDATE_VERIFYING
                ? "DO NOT POWER OFF THE TRANSMITTER"
                : "SAFE MODE / RADIO CONTROL OUTPUT STOPPED"
    );
}

void FirmwareUpdateView_showPassword(
    const char *ssid,
    const char *password,
    uint8_t cursor
) {
    UiManager_showTextKeyboard(
        "CONNECT TO WI-FI",
        ssid,
        "PASSWORD",
        password,
        cursor,
        63,
        true
    );
}
