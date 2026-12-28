#pragma once

#include "telemetry.h"

// Must be called from the LVGL task, after display registration.
enum class KineticTheme { Pro, Sport };
void ui_init();
void ui_update(const Telemetry& telemetry);
// Changes the native-vector accent colors. Does not alter scooter settings.
void ui_set_theme(KineticTheme theme);
// Permanently flags synthetic data in the header, never as a connected scooter.
void ui_set_demo(bool enabled);
