#include "gateway.h"
#include "gateway_page.h"
#include "capture.h"
#include "pure_ble.h"
#include "nfc.h"
#include "ota.h"
#include "memory_diag.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <atomic>

namespace {
std::atomic<bool> enabled{false}, listener_ready{false}, listener_failed{false};
class CheckedWebServer: public WebServer {
 public: explicit CheckedWebServer(uint16_t port):WebServer(port){}
 bool listening(){return static_cast<bool>(_server);}
};
TaskHandle_t worker=nullptr;
char token[33]{},sessionId[17]{};
const char* fwVersion="";
void randomHex(char* out,size_t bytes){
  uint8_t raw[16];esp_fill_random(raw,bytes);
  constexpr char digits[]="0123456789abcdef";
  for(size_t i=0;i<bytes;++i){out[2*i]=digits[raw[i]>>4];out[2*i+1]=digits[raw[i]&15];}out[2*bytes]=0;
}
bool authorized(WebServer& s){
  const String given=s.header("X-Dashboard-Token");
  unsigned diff=given.length()^32;
  for(size_t i=0;i<32;++i)diff|=uint8_t(i<given.length()?given[i]:0)^uint8_t(token[i]);
  if(diff||!enabled.load()){s.send(401,"text/plain","Invalid session token");return false;}
  return true;
}
void headers(WebServer& s){
  s.sendHeader("Cache-Control","no-store");
  s.sendHeader("X-Content-Type-Options","nosniff");
  s.sendHeader("Referrer-Policy","no-referrer");
  s.sendHeader("X-Frame-Options","DENY");
}
String address(){
  if(WiFi.status()==WL_CONNECTED)return WiFi.localIP().toString();
  return WiFi.softAPIP().toString();
}
uint32_t parseAfter(const String& s){
  if(!s.length()||s.length()>10)return 0;
  uint64_t n=0;for(size_t i=0;i<s.length();++i){char c=s[i];if(c<'0'||c>'9')return 0;n=n*10+c-'0';if(n>UINT32_MAX)return 0;}
  return uint32_t(n);
}
void run(void*){
  CheckedWebServer server(80);
  const char* names[]={"X-Dashboard-Token"};
  server.collectHeaders(names,1);
  server.on("/",HTTP_GET,[&](){
    headers(server);server.sendHeader("Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'");
    server.send_P(200,"text/html; charset=utf-8",GATEWAY_PAGE);
  });
  server.on("/api/status",HTTP_GET,[&](){
    headers(server);if(!authorized(server))return;
    JsonDocument doc;doc["version"]=fwVersion;doc["session"]=sessionId;doc["connected"]=pure_ble_connected();doc["latest"]=capture_latest();doc["ip"]=address();doc["nfc"]=nfc_status();
    const auto live=pure_ble_telemetry();auto l=doc["live"].to<JsonObject>();
    l["valid_mask"]=live.valid_mask;
    if(live.valid_mask&T_MODE)l["mode"]=live.mode;else l["mode"]=nullptr;
    if(live.valid_mask&T_LEFT)l["left"]=live.left;else l["left"]=nullptr;
    if(live.valid_mask&T_RIGHT)l["right"]=live.right;else l["right"]=nullptr;
    if(live.valid_mask&T_HEADLIGHT)l["headlight"]=live.headlight;else l["headlight"]=nullptr;
    if(live.valid_mask&T_CRUISE)l["cruise_enabled"]=live.cruise_enabled;else l["cruise_enabled"]=nullptr;
    if(live.valid_mask&T_SPEED)l["speed_test"]=live.speed_kmh;else l["speed_test"]=nullptr;
    if(live.valid_mask&T_BATTERY)l["battery_test"]=live.battery_pct;else l["battery_test"]=nullptr;
    int16_t raw=0;if(pure_ble_motion_raw(raw))l["motion_raw"]=raw;else l["motion_raw"]=nullptr;
    const auto heap=heap_snapshot();auto h=doc["heap"].to<JsonObject>();h["internal_free"]=heap.internal_free;h["internal_largest"]=heap.internal_largest;h["internal_minimum"]=heap.internal_minimum;h["psram_free"]=heap.psram_free;
    const auto ota=ota_status();auto otaObj=doc["ota"].to<JsonObject>();
    otaObj["state"]=static_cast<uint8_t>(ota.state);otaObj["progress"]=ota.progress;
    otaObj["available"]=ota.availableVersion;otaObj["message"]=ota.message;
    String s;serializeJson(doc,s);server.send(200,"application/json",s);
  });
  server.on("/api/logs",HTTP_GET,[&](){
    headers(server);if(!authorized(server))return;server.send(200,"application/json",capture_page(parseAfter(server.arg("after")),16));
  });
  uint32_t last=0;
  server.on("/api/command",HTTP_POST,[&](){
    headers(server);if(!authorized(server))return;
    // Explicit whitelist is the shared BLE command parser; no serial, NFC,
    // Wi-Fi, arbitrary characteristic write or OTA commands exposed via HTTP.
    String cmd=server.arg("plain");cmd.trim();
    if(cmd.length()>120||cmd.indexOf('\r')>=0||cmd.indexOf('\n')>=0){server.send(400,"text/plain","Invalid command");return;}
    uint32_t now=millis();if(last&&now-last<180){server.send(429,"text/plain","Wait before issuing another command");return;}
    last=now;auto result=pure_ble_submit(cmd);
    if(result==BleSubmit::Invalid){server.send(400,"text/plain","Unknown or invalid read-only BLE command");return;}
    if(result==BleSubmit::Busy){server.send(503,"text/plain","BLE worker busy");return;}
    server.send(202,"application/json","{\"queued\":true}");
  });
  server.on("/api/mark",HTTP_POST,[&](){
    headers(server);if(!authorized(server))return;
    String mark=server.arg("plain");mark.trim();
    if(!mark.length()||mark.length()>160){server.send(400,"text/plain","Annotation must be 1–160 characters");return;}
    for(size_t i=0;i<mark.length();++i)if(uint8_t(mark[i])<32||uint8_t(mark[i])==127){server.send(400,"text/plain","Invalid annotation");return;}
    String line="USER MARK ";line+=mark;capture_record(line.c_str());server.send(200,"application/json","{\"ok\":true}");
  });
  server.on("/api/clear",HTTP_POST,[&](){
    headers(server);if(!authorized(server))return;
    if(server.arg("plain")!="clear"){server.send(400,"text/plain","Explicit clear required");return;}
    capture_clear();JsonDocument doc;doc["latest"]=capture_latest();String result;serializeJson(doc,result);server.send(200,"application/json",result);
  });
  server.onNotFound([&](){headers(server);server.send(404,"text/plain","Not found");});
  bool listening=false;
  for(;;){
    if(enabled.load()){
      if(!listening){
        server.begin();listening=server.listening();listener_ready.store(listening);
        if(!listening){
          server.stop();listener_failed.store(true);enabled.store(false);
          Serial.println("GATEWAY ERROR HTTP port 80 could not listen; check heap/network");
          char line[180];heap_format(line,sizeof(line),"HTTP_listen_failed");Serial.println(line);capture_record(line);
        }else{
          char line[180];heap_format(line,sizeof(line),"HTTP_listening");Serial.println(line);capture_record(line);
          Serial.printf("GATEWAY listening http://%s\n",address().c_str());
        }
      }
      if(listening&&enabled.load()){listener_ready.store(true);server.handleClient();}
    }else if(listening){server.stop();listening=false;listener_ready.store(false);}
    vTaskDelay(pdMS_TO_TICKS(8));
  }
}
}
bool gateway_start(const char* version){
  if(enabled.load())return true;
  if(WiFi.getMode()==WIFI_OFF||(!(WiFi.getMode()&WIFI_AP)&&WiFi.status()!=WL_CONNECTED))return false;
  if(!worker){
    fwVersion=version;randomHex(token,16);randomHex(sessionId,8);
    if(xTaskCreate(run,"diag-http",9216,nullptr,1,&worker)!=pdPASS){worker=nullptr;return false;}
  }
  listener_failed.store(false);enabled.store(true);return true;
}
void gateway_stop(){enabled.store(false);listener_ready.store(false);}
bool gateway_listening(){return enabled.load()&&listener_ready.load();}
bool gateway_active(){return enabled.load();}
void gateway_print_access(){
  if(!enabled.load()){Serial.println(listener_failed.load()?"Gateway failed to listen on port 80":"Gateway disabled");return;}
  if(!gateway_listening()){Serial.println("Gateway starting; retry gateway status shortly");return;}
  Serial.printf("Gateway http://%s  session token: %s\n",address().c_str(),token);
  Serial.println("Local private network only; do not forward port 80. Token is RAM-only.");
}
bool gateway_local_token(char* out,size_t size){
  if(!out||size<33)return false;
  out[0]=0;if(!gateway_listening())return false;
  strlcpy(out,token,size);return true;
}
