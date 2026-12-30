#pragma once
#include "air6_f1f2.h"
#include <cstring>

namespace air6_settings {
enum class Field : uint8_t { Light, Cruise, Mode, Units, BootMode, Limit1, Limit2, Limit3 };
enum class Result : uint8_t { Idle, Waiting, Confirmed, Rejected, Timeout };
struct Command { uint8_t bytes[10]{}; uint16_t config_flags=0; };
inline uint8_t state_byte(uint16_t word){
    return uint8_t((word&3)|((word&0x0004)?4:0)|((word&0x8000)?8:0)|
        ((word&0x0200)?16:0)|((word&0x0020)?32:0)|((word&0x0040)?64:0)|((word&0x0800)?128:0));
}
// Factory values are not protocol maxima. Each setting occupies one unsigned
// byte; zero has unknown meaning. No validated physical maximum is implied.
constexpr unsigned limit_byte_max=255;
inline bool valid_limit_value(unsigned value){return value>=1&&value<=limit_byte_max;}
inline bool advanced_profile(const zyd_candidate::Frame& c,uint16_t word){
    if(c.type!=zyd_candidate::Frame::Type::Configuration||c.config_flags!=0x0100||
       c.cruise_limit!=3||(word&0x0040))return false;
    for(unsigned i=0;i<3;i++)if(!valid_limit_value(c.mode_limits[i]))return false;
    return true;
}
inline bool ordinary(Field field){
    return field==Field::Light||field==Field::Cruise||field==Field::Mode||field==Field::Units;
}
inline bool modeMatches(const zyd_candidate::Frame& f){
    const auto gear=f.control_word&3;
    return f.mode<=2&&(gear==f.mode||(f.mode==0&&gear==3));
}
// A0 is a veto whenever present. A continuous F1 standstill is sufficient
// for ordinary controls on the observed Air6 profile.
inline bool parkedF1(const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,uint32_t g,uint32_t now){
    return air6_f1f2::fresh(l,g,now)&&air6_f1f2::fresh(c,g,now)&&
        l.frame.type==zyd_candidate::Frame::Type::Live&&l.parked&&
        uint32_t(now-l.stamp)<=650&&!l.frame.speed_word_a&&!l.frame.speed_word_b&&
        advanced_profile(c.frame,0);
}
// Shared by the screen and BLE worker. A stale nonzero A0 never
// authorizes the fallback. Require fresh data from both F1 subtypes.
inline bool parkedFor(Field field,bool basic,bool basicMoving,
                      const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,uint32_t g,uint32_t now){
    if(basicMoving||l.frame.speed_word_a||l.frame.speed_word_b)return false;
    if(!air6_f1f2::fresh(l,g,now)||!air6_f1f2::fresh(c,g,now))return false;
    if(basic)return true;
    if(!parkedF1(l,c,g,now))return false;
    return ordinary(field)||(l.stable_stop&&uint32_t(now-c.stamp)<=650);
}
inline bool encode(const air6_f1f2::Sample& live,const air6_f1f2::Sample& config,
                   uint32_t generation,uint32_t now,Field field,uint8_t value,Command& out,uint8_t lampChoice=0){
    if(!air6_f1f2::fresh(live,generation,now)||!air6_f1f2::fresh(config,generation,now)||
       live.frame.type!=zyd_candidate::Frame::Type::Live||config.frame.type!=zyd_candidate::Frame::Type::Configuration||
       live.frame.speed_word_a||live.frame.speed_word_b)return false;
    if(!modeMatches(live.frame))return false;
    uint8_t state=state_byte(live.frame.control_word);
    if(live.frame.mode==0){
        if(!ordinary(field))return false;
        // An ECO flash is not the requested lamp state. Use the reviewed
        // setting, never the instantaneous output from the current frame.
        if(field!=Field::Light){
            if(lampChoice!=1&&lampChoice!=2)return false;
            state=(state&~4)|(lampChoice==2?4:0);
        }
    }
    uint8_t mask=0,bits=0;
    int limit_index=-1;
    const auto& c=config.frame;
    if(uint8_t(field)>=uint8_t(Field::BootMode)&&!advanced_profile(c,live.frame.control_word))return false;
    switch(field){
        case Field::Light:mask=4;break;
        case Field::Cruise:mask=16;break;
        case Field::Units:mask=64;break;
        case Field::BootMode:mask=32;break;
        case Field::Limit1:case Field::Limit2:case Field::Limit3:
            limit_index=int(uint8_t(field)-uint8_t(Field::Limit1));
            if(!valid_limit_value(value))return false;
            break;
        case Field::Mode:if(value>2)return false;mask=3;bits=value==0?3:value;break;
        default:return false;
    }
    if(field!=Field::Mode&&limit_index<0){if(value>1)return false;bits=value?mask:0;}
    // Preserve all four observed configuration bytes, including limits.
    out.config_flags=c.config_flags;
    uint8_t* d=out.bytes;
    d[0]=0xAB;d[1]=0;d[2]=10;d[3]=(state&~mask)|bits;
    d[4]=c.cruise_limit;for(unsigned i=0;i<3;i++)d[5+i]=c.mode_limits[i];
    if(limit_index>=0)d[5+limit_index]=value;
    const uint16_t crc=zyd_candidate::checksum(d,8);d[8]=uint8_t(crc);d[9]=uint8_t(crc>>8);
    return true;
}
inline bool confirmed(const Command& command,const air6_f1f2::Sample& live,const air6_f1f2::Sample& config,
                      uint32_t generation,uint32_t sent,uint32_t now,Field field){
    if(!air6_f1f2::fresh(live,generation,now)||!air6_f1f2::fresh(config,generation,now)||
       int32_t(live.stamp-sent)<=0||int32_t(config.stamp-sent)<=0||
       live.frame.type!=zyd_candidate::Frame::Type::Live||config.frame.type!=zyd_candidate::Frame::Type::Configuration)return false;
    if(uint8_t(field)>=uint8_t(Field::BootMode)&&config.frame.config_flags!=command.config_flags)return false;
    uint8_t state=state_byte(live.frame.control_word);
    if(!modeMatches(live.frame))return false;
    const auto gear=command.bytes[3]&3;
    if(live.frame.mode!=(gear==3?0:gear))return false;
    if(live.frame.mode==0){
        state=(state&~3)|gear;
        if(field==Field::Light&&(!live.lamp_stable||uint32_t(live.stamp-sent)<1200))return false;
    }
    const uint8_t compareMask=live.frame.mode==0&&field!=Field::Light?uint8_t(~4):uint8_t(255);
    if((state&compareMask)!=(command.bytes[3]&compareMask))return false;
    return config.frame.cruise_limit==command.bytes[4]&&std::memcmp(config.frame.mode_limits,command.bytes+5,3)==0;
}
}
