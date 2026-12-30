#pragma once
#include <stdint.h>

// Pending OTA only. Hardware tests run in loop(), independent deadline in esp_timer.
void boot_guard_begin();
bool boot_guard_pending();
void boot_guard_poll(bool healthy);
