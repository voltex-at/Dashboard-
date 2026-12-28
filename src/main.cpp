#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <lvgl.h>
#include "board_display.h"
#include "telemetry.h"
#include "ui_kinetic.h"
#include "pure_ble.h"
#include "ota.h"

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
#define DASHBOARD_VERSION "0.1.0"
#endif
constexpr const char* BOARD_ID="waveshare_s3_lcd35_v2";
TelemetryStore live;
Preferences prefs;
bool displayOk=false, demo=false, prefsOk=false;
bool sport=false;
String input;
bool overflow=false;
uint32_t lastRefresh=0;
String wifiSsid,wifiPass;

void help(){
  Serial.println("Dashboardy " DASHBOARD_VERSION " | Kinetic | Waveshare 3.5 rev2");
  Serial.println("help | theme pro | theme sport | demo on | demo off | wifi set <SSID>|<password> | wifi forget | wifi status");
  Serial.println("ota check | ota status | ota install PARKED_POWERED | ota reboot PARKED_POWERED");
  Serial.println("BLE: ble scan / ble target / ble connect / ble gatt / ble read / ble subscribe / ble status / ble disconnect / ble clear");
}
void selectTheme(bool value){
  sport=value;if(prefsOk)prefs.putBool("sport",sport);
  if(displayOk)ui_set_theme(sport?KineticTheme::Sport:KineticTheme::Pro);
}
void connectWifi(){
  if(!wifiSsid.length())return;
  WiFi.mode(WIFI_STA);WiFi.begin(wifiSsid.c_str(),wifiPass.c_str());
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3","pool.ntp.org","time.cloudflare.com");
}
void process(String line){
  line.trim();
  if(pure_ble_command(line))return;
  if(line=="help"){help();return;}
  if(line=="theme pro"){selectTheme(false);return;}
  if(line=="theme sport"){selectTheme(true);return;}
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
    connectWifi();Serial.println("Wi-Fi connection requested (RAM only)");return;
  }
  if(line=="wifi forget"){WiFi.disconnect(true,true);wifiSsid="";wifiPass="";return;}
  if(line=="wifi status"){Serial.println(WiFi.status()==WL_CONNECTED?"Wi-Fi connected":"Wi-Fi offline");return;}
  if(line=="ota status"){
    const auto s=ota_status();Serial.printf("OTA state=%u progress=%u version=%s message=%s\n",unsigned(s.state),s.progress,s.availableVersion,s.message);return;
  }
  if(line=="ota check"){Serial.println(ota_request_check()?"OTA check requested":"OTA check unavailable");return;}
  // Explicit bench-only consent; never install while BLE is connected or simulation is active.
  if(line=="ota install PARKED_POWERED"){
    Serial.println((!pure_ble_connected()&&!demo&&ota_request_install(true))?"OTA install requested":"OTA install unavailable: disconnect BLE and disable demo");return;
  }
  if(line=="ota reboot PARKED_POWERED"){
    if(!pure_ble_connected()&&!demo&&ota_request_reboot(true))return;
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
  prefsOk=prefs.begin("dashboard",false);if(prefsOk)sport=prefs.getBool("sport",false);
  if(displayOk){ui_init();ui_set_theme(sport?KineticTheme::Sport:KineticTheme::Pro);ui_set_demo(false);}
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
  const uint32_t now=millis();
  live.set_connected(pure_ble_connected());
  if(displayOk){
    if(now-lastRefresh>=100){lastRefresh=now;ui_update(demo?demoData(now):live.snapshot(now));}
    lv_timer_handler();
  }
  delay(5);
}
