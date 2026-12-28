#include "capture_ring.h"
#include <cassert>
#include <cstring>
int main(){
 CaptureRecord data[3]{};CaptureRing r;assert(!r.init(nullptr,3));assert(r.init(data,3));
 assert(r.first()==1&&r.latest()==0&&r.count()==0);assert(r.append(1,"a"));assert(r.append(2,"b"));assert(r.append(3,"c"));assert(r.append(4,"d"));
 CaptureRecord q;assert(r.first()==2&&r.latest()==4&&r.count()==3);assert(r.get(0,q)&&q.seq==2&&!strcmp(q.line,"b"));assert(r.get(2,q)&&q.seq==4);assert(!r.get(3,q));
 r.clear();assert(r.count()==0&&r.latest()==4&&r.first()==5);assert(r.append(9,"e")&&r.get(0,q)&&q.seq==5);
 char large[512];memset(large,'x',sizeof(large));large[511]=0;assert(r.append(10,large));assert(r.get(1,q)&&strlen(q.line)==383);
}
