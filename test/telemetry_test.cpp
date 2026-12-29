#include "telemetry.h"
#include <cassert>
#include <limits>
int main(){
 TelemetryStore s;
 assert(!s.update(T_SPEED,0,1));
 s.set_connected(true);
 assert(!s.update(T_BATTERY,101,100));
 assert(!s.update(T_VOLTAGE,std::numeric_limits<float>::quiet_NaN(),100));
 assert(s.update(T_SPEED,0,100));
 assert(s.update(T_BATTERY,78,100));
 assert(s.update(T_LEFT,0,100));
 assert(s.update(T_CRUISE,1,100));assert(!s.update(T_CRUISE,2,100));assert(s.snapshot(100).cruise_enabled);
 auto a=s.snapshot(100);assert(a.connected&&a.speed_kmh==0&&(a.valid_mask&T_SPEED)&&(a.valid_mask&T_LEFT)&&!a.left);
 auto b=s.snapshot(2000);assert(!(b.valid_mask&T_SPEED)&&(b.valid_mask&T_BATTERY)&&!(b.valid_mask&T_LEFT)&&!(b.valid_mask&T_CRUISE));
 s.set_connected(false);assert(!s.snapshot(2000).valid_mask);
 s.set_connected(true);assert(s.update(T_SPEED,25,UINT32_MAX-10));assert(s.snapshot(25).valid_mask&T_SPEED);
 assert(!(s.snapshot(2000).valid_mask&T_SPEED));
}
