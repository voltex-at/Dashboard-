#include "pn532_frame.h"
#include <cassert>
int main(){
 uint8_t c[]={0x02},b[16]{};auto n=pn532::encode(c,1,b,sizeof(b));assert(n==9);
 uint8_t expect[]={0,0,255,2,254,0xd4,2,0x2a,0};assert(!memcmp(b,expect,n));
 uint8_t ack[]={0,0,255,0,255,0};assert(pn532::isAck(ack,6));assert(!pn532::isAck(ack,5));
 uint8_t f[]={0,0,255,12,244,0xd5,0x4b,1,1,0x04,0,0x08,4,0x11,0x22,0x33,0x44,0,0};
 uint8_t sum=0;for(int i=5;i<17;i++)sum+=f[i];f[17]=uint8_t(0-sum);
 pn532::Response r;assert(pn532::parse(f,sizeof(f),0x4a,r));uint8_t id[10];size_t len;assert(pn532::uid(r,id,len)&&len==4&&id[3]==0x44);f[17]++;assert(!pn532::parse(f,sizeof(f),0x4a,r));
 assert(!pn532::parse(f,4,0x4a,r));
}
