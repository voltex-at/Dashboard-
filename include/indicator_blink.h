#pragma once
#include <stdint.h>

// BLE reports enabled state, not the physical lamp's individual flashes.
// Animate only the confirmed enabled flags; never animate unavailable data.
struct IndicatorIcons {
  int left=-1;
  int right=-1;
};
class IndicatorBlink {
  uint8_t active_=0;
  uint32_t started_=0;
public:
  static constexpr uint32_t kHalfPeriodMs=500;
  IndicatorIcons update(bool leftValid,bool leftEnabled,bool rightValid,bool rightEnabled,uint32_t now){
    const uint8_t active=((leftValid&&leftEnabled)?1:0)|((rightValid&&rightEnabled)?2:0);
    // New activation or direction change starts immediately in the bright
    // phase. Both enabled indicators use the same local phase.
    if(active!=active_){active_=active;started_=now;}
    const bool bright=active_&&(uint32_t(now-started_)/kHalfPeriodMs)%2==0;
    IndicatorIcons s;
    s.left=leftValid?int((active_&1)&&bright):-1;
    s.right=rightValid?int((active_&2)&&bright):-1;
    return s;
  }
};
