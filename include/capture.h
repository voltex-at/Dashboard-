#pragma once
#include <Arduino.h>
#include <stdint.h>

// Fixed bounded PSRAM ring. Only diagnostic records; no Wi-Fi credentials or tag UID.
bool capture_begin();
void capture_record(const char* line);
void capture_clear();
String capture_page(uint32_t after, uint16_t limit);
uint32_t capture_latest();
