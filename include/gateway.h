#pragma once
#include <Arduino.h>
bool gateway_start(const char* version);
void gateway_stop();
bool gateway_active();
void gateway_print_access();
// Local screen only; never included in the exported capture.
bool gateway_local_token(char* out,size_t size);
// True only after the actual HTTP socket has successfully started listening.
bool gateway_listening();
