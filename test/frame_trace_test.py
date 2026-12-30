"""Simulate Arduino's USB console, critical section and PSRAM for the real trace buffer."""
from pathlib import Path
import tempfile, subprocess
code=r'''
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
#include "frame_trace.h"
using portMUX_TYPE=int;
constexpr int portMUX_INITIALIZER_UNLOCKED=0,MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
void portENTER_CRITICAL(int* x){assert((*x)++==0);}
void portEXIT_CRITICAL(int* x){assert(--(*x)==0);}
bool haveMemory=false;
void* heap_caps_malloc(size_t n,int){return haveMemory?malloc(n):nullptr;}
void delay(int){}
struct SerialPort {
    std::vector<std::string> lines;
    void println(const char* x){lines.emplace_back(x);}
    void printf(const char* f,...){
        char b[256];va_list a;va_start(a,f);
        vsnprintf(b,sizeof b,f,a);va_end(a);lines.emplace_back(b);
    }
} Serial;
'''
code+='\n'.join(l for l in Path('src/frame_trace.cpp').read_text().splitlines() if not l.startswith('#include'))
code+=r'''
int main(){
    traceStart();assert(Serial.lines.back()=="TRACE ERROR no PSRAM");
    haveMemory=true;
    uint8_t sample[25]={0xab,0xa0,25};
    traceStart();traceFrame(sample,77,123);
    traceStart();assert(Serial.lines.back()=="TRACE already active");
    sample[1]=0;traceFrame(sample,77,200);
    sample[1]=1;traceFrame(sample,77,201);
    traceStop();traceFrame(sample,77,202);
    Serial.lines.clear();traceDump();
    assert(Serial.lines.size()==6);
    assert(Serial.lines[2]=="TRACE 123,77,A0,ABA019"+std::string(44,'0')+"\n");
    assert(Serial.lines[3]=="TRACE 200,77,AB00,AB0019"+std::string(44,'0')+"\n");
    assert(Serial.lines[4]=="TRACE 201,77,AB01,AB0119"+std::string(44,'0')+"\n");
    assert(Serial.lines[5]=="TRACE END count=3\n");
    traceStart();
    for(unsigned i=0;i<2200;++i)traceFrame(sample,78,i);
    Serial.lines.clear();traceDump();
    assert(Serial.lines.front()=="TRACE STOP count=2048 full=1\n");
    assert(Serial.lines.back()=="TRACE END count=2048\n");
    assert(Serial.lines.size()==2051);
    free(rows);
}
'''
with tempfile.TemporaryDirectory() as work:
    src=Path(work)/'trace.cpp'
    src.write_text(code)
    subprocess.run(['g++','-std=c++11','-Wall','-Wextra','-Werror','-Iinclude',str(src),'-o',work+'/trace'],check=True)
    subprocess.run([work+'/trace'],check=True)
print('PASS: USB trace start/stop/dump, exact bytes and session, memory failure, repeated start, 2048-frame capacity')
