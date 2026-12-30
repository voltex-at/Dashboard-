#pragma once
#include <Arduino.h>
// Optional PN532 (I2C). Reader disabled initially. Only local card recognition;
// never writes a scooter characteristic or treats a UID as secure authorization.
bool nfc_command(const String& command);
void nfc_tick();
const char* nfc_status();

#include "ui_connectivity.h"
UiNfcSnapshot nfc_ui_snapshot();

void nfc_cancel();
void nfc_remove(uint8_t index,uint8_t expectedRevision);
