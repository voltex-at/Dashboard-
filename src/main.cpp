#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <nvs.h>
#include <lvgl.h>
#include "board_display.h"
#include "boot_guard.h"
#include "telemetry.h"
#include "ui_kinetic.h"
#include "pure_ble.h"
#include "ota.h"
#include "capture.h"
#include "frame_trace.h"
#include "nfc.h"
#include "memory_diag.h"

#if __has_include("ota_trust.h")
#include "ota_trust.h"
#else
#include "ota_public.h"
#endif
#if __has_include("release_version.h")
#include "release_version.h"
#endif
#ifndef DASHBOARD_VERSION
#define DASHBOARD_VERSION "0.4.8"
#endif
constexpr const char* BOARD_ID="waveshare_s3_lcd35_v2";
Preferences prefs;
bool displayOk=false, demo=false, prefsOk=false;
UiPreferences selected{KineticTheme::Velocity,UiLanguage::English};
String input;
bool overflow=false;
uint32_t lastRefresh=0;
String wifiSsid,wifiPass;
UiWifiSnapshot wifiUi{};
uint32_t wifiStarted=0;
bool wifiScanRunning=false;
uint32_t wifiActivity=0;
constexpr uint32_t WIFI_IDLE_MS=180000;
bool otaBusy(){auto state=ota_status().state;return state==OtaState::Checking||state==OtaState::Downloading;}
bool wifiAllowed(){return ota_radio_allowed(demo,pure_ble_connected(),pure_ble_busy());}
bool wifiActive(){return WiFi.getMode()!=WIFI_OFF;}
void wifiForget(){
  if(otaBusy())return;
  if(wifiScanRunning){wifiScanRunning=false;WiFi.scanDelete();}
  WiFi.disconnect(true,true);WiFi.mode(WIFI_OFF);
  wifiSsid="";wifiPass="";wifiUi=UiWifiSnapshot{};
}
void wifiScan(){
  if(wifiScanRunning||wifiUi.phase==UiRadioPhase::Connecting)return;
  if(!wifiAllowed()||otaBusy()){wifiUi.phase=UiRadioPhase::Error;return;}
  wifiActivity=millis();
  if(WiFi.getMode()==WIFI_OFF)WiFi.mode(WIFI_STA);
  WiFi.scanDelete();wifiUi.count=0;memset(wifiUi.networks,0,sizeof(wifiUi.networks));
  int result=WiFi.scanNetworks(true,false);wifiScanRunning=result==WIFI_SCAN_RUNNING||result>=0;
  wifiUi.phase=wifiScanRunning?UiRadioPhase::Scanning:UiRadioPhase::Error;
}
void wifiUiTick(){
  if(wifiScanRunning){
    int n=WiFi.scanComplete();
    if(n!=WIFI_SCAN_RUNNING){
      wifiScanRunning=false;
      if(n<0)wifiUi.phase=UiRadioPhase::Error;
      else{
        for(int i=0;i<n&&wifiUi.count<UI_NETWORK_MAX;i++){
          String name=WiFi.SSID(i);if(!name.length()||name.length()>32)continue;
          bool dup=false;for(uint8_t j=0;j<wifiUi.count;j++)if(name==wifiUi.networks[j].ssid){dup=true;break;}
          if(dup)continue;
          auto& item=wifiUi.networks[wifiUi.count++];strlcpy(item.ssid,name.c_str(),sizeof(item.ssid));
          item.rssi=WiFi.RSSI(i);item.secured=WiFi.encryptionType(i)!=WIFI_AUTH_OPEN;
        }
        wifiUi.phase=UiRadioPhase::Ready;
      }
      WiFi.scanDelete();
    }
  }
  wifiUi.connected=WiFi.status()==WL_CONNECTED;wifiUi.radio_on=wifiActive();
  if(wifiUi.phase==UiRadioPhase::Connecting){
    if(wifiUi.connected)wifiUi.phase=UiRadioPhase::Ready;
    else if(millis()-wifiStarted>25000){wifiForget();wifiUi.phase=UiRadioPhase::Error;}
  }
  memset(wifiUi.ssid,0,sizeof(wifiUi.ssid));memset(wifiUi.ip,0,sizeof(wifiUi.ip));
  if(wifiUi.connected){static uint32_t lastRssi=0;if(!wifiUi.rssi||millis()-lastRssi>3000){wifiUi.rssi=WiFi.RSSI();lastRssi=millis();}strlcpy(wifiUi.ssid,WiFi.SSID().c_str(),sizeof(wifiUi.ssid));strlcpy(wifiUi.ip,WiFi.localIP().toString().c_str(),sizeof(wifiUi.ip));}
  const auto status=ota_status();
  static OtaState previous=OtaState::Disabled;
  if(wifiActive()&&!otaBusy()&&(
      (status.state!=previous&&(status.state==OtaState::UpToDate||status.state==OtaState::ReadyToReboot))||
      uint32_t(millis()-wifiActivity)>WIFI_IDLE_MS)){
    wifiForget();
  }
  if(otaBusy())wifiActivity=millis();
  wifiUi.radio_on=wifiActive();wifiUi.connected=WiFi.status()==WL_CONNECTED;
  previous=status.state;
  strlcpy(wifiUi.running_version,DASHBOARD_VERSION,sizeof(wifiUi.running_version));
  wifiUi.ota_state=static_cast<uint8_t>(status.state);wifiUi.ota_progress=status.progress;
  strlcpy(wifiUi.ota_message,status.message,sizeof(wifiUi.ota_message));
  strlcpy(wifiUi.ota_version,status.availableVersion,sizeof(wifiUi.ota_version));

}


void help(){
  Serial.println("Dashboardy " DASHBOARD_VERSION " | Velocity | Waveshare 3.5 rev2");
  Serial.println("help | theme velocity | theme pro | theme sport | theme apex | lang en | lang de | lang pl | demo on | demo off | wifi set <SSID>|<password> | wifi forget | wifi status");
  Serial.println("heap status | touch status | touch trace on | touch trace off | touch map 0..7 | touch reinit");
  Serial.println("ota check | ota status | ota install PARKED_POWERED | ota reboot PARKED_POWERED");
  Serial.println("trace start | trace stop | trace dump (A0, AB00, AB01)");
  Serial.println("BLE: ble scan | ble target | ble connect | ble gatt | ble readall | ble read | ble subscribe");
  Serial.println("Wi-Fi is only for manual OTA; BLE must be disconnected. No HTTP server/AP.");
  Serial.println("nfc on | nfc off | nfc enroll | nfc status | nfc clear CONFIRM");
}
void saveUiPreferences(UiPreferences value){
  selected=ui_preferences_decode(static_cast<uint8_t>(value.theme),static_cast<uint8_t>(value.language));
  if(prefsOk){uint8_t packed=static_cast<uint8_t>(selected.theme)|uint8_t(static_cast<uint8_t>(selected.language)<<2);if(prefs.putUChar("ui_config",packed)!=1)Serial.println("UI preference save failed");}
  if(displayOk)ui_set_preferences(selected);
}
void selectTheme(KineticTheme value){saveUiPreferences({value,selected.language});}
void selectLanguage(UiLanguage value){saveUiPreferences({selected.theme,value});}
void connectWifi(){
  if(!wifiSsid.length())return;
  WiFi.mode(WIFI_STA);WiFi.begin(wifiSsid.c_str(),wifiPass.c_str());
  wifiUi.phase=UiRadioPhase::Connecting;wifiStarted=millis();wifiActivity=wifiStarted;
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3","pool.ntp.org","time.cloudflare.com");
}
bool wifiConnect(const char* ssid,const char* password){
  if(!ui_wifi_credentials_valid(ssid,password)||wifiScanRunning||!wifiAllowed()||otaBusy())return false;
  wifiSsid=ssid;wifiPass=password;connectWifi();return true;
}
// UI task owns saved peer data. Reconnect uses a fresh scan, never replays settings.
struct Peer {char addr[18];uint8_t type,automatic;};
Peer saved{},requested{};
bool wasConnected=false,lost=false,paused=false,scanningForPeer=false;
uint32_t duePeer=0;
void persistPeer(){
  if(!prefsOk)return;
  if(!saved.addr[0])prefs.remove("ble_peer");
  else if(prefs.putBytes("ble_peer",&saved,sizeof(saved))!=sizeof(saved))Serial.println("Failed to save BLE peer");
}
void rememberTick(UiBleSnapshot& b){
  if(b.connected&&!wasConnected){
    if(requested.addr[0]){
      if(strcmp(requested.addr,saved.addr)||requested.type!=saved.type){saved=requested;persistPeer();}
      paused=false;
    }
    requested=Peer{};lost=false;scanningForPeer=false;
  }
  if(!b.connected&&wasConnected){
    lost=!paused;
    duePeer=millis()+5000;
  }
  wasConnected=b.connected;
  strlcpy(b.saved_addr,saved.addr,sizeof(b.saved_addr));b.saved_type=saved.type;
  b.saved=saved.addr[0];b.reconnect=saved.automatic;b.lost=lost;
  if(b.phase==UiRadioPhase::Error)requested=Peer{};
  if(!b.saved||!b.reconnect||paused||demo||ui_radio_menu_active()||wifiActive()||b.connected||pure_ble_busy())return;
  UiNetAction a{};
  if(scanningForPeer){
    scanningForPeer=false;
    if(b.phase!=UiRadioPhase::Ready)return;
    for(uint8_t i=0;i<b.count;i++){
      auto& d=b.devices[i];
      if(!strcmp(d.address,saved.addr)&&d.address_type==saved.type){
        a.kind=UiNetKind::BleConnect;strlcpy(a.address,saved.addr,sizeof(a.address));a.address_type=saved.type;
        if(pure_ble_ui_request(a))requested=saved;
        break;
      }
    }
  }else if(int32_t(millis()-duePeer)>=0){
    a.kind=UiNetKind::BleScan;scanningForPeer=pure_ble_ui_request(a);duePeer=millis()+30000;
  }
}
void networkAction(const UiNetAction& a){
  switch(a.kind){
    case UiNetKind::BleSignals:case UiNetKind::BleMonitorRetry:case UiNetKind::VehicleSetting:
      if(demo||wifiActive()||!pure_ble_ui_request(a))Serial.println("BLE request blocked or busy");
      break;
    case UiNetKind::BleScan:case UiNetKind::BleConnect:case UiNetKind::BleDisconnect:
      if(!wifiActive()&&pure_ble_ui_request(a)){
        paused=true;lost=false;scanningForPeer=false;requested=Peer{};
        if(a.kind==UiNetKind::BleConnect){strlcpy(requested.addr,a.address,sizeof(requested.addr));requested.type=a.address_type;}
      }break;
    case UiNetKind::BleAuto:
      if(saved.addr[0]){saved.automatic=!saved.automatic;paused=false;duePeer=millis()+3000;persistPeer();}break;
    case UiNetKind::BleForget:saved=Peer{};requested=Peer{};scanningForPeer=false;lost=false;persistPeer();break;
    case UiNetKind::NfcCancel:nfc_cancel();break;
    case UiNetKind::NfcDelete:nfc_remove(a.setting_field,a.setting_value);break;
    case UiNetKind::WifiScan:wifiScan();break;
    case UiNetKind::WifiConnect:if(!wifiConnect(a.ssid,a.password))wifiUi.phase=UiRadioPhase::Error;break;
    case UiNetKind::WifiDisconnect:wifiForget();break;
    case UiNetKind::OtaCheck:if(wifiAllowed()&&WiFi.status()==WL_CONNECTED){wifiActivity=millis();ota_request_check();}break;
    case UiNetKind::OtaInstall:if(wifiAllowed()&&WiFi.status()==WL_CONNECTED){wifiActivity=millis();ota_request_install(true);}break;
    case UiNetKind::OtaReboot:if(wifiAllowed())ota_request_reboot(true);break;
    case UiNetKind::NfcOn:nfc_command("nfc on");break;
    case UiNetKind::NfcOff:nfc_command("nfc off");break;
    case UiNetKind::NfcEnroll:nfc_command("nfc enroll");break;
    default:break;
  }
}
void process(String line){
  line.trim();
  if((line=="ble"||line.startsWith("ble ")||line.startsWith("ble\t"))&&wifiActive()){Serial.println("Turn off OTA Wi-Fi before BLE.");return;}
  if(line=="ble disconnect"||line=="ble clear"||line=="ble scan"||line.startsWith("ble target ")){paused=true;scanningForPeer=false;requested=Peer{};}
  if(pure_ble_command(line)||nfc_command(line))return;
  if(line=="help"){help();return;}
  if(line=="trace start"){traceStart();return;}
  if(line=="trace stop"){traceStop();return;}
  if(line=="trace dump"){traceDump();return;}
  if(line=="heap status"){char line[180];heap_format(line,sizeof(line),"manual");Serial.println(line);capture_record(line);return;}
  if(line=="touch status"){board_touch_status();return;}
  if(line=="touch trace on"||line=="touch trace off"){board_touch_trace(line=="touch trace on");return;}
  if(line=="touch reinit"){Serial.println(board_touch_reinit()?"TOUCH reinit OK":"TOUCH reinit FAIL");return;}
  if(line.startsWith("touch map ")){
    if(line.length()!=11||line[10]<'0'||line[10]>'7'){Serial.println("Use touch map 0..7");return;}
    uint8_t mode=uint8_t(line[10]-'0');
    if(board_touch_set_map(mode)&&prefsOk&&prefs.putUChar("touch_map",mode)!=1)Serial.println("Touch map save failed");
    return;
  }
  if(line=="theme velocity"){selectTheme(KineticTheme::Velocity);return;}
  if(line=="theme pro"){selectTheme(KineticTheme::Pro);return;}
  if(line=="theme sport"){selectTheme(KineticTheme::Sport);return;}
  if(line=="theme apex"){selectTheme(KineticTheme::Apex);return;}
  if(line=="lang en"){selectLanguage(UiLanguage::English);return;}
  if(line=="lang de"){selectLanguage(UiLanguage::German);return;}
  if(line=="lang pl"){selectLanguage(UiLanguage::Polish);return;}
  if(line=="demo on"||line=="demo off"){
    if(wifiActive()){Serial.println("Disable OTA Wi-Fi first.");return;}
    demo=line=="demo on";if(displayOk)ui_set_demo(demo);
    Serial.println(demo?"DEMO: simulated values, not scooter data":"LIVE: only confirmed readings");
    return;
  }
  if(line.startsWith("wifi set ")){
    const int split=line.indexOf('|',9);
    if(split<=9||line.length()-split-1>63||split-9>32){Serial.println("Invalid Wi-Fi input");return;}
    String ssid=line.substring(9,split),pass=line.substring(split+1);
    if(!wifiConnect(ssid.c_str(),pass.c_str())){Serial.println("Invalid Wi-Fi input or scan in progress");return;}
    Serial.println("Wi-Fi connection requested (RAM only); once connected, ota check");return;
  }
  if(line=="wifi forget"){wifiForget();return;}
  if(line=="wifi status"){Serial.printf("OTA Wi-Fi mode=%d STA=%s\n",int(WiFi.getMode()),WiFi.localIP().toString().c_str());return;}
  if(line=="ota status"){
    const auto s=ota_status();Serial.printf("OTA state=%u progress=%u version=%s message=%s\n",unsigned(s.state),s.progress,s.availableVersion,s.message);return;
  }
  if(line=="ota check"){Serial.println((wifiAllowed()&&WiFi.status()==WL_CONNECTED&&ota_request_check())?"OTA check requested":"OTA check unavailable");return;}
  // Explicit bench-only consent; never install while BLE is connected or simulation is active.
  if(line=="ota install PARKED_POWERED"){
    Serial.println((wifiAllowed()&&WiFi.status()==WL_CONNECTED&&ota_request_install(true))?"OTA install requested":"OTA install unavailable: disconnect BLE, connect OTA Wi-Fi and disable demo");return;
  }
  if(line=="ota reboot PARKED_POWERED"){
    if(wifiAllowed()&&ota_request_reboot(true))return;
    Serial.println("OTA reboot refused");return;
  }
  Serial.println("Unknown command. Type help.");
}
Telemetry demoData(uint32_t now){
  Telemetry t;t.connected=true;t.valid_mask=T_ALL;
  t.speed_kmh=19.0f+6.0f*sinf(now/1800.0f);t.battery_pct=78;
  t.voltage_v=49.2;t.current_a=8.5f;t.power_w=t.voltage_v*t.current_a;
  t.range_km=32;t.trip_km=4.8;t.odo_km=182;t.avg_kmh=18.6;t.temp_c=38;
  t.motor_temp_c=35;t.mode=2;t.left=true;t.headlight=true;return t;
}
// Inspect the actual preferences namespace without writing a probe key.
bool nvsReadable(){
  nvs_handle_t handle;
  if(nvs_open("dashboard",NVS_READONLY,&handle)!=ESP_OK)return false;
  size_t used=0;
  auto rc=nvs_get_used_entry_count(handle,&used);
  uint8_t packed;
  if(rc==ESP_OK)rc=nvs_get_u8(handle,"ui_config",&packed);
  nvs_close(handle);
  return rc==ESP_OK||rc==ESP_ERR_NVS_NOT_FOUND;
}
bool nvsOk=false;
void setup(){
  boot_guard_begin();
  Serial.begin(115200);delay(250);
  displayOk=board_display_begin();
  prefsOk=prefs.begin("dashboard",false);
  nvsOk=prefsOk&&nvsReadable();
  if(prefsOk){uint8_t packed=prefs.getUChar("ui_config",prefs.isKey("sport")?(prefs.getBool("sport",false)?1:0):3);selected=(packed&0xf0)?ui_preferences_decode(255,255):ui_preferences_decode(packed&3,(packed>>2)&3);}
  if(displayOk){
    uint8_t map=prefsOk?prefs.getUChar("touch_map",0):0;
    if(map>7)map=0;
    board_touch_set_map(map);
    ui_set_preferences(selected);ui_init();ui_set_demo(false);
  }
  capture_begin();
  pure_ble_begin();
  if(prefsOk&&prefs.getBytesLength("ble_peer")==sizeof(saved)){
    if(prefs.getBytes("ble_peer",&saved,sizeof(saved))!=sizeof(saved)||saved.addr[17]!=0||saved.type>3||saved.automatic>1)saved=Peer{};
  }
  duePeer=millis()+5000;
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_OFF);
  bool enabled=ota_init(DASHBOARD_VERSION,BOARD_ID,ROOT_CA_BUNDLE_PEM,RELEASE_PUBLIC_KEY_PEM);
  Serial.printf("OTA %s | v%s | %s | %s\n",enabled?"ON":"OFF",DASHBOARD_VERSION,BOARD_ID,ota_status().message);
  if(boot_guard_pending())Serial.println("OTA startup check pending");
  char mem[180];heap_format(mem,sizeof(mem),"setup_done");Serial.println(mem);capture_record(mem);
  help();
}
void loop(){
  if(boot_guard_pending()){
    if(displayOk)lv_timer_handler();
    // Do not service queued actions, auto-connect, or accept commands on probation.
    UiNetAction ignored{};
    ui_take_net_action(ignored);
    boot_guard_poll(displayOk&&nvsOk&&board_display_healthy()&&
                    pure_ble_worker_ready()&&ota_worker_ready());
    delay(5);
    return;
  }
  while(Serial.available()){
    char c=char(Serial.read());
    if(c=='\r'||c=='\n'){
      if(!overflow&&input.length())process(input);
      if(overflow)Serial.println("Command too long");
      input="";overflow=false;
    }else if(!overflow){
      if(input.length()<240)input+=c;else {overflow=true;input="";}
    }
  }
  pure_ble_tick();
  nfc_tick();
  const uint32_t now=millis();
  if(now-lastRefresh>=100){lastRefresh=now;wifiUiTick();if(displayOk){ui_update(demo?demoData(now):pure_ble_telemetry());static UiBleSnapshot b{};b=pure_ble_ui_snapshot();rememberTick(b);ui_set_networks(b,wifiUi);ui_set_nfc(nfc_ui_snapshot());}}
  if(displayOk){
    lv_timer_handler();
    UiPreferences requested;
    if(ui_take_preferences_change(requested))saveUiPreferences(requested);
    UiNetAction action{};if(ui_take_net_action(action))networkAction(action);memset(&action,0,sizeof(action));
  }
  delay(5);
}
