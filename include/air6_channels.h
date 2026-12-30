#pragma once
#include <stdint.h>

// Worker only. Give passive FFF2 a head start, but never make it a
// prerequisite of the second service. All deadlines use wrapping millis().
namespace air6_channels {
class Recovery {
    uint32_t since=0;
    uint8_t attempts=0;
public:
    void reset(uint32_t now){since=now;attempts=0;}
    void renewed(uint32_t now){since=now;if(attempts<4)++attempts;}
    bool due(uint32_t now,bool fresh,bool busy){
        if(fresh){reset(now);return false;}
        return !busy && uint32_t(now-since)>=(2500u<<attempts);
    }
    static bool startExtended(uint32_t elapsed,bool validA0){
        return (validA0&&elapsed>=400)||elapsed>=1800;
    }
};
}
