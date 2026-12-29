# Dashboardy — PURE Air6 Ultra / Kinetic R2

Development firmware for the independent 480×320 secondary cockpit. **v0.2.6 DEV — locally animated turn indicators, passive FFF2 telemetry, provisional speed and SOC, verified cruise enabled setting.** It does not replace the original instrument cluster or modify scooter firmware.

Target: **Waveshare ESP32-S3-Touch-LCD-3.5 rev 2.0** (not 3.5B). SPI ST7796 320×480 in landscape, FT6336 touch, 16 MB flash, 8 MB PSRAM. LVGL 9.2.2, Arduino-ESP32 2.x, PlatformIO. Kinetic PRO (blue/violet), Kinetic SPORT (ice/copper) and independent APEX (asymmetric speed/data tiles) are selectable via the settings gear.

## Quick start: BLE–Wi-Fi research
On the touchscreen open Settings → BLE / Wi-Fi (see [connectivity](docs/CONNECTIVITY.md)). Alternatively, open serial at 115200 and type `wifi ap`. Join the printed WPA2 network, open the printed private HTTP address and enter the printed session token. Scan, connect to your own scooter, discover, read and export JSON. See [gateway and NFC instructions](docs/GATEWAY.md).

## What exists
- Native LVGL cockpit with a larger speed readout; three layouts / palettes, English–Deutsch–Polski settings and NVS persistence; live state validated against the original scooter is displayed; speed is explicitly marked TEST (0–3 km/h compared only), unavailable fields are dashes, and simulated readings are explicitly marked DEMO.
- Typed telemetry with validity bits, range checks, timeout and disconnect invalidation.
- Direct BLE GATT diagnostic worker: explicit scan, select, connect, inspect characteristics, read and subscribe. No unknown proprietary commands or settings writes. Local token-gated BLE–Wi-Fi diagnostic panel with paginated JSON capture export. Optional PN532 NFC reader and local enrollment test (no scooter lock/unlock yet). On explicit connection to a scanned ZYD_ target, request standard FFF2 notifications. The separate F1F2 candidate decoder remains console-only. See [Air6 FFF2 evidence](docs/AIR6_FFF2.md).
- Wi-Fi connection via local USB serial; credentials are RAM-only. Signed, HTTPS, board-specific A/B OTA infrastructure; disabled until trusted CA and signing public key are provisioned.
- CI builds development artifacts, renders all 9 UI combinations and tests the responsive translated browser panel, not automatic stable releases. See [OTA provisioning](docs/OTA.md#021--provision-then-build-a-signed-candidate).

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
- `theme pro`, `theme sport`, `theme apex`; `lang en`, `lang de`, `lang pl` — appearance and language saved to NVS. On-screen gear is available when disconnected, in DEMO, or with a confirmed near-zero speed.
- `demo on`, `demo off` — explicit simulation test; it never starts enabled.
- `ble scan` — list nearby BLE devices; choose only your own scooter.
- `ble target <MAC> public` (or `random`), `ble connect`, `ble gatt`, `ble read <service> <characteristic>`, `ble subscribe <service> <characteristic>`, `ble status`, `ble disconnect`. See BLE notes for exact syntax. `ble decode on` enables clearly marked, unverified candidate parsing only if the expected service and characteristic are present.
- `wifi set <SSID>|<password>` (local USB, not a public log), `wifi status`, `wifi forget`.
- `ota check`, `ota status`, `ota install PARKED_POWERED`, `ota reboot PARKED_POWERED`; bench only, trust configuration needed. See OTA document.

## Current limitations and milestones
1. Physical test: LCD color/rotation, touch transform, boot stability, BLE plus Wi-Fi memory. Check the original speedometer independently.
2. Collect GATT map and raw payload samples from the user's Air6 Ultra; map fields against the original display and official app. FFF2 frame CRC and four state fields verified; preliminary speed compared only at walking pace. Unknown fields show dashes.
3. Decode verified speed, SOC, voltage, current, power, range, trip, odometer, average speed, temperature, mode, lights and indicators; investigate BMS status/firmware/error codes. Read settings first and only expose supported, tested, reversible settings later.
4. Expand on-screen settings beyond appearance/language, verified scooter actions, RTC time, trip history and optional SD logging; do not capture device identifiers or personal ride logs in public GitHub.
5. Establish release provenance, deploy signed OTA assets after hardware acceptance. Test USB recovery and OTA failure/rollback before publishing stable releases.

See [BLE research](docs/PURE_BLE_RESEARCH.md) and [OTA design](docs/OTA.md).
