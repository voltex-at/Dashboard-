#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// The device driver pre-allocates the entire LVGL TLSF pool in PSRAM and
// checks allocation before lv_init. Host LVGL keeps its built-in pool.
void* dashboard_lvgl_pool_alloc(size_t bytes);
#ifdef __cplusplus
}
#endif
