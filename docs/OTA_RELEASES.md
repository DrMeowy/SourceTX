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

## Public download requirement

Never embed a GitHub access token in SourceTX firmware. The manifest,
signature, and firmware assets must be anonymously downloadable over HTTPS.
SourceTX source remains private. Its signed manifest, signature, and firmware
are anonymously downloadable from the separate public release-only repository.
