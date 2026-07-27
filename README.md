# SourceTX

SourceTX is ESP32-S3 surface-radio firmware for a 480x320 ST7796U display,
FT6x36 capacitive touch, INA219 battery monitoring, and an external
ExpressLRS module over CRSF.

## Build

Open this folder in VS Code with PlatformIO and build or upload the
`esp32s3_supermini_ota` production environment. The `esp32s3_supermini`
environment is retained only as an emergency USB recovery image. Display
configuration is compiled from
`include/User_Setup.h`; product/version information lives in
`include/FirmwareInfo.h`.

## Architecture

- CRSF UART and channel scheduling run on core 0 at priority 3 and 250 Hz.
- LVGL, menus, touch, storage, and transmitter services run on core 1.
- `SharedState` is the synchronization boundary between those cores.
- Physical and touch inputs map to AUX1-AUX8; each model maps those sources to
  CRSF CH1-CH16.
- Surface-model processing includes graphical expo, a touch-adjustable
  five-point throttle curve, steering speed, throttle hold, bounded mixes, and
  configurable brake ABS.
- Global settings, radio input mapping, touch controls, and ten model slots are
  checksum-protected in NVS with last-known-good backup recovery.
- CRSF transport health and standard link/battery telemetry decoding are kept
  outside the protected 250 Hz channel transmitter.
- The OTA build uses two 1.81 MiB application slots so a signed release can be
  staged without overwriting the running firmware.

## Releases

GitHub Actions builds the signed dual-slot OTA production image. Stable OTA
binaries are immutable assets in the public `DrMeowy/SourceTX-Updates` release
repository; `stable.json` is the compact machine-readable update manifest. The
lean USB environment remains available only as a recovery build. See
`docs/OTA_RELEASES.md` before publishing or rotating release keys.

Read `docs/ENGINEERING_RULES.md` before changing CRSF or adding large modules.
The current feature/status summary is in `docs/CURRENT_STATUS.md`.
