#pragma once
#include "telemetry.h"
#include "zyd_candidate_rx.h"
#include <stddef.h>
#include <stdint.h>

// Pure Air6 Ultra FFF0/FFF2 receive-only decoder. The controlled bench tests
// mapped A0 byte 6, not the related-model F1F2 protocol. No command encoder.
namespace air6_rx {
constexpr size_t kFrameBytes=25;
constexpr uint32_t kTimeoutMs=1500;
struct Sample {
  uint32_t generation=0, stamp=0;
  uint8_t flags=0;
  bool valid=false;
  int16_t motion_raw=0;
  uint8_t display_speed=0;
  bool stable_stop=false;
};
// Shorter lifetime for authorizing control than for displaying a signal.
// Only a sequence of actual samples can establish standstill.
constexpr uint32_t kStopGapMs=500;
class StopHistory {
  uint32_t session=0,previous=0,since=0;
  bool zero=false;
public:
  void observe(Sample& s){
    const bool nowZero=s.valid&&!s.motion_raw&&!s.display_speed;
    if(!zero||!nowZero||session!=s.generation||uint32_t(s.stamp-previous)>kStopGapMs)
      since=s.stamp;
    s.stable_stop=nowZero&&uint32_t(s.stamp-since)>=1000;
    session=s.generation;
    previous=s.stamp;
    zero=nowZero;
  }
};
inline bool stopped(const Sample& s,uint32_t generation,uint32_t now){
  return s.valid&&s.generation==generation&&s.stable_stop&&!s.motion_raw&&!s.display_speed&&
         uint32_t(now-s.stamp)<=kStopGapMs;
}
struct BatterySample {
  uint32_t generation=0,stamp=0;
  uint8_t percent=0;
  uint16_t voltage_dv=0;
  bool valid=false;
};
inline bool checked(const uint8_t* d,size_t n,uint8_t type){
  if(!d||n!=kFrameBytes||d[0]!=0xAB||d[1]!=type||d[2]!=kFrameBytes)return false;
  const uint16_t wire=uint16_t(d[23])|(uint16_t(d[24])<<8);
  return zyd_candidate::checksum(d,23)==wire;
}
inline bool parse(const uint8_t* d,size_t n,Sample& out,uint32_t generation,uint32_t now){
  if(!checked(d,n,0xA0))return false;
  const uint16_t raw=uint16_t((uint16_t(d[18])<<8)|d[19]);
  out.generation=generation;out.stamp=now;out.flags=d[6];out.valid=true;out.stable_stop=false;
  out.motion_raw=int16_t(zyd_candidate::wireSigned16(raw));out.display_speed=d[8];
  return true;
}
// A1 byte 9 was exactly 79 when the owner's official app also displayed 79%.
// Still provisional pending comparison at another state of charge.
inline bool parse_battery(const uint8_t* d,size_t n,BatterySample& out,uint32_t generation,uint32_t now){
  if(!checked(d,n,0xA1)||d[9]>100)return false;
  out.generation=generation;out.stamp=now;out.percent=d[9];out.voltage_dv=zyd_candidate::readBe16(d+7);out.valid=true;
  return true;
}
inline void apply_battery(const BatterySample& s,Telemetry& t,uint32_t generation,uint32_t now){
  if(!t.connected||!s.valid||s.generation!=generation||uint32_t(now-s.stamp)>kTimeoutMs)return;
  t.valid_mask|=T_BATTERY;t.battery_pct=s.percent;t.battery_provisional=true;
  if(s.voltage_dv>=300&&s.voltage_dv<=650){t.voltage_v=s.voltage_dv/10.0f;t.valid_mask|=T_VOLTAGE;t.voltage_provisional=true;}
}
inline bool fresh(const Sample& s,bool connected,uint32_t generation,uint32_t now){
  return connected&&s.valid&&s.generation==generation&&uint32_t(now-s.stamp)<=kTimeoutMs;
}
inline Telemetry snapshot(const Sample& s,bool connected,uint32_t generation,uint32_t now){
  Telemetry t{};t.connected=connected;
  if(!fresh(s,connected,generation,now))return t;
  t.valid_mask=T_LEFT|T_RIGHT|T_HEADLIGHT|T_CRUISE;
  // Byte 8 matched the factory display at 0–3 km/h; higher speeds are
  // not independently checked. Use the integer display value, never convert
  // the signed raw movement word without calibration.
  t.speed_provisional=true;
  t.motion_detected=s.motion_raw!=0||s.display_speed!=0;
  if(s.display_speed<=150){t.valid_mask|=T_SPEED;t.speed_kmh=s.display_speed;}
  t.left=(s.flags&0x40)!=0;
  t.right=(s.flags&0x80)!=0;
  t.headlight=(s.flags&0x10)!=0;
  // OFF/ON/OFF confirmed at rest via the owner’s official app.
  // This is the enabled setting, not engagement of the speed hold.
  t.cruise_enabled=(s.flags&0x20)!=0;
  const uint8_t mode=s.flags&0x0F;
  if(mode<=2){t.valid_mask|=T_MODE;t.mode=mode;}
  return t;
}
// Some BLE transports split a frame at ATT_MTU-3 or batch several frames.
// Slide on damage, and never stitch partial frames across sessions or long gaps.
class Stream {
    uint8_t bytes[kFrameBytes]{};
    size_t used=0;
    uint32_t generation=0,stamp=0;
public:
    template<class Receiver>
    void feed(const uint8_t* src,size_t size,uint32_t g,uint32_t now,Receiver receive){
        if(!src)return;
        if(generation!=g||uint32_t(now-stamp)>500)used=0;
        generation=g;stamp=now;
        while(size--){
            bytes[used++]=*src++;
            while(used){
                if(bytes[0]==0xab&&(used<2||bytes[1]==0xa0||bytes[1]==0xa1)&&
                   (used<3||bytes[2]==kFrameBytes)){
                    if(used<kFrameBytes)break;
                    if(checked(bytes,used,bytes[1])){
                        receive(bytes);used=0;break;
                    }
                }
                --used;std::memmove(bytes,bytes+1,used);
            }
        }
    }
};
} // namespace air6_rx
