#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Plain data boundary between LVGL (single UI thread) and radio workers.
constexpr uint8_t UI_NETWORK_MAX=20;
enum class UiRadioPhase : uint8_t { Idle, Scanning, Connecting, Ready, Error };
struct UiBleEntry { char name[49]; char address[18]; uint8_t address_type; int16_t rssi; };
enum class WriteBlock : uint8_t { None, Standstill, Live, Config, Motion, Mode, Conflict, Monitor, Pending, Profile, Basic, MissingA0 };
enum class SignalTrace : uint8_t { Silent, Packets, A1Only, BeforeF1, Expired, Current };
struct UiBleSnapshot {
  uint32_t initial_limits;
  SignalTrace signal_trace; uint8_t last_field,last_request,last_read;
  WriteBlock block; uint8_t lamp_hint; bool basic,live,config; bool restoring;
  char saved_addr[18]; uint8_t saved_type; uint32_t session;
  UiRadioPhase phase; bool connected; bool lost,saved,reconnect; uint8_t count; uint8_t monitor_state, setting_result; bool control_ready,advanced_ready; UiBleEntry devices[UI_NETWORK_MAX];
};
struct UiNfcSnapshot { uint8_t state,count; bool armed; uint8_t result,version; };
struct UiWifiEntry { char ssid[33]; int16_t rssi; bool secured; };
struct UiWifiSnapshot {
  UiRadioPhase phase; bool connected, radio_on; uint8_t count; UiWifiEntry networks[UI_NETWORK_MAX];
  char ssid[33], ip[16]; int16_t rssi;
  uint8_t ota_state, ota_progress;
  char ota_message[120], ota_version[24], running_version[24];
};
enum class UiNetKind : uint8_t { None, BleScan, BleConnect, BleDisconnect, WifiScan, WifiConnect, WifiDisconnect, OtaCheck, OtaInstall, OtaReboot, NfcOn, NfcOff, NfcEnroll, BleMonitorRetry, VehicleSetting, NfcCancel,NfcDelete,BleAuto,BleForget,BleSignals };
struct UiNetAction { UiNetKind kind; uint32_t initial_limits; char address[18]; uint8_t address_type; uint8_t setting_field, setting_value, lamp_choice, source_mode; bool source_imperial; uint32_t session; char ssid[33], password[64]; };
inline bool ota_radio_allowed(bool demo,bool bleConnected,bool bleBusy){return !demo&&!bleConnected&&!bleBusy;}
inline bool ui_wifi_credentials_valid(const char* ssid,const char* password){
  if(!ssid||!password)return false;
  size_t n=strlen(ssid),p=strlen(password);
  return n>0&&n<=32&&(p==0||(p>=8&&p<=63));
}
inline bool ui_network_allowed(bool demo,bool connected,bool speedValid,float speed){
  return demo||!connected||!speedValid||(speed>=0&&speed<0.5f);
}
inline bool ui_network_confirm_required(bool demo,bool connected,bool speedValid){return !demo&&connected&&!speedValid;}
