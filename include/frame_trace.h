#pragma once
#include <stdint.h>
#include <stddef.h>
inline void frameHex(const uint8_t* data,size_t n,char (&out)[51]){
    const char digits[]="0123456789ABCDEF";
    if(n>25)n=25;
    for(size_t i=0;i<n;++i){out[2*i]=digits[data[i]>>4];out[2*i+1]=digits[data[i]&15];}
    out[n*2]=0;
}
void traceFrame(const uint8_t* frame,uint32_t session,uint32_t ms);
void traceStart();
void traceStop();
void traceDump();
