#pragma once
#include <stdint.h>
#include <string.h>

// The top byte versions the three raw profile limits in NVS.
// Keep each peer separate, including its BLE address type.
namespace limit_backup {
inline uint32_t pack(const uint8_t* v){
    if(!v||!v[0]||!v[1]||!v[2])return 0;
    return 0x01000000u|(uint32_t(v[0])<<16)|(uint32_t(v[1])<<8)|v[2];
}
inline bool unpack(uint32_t word,uint8_t* v){
    uint8_t limits[]={uint8_t(word>>16),uint8_t(word>>8),uint8_t(word)};
    if(!word||pack(limits)!=word)return false;
    memcpy(v,limits,3);
    return true;
}
inline bool peerKey(const char* addr,unsigned type,char (&out)[14]){
    if(type>3||!addr||strlen(addr)!=17)return false;
    out[0]=char('0'+type);
    unsigned n=1;
    for(unsigned i=0;i<17;i++){
        char c=addr[i];
        if(i%3==2){if(c!=':')return false;continue;}
        if(c>='A'&&c<='F')c=char(c+32);
        if(!((c>='a'&&c<='f')||(c>='0'&&c<='9')))return false;
        out[n++]=c;
    }
    out[n]=0;return n==13;
}
}
