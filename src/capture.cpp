#include "capture.h"
#include "capture_ring.h"
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <ArduinoJson.h>

namespace {
CaptureRing ring;
SemaphoreHandle_t lock=nullptr;
constexpr size_t kCapacity=2048;
}
bool capture_begin(){
  if(lock)return true;
  auto* p=(CaptureRecord*)heap_caps_calloc(kCapacity,sizeof(CaptureRecord),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!p){Serial.println("CAPTURE unavailable: PSRAM allocation failed");return false;}
  lock=xSemaphoreCreateMutex();
  if(!lock){heap_caps_free(p);return false;}
  ring.init(p,kCapacity);return true;
}
void capture_record(const char* line){
  if(!lock||!line||xSemaphoreTake(lock,pdMS_TO_TICKS(15))!=pdTRUE)return;
  ring.append(millis(),line);xSemaphoreGive(lock);
}
void capture_clear(){if(lock&&xSemaphoreTake(lock,pdMS_TO_TICKS(100))==pdTRUE){ring.clear();xSemaphoreGive(lock);}}
uint32_t capture_latest(){
  if(!lock||xSemaphoreTake(lock,pdMS_TO_TICKS(100))!=pdTRUE)return 0;
  uint32_t s=ring.latest();xSemaphoreGive(lock);return s;
}
String capture_page(uint32_t after,uint16_t limit){
  if(!lock)return "{\"available\":false,\"records\":[]}";
  if(limit==0||limit>16)limit=16;
  // Copy under lock, serialize afterwards; no network operations while holding the mutex.
  auto* snapshot=(CaptureRecord*)heap_caps_malloc(sizeof(CaptureRecord)*limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!snapshot)return "{\"available\":false,\"records\":[]}";
  if(xSemaphoreTake(lock,pdMS_TO_TICKS(100))!=pdTRUE){heap_caps_free(snapshot);return "{\"available\":false,\"records\":[]}";}
  const uint32_t first=ring.first(),latest=ring.latest();size_t count=0;
  for(size_t i=0;i<ring.count()&&count<limit;++i){
    CaptureRecord r;
    if(ring.get(i,r)&&r.seq>after)snapshot[count++]=r;
  }
  xSemaphoreGive(lock);
  JsonDocument doc;
  doc["available"]=true;doc["first"]=first;doc["latest"]=latest;
  doc["gap"]=first>after+1;
  JsonArray records=doc["records"].to<JsonArray>();
  for(size_t i=0;i<count;++i){
    JsonObject o=records.add<JsonObject>();
    o["seq"]=snapshot[i].seq;o["ms"]=snapshot[i].ms;o["line"]=snapshot[i].line;
  }
  String result;serializeJson(doc,result);heap_caps_free(snapshot);return result;
}
