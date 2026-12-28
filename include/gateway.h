#pragma once
#include <Arduino.h>
bool gateway_start(const char* version);
void gateway_stop();
bool gateway_active();
void gateway_print_access();
