#pragma once
#include <stdint.h>
bool board_display_begin();
bool board_touch_set_map(uint8_t mode);
void board_touch_status();
void board_touch_trace(bool enable);
bool board_touch_reinit();
bool board_display_healthy();
