# Signed OTA releases

SourceTX uses the `esp32s3_supermini_ota` environment and two 0x1D0000-byte
application slots. A running image downloads only into the inactive slot.

## First-time provisioning

1. Generate a P-256 ECDSA private key and its public key.
2. Store the private PEM as the GitHub Actions secret
   `SOURCETX_SIGNING_KEY_PEM` and keep an offline copy.
3. Store a token with Contents write access to only
   `DrMeowy/SourceTX-Updates` as `SOURCETX_RELEASE_TOKEN`.
4. Compile the public PEM into `include/SourceTxUpdateKey.h`.
5. Install an OTA-partitioned build over USB once before using wireless OTA.

## Publishing

1. Update `SOURCETX_FIRMWARE_VERSION`.
2. Merge the tested firmware into `main`.
3. Run **SourceTX Signed Release** with the exact version, or push the matching
   `vX.Y` tag.
4. The workflow builds the OTA environment, signs the firmware, creates
   `stable.json`, and publishes all three files to a release in the public
   `DrMeowy/SourceTX-Updates` repository.

The transmitter must reject mismatched product/hardware identifiers, invalid
sizes or hashes, older versions, and any firmware whose ECDSA signature does
not validate against its embedded public key.

## On-device flow

The transmitter enters maintenance mode before enabling Wi-Fi, which inhibits
CRSF channel transmission while leaving the user interface responsive. It then
scans for a network, accepts the password through the touchscreen keyboard,
checks the public stable manifest, and asks for confirmation before installing.
The firmware is streamed into the inactive slot and is accepted only after its
size, SHA-256 digest, and P-256 ECDSA signature all validate.

HTTPS uses the compact root set in `include/SourceTxUpdateTlsRoots.h` instead of
the ESP-IDF all-purpose CA bundle. It trusts GitHub's Sectigo E46 root (expires
2046), USERTrust ECC for GitHub's cross-signed E46 path (expires 2038), and the
release CDN's ISRG Root X1 (expires 2035). Revalidate and rotate these public
roots if GitHub changes either TLS chain; never disable certificate or hostname
validation to work around a chain change.

## Public download requirement

Never embed a GitHub access token in SourceTX firmware. The manifest,
signature, and firmware assets must be anonymously downloadable over HTTPS.
SourceTX source remains private. Its signed manifest, signature, and firmware
are anonymously downloadable from the separate public release-only repository.
