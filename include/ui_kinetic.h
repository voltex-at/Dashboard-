#pragma once
#include "telemetry.h"
#include "ui_preferences.h"
void ui_init();
void ui_update(const Telemetry& telemetry);
void ui_set_theme(KineticTheme theme);
void ui_set_language(UiLanguage language);
void ui_set_preferences(UiPreferences prefs);
UiPreferences ui_get_preferences();
bool ui_take_preferences_change(UiPreferences& prefs);
void ui_set_demo(bool enabled);
#include "ui_connectivity.h"
void ui_set_networks(const UiBleSnapshot& ble,const UiWifiSnapshot& wifi);
bool ui_take_net_action(UiNetAction& action);

void ui_set_nfc(const UiNfcSnapshot& nfc);

bool ui_radio_menu_active();
BleView ui_ble_view();
