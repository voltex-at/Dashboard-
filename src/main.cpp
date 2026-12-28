#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <lvgl.h>
#include "board_display.h"
#include "telemetry.h"
#include "ui_kinetic.h"
#include "pure_ble.h"
#include "ota.h"
#include "capture.h"
#include "gateway.h"
#include "nfc.h"
#include <esp_system.h>

#if __has_include("ota_trust.h")
#include "ota_trust.h"
#else
static constexpr char ROOT_CA_BUNDLE_PEM[]="";
static constexpr char RELEASE_PUBLIC_KEY_PEM[]="";
#endif
#if __has_include("release_version.h")
#include "release_version.h"
#endif
#ifndef DASHBOARD_VERSION
#define DASHBOARD_VERSION "0.2.2"
#endif
constexpr const char* BOARD_ID="waveshare_s3_lcd35_v2";
TelemetryStore live;
Preferences prefs;
bool displayOk=false, demo=false, prefsOk=false;
UiPreferences selected{KineticTheme::Pro,UiLanguage::English};
String input;
bool overflow=false;
uint32_t lastRefresh=0;
String wifiSsid,wifiPass;

void help(){
  Serial.println("Dashboardy " DASHBOARD_VERSION " | Kinetic | Waveshare 3.5 rev2");
  Serial.println("help | theme pro | theme sport | theme apex | lang en | lang de | lang pl | demo on | demo off | wifi set <SSID>|<password> | wifi forget | wifi status");
  Serial.println("touch status | touch trace on | touch trace off | touch map 0..7 | touch reinit");
  Serial.println("ota check | ota status | ota install PARKED_POWERED | ota reboot PARKED_POWERED");
  Serial.println("BLE: ble scan | ble target | ble connect | ble gatt | ble readall | ble read | ble subscribe");
  Serial.println("wifi ap | gateway start | gateway stop | gateway status");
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
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3","pool.ntp.org","time.cloudflare.com");
}
void process(String line){
  line.trim();
  if(pure_ble_command(line)||nfc_command(line))return;
  if(line=="help"){help();return;}
  if(line=="touch status"){board_touch_status();return;}
  if(line=="touch trace on"||line=="touch trace off"){board_touch_trace(line=="touch trace on");return;}
  if(line=="touch reinit"){Serial.println(board_touch_reinit()?"TOUCH reinit OK":"TOUCH reinit FAIL");return;}
  if(line.startsWith("touch map ")){
    if(line.length()!=11||line[10]<'0'||line[10]>'7'){Serial.println("Use touch map 0..7");return;}
    uint8_t mode=uint8_t(line[10]-'0');
    if(board_touch_set_map(mode)&&prefsOk&&prefs.putUChar("touch_map",mode)!=1)Serial.println("Touch map save failed");
    return;
  }
  if(line=="theme pro"){selectTheme(KineticTheme::Pro);return;}
  if(line=="theme sport"){selectTheme(KineticTheme::Sport);return;}
  if(line=="theme apex"){selectTheme(KineticTheme::Apex);return;}
  if(line=="lang en"){selectLanguage(UiLanguage::English);return;}
  if(line=="lang de"){selectLanguage(UiLanguage::German);return;}
  if(line=="lang pl"){selectLanguage(UiLanguage::Polish);return;}
  if(line=="demo on"||line=="demo off"){
    demo=line=="demo on";if(displayOk)ui_set_demo(demo);
    Serial.println(demo?"DEMO: simulated values, not scooter data":"LIVE: only confirmed readings");
    return;
  }
  if(line.startsWith("wifi set ")){
    const int split=line.indexOf('|',9);
    if(split<=9||line.length()-split-1>63||split-9>32){Serial.println("Invalid Wi-Fi input");return;}
    wifiSsid=line.substring(9,split);wifiPass=line.substring(split+1);
    // Credentials remain in device RAM; never print them or persist them.
    gateway_stop();WiFi.softAPdisconnect(true);connectWifi();Serial.println("Wi-Fi connection requested (RAM only); once connected, gateway start");return;
  }
  if(line=="wifi ap"){
    gateway_stop();WiFi.disconnect(true,true);WiFi.mode(WIFI_AP);
    char pass[25];uint8_t raw[12];esp_fill_random(raw,sizeof(raw));
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<sizeof(raw);++i){pass[i*2]=digits[raw[i]>>4];pass[i*2+1]=digits[raw[i]&15];}pass[24]=0;
    char name[32];snprintf(name,sizeof(name),"Dashboardy-%04X",unsigned(ESP.getEfuseMac()&0xffff));
    if(!WiFi.softAP(name,pass,1,0,2)){Serial.println("Wi-Fi AP failed");return;}
    Serial.printf("Private Wi-Fi AP SSID: %s  WPA2 password: %s\n",name,pass);
    if(gateway_start(DASHBOARD_VERSION))gateway_print_access();else Serial.println("Gateway failed to start");
    return;
  }
  if(line=="gateway start"){if(gateway_start(DASHBOARD_VERSION))gateway_print_access();else Serial.println("Connect Wi-Fi first or use wifi ap");return;}
  if(line=="gateway stop"){gateway_stop();Serial.println("Gateway stopped");return;}
  if(line=="gateway status"){gateway_print_access();return;}
  if(line=="wifi forget"){gateway_stop();WiFi.softAPdisconnect(true);WiFi.disconnect(true,true);WiFi.mode(WIFI_OFF);wifiSsid="";wifiPass="";return;}
  if(line=="wifi status"){Serial.printf("Wi-Fi mode=%d STA=%s AP=%s\n",int(WiFi.getMode()),WiFi.localIP().toString().c_str(),WiFi.softAPIP().toString().c_str());return;}
  if(line=="ota status"){
    const auto s=ota_status();Serial.printf("OTA state=%u progress=%u version=%s message=%s\n",unsigned(s.state),s.progress,s.availableVersion,s.message);return;
  }
  if(line=="ota check"){Serial.println(ota_request_check()?"OTA check requested":"OTA check unavailable");return;}
  // Explicit bench-only consent; never install while BLE is connected or simulation is active.
  if(line=="ota install PARKED_POWERED"){
    Serial.println((!pure_ble_connected()&&!gateway_active()&&!demo&&ota_request_install(true))?"OTA install requested":"OTA install unavailable: disconnect BLE, stop gateway and disable demo");return;
  }
  if(line=="ota reboot PARKED_POWERED"){
    if(!pure_ble_connected()&&!gateway_active()&&!demo&&ota_request_reboot(true))return;
    Serial.println("OTA reboot refused");return;
  }
  Serial.println("Unknown command. Type help.");
}
Telemetry demoData(uint32_t now){
  Telemetry t;t.connected=true;t.valid_mask=T_ALL;
  t.speed_kmh=19.0f+6.0f*sinf(now/1800.0f);t.battery_pct=78;
  t.voltage_v=49.2;t.current_a=8.5f;t.power_w=t.voltage_v*t.current_a;
  t.range_km=32;t.trip_km=4.8;t.odo_km=182;t.avg_kmh=18.6;t.temp_c=38;
  t.mode=2;t.left=((now/400)%2)==0;t.headlight=true;return t;
}
void setup(){
  Serial.begin(115200);delay(250);
  displayOk=board_display_begin();
  prefsOk=prefs.begin("dashboard",false);
  if(prefsOk){uint8_t packed=prefs.getUChar("ui_config",prefs.getBool("sport",false)?1:0);selected=(packed&0xf0)?ui_preferences_decode(255,255):ui_preferences_decode(packed&3,(packed>>2)&3);}
  if(displayOk){
    uint8_t map=prefsOk?prefs.getUChar("touch_map",0):0;
    if(map>7)map=0;
    board_touch_set_map(map);
    ui_set_preferences(selected);ui_init();ui_set_demo(false);
  }
  capture_begin();
  pure_ble_begin();
  WiFi.persistent(false);
  ota_init(DASHBOARD_VERSION,BOARD_ID,ROOT_CA_BUNDLE_PEM,RELEASE_PUBLIC_KEY_PEM);
  // Do not mark the image healthy before a physical display/touch/worker acceptance test.
  help();
}
void loop(){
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
  live.set_connected(pure_ble_connected());
  if(displayOk){
    if(now-lastRefresh>=100){lastRefresh=now;ui_update(demo?demoData(now):live.snapshot(now));}
    lv_timer_handler();
    UiPreferences requested;
    if(ui_take_preferences_change(requested))saveUiPreferences(requested);
  }
  delay(5);
}
