#pragma once

#include <stdint.h>

// FreeRTOS-backed updater. Call from application/UI only; status snapshots are thread-safe.
enum class OtaState : uint8_t {
    Disabled, Idle, Checking, UpToDate, Available, Downloading, ReadyToReboot, Error
};

struct OtaStatus {
    OtaState state = OtaState::Disabled;
    uint8_t progress = 0;
    char availableVersion[24] = {};
    char message[120] = {};
};

// Strings MUST remain valid for the lifetime of the program. Use firmware constants.
// A valid HTTPS CA bundle and release signing PUBLIC key are required.
bool ota_init(const char* runningVersion, const char* boardId,
              const char* caPem, const char* signingPublicKeyPem);
bool ota_request_check();
// Only call after explicit user confirmation, while stationary, with stable power.
bool ota_request_install(bool parkedAndPowered);
OtaStatus ota_status();
// No automatic reboot. Invoke explicitly after installation, while stationary.
bool ota_request_reboot(bool parkedAndPowered);
// After actual local self-tests; no internet or scooter connection required.
// A/B is not a guarantee of automatic rollback: inspect the bootloader config.
bool ota_mark_healthy();
bool ota_worker_ready();
