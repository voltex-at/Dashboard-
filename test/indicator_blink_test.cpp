#include "indicator_blink.h"
#include <cassert>
#include <cstdio>
static void check(IndicatorIcons s,int l,int r){assert(s.left==l&&s.right==r);}
int main(){
  IndicatorBlink blink;
  check(blink.update(false,true,false,true,0),-1,-1);
  check(blink.update(true,false,true,false,100),0,0);
  check(blink.update(true,true,true,false,1000),1,0);
  check(blink.update(true,true,true,false,1499),1,0);
  check(blink.update(true,true,true,false,1500),0,0);
  check(blink.update(true,true,true,false,1999),0,0);
  check(blink.update(true,true,true,false,2000),1,0);
  check(blink.update(true,false,true,true,2180),0,1);
  check(blink.update(true,false,true,true,2680),0,0);
  check(blink.update(true,true,true,true,2700),1,1);
  check(blink.update(true,true,true,true,3200),0,0);
  check(blink.update(false,true,true,true,3300),-1,1);
  check(blink.update(false,true,false,true,3301),-1,-1);
  check(blink.update(true,false,true,false,3302),0,0);
  check(blink.update(true,true,true,false,UINT32_MAX-200),1,0);
  check(blink.update(true,true,true,false,300),0,0);
  check(blink.update(true,true,true,false,800),1,0);
  puts("PASS: indicators blink on/off, immediate activation/stop, direction switch, sync, unavailable, tick rollover");
}
