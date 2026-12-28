#pragma once
#include <stddef.h>
#include <stdint.h>

// FT6x36 point frame: 16 bytes starting at register 0x00.
enum class TouchFrameState : uint8_t { Released, Pressed, Invalid };
struct TouchSample { TouchFrameState state; uint16_t x; uint16_t y; uint8_t count; };
inline TouchSample ft6336_decode(const uint8_t* p,size_t n){
  if(!p||n<16)return {TouchFrameState::Invalid,0,0,0};
  const uint8_t count=p[2]&0x0f;
  if(count==0)return {TouchFrameState::Released,0,0,0};
  if(count>2)return {TouchFrameState::Invalid,0,0,count};
  const uint16_t x=uint16_t((p[3]&0x0f)<<8)|p[4],y=uint16_t((p[5]&0x0f)<<8)|p[6];
  const uint8_t event=(p[3]>>6)&3;
  // 0=down, 1=up, 2=contact, 3=reserved. Never present an invalid frame as a tap.
  return {event==1?TouchFrameState::Released:event==3?TouchFrameState::Invalid:TouchFrameState::Pressed,x,y,count};
}
struct TouchPoint { int16_t x; int16_t y; bool valid; };
inline TouchPoint touch_map(uint16_t x,uint16_t y,uint8_t mode){
  if(mode>7)return {0,0,false};
  // 0..3: native 320x480 (factory portrait); 4..7: a landscape-coordinate panel variant.
  if(mode<4){
    if(x>=320||y>=480)return {0,0,false};
    // Default mode 0 corresponds to ST7796 rotation 1 (MX|MV).
    return {int16_t((mode&1)?479-y:y),int16_t((mode&2)?x:319-x),true};
  }
  if(x>=480||y>=320)return {0,0,false};
  return {int16_t((mode&1)?479-x:x),int16_t((mode&2)?319-y:y),true};
}
