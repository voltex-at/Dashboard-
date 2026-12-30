#pragma once
#include <Arduino.h>
#include "telemetry.h"

// GATT diagnostics, telemetry and explicit vehicle settings for the selected peer.
// Initialization creates a worker; no BLE radio activity starts until a command.
void pure_ble_begin();
void pure_ble_tick();
bool pure_ble_command(const String& command);

// Reports BLE link status only, not verified telemetry availability.
bool pure_ble_connected();
bool pure_ble_busy();
// Validated receive-only A0 state; unavailable fields remain invalid.
Telemetry pure_ble_telemetry();
// Uncalibrated motion-related field, for diagnostics only.
bool pure_ble_motion_raw(int16_t& value);

enum class BleSubmit { Invalid, Busy, Accepted };
BleSubmit pure_ble_submit(const String& command);
#include "ui_connectivity.h"
UiBleSnapshot pure_ble_ui_snapshot();
bool pure_ble_ui_request(const UiNetAction& action);
bool pure_ble_worker_ready();
