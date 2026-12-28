#include "ft6336_touch.h"
#include <cassert>
#include <initializer_list>
int main(){
 uint8_t p[16]{};
 assert(ft6336_decode(p,16).state==TouchFrameState::Released);
 assert(ft6336_decode(p,15).state==TouchFrameState::Invalid);
 p[2]=1;p[3]=0x81;p[4]=0x3f;p[5]=0x01;p[6]=0xdf;
 auto s=ft6336_decode(p,16);assert(s.state==TouchFrameState::Pressed&&s.x==319&&s.y==479);
 auto c=touch_map(s.x,s.y,0);assert(c.valid&&c.x==479&&c.y==0);
 c=touch_map(0,0,0);assert(c.valid&&c.x==0&&c.y==319);
 c=touch_map(100,300,0);assert(c.valid&&c.x==300&&c.y==219);
 c=touch_map(100,300,3);assert(c.valid&&c.x==179&&c.y==100); // original 0.2.1 transform
 c=touch_map(324,18,4);assert(c.valid&&c.x==324&&c.y==18);
 for(int m=0;m<8;m++){
   int xmax=m<4?319:479,ymax=m<4?479:319;
   for(int x:{0,xmax})for(int y:{0,ymax}){c=touch_map(x,y,m);assert(c.valid&&c.x>=0&&c.x<480&&c.y>=0&&c.y<320);}
   assert(!touch_map(xmax+1,0,m).valid);assert(!touch_map(0,ymax+1,m).valid);
 }
 p[3]=0x41;assert(ft6336_decode(p,16).state==TouchFrameState::Released);
 p[3]=0xc1;assert(ft6336_decode(p,16).state==TouchFrameState::Invalid);
 p[2]=0x0f;assert(ft6336_decode(p,16).state==TouchFrameState::Invalid);
 assert(!touch_map(0,0,8).valid);
}
