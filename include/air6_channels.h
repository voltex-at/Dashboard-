#pragma once
#include <stdint.h>

// Worker only. Give passive FFF2 a head start, but never make it a
// prerequisite of the second service. All deadlines use wrapping millis().
namespace air6_channels {
struct Session {
    bool polling=false;
    // Listen first. F1 devices that push both kinds of telemetry need
    // no keep-alive. If either is absent, use one steady poll schedule.
    bool needPolling(uint32_t elapsed,bool pairRecent){
        if(!polling&&elapsed>=750&&!pairRecent)polling=true;
        return polling;
    }
    static bool startExtended(uint32_t elapsed,bool validA0){
        return (validA0&&elapsed>=400)||elapsed>=1800;
    }
};
}
