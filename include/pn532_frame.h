#pragma once
#include <stddef.h>
#include <stdint.h>
#include <cstring>

namespace pn532 {
// Normal frame format (NXP UM0701); host TFI D4, response TFI D5.
inline size_t encode(const uint8_t* command,size_t n,uint8_t* out,size_t cap){
  if(!command||!n||n>250||!out||cap<n+8)return 0;
  const uint8_t len=uint8_t(n+1);out[0]=0;out[1]=0;out[2]=0xff;out[3]=len;out[4]=uint8_t(0-len);out[5]=0xd4;
  uint8_t sum=0xd4;for(size_t i=0;i<n;++i){out[6+i]=command[i];sum+=command[i];}
  out[6+n]=uint8_t(0-sum);out[7+n]=0;return n+8;
}
inline bool isAck(const uint8_t* frame,size_t n){
  constexpr uint8_t ack[]={0,0,0xff,0,0xff,0};return frame&&n>=sizeof(ack)&&std::memcmp(frame,ack,sizeof(ack))==0;
}
struct Response { const uint8_t* data=nullptr; size_t length=0; };
inline bool parse(const uint8_t* f,size_t n,uint8_t command,Response& r){
  if(!f||n<9||f[0]!=0||f[1]!=0||f[2]!=0xff)return false;
  size_t len=f[3];if(len<2||f[3]==0xff||uint8_t(f[3]+f[4])!=0||n<len+7)return false;
  if(f[5]!=0xd5||f[6]!=uint8_t(command+1)||f[6+len]!=0)return false;
  uint8_t sum=0;for(size_t i=0;i<len+1;++i)sum+=f[5+i];if(sum)return false;
  r.data=f+7;r.length=len-2;return true;
}
inline bool uid(const Response& r,uint8_t* out,size_t& n){
  n=0;if(!r.data||r.length<6||r.data[0]!=1||r.data[1]!=1)return false;
  const size_t size=r.data[5];if((size!=4&&size!=7&&size!=10)||r.length<6+size)return false;
  std::memcpy(out,r.data+6,size);n=size;return true;
}
}
