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
// Only the owner's captured Air6 factory profile is eligible for the
// experimental advanced editor. Values above these observed ceilings, unknown
// configuration variants, and imperial mode are not validated.
inline uint8_t factory_ceiling(unsigned index){return index==0?6:index==1?15:index==2?25:0;}
inline bool advanced_profile(const zyd_candidate::Frame& c,uint16_t word){
    if(c.type!=zyd_candidate::Frame::Type::Configuration||c.config_flags!=0x0100||
       c.cruise_limit!=3||(word&0x0040))return false;
    for(unsigned i=0;i<3;i++)if(!c.mode_limits[i]||c.mode_limits[i]>factory_ceiling(i))return false;
    return true;
}
inline bool encode(const air6_f1f2::Sample& live,const air6_f1f2::Sample& config,
                   uint32_t generation,uint32_t now,Field field,uint8_t value,Command& out){
    if(!air6_f1f2::fresh(live,generation,now)||!air6_f1f2::fresh(config,generation,now)||
       live.frame.type!=zyd_candidate::Frame::Type::Live||config.frame.type!=zyd_candidate::Frame::Type::Configuration||
       live.frame.speed_word_a||live.frame.speed_word_b)return false;
    // In Eco, the reported lamp output can pulse. Do not copy a transient
    // output into a persistent configuration. Allow only when state is unambiguous.
    if(live.frame.mode==0||live.frame.mode>2)return false;
    uint8_t state=state_byte(live.frame.control_word);
    if((state&3)!=live.frame.mode)return false;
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
            if(!value||value>factory_ceiling(unsigned(limit_index)))return false;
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
    if(field==Field::Mode&&(command.bytes[3]&3)==3&&live.frame.mode==0)state=(state&~3)|3;
    // Eco lamp output can pulse, so only verify the mode and other stable flags.
    const uint8_t compareMask=live.frame.mode==0?uint8_t(~4):uint8_t(255);
    if((state&compareMask)!=(command.bytes[3]&compareMask))return false;
    return config.frame.cruise_limit==command.bytes[4]&&std::memcmp(config.frame.mode_limits,command.bytes+5,3)==0;
}
}
