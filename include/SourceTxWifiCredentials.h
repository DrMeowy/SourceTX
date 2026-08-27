#ifndef SOURCE_TX_WIFI_CREDENTIALS_H
#define SOURCE_TX_WIFI_CREDENTIALS_H

#include <stddef.h>

// Stores one approved Wi-Fi credential in plaintext NVS.
bool SourceTxWifiCredentials_load(
    const char *ssid,
    char *password,
    size_t passwordSize
);
bool SourceTxWifiCredentials_save(const char *ssid, const char *password);
bool SourceTxWifiCredentials_clear();

#endif
