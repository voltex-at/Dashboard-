#include "air6_rx.h"
#include <array>
#include <cassert>
#include <cstdio>
using namespace air6_rx;
// Synthetic regression packets; no user-specific raw frame or identifier.
using Packet=std::array<uint8_t,kFrameBytes>;
Packet frame(uint8_t flags,uint8_t type=0xA0){
  Packet d{};d[0]=0xAB;d[1]=type;d[2]=kFrameBytes;d[6]=flags;
  uint16_t crc=zyd_candidate::checksum(d.data(),23);
  d[23]=uint8_t(crc);d[24]=uint8_t(crc>>8);return d;
}
int main(){
  auto left=frame(0x41),right=frame(0x81);
  Stream stream;int count=0;
  auto receive=[&](const uint8_t* p){
    Sample point{};assert(parse(p,kFrameBytes,point,8,900));
    auto v=snapshot(point,true,8,900);
    assert(v.left==(count%2==0)&&v.right==(count%2==1));++count;
  };
  stream.feed(left.data(),20,6,0,receive);stream.feed(left.data()+20,5,7,10,receive);
  stream.feed(left.data(),20,7,20,receive);stream.feed(left.data()+20,5,7,700,receive);
  assert(!count);
  uint8_t pair[50];std::memcpy(pair,left.data(),25);std::memcpy(pair+25,right.data(),25);
  auto broken=left;broken[9]^=1;stream.feed(broken.data(),25,8,800,receive);
  for(unsigned split=0;split<=50;++split){
    stream.feed(pair,split,8,850,receive);stream.feed(pair+split,50-split,8,900,receive);
    assert(count==int((split+1)*2));
  }
  Sample s{};
  assert(!snapshot(s,true,1,100).valid_mask);
  for(unsigned mode=0;mode<3;++mode)for(unsigned bits=0;bits<16;++bits){
    uint8_t f=uint8_t(((bits&8)?0x20:0)|mode|((bits&1)?0x10:0)|((bits&2)?0x40:0)|((bits&4)?0x80:0));
    auto d=frame(f);assert(parse(d.data(),d.size(),s,1,100));
    auto t=snapshot(s,true,1,200);
    assert(t.valid_mask==(T_MODE|T_LEFT|T_RIGHT|T_HEADLIGHT|T_SPEED|T_CRUISE)&&t.mode==int(mode));
    assert(t.headlight==bool(bits&1)&&t.left==bool(bits&2)&&t.right==bool(bits&4)&&t.cruise_enabled==bool(bits&8));
  }
  // The physical OFF -> ON -> OFF test, synthetic CRC-valid frames.
  for(uint8_t flags:{0x01,0x21,0x01}){auto d=frame(flags);assert(parse(d.data(),d.size(),s,1,100));auto t=snapshot(s,true,1,200);assert((t.valid_mask&T_CRUISE)&&t.cruise_enabled==bool(flags&0x20)&&t.mode==1);}
  auto moving=frame(0x22);moving[19]=48;moving[8]=2;uint16_t movedCrc=zyd_candidate::checksum(moving.data(),23);
  moving[23]=uint8_t(movedCrc);moving[24]=uint8_t(movedCrc>>8);
  assert(parse(moving.data(),moving.size(),s,1,100)&&s.motion_raw==48);
  auto provisional=snapshot(s,true,1,200);
  assert((provisional.valid_mask&T_SPEED)&&provisional.speed_kmh==2&&provisional.speed_provisional&&provisional.motion_detected);
  moving[18]=0xFF;moving[19]=0xFA;moving[8]=0;
  movedCrc=zyd_candidate::checksum(moving.data(),23);moving[23]=uint8_t(movedCrc);moving[24]=uint8_t(movedCrc>>8);
  assert(parse(moving.data(),moving.size(),s,1,100)&&s.motion_raw==-6);
  assert(snapshot(s,true,1,200).motion_detected&&snapshot(s,true,1,200).speed_kmh==0);
  auto d=frame(0x23);assert(parse(d.data(),d.size(),s,1,100));
  assert(!(snapshot(s,true,1,200).valid_mask&T_MODE));
  d=frame(0xB2);assert(parse(d.data(),d.size(),s,2,100));
  assert(snapshot(s,true,2,1600).right);
  assert(!snapshot(s,true,2,1601).valid_mask);
  assert(!snapshot(s,false,2,200).valid_mask);
  assert(!snapshot(s,true,3,200).valid_mask);
  // A1 and related-model A0=00 frames must never overwrite A0 state.
  auto a1=frame(0x72,0xA1);assert(!parse(a1.data(),a1.size(),s,2,300));
  auto other=frame(0x72,0x00);assert(!parse(other.data(),other.size(),s,2,300));
  assert(!parse(d.data(),24,s,2,300));assert(!parse(nullptr,25,s,2,300));
  d[6]^=0x40;assert(!parse(d.data(),d.size(),s,2,300));
  assert(snapshot(s,true,2,300).right&&!snapshot(s,true,2,300).left);
  d=frame(0x72);assert(parse(d.data(),d.size(),s,4,UINT32_MAX-10));
  assert(snapshot(s,true,4,25).left);
  assert(!snapshot(s,true,4,2000).valid_mask);
  // Authorization uses fresh notifications, not the age of an icon.
  StopHistory stop;
  Sample a{};
  a.valid=true;a.generation=3;
  const uint32_t first=UINT32_MAX-620;
  for(unsigned i=0;i<11;++i){
    a.stamp=first+i*100;stop.observe(a);
    assert(stopped(a,3,a.stamp)==(i==10));
  }
  assert(stopped(a,3,a.stamp+500)&&!stopped(a,3,a.stamp+501));
  assert(!stopped(a,4,a.stamp));
  a.stamp+=501;stop.observe(a);assert(!stopped(a,3,a.stamp));
  for(unsigned i=0;i<10;++i){a.stamp+=100;stop.observe(a);}
  assert(stopped(a,3,a.stamp));
  ++a.generation;stop.observe(a);assert(!stopped(a,4,a.stamp));
  for(unsigned i=0;i<10;++i){a.stamp+=100;stop.observe(a);}
  a.motion_raw=-1;stop.observe(a);assert(!stopped(a,4,a.stamp));
  a.motion_raw=0;a.stamp+=100;stop.observe(a);assert(!stopped(a,4,a.stamp));
  a.display_speed=3;a.stamp+=100;stop.observe(a);assert(!stopped(a,4,a.stamp));
  a.display_speed=0;a.stamp+=100;stop.observe(a);assert(!stopped(a,4,a.stamp));
  puts("PASS: A0 stop window, signed motion, display speed, 500/501ms, session and millis rollover");
  BatterySample battery{};
  auto b=frame(0,0xA1);b[9]=79;auto bcrc=zyd_candidate::checksum(b.data(),23);
  b[23]=uint8_t(bcrc);b[24]=uint8_t(bcrc>>8);
  assert(parse_battery(b.data(),b.size(),battery,5,100));
  Telemetry t{};t.connected=true;apply_battery(battery,t,5,200);
  assert(t.valid_mask==T_BATTERY&&t.battery_pct==79&&t.battery_provisional);
  t=Telemetry{};t.connected=true;apply_battery(battery,t,5,1601);assert(!t.valid_mask);
  apply_battery(battery,t,6,200);assert(!t.valid_mask);
  t.connected=false;apply_battery(battery,t,5,200);assert(!t.valid_mask);
  b[9]=101;bcrc=zyd_candidate::checksum(b.data(),23);b[23]=uint8_t(bcrc);b[24]=uint8_t(bcrc>>8);
  assert(!parse_battery(b.data(),b.size(),battery,5,300));
  b[9]=80;assert(!parse_battery(b.data(),b.size(),battery,5,300));
  assert(battery.percent==79&&battery.stamp==100);
  auto a0=frame(0x22);assert(!parse_battery(a0.data(),a0.size(),battery,5,300));
  // A1 may remain fresh independently of the A0 stream.
  t=snapshot(s,true,5,200);apply_battery(battery,t,5,200);assert(t.valid_mask==T_BATTERY);
  puts("PASS: Air6 A1 battery CRC, range, independent age and connection generation");
  puts("PASS: Air6 A0 CRC, mode, lights, indicators, stale/disconnect/reconnect, unknown frame rejection");
}
