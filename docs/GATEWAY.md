# Dashboardy 0.2.6 DEV: BLE–Wi-Fi research gateway

## First use (bench only)
Use the touchscreen Settings → BLE / Wi-Fi / Web panel as described in [CONNECTIVITY.md](CONNECTIVITY.md), or the equivalent USB commands below.
1. Use the Waveshare ESP32-S3-Touch-LCD-3.5 rev 2.0, powered by USB. Back up previous firmware/settings. Flash the matching merged development image at 0x0; app-only firmware.bin is for a trusted OTA installation, not first flash.
2. Open USB serial at 115200 baud. Type `wifi ap`. The console prints a unique SSID, random WPA2 password, address (normally http://192.168.4.1) and 128-bit session token. Credentials are not stored or exported. Connect phone/PC to that private Wi-Fi. The AP has no internet; remain connected when the OS asks. Browse to the printed address; enter the token.
3. Alternative: `wifi set SSID|password`, wait for `wifi status` to show the station IP, then `gateway start`. This is local HTTP on the selected LAN; a random token protects every API request but HTTP is not encrypted. Prefer the WPA2 private AP. Never expose port 80, forward it, or use an untrusted network. No cloud relay or remote-write API.
4. Switch on your scooter, park it securely, close the Pure app (BLE may support only one client), scan, select your own scooter and click Connect. Discover services, then Read all readable. Manually subscribe to interesting notification characteristics. Candidate decoder is explicitly opt-in and diagnostic only; compare with the original dashboard.
5. Put annotations into the log while observing the original app/dashboard (e.g. observed SOC, light state, mode, distance). Wait for traffic; if none arrives, a proprietary app session/request may be needed. Do not send guessed packets or replay writes. If the device requires pairing/authentication, use normal manufacturer authorization; no bypass.
6. Press **Export capture JSON** and review it locally, then attach it to the conversation. Nearby scan records are excluded by default and formatted MAC addresses redacted; raw characteristic bytes can still contain identifiers, serials or authentication-related data. Do not include private data you do not want to share. Do not upload captures to the public repository. ChatGPT does not automatically access an IP in your private network.
7. If the panel does not load, run `gateway status` and `heap status` (see [MEMORY.md](MEMORY.md)). `gateway stop` disables the HTTP service. `wifi forget` stops it and disconnects Wi-Fi/AP. Credentials and token change after reboot.

The panel has an independent English / German / Polish language selector (saved locally in the browser, never the session token). Mobile BLE/GATT tables use stacked rows. The OTA state is informational only; updates cannot be triggered over HTTP.

## Diagnostics
- Service and characteristic UUID, handle, READ/NOTIFY/INDICATE/WRITE flags.
- Explicit Read all: max 80 advertised READ characteristics per command with pacing. A read may be empty/denied; not proof that no value exists. No proprietary writes. Standard CCCD subscriptions are only explicit through UI and can send descriptor writes.
- Captures raw 512-byte maximum ATT values as up to 80-byte hex chunks with packet ID, service UUID, characteristic UUID, original length, byte offset and device time in ms. Longer values marked truncated; queue overflow reports dropped logs.
- PSRAM circular record buffer 2,048 lines; browser receives paginated JSON and retains up to 20,000 lines while open. Sequence gaps and discarded browser records are reported. Export can contain incomplete frames if capture was overloaded or older records got overwritten.
- Browser can annotate experiments. NFC raw UIDs and Wi-Fi passwords never logged into capture.
- Browser page uses a random session-token header, no cookies, no cross-origin policy, no write-characteristic endpoint. Only BLE diagnostic commands exposed. HTTP worker separated from LVGL, BLE worker separated from HTTP. It is not designed for management while riding.

## NFC (optional, local enrollment)
PN532 module in **I2C** mode (7-bit address 0x24). Compatible ISO14443-A test tags (4, 7 or 10 byte UID).
- Board already uses SDA GPIO8/SCL GPIO7 for the display touch/other peripherals. Connect SDA/SCL to the labeled shared I2C header, common GND, and a module-approved 3.3 V-compatible supply. Confirm your exact PN532 module voltage/logic levels and I2C switch settings first; do not put 5 V logic on ESP32 pins or change the onboard I2C pins.
- Our polling driver does not require IRQ/reset. No boot-time probe; explicitly enable after wiring using `nfc on`. `nfc status` reports state. If the reader fails, switch it off and check wiring/mode; power-cycle if needed.
- Hold a test tag near the reader; use `nfc enroll` without any card present, then present it within 30 seconds. Up to four test tags stored locally as salted UID hashes. Remove and re-present the card; a recognized tag emits a local diagnostic event only. `nfc off`, `nfc clear CONFIRM`.
- **Not a scooter lock/unlock implementation. UID-only recognition is clonable and is not secure authentication.** No UID exposed via gateway, no proprietary BLE write, no simulated unlock success. Real lock/unlock must use secure tag authentication (e.g. cryptographic cards), verified scooter-supported lock command and normal authorization, stationary state verification, explicit enrollment/revocation, and failure handling. Never lock while moving.
- Physical PN532 hardware, I2C coexistence, and actual Pure compatibility are untested. Driver based on NXP PN532 UM0701: https://www.nxp.com/docs/en/user-guide/141520.pdf

## What to collect first
- GATT inventory and readable values, power-on/idle for 30–60 s.
- SOC, speed/mode on original display, voltage/temperature if official app exposes them.
- One marked change at a time for supported display settings or light state, stationary. If no updates are emitted automatically, provide a capture of the official app exchange using a permitted device-specific diagnostic workflow; do not assume related models use the same commands.

## 0.2.5 live state
The authenticated status endpoint and translated panel show CRC-checked A0 mode, two indicators, headlight and the provisional integer speed, plus the signed uncalibrated motion word. Null/dashes indicate missing or stale data; none of these controls send proprietary writes. See [the evidence and limits](AIR6_FFF2.md).

In 0.2.6 the cockpit animates the enabled indicator flags (500 ms bright / 500 ms dim). The web panel reports the enabled state, not lamp phase. The local animation is not synchronized to the physical lamps.

A1 byte 9 is shown as battery (test), matching the owner’s app at 79%; validate at another charge state. Age and connection generation are checked independently of A0.

Cruise enabled setting (A0 bit 0x20) is now read-only; CC ON/OFF on the cockpit and localized web status. The enabled setting differs from actual speed-hold engagement.
