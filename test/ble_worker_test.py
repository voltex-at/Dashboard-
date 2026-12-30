"""Run from Dashboardy source root with python3 test/ble_worker_test.py. No hardware I/O."""
from pathlib import Path
import tempfile, subprocess
source=Path('src/pure_ble.cpp').read_text()
def take(a,b):
    s=source.index(a)
    return source[s:source.index(b,s)]
assert source.count("client->disconnect()")==1
assert "client->disconnect()" in take("case Operation::Disconnect:", "case Operation::Clear:")
assert "BleView" not in source and "signals_only" not in source
code=r"""
#include <atomic>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "ui_connectivity.h"
#include "air6_settings.h"
#include "air6_rx.h"
#include "air6_channels.h"
using String=std::string;
using esp_ble_addr_type_t=int;
bool validAddress(const String&){return false;}
void strlcpy(char* a,const char* b,unsigned n){std::snprintf(a,n,"%s",b);}
UiBleSnapshot* scan_snapshot=nullptr;
air6_rx::Sample a0{},*air6_snapshot=&a0;
air6_rx::BatterySample a1{},*air6_battery_snapshot=&a1;
air6_f1f2::Sample l{},c{},*f1_live=&l,*f1_config=&c;
const int pdTRUE=1;
template<class T>int xQueuePeek(T* src,T* out,int){*out=*src;return 1;}
template<class T>void xQueueOverwrite(T* dst,T* src){*dst=*src;}
uint32_t tick=0;
uint32_t millis(){return tick;}
void logf(const char*,...){}
void logPayload(const char*,...){}
int pdMS_TO_TICKS(int x){return x;}
void vTaskDelay(int){}
std::vector<int> cccd;
std::vector<std::vector<uint8_t>> writes;
struct BLEUUID{unsigned id; std::string toString(){
 char s[44];sprintf(s,"0000%04x-0000-1000-8000-00805f9b34fb",id);return s;}
 BLEUUID(unsigned n):id(n){}
};
struct Desc{void writeValue(uint8_t* d,size_t n,bool){assert(n==2);cccd.push_back(d[0]);}} descriptor;
struct BLERemoteCharacteristic{
 unsigned id;
 BLEUUID getUUID(){return id;}
 BLERemoteCharacteristic* getRemoteService(){static BLERemoteCharacteristic svc;svc.id=id&~15;return &svc;}
 bool canWriteNoResponse(){return true;}
 bool canWrite(){return true;}
 bool canNotify(){return true;}
 bool canIndicate(){return false;}
 Desc* getDescriptor(BLEUUID u){assert(u.id==0x2902);return &descriptor;}
 void writeValue(uint8_t* d,size_t n,bool respond){assert(id==0xf1f1);if(n==15||n==10)assert(respond);if(n==10||n==15)writes.emplace_back(d,d+n);}
} rx{0xfff2},live{0xf1f2},tx{0xf1f1};
"""
code+=take("enum class Operation","struct Log")+take("std::atomic<bool> ui_pending","BLEClient* client")+take("std::atomic<uint8_t> monitor_state","char target[18]")
code+=r"""
bool connected(){return link_up.load();}
bool targetWasScannedZyd(){return true;}
BLERemoteCharacteristic* resolve(const Request& r){return !strcmp(r.second,"fff2")?&rx:&tx;}
int extended=0;
void subscribe(const Request& r){assert(!strcmp(r.second,"f1f2"));++extended;}
Request req{};
bool enqueue(Request r){req=r;return true;}
"""
code+=take("void printCandidate(","bool connected() {")+take("bool monitorWrite(","void runWorker(")+take("UiBleSnapshot pure_ble_ui_snapshot(){","bool pure_ble_motion_raw(")
code+=r"""
uint8_t ldata[25]={0xab,0,25,1,1,79,0,0,0,0,1,255,0,6,15,14,0,0,0,0,127,12,1};
uint8_t config[25]={0xab,1,25,3,6,15,25,0,0,0,1};
uint8_t basic[25]={0xab,0xa0,25,0,0,0,0x41};
void notify(BLERemoteCharacteristic* ch,uint8_t* d){
 auto crc=zyd_candidate::checksum(d,23);d[23]=crc;d[24]=crc>>8;
 onNotify(ch,d,20,true);onNotify(ch,d+20,5,true);
}
void step(){tick+=100;notify(&live,ldata);notify(&live,config);monitorTick();}
void send(int f,int v){
 UiNetAction a{};a.kind=UiNetKind::VehicleSetting;a.setting_field=f;a.setting_value=v;
 a.session=1;a.source_imperial=bool(ldata[22]&64);a.source_mode=ldata[4];a.lamp_choice=a.source_mode?0:1;
 assert(pure_ble_ui_request(a));submitSetting(req);ui_pending=false;
}
int main(int argc,char** argv){
 if(argc==2){
    link_up=true;monitor_generation=link_generation=1;candidate_enabled=true;monitor_tx=&tx;
    FILE* file=fopen(argv[1],"rb");assert(file);unsigned frames=0,ordinary=0,advanced=0,normal=0;
    while(fread(&tick,4,1,file)==1){
        uint8_t n=0,d[25];assert(fread(&n,1,1,file)==1&&n<=25&&fread(d,1,n,file)==n);
        if(n==10) continue;
        assert(n==25);onNotify(&live,d,n,true);monitorTick();
        auto ui=pure_ble_ui_snapshot();assert(!ui.basic);++frames;
        if(ui.control_ready)++ordinary;
        if(ui.advanced_ready)++advanced;
        if(ui.live&&l.frame.mode)++normal;
    }
    fclose(file);
    printf("F1 replay: %u frames, ordinary ready on %u, advanced ready on %u, Normal/Sport on %u. No setting writes.\n",frames,ordinary,advanced,normal);
    assert(advanced>0&&ordinary>=advanced&&advanced<=normal&&writes.empty());return 0;
 }

 link_up=true;monitor_generation=link_generation=1;starting_extended=true;
 assert(pure_ble_ui_snapshot().signal_trace==SignalTrace::Silent);
 uint8_t bad[5]={1,2,3,4,5};
 onNotify(&rx,bad,5,true);assert(pure_ble_ui_snapshot().signal_trace==SignalTrace::Packets);
 uint8_t bat[25]={0xab,0xa1,25};notify(&rx,bat);assert(pure_ble_ui_snapshot().signal_trace==SignalTrace::A1Only);
 notify(&rx,basic);assert(pure_ble_ui_snapshot().signal_trace==SignalTrace::Current);
 tick=1799;monitorTick();assert(!extended);tick=1800;monitorTick();assert(extended==1);
 for(int i=0;i<26;i++)step();
 auto ui=pure_ble_ui_snapshot();
 assert(ui.signal_trace==SignalTrace::BeforeF1);
 assert(ui.connected&&!ui.basic&&ui.live&&ui.config&&ui.advanced_ready);
 assert(cccd.empty());
 send(7,20);assert(writes.size()==1&&writes.back()[7]==20&&setting_pending);
 step();assert(setting_pending);config[6]=20;step();assert(setting_result==2);
 send(4,1);assert(writes.size()==2&&(writes.back()[3]&32)&&writes.back()[7]==20);
 ldata[22]|=32;step();assert(setting_pending==false&&setting_result==2);
 send(7,19);for(int i=0;i<52;++i)step();assert(writes.size()==3&&setting_result==8);
 assert(last_request==19&&last_read==20&&last_field==7);
 for(int m=0;m<3;m++){
   ldata[4]=m;ldata[22]=m;step();
   for(int value:{1,0}){
    assert(pure_ble_ui_snapshot().control_ready);send(3,value);assert(setting_pending);
    assert(writes.back()[3]==(128+m+64*value));ldata[22]=m+64*value;step();
    assert(setting_result==2&&pure_ble_telemetry().imperial==bool(value));
   }
 }
 assert(writes.size()==9);
 notify(&rx,basic);auto t=pure_ble_telemetry();
 assert(t.extended_live&&t.configuration_valid&&t.left&&!t.right&&t.battery_pct==79&&t.motor_temp_c==14);
 basic[6]=0x81;notify(&rx,basic);t=pure_ble_telemetry();assert(t.extended_live&&t.right&&!t.left);
 basic[19]=3;notify(&rx,basic);
 assert(!pure_ble_ui_snapshot().advanced_ready);send(8,20);assert(writes.size()==9&&setting_result==3);
 for(int i=0;i<26;i++)step();
 assert(pure_ble_ui_snapshot().signal_trace==SignalTrace::Expired);
 assert(pure_ble_ui_snapshot().advanced_ready);
 send(8,20);assert(writes.size()==10&&writes.back().size()==15&&setting_pending);
 step();onNotify(&live,writes.back().data(),15,true);step();assert(setting_pending);
 uint8_t reply[]={1,0x17,2,0,200,0,0};const uint16_t crc=zyd_candidate::checksum(reply,5);
 onNotify(&live,reply,7,true);step();assert(setting_pending);
 reply[5]=crc;reply[6]=crc>>8;onNotify(&live,reply,7,true);step();
 assert(setting_result==5&&!setting_pending);
 send(8,19);onNotify(&live,reply,7,true);step();assert(setting_result==6&&!setting_pending);
 send(8,20);for(int i=0;i<32;++i)step();
 assert(writes.size()==12&&setting_result==12&&!setting_pending);
 onNotify(&live,reply,7,true);step();assert(setting_result==12);
 ++link_generation;send(8,20);assert(writes.size()==12&&!pure_ble_telemetry().extended_live);
 // The indicator stream may vanish after LIVE starts. Keep polling LIVE on this same link.
 monitor_generation=link_generation=1;
 basic[19]=0;
 for(int i=0;i<60;i++){
    basic[6]=i%2?0x42:0x82;
    notify(&rx,basic);step();auto state=pure_ble_telemetry();
    assert(state.left==bool(i%2)&&state.right!=state.left&&state.extended_live&&state.configuration_valid);
    assert((state.valid_mask&T_POWER)&&state.power_w>5&&state.power_w<5.2f);
    assert(pure_ble_ui_snapshot().session==1);
 }
 for(int i=0;i<30;i++)step();
 assert(!pure_ble_ui_snapshot().basic&&pure_ble_ui_snapshot().advanced_ready);
 assert(pure_ble_telemetry().valid_mask&T_POWER);
 Request refresh{};refresh.op=Operation::Signals;refresh.session=1;
 send(4,1);refreshStream(refresh);assert(cccd.empty());
 for(int i=0;i<51;i++)step();
 assert(setting_result==8&&last_read==0&&last_request==1);
 config[6]=25;ldata[22]|=64;
 for(int i=0;i<30;i++)step();
 assert(pure_ble_ui_snapshot().advanced_ready);
 req.session=1;req.field=7;req.value=30;req.source_imperial=false;
 submitSetting(req);assert(setting_result==3&&writes.size()==13);
 send(7,30);assert(setting_pending&&writes.back()[7]==30&&(writes.back()[3]&64));
 for(int i=0;i<51;i++)step();
 assert(setting_result==8&&last_request==30&&last_read==25);
 refreshStream(refresh);assert(cccd.size()==1&&cccd[0]==1);
 notify(&rx,basic);step();
 assert(pure_ble_telemetry().left&&(pure_ble_telemetry().valid_mask&T_POWER));
 assert(extended==1&&link_generation==1&&writes.size()==14);
 puts("PASS: one link, left/right + electrical power, A0 expiry/recovery, no UI reconnect, stale unit veto, 30/25 and 1/0 readbacks.");
 puts("PASS: mock GATT. F1 without A0, fresh motion veto, A0 expiry, signals, telemetry, start, units, profile, ESC match/mismatch, echo, CRC, timeout, session.");
}
"""
with tempfile.TemporaryDirectory() as work:
    path=Path(work)/'worker.cpp'
    path.write_text(code)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-Iinclude',str(path),'-o',work+'/worker'],check=True)
    subprocess.run([work+'/worker'],check=True)
    import sys
    for arg in sys.argv[1:]:subprocess.run([work+'/worker',arg],check=True)
