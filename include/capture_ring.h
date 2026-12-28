#pragma once
#include <stddef.h>
#include <stdint.h>
#include <cstring>

// Caller owns the storage and serialization lock. Monotonic sequence within a boot.
struct CaptureRecord { uint32_t seq=0, ms=0; char line[384]{}; };
class CaptureRing {
  CaptureRecord* slots_=nullptr; size_t capacity_=0, count_=0, next_=0;
  uint32_t latest_=0;
 public:
  bool init(CaptureRecord* slots,size_t capacity) {
    if(!slots||!capacity)return false;
    slots_=slots;capacity_=capacity;count_=next_=0;latest_=0;return true;
  }
  void clear(){count_=next_=0;}
  bool append(uint32_t ms,const char* line){
    if(!slots_||!line)return false;
    auto& r=slots_[next_];r.seq=++latest_;r.ms=ms;
    size_t n=std::strlen(line);if(n>=sizeof(r.line))n=sizeof(r.line)-1;
    std::memcpy(r.line,line,n);r.line[n]=0;
    next_=(next_+1)%capacity_;if(count_<capacity_)++count_;return true;
  }
  uint32_t latest() const{return latest_;}
  uint32_t first() const{return count_?slots_[(next_+capacity_-count_)%capacity_].seq:latest_+1;}
  size_t count() const{return count_;}
  bool get(size_t offset,CaptureRecord& out) const{
    if(offset>=count_)return false;
    out=slots_[(next_+capacity_-count_+offset)%capacity_];return true;
  }
};
