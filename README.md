# Dashboardy Velocity 0.4.7 | PURE Air6 Ultra

Single-session BLE field test for the secondary cockpit. Read [0.4.7 radio behaviour and test steps](docs/OTA_047.md). Read [OTA installation](docs/OTA_045.md) and [vehicle controls and limitations](docs/DEV_044.md). USB installation is required when upgrading from a DEV build without a trusted public key. This firmware can send explicitly confirmed vehicle settings. It does not update the scooter firmware.

Target: **Waveshare ESP32-S3-Touch-LCD-3.5 rev 2.0** (not 3.5B). SPI ST7796 320×480 in landscape, FT6336 touch, 16 MB flash, 8 MB PSRAM. LVGL 9.2.2, Arduino-ESP32 2.x, PlatformIO. Velocity, Kinetic PRO (blue/violet), Kinetic SPORT (ice/copper) and independent APEX (asymmetric speed/data tiles) are selectable via the settings gear.

## Quick start: independent BLE dashboard
Open Settings → BLE, scan and explicitly select your own scooter. Use the original display to verify speed. Details shows extended live telemetry if F1F2 notifications arrive; unavailable data remains dashed. Settings → NFC enables local reader/testing. The former web gateway and hotspot are excluded from the firmware. Settings → OTA Wi-Fi is only for explicit maintenance, with BLE disconnected. USB serial 115200 remains the research interface.

## What exists
- Native LVGL cockpit; four layouts / palettes, English–Deutsch–Polski settings and NVS persistence. Locally blinking indicators, provisional speed and fallback SOC are preserved. DEMO is explicitly labeled.
- CRC-checked FFF2 and F1F2 snapshots are separate and have connection-generation checks and freshness limits. F1F2 extends SOC, voltage, current, calculated power, both temperatures, trip and odometer when available.
- Optional PN532 NFC reader and local enrollment test (no scooter lock/unlock yet).
- Normally off Wi-Fi; signed, HTTPS board-specific A/B OTA infrastructure, disabled until trusted CA and signing public key are provisioned.
- CI builds development artifacts and renders native LVGL UI. No automatic stable releases.

Read [0.4.5 acceptance and limitations](docs/OTA_045.md) before installation. The older gateway/connectivity documentation describes the retired research firmware.

## Build
Install PlatformIO, then from repository root:
```sh
pio run -e waveshare_s3_lcd35_v2
```
Only after checking board identity, compiling successfully and backing up the original firmware, upload on a stationary bench:
```sh
pio run -e waveshare_s3_lcd35_v2 -t upload
pio device monitor -b 115200
```
A successful CI build publishes firmware-merged.bin for initial USB flashing at 0x0 (only the matching board). firmware.bin is the app-only OTA image; never flash it at 0x0. Initial USB flash includes a new partition layout. Do not use the 3.5B image or overwrite an existing installation without a backup. This DEV source is not yet a validated release binary.

## Touch troubleshooting
See [memory diagnostics](docs/MEMORY.md). See [touch diagnostics and calibration](docs/TOUCH.md). 0.2.2 uses a full FT6x36 frame, a vendor/chip probe, and selectable coordinate transforms.

## Serial commands
- `theme velocity`, `theme pro`, `theme sport`, `theme apex`; `lang en`, `lang de`, `lang pl` — appearance and language saved to NVS. On-screen gear is available when disconnected, in DEMO, or with a confirmed near-zero speed.
- `demo on`, `demo off` — explicit simulation test; it never starts enabled.
- `ble scan` — list nearby BLE devices; choose only your own scooter.
- `ble target <MAC> public` (or `random`), `ble connect`, `ble gatt`, `ble read <service> <characteristic>`, `ble subscribe <service> <characteristic>`, `ble status`, `ble disconnect`. See BLE notes for exact syntax. `ble decode on` enables extended F1F2 parsing on the expected characteristic.
- `wifi set <SSID>|<password>` (local USB, not a public log), `wifi status`, `wifi forget`.
- `ota check`, `ota status`, `ota install PARKED_POWERED`, `ota reboot PARKED_POWERED`; bench only, trust configuration needed. See OTA document.

## Current limitations
See [0.4.5 acceptance and limitations](docs/OTA_045.md). [FFF2 research](docs/AIR6_FFF2.md) describes the earlier verified passive parser. [OTA provisioning](docs/OTA.md) is unchanged; the DEV build must not be presented as a verified release binary.
