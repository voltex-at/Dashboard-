#include "frame_trace.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
namespace {
struct Record {uint32_t ms,session; uint8_t bytes[25];};
constexpr size_t capacity=2048;
Record* rows=nullptr;
portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
bool recording=false;
size_t count=0;
}
void traceFrame(const uint8_t* frame,uint32_t session,uint32_t ms){
    portENTER_CRITICAL(&guard);
    if(recording){
        auto& row=rows[count++];
        row.ms=ms;row.session=session;
        memcpy(row.bytes,frame,25);
        if(count==capacity)recording=false;
    }
    portEXIT_CRITICAL(&guard);
}
void traceStart(){
    if(!rows)rows=static_cast<Record*>(heap_caps_malloc(capacity*sizeof(Record),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!rows){Serial.println("TRACE ERROR no PSRAM");return;}
    portENTER_CRITICAL(&guard);
    bool busy=recording;
    if(!busy){count=0;recording=true;}
    portEXIT_CRITICAL(&guard);
    Serial.println(busy?"TRACE already active":"TRACE START A0 AB00 AB01");
}
void traceStop(){
    portENTER_CRITICAL(&guard);
    recording=false;
    size_t n=count;
    portEXIT_CRITICAL(&guard);
    Serial.printf("TRACE STOP count=%u full=%d\n",unsigned(n),n==capacity);
}
void traceDump(){
    traceStop();
    Serial.println("TRACE BEGIN ms,session,type,hex");
    for(size_t i=0;i<count;++i){
        const auto& r=rows[i];
        char hex[51];frameHex(r.bytes,25,hex);
        Serial.printf("TRACE %lu,%lu,%s,%s\n",(unsigned long)r.ms,(unsigned long)r.session,
            r.bytes[1]==0xa0?"A0":r.bytes[1]==0?"AB00":"AB01",hex);
        if(i%16==15)delay(1);
    }
    Serial.printf("TRACE END count=%u\n",unsigned(count));
}
