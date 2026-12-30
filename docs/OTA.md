# Dashboardy — OTA

Since 0.4.5, the public trust anchors are also embedded in the Velocity candidate. See [USB testing and startup checks](DEV_048.md) and [the 0.4.5 instructions](OTA_045.md). The following provisioning history applies to earlier builds.

## Design

Project pattern follows [Peppiuhr’s releases](https://github.com/voltex-at/Peppiuhr/releases) (separate USB and OTA images, user confirmation) and [the DIY Shelly Remote OTA security design](https://github.com/voltex-at/DIY-Shelly-Remote/blob/main/docs/OTA.md).

- OTA updates the **Dashboardy ESP32 only**, never the Pure scooter/controller/BMS.
- The firmware checks for updates on request, over Wi-Fi and HTTPS with an explicitly provisioned trusted CA bundle. It permits up to four redirects and checks HTTPS and the host allowlist on every hop. GitHub public Releases require no token.
- It accepts a stable, strictly newer numeric version and the exact compiled hardware profile only. The manifest binds repository, version, board, image length, image SHA-256 and exact tag-specific release URL to an ECDSA signature.
- The trusted release-signing **public** key must be provisioned in firmware. Without a trusted CA and signing key the updater is intentionally disabled. Never use insecure TLS.
- Check and download run on a worker task, not the LVGL thread. Installation requires a separate explicit confirmation while stopped and on stable power. No automatic reboot or update.
- An image is written to the inactive OTA application partition. The active application is not erased by OTA. Before selecting the new boot partition, the updater verifies its length and SHA-256, then calls the ESP-IDF app image validator. Errors/interruption leave the old boot selection in place until the new image is verified.
- A/B layout alone **does not guarantee automatic rollback**. Enable and test ESP-IDF bootloader rollback when using a custom bootloader and SDK configuration. A stock Arduino toolchain may ship a bootloader without that option. No automatic rollback claim until it passes the physical test.
- Call `ota_mark_healthy()` only after local self-tests (NVS, LVGL, screen/touch and essential workers) actually pass. A connection to the scooter or Internet isn't a boot-health prerequisite. Recovery via USB must be available.

## Flash layout

`partitions.csv` intentionally supports a minimum **8 MiB** flash and gives each app a 3 MiB slot. A 16 MiB board can use the same offsets, leaving upper flash unused. Confirm the flash size on the exact board; if the compiled binary exceeds this slot, use a separately tested 16 MiB partition profile **before** the first USB installation. Do not silently change the partition table through OTA. A new layout requires a deliberate USB migration/back up of user settings.

## Release files

In public `voltex-at/Dashboard-`, create a release with a stable numeric tag such as `v0.1.1` and assets:

- `firmware.bin` — only the ESP application binary (OTA).
- `ota.json` — signed metadata generated specifically for the matching application and board.
- Optional `firmware-merged.bin` — complete USB image, including a bootloader and partition table for this board. Never use it as an OTA asset.
- Optional source archive, checksum file and release notes.

The initial OTA contract uses GitHub's `releases/latest/download/ota.json` endpoint; the manifest's board must match the one compiled in the running dashboard. If multiple hardware profiles are later supported, introduce per-board metadata and asset names; never silently install a different profile.

## Release signing

Generate and store a release signing private key **outside the repository**:

```sh
openssl ecparam -name prime256v1 -genkey -noout -out /secure/dashboardy-signing.pem
openssl ec -in /secure/dashboardy-signing.pem -pubout -out dashboardy-public.pem
```

The public PEM is embedded in the factory firmware through the board's trusted configuration. The private key belongs only in a local secure signing location or protected GitHub release environment secret exposed solely to an authorized release job. Do not print it or include it in artifacts. Key rotation requires a trusted transition; do not casually replace the public key in a manifest.

Generate metadata (requires Python 3 and OpenSSL):

```sh
python3 scripts/release_manifest.py \
  --version 0.1.1 --board EXACT_BOARD_ID \
  --firmware .pio/build/BOARD/firmware.bin \
  --signing-key /secure/dashboardy-signing.pem \
  --output ota.json
```

The JSON is schema 1. Its signature is base64 DER ECDSA/SHA-256 of exactly these UTF-8/ASCII bytes, including terminal newline:

```text
schema=1
repo=voltex-at/Dashboard-
version=0.1.1
board=EXACT_BOARD_ID
size=1234567
sha256=LOWERCASE_64_HEX
url=https://github.com/voltex-at/Dashboard-/releases/download/v0.1.1/firmware.bin
```

The example is illustrative, not a valid signature. Publish the exact signed bytes; do not rebuild or overwrite the binary after signing. The script's ESP magic and size checks are preliminary: generate the image from the correct board build and inspect the ESP image build metadata before release. Never publish an unsigned manifest or promote a CI artifact to a stable release without hardware validation.

## Firmware integration

`ota_init(FIRMWARE_VERSION, BOARD_ID, ROOT_CA_BUNDLE_PEM, RELEASE_PUBLIC_KEY_PEM)` once from setup, with strings that remain valid for the device lifetime. Use a current trust bundle for the GitHub release and asset HTTPS hosts, and provision a trusted clock before HTTPS. Do not publish a private signing key or Wi-Fi credentials in source.

`ota_request_check()`, `ota_status()`, `ota_request_install(parkedAndPowered)`, `ota_request_reboot(parkedAndPowered)`, and `ota_mark_healthy()` are exposed in `include/ota.h`. The app must gate install/reboot on explicit user action, stable power, and a stopped scooter; the boolean parameter is the application's assertion, not a hardware sensor reading. The updater does not itself measure vehicle speed or supply voltage. Keep controls unavailable during riding and avoid initiating updates when the board is used for riding. The caller must surface errors and progress; installation cannot be invoked in the boot path.

Use settings for Wi-Fi provisioning, Check for firmware update, and a separate affirmative install step. No unauthenticated HTTP upload endpoint.

## Hardware acceptance tests before release

1. Recover via USB; confirm the selected board and flash size; inspect both partition addresses.
2. Connect Wi-Fi and verify accurate time. Missing/untrusted TLS and missing public-key configuration must fail closed.
3. Check malformed, unsigned, modified-signature, outdated, wrong-board and oversized manifests; no installer should become available.
4. Download a valid signed image, interrupt it at mid-transfer, reboot, verify the existing app still boots and settings remain intact.
5. Download an image with mismatched hash/body length, verify the old boot slot remains selected.
6. Install a matching signed image, explicitly restart while stationary, test screen/touch and Wi-Fi, verify the correct app slot boots and configuration persists.
7. With rollback-enabled bootloader, deliberately fail local post-boot health check using a dedicated test build and verify rollback. If unsupported, document USB recovery rather than claiming rollback.

Current status: implementation and signing script provided; TLS with real GitHub asset redirects, signed release, partition layout, bootloader rollback and update path require physical board verification.

## Manual GitHub release workflow

The `.github/workflows/release.yml` workflow is manual-only, on main, and requires the hardware-tested checkbox. Configure a protected GitHub environment named `stable-release` with appropriate approval rules and two environment secrets: `DASHBOARDY_SIGNING_KEY` (private ECDSA PEM, never commit it) and `DASHBOARDY_ROOT_CA_BUNDLE` (current approved root CA PEM bundle). The workflow embeds the **derived public key** and CA, builds the exact numeric version, signs the manifest and publishes assets. Never enable the workflow before provisioning and confirming the trust material. CI development artifacts intentionally contain no private or public trust key and cannot accept OTA. The initial trusted factory firmware must be flashed by USB using the same public key; the signed release also includes firmware-merged.bin for first USB installation at offset 0x0. This image includes the bootloader, partition table, initial OTA data and application. It must never be used for OTA.

## 0.2.1 — provision, then build a signed candidate

There is no production private key or CA committed in this public repository.
Provision from an administrator's trusted computer. Create **stable-release**
under Settings → Environments and restrict deployments to main; configure
review/approval protection before running the script. Supply an approved HTTPS
CA-root PEM bundle covering GitHub and its permitted asset hosts (maximum
48 KB for the GitHub secret). Do not use the server leaf certificate or insecure
TLS. Install and authenticate the official GitHub CLI locally, then:

```sh
bash scripts/provision_ota.sh /path/to/approved-roots.pem "$HOME/.dashboardy-keys"
```

The script refuses existing OTA secrets or keys and never rotates them
automatically. It accepts private signing material only through stdin to the
encrypted GitHub Secrets operation, keeps a permission-restricted local backup,
and verifies the two secret names. If a partial upload fails, preserve the
existing key and complete the remaining upload manually; do NOT create a new key.
Never share the private PEM or put it in chat, logs, source control or artifacts.

After provisioning, run **Signed Dashboardy candidate / release**, version
`0.2.1`, with `publish_release=false` and `hardware_tested=false`. The
protected job compiles trust into the firmware, tests it and signs the
manifest. It produces an Actions artifact only; it does not change Releases.
Use its merged binary for initial USB installation after matching the hardware
and backing up. Run the physical acceptance plan in this document. Only then
publish with both checkboxes true. The normal CI artifact is intentionally
untrusted and cannot accept OTA. The diagnostic web panel displays OTA status
only; it does not accept update/install commands.
