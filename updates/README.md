# SourceTX updates

Firmware binaries are published as immutable GitHub Release assets rather
than committed to this directory. SourceTX checks the predictable manifest at:

`https://github.com/DrMeowy/SourceTX-Updates/releases/latest/download/stable.json`

Each stable release contains:

- `SourceTX-vX.Y-esp32s3-st7796.bin`
- the matching `.bin.sig` DER ECDSA signature
- `stable.json` with the hardware ID, version, size, SHA-256 digest, and URLs

The release private key is stored only in the repository secret
`SOURCETX_SIGNING_KEY_PEM`. Never commit it. The matching public key is
compiled into `include/SourceTxUpdateKey.h`.

These URLs must be publicly readable. SourceTX will never contain a GitHub
personal access token merely to download updates from a private repository.
