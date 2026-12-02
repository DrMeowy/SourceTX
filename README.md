# SourceTX

SourceTX is an open-source ESP32-S3 transmitter project bringing ExpressLRS (ELRS) to RC ground vehicles — cars, trucks, crawlers, boats and more.

The aim is to build a compact, touchscreen-based transmitter with vehicle-focused controls, telemetry, model profiles and safety features, while keeping the firmware open for the community to develop.

## More about SourceTX

For more photos, discussion and updates, see SourceTX on Reddit:

[SourceTX on Reddit](https://www.reddit.com/r/rccars/s/MoHWdQsGZC)

## Installation

For easier first-time installation, use [SourceTX Companion](https://github.com/DrMeowy/SourceTX-Companion), a standalone Windows app to download and flash firmware to an ESP32-S3.

## Features

- ELRS / CRSF communication
- 480 × 320 touchscreen interface
- Steering and throttle controls
- Model profiles and configuration
- Receiver matching and safety interlocks
- Telemetry, GPS and lap timing
- Battery monitoring and alerts
- Firmware updates and recovery support

## Minimum hardware

- **ESP32-S3:** 4 MB flash and 2 MB PSRAM minimum. 8 MB flash / 4 MB PSRAM or 16 MB flash / 8 MB PSRAM recommended.
- **Display:** 480 × 320 ST7796U with FT6x36-compatible touch controller.
- **ELRS:** Any CRSF-compatible external TX module.
- **Steering and throttle:** 2 analog potentiometers.

Other ESP32-S3 boards may need a matching firmware target and hardware configuration. Check compatibility before flashing.

## Building from source

For firmware development, SourceTX uses PlatformIO with the Arduino framework.

```bash
git clone https://github.com/DrMeowy/SourceTX.git
cd SourceTX
pio run -e esp32s3_supermini_ota
```

The default build environment is `esp32s3_supermini_ota`. Choose the environment that matches your board's flash and PSRAM.

SourceTX is under active development and currently in beta. Some features may not work as expected. If you encounter any bugs, please report them so we can investigate and fix them.
