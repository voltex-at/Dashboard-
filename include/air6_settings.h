#pragma once
#include "air6_f1f2.h"
#include "air6_rx.h"
#include "limit_backup.h"
#include <cstring>

namespace air6_settings {
enum class Field : uint8_t { Light, Cruise, Mode, Units, BootMode, Limit1, Limit2, Limit3, EscLimit, Restore };
enum class Result : uint8_t { Idle, Waiting, Confirmed, Rejected, Timeout, EscMatch, EscDifferent, EscException, Different, OtherChanged, NoLive, NoConfig, EscTimeout, Unknown, RestoreMismatch };
struct Command { uint8_t bytes[15]{}; uint8_t size=10; uint16_t config_flags=0; };
inline uint8_t state_byte(uint16_t word){
    return uint8_t((word&3)|((word&0x0004)?4:0)|((word&0x8000)?8:0)|
        ((word&0x0200)?16:0)|((word&0x0020)?32:0)|((word&0x0040)?64:0)|((word&0x0800)?128:0));
}
// Factory values are not protocol maxima. Each setting occupies one unsigned
// byte; zero has unknown meaning. No validated physical maximum is implied.
constexpr unsigned limit_byte_max=255;
inline bool valid_limit_value(unsigned value){return value>=1&&value<=limit_byte_max;}
// The owner's AB01 limits stay 6/15/25 across both unit switches, even
// when AB00 changes the odometer from 12.7 km to 7.8 mi. Keep wire values
// in whole km/h. Only the editor and display cross this boundary.
inline unsigned mph10(unsigned kmh){return (kmh*10000000ULL+804672)/1609344;}
inline bool parseLimit(const char* text,bool miles,bool esc,uint8_t& wire){
    if(!text||!*text)return false;
    unsigned n=0,digits=0;
    while(*text>='0'&&*text<='9'){
        if(++digits>3)return false;
        n=10*n+unsigned(*text++-'0');
    }
    if(!digits)return false;
    if(miles){
        n*=10;
        if(*text=='.'){
            ++text;
            if(*text<'0'||*text>'9')return false;
            n+=unsigned(*text++-'0');
        }
        // Reject out-of-range input even if it would round into range.
        if(n<mph10(1)||n>mph10(esc?60:limit_byte_max))return false;
        n=(n*1609344ULL+5000000)/10000000;
    }
    if(*text||!valid_limit_value(n)||(esc&&n>60))return false;
    wire=uint8_t(n);return true;
}
inline bool advanced_profile(const zyd_candidate::Frame& c,uint16_t /*word*/){
    if(c.type!=zyd_candidate::Frame::Type::Configuration||c.config_flags!=0x0100||
       c.cruise_limit!=3)return false;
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
// Protocol-side checks alone do not authorize any transmission.
inline bool parkedF1(const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,uint32_t g,uint32_t now){
    return air6_f1f2::fresh(l,g,now)&&air6_f1f2::fresh(c,g,now)&&
        l.frame.type==zyd_candidate::Frame::Type::Live&&l.parked&&
        uint32_t(now-l.stamp)<=650&&!l.frame.speed_word_a&&!l.frame.speed_word_b&&
        advanced_profile(c.frame,0);
}
inline bool f1ReadyFor(Field field,
                      const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,uint32_t g,uint32_t now){
    if(!parkedF1(l,c,g,now))return false;
    return ordinary(field)||(l.stable_stop&&uint32_t(now-c.stamp)<=650);
}

// Both streams must independently agree. Require the current BLE generation.
inline bool parkedFor(Field field,const air6_rx::Sample& a,
                      const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,uint32_t g,uint32_t now){
    return air6_rx::stopped(a,g,now)&&f1ReadyFor(field,l,c,g,now);
}

// Separate candidate ESC transaction. This is the protocol input range from
// Pure Unlock, not a physical speed rating. Never truncate or silently clamp.
inline bool valid_esc_value(unsigned kph){return kph>=1&&kph<=60;}
inline void encodeEsc(uint8_t kph,Command& out){
    constexpr uint8_t header[]={1,0x17,0,32,0,1,0,32,0,1,2};
    out.size=15;
    std::memcpy(out.bytes,header,sizeof(header));
    uint16_t tenths=uint16_t(kph)*10;
    out.bytes[11]=uint8_t(tenths>>8);out.bytes[12]=uint8_t(tenths);
    const uint16_t check=zyd_candidate::checksum(out.bytes,13);
    out.bytes[13]=uint8_t(check);out.bytes[14]=uint8_t(check>>8);
}
// Only accept one complete, CRC-checked response. A matching word is
// diagnostic evidence, not proof of persistence or an effective speed.
inline Result escResponse(const uint8_t* d,size_t n,uint16_t tenths){
    if(!d||(n!=5&&n!=7)||d[0]!=1)return Result::Idle;
    if(zyd_candidate::checksum(d,n-2)!=(d[n-2]|(uint16_t(d[n-1])<<8)))return Result::Idle;
    if(n==5&&d[1]==0x97)return Result::EscException;
    if(n!=7||d[1]!=0x17||d[2]!=2)return Result::Idle;
    return zyd_candidate::readBe16(d+3)==tenths?Result::EscMatch:Result::EscDifferent;
}
inline bool encode(const air6_f1f2::Sample& live,const air6_f1f2::Sample& config,
                   uint32_t generation,uint32_t now,Field field,uint8_t value,Command& out,uint8_t lampChoice=0,uint32_t initial=0){
    if(!air6_f1f2::fresh(live,generation,now)||!air6_f1f2::fresh(config,generation,now)||
       live.frame.type!=zyd_candidate::Frame::Type::Live||config.frame.type!=zyd_candidate::Frame::Type::Configuration||
       live.frame.speed_word_a||live.frame.speed_word_b)return false;
    if(!modeMatches(live.frame))return false;
    out=Command{};
    if(field==Field::EscLimit){
        if(!valid_esc_value(value)||!live.frame.mode||
           !advanced_profile(config.frame,live.frame.control_word)||
           !f1ReadyFor(field,live,config,generation,now))return false;
        encodeEsc(value,out);
        return true;
    }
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
        case Field::Restore:
            if(!initial||initial==limit_backup::pack(c.mode_limits))return false;
            break;
        case Field::Limit1:case Field::Limit2:case Field::Limit3:
            limit_index=int(uint8_t(field)-uint8_t(Field::Limit1));
            if(!valid_limit_value(value))return false;
            break;
        case Field::Mode:if(value>2)return false;mask=3;bits=value==0?3:value;break;
        default:return false;
    }
    if(field!=Field::Restore&&field!=Field::Mode&&limit_index<0){if(value>1)return false;bits=value?mask:0;}
    // Preserve all four observed configuration bytes, including limits.
    out.config_flags=c.config_flags;
    uint8_t* d=out.bytes;
    d[0]=0xAB;d[1]=0;d[2]=10;d[3]=(state&~mask)|bits;
    d[4]=c.cruise_limit;for(unsigned i=0;i<3;i++)d[5+i]=c.mode_limits[i];
    if(limit_index>=0)d[5+limit_index]=value;
    if(field==Field::Restore&&!limit_backup::unpack(initial,d+5))return false;
    const uint16_t crc=zyd_candidate::checksum(d,8);d[8]=uint8_t(crc);d[9]=uint8_t(crc>>8);
    return true;
}
// Never accept a write echo or a pre-request sample as controller readback.
inline uint8_t observed(Field f,const air6_f1f2::Sample& l,const air6_f1f2::Sample& c){
    if(f==Field::BootMode)return (l.frame.control_word&0x20)?1:0;
    if(f>=Field::Limit1&&f<=Field::Limit3)return c.frame.mode_limits[unsigned(f)-unsigned(Field::Limit1)];
    return 0;
}
inline Result diagnose(Field f,uint8_t wanted,const air6_f1f2::Sample& l,const air6_f1f2::Sample& c,
                       uint32_t generation,uint32_t sent,uint32_t now){
    if(!air6_f1f2::fresh(l,generation,now)||int32_t(l.stamp-sent)<=0)return Result::NoLive;
    if(!air6_f1f2::fresh(c,generation,now)||int32_t(c.stamp-sent)<=0)return Result::NoConfig;
    if(ordinary(f))return Result::Timeout;
    if(f==Field::Restore)return Result::RestoreMismatch;
    return observed(f,l,c)==wanted?Result::OtherChanged:Result::Different;
}
inline bool confirmed(const Command& command,const air6_f1f2::Sample& live,const air6_f1f2::Sample& config,
                      uint32_t generation,uint32_t sent,uint32_t now,Field field){
    if(field==Field::EscLimit||command.size!=10)return false;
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
