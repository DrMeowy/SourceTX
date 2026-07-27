#include "SecureUpdatePortal.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE

#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <string.h>

#include "Debug.h"
#include "SourceTxUpdateKey.h"
#include "SharedState.h"

namespace {

WebServer server(80);
SecureUpdateSnapshot portal;
uint8_t signature[96];
size_t signatureLength = 0;
bool signatureReady = false;
bool uploadOpen = false;
bool uploadVerified = false;
uint32_t rebootAtMs = 0;
mbedtls_sha256_context shaContext;

const char UPDATE_PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta name=viewport content="width=device-width">
<title>SourceTX Update</title><style>
body{font-family:system-ui;background:#101318;color:#fff;max-width:620px;margin:40px auto;padding:20px}
.card{background:#1b2028;padding:24px;border-radius:16px}button{padding:12px 20px;background:#2878ff;color:#fff;border:0;border-radius:10px}
input{display:block;margin:14px 0;width:100%}</style></head><body><div class=card>
<h1>SourceTX maintenance</h1><h2>Signed firmware update</h2><p>Select the PlatformIO firmware.bin and its DER ECDSA signature.</p>
<input id=fw type=file accept=.bin><input id=sig type=file accept=.sig>
<button onclick=send()>Verify and install</button><p id=status></p></div><script>
async function send(){const s=document.querySelector('#status'),fw=document.querySelector('#fw').files[0],sig=document.querySelector('#sig').files[0];
if(!fw||!sig){s.textContent='Select both files.';return} s.textContent='Uploading signature...';
const b=new Uint8Array(await sig.arrayBuffer());let raw='';for(const v of b)raw+=String.fromCharCode(v);
let r=await fetch('/signature',{method:'POST',headers:{'Content-Type':'text/plain'},body:btoa(raw)});if(!r.ok){s.textContent=await r.text();return}
s.textContent='Uploading firmware...';const f=new FormData();f.append('firmware',fw);r=await fetch('/update',{method:'POST',body:f});s.textContent=await r.text()}
</script></body></html>)HTML";

void setMessage(const char *message) {
    snprintf(portal.message, sizeof(portal.message), "%s", message);
}

bool verifyDigest(const uint8_t digest[32]) {
    mbedtls_pk_context publicKey;
    mbedtls_pk_init(&publicKey);
    const char *pem = SOURCETX_UPDATE_PUBLIC_KEY_PEM;
    const int parsed = mbedtls_pk_parse_public_key(
        &publicKey,
        reinterpret_cast<const unsigned char *>(pem),
        strlen(pem) + 1
    );
    const int verified = parsed == 0
        ? mbedtls_pk_verify(
            &publicKey,
            MBEDTLS_MD_SHA256,
            digest,
            32,
            signature,
            signatureLength
        )
        : parsed;
    mbedtls_pk_free(&publicKey);
    return verified == 0;
}

void handleSignature() {
    signatureReady = false;
    signatureLength = 0;
    if (!SecureUpdatePortal_keyProvisioned()) {
        server.send(403, "text/plain", "SourceTX signing public key is not provisioned");
        return;
    }
    const String encoded = server.arg("plain");
    size_t decodedLength = 0;
    const int result = mbedtls_base64_decode(
        signature,
        sizeof(signature),
        &decodedLength,
        reinterpret_cast<const unsigned char *>(encoded.c_str()),
        encoded.length()
    );
    if (result != 0 || decodedLength == 0) {
        server.send(400, "text/plain", "Invalid signature file");
        return;
    }
    signatureLength = decodedLength;
    signatureReady = true;
    server.send(200, "text/plain", "Signature staged");
}

void handleUploadChunk() {
    HTTPUpload &upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
        uploadVerified = false;
        uploadOpen = false;
        if (!SecureUpdatePortal_keyProvisioned() ||
            !signatureReady ||
            !Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            portal.state = SECURE_UPDATE_FAILED;
            setMessage("Update staging failed");
            return;
        }
        mbedtls_sha256_init(&shaContext);
        mbedtls_sha256_starts(&shaContext, 0);
        uploadOpen = true;
        portal.state = SECURE_UPDATE_RECEIVING;
        setMessage("Receiving firmware");
    } else if (upload.status == UPLOAD_FILE_WRITE && uploadOpen) {
        mbedtls_sha256_update(&shaContext, upload.buf, upload.currentSize);
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.abort();
            uploadOpen = false;
            portal.state = SECURE_UPDATE_FAILED;
            setMessage("Flash write failed");
        }
    } else if (upload.status == UPLOAD_FILE_END && uploadOpen) {
        uint8_t digest[32];
        mbedtls_sha256_finish(&shaContext, digest);
        mbedtls_sha256_free(&shaContext);
        uploadOpen = false;
        if (!verifyDigest(digest)) {
            Update.abort();
            portal.state = SECURE_UPDATE_FAILED;
            setMessage("Signature rejected");
            return;
        }
        if (!Update.end(true)) {
            portal.state = SECURE_UPDATE_FAILED;
            setMessage("Image validation failed");
            return;
        }
        uploadVerified = true;
        signatureReady = false;
        portal.state = SECURE_UPDATE_VERIFIED;
        setMessage("Verified; restarting");
        rebootAtMs = millis() + 1000U;
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (uploadOpen) {
            Update.abort();
            mbedtls_sha256_free(&shaContext);
        }
        uploadOpen = false;
        portal.state = SECURE_UPDATE_FAILED;
        setMessage("Upload aborted");
    }
}

void handleUploadComplete() {
    server.send(
        uploadVerified ? 200 : 400,
        "text/plain",
        uploadVerified ? "Signature verified. SourceTX is restarting."
                       : portal.message
    );
}

}  // namespace

void SecureUpdatePortal_begin() {
    portal = SecureUpdateSnapshot();
    portal.keyProvisioned = SecureUpdatePortal_keyProvisioned();
    setMessage(portal.keyProvisioned ? "Portal stopped" : "Signing key required");
    server.on("/", HTTP_GET, []() {
        server.send_P(200, "text/html", UPDATE_PAGE);
    });
    server.on("/signature", HTTP_POST, handleSignature);
    server.on("/update", HTTP_POST, handleUploadComplete, handleUploadChunk);
}

bool SecureUpdatePortal_keyProvisioned() {
    return SOURCETX_UPDATE_PUBLIC_KEY_PEM[0] != '\0';
}

bool SecureUpdatePortal_start() {
    if (portal.active) return false;
    const uint64_t mac = ESP.getEfuseMac();
    snprintf(portal.ssid, sizeof(portal.ssid), "SourceTX-Update-%04X",
        (unsigned)(mac & 0xFFFFU));
    snprintf(portal.password, sizeof(portal.password), "STX-%08lX",
        (unsigned long)esp_random());
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(portal.ssid, portal.password)) {
        WiFi.mode(WIFI_OFF);
        portal.state = SECURE_UPDATE_FAILED;
        setMessage("Wi-Fi access point failed");
        return false;
    }
    snprintf(portal.address, sizeof(portal.address), "%s",
        WiFi.softAPIP().toString().c_str());
    server.begin();
    portal.active = true;
    portal.state = SECURE_UPDATE_READY;
    // Maintenance mode intentionally stops CRSF channel frames while the
    // inactive application slot is being written. UI/network servicing stays
    // active so the portal can be cancelled without a power cycle.
    SharedState_setSystemMode(SYSTEM_MODE_MAINTENANCE);
    setMessage("Signed update portal ready");
    DEBUG_PRINTF("[UPDATE] Secure portal %s at %s\n", portal.ssid, portal.address);
    return true;
}

void SecureUpdatePortal_stop() {
    if (!portal.active) return;
    server.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    portal.active = false;
    portal.state = SECURE_UPDATE_OFF;
    signatureReady = false;
    setMessage("Portal stopped");
    SharedState_setSystemMode(SYSTEM_MODE_TX);
}

void SecureUpdatePortal_update() {
    if (portal.active) server.handleClient();
    if (rebootAtMs != 0 && millis() >= rebootAtMs) ESP.restart();
}

SecureUpdateSnapshot SecureUpdatePortal_snapshot() {
    portal.keyProvisioned = SecureUpdatePortal_keyProvisioned();
    return portal;
}

#endif
