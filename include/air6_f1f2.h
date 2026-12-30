#pragma once
#include "telemetry.h"
#include "zyd_candidate_rx.h"
#include <cmath>

namespace air6_f1f2 {
constexpr uint32_t kTimeoutMs=1500;
struct Sample {
    zyd_candidate::Frame frame{};
    uint32_t generation=0,stamp=0;
    bool valid=false;
    // Derived only from consecutive LIVE notifications, never from UI ticks.
    bool stable_stop=false, parked=false, lamp_stable=false, pulsing=false;
    uint8_t lamp_hint=0; // 0 unknown, 1 off, 2 on
};
class History {
    uint32_t last=0,session=0,stillSince=0,lampSince=0;
    uint8_t lastMode=255,edges=0,hint=0;
    bool lastLamp=false,still=false;
public:
    void observe(Sample& s){
        const auto& f=s.frame;
        if(!s.valid||f.type!=zyd_candidate::Frame::Type::Live)return;
        const bool gap=lastMode==255||session!=s.generation||uint32_t(s.stamp-last)>650;
        const bool zeroSpeed=!f.speed_word_a&&!f.speed_word_b;
        if(gap||!still||!zeroSpeed)stillSince=s.stamp;
        still=zeroSpeed;
        s.stable_stop=still&&uint32_t(s.stamp-stillSince)>=2500;
        s.parked=still&&uint32_t(s.stamp-stillSince)>=1000;
        const bool lamp=(f.control_word&4)!=0;
        if(gap)hint=0;
        if(gap||lastMode!=f.mode){edges=0;lampSince=s.stamp;}
        else if(lamp!=lastLamp){if(edges<2)++edges;lampSince=s.stamp;}
        s.lamp_stable=uint32_t(s.stamp-lampSince)>=1200;
        if(s.lamp_stable)edges=0;
        s.pulsing=f.mode==0&&edges>=2;
        if(f.mode==1||f.mode==2||s.lamp_stable)hint=lamp?2:1;
        s.lamp_hint=hint;
        lastLamp=lamp;lastMode=f.mode;session=s.generation;last=s.stamp;
    }
};
inline bool fresh(const Sample& s,uint32_t generation,uint32_t now) {
    return s.valid&&s.generation==generation&&uint32_t(now-s.stamp)<=kTimeoutMs;
}
// Independent decoder from owner captures. FFF2 remains the speed/indicator
// source; F1F2 speed scaling has not been validated dynamically on this model.
inline void apply(const Sample& s,Telemetry& t,uint32_t generation,uint32_t now) {
    if(!t.connected||!fresh(s,generation,now)||s.frame.type!=zyd_candidate::Frame::Type::Live)return;
    const auto& f=s.frame;
    t.extended_live=true;
    t.live_word=f.control_word;
    t.boot_flag=(f.control_word&0x0020)!=0;
    t.lock_flag=(f.control_word&0x0800)!=0;
    t.ambient_flag=(f.control_word&0x8000)!=0;
    TelemetryStore values;
    values.set_connected(true);
    values.update(T_BATTERY,f.charge_percent,now);
    values.update(T_VOLTAGE,f.voltage_decivolts/10.0f,now);
    const float amps=std::round(f.current_units_1_64a*10.0f/64.0f)/10.0f;
    values.update(T_CURRENT,amps,now);
    values.update(T_TEMP,f.temperature_a,now);
    values.update(T_MOTOR_TEMP,f.temperature_b,now);
    values.update(T_TRIP,f.trip_tenth_units/10.0f,now);
    values.update(T_ODO,f.odometer_tenth_units/10.0f,now);
    values.update(T_MODE,f.mode,now);
    values.update(T_CRUISE,(f.control_word&0x0200)!=0,now);
    values.update(T_UNITS,(f.control_word&0x0040)!=0,now);
    auto v=values.snapshot(now);
    if((v.valid_mask&(T_CURRENT|T_VOLTAGE))==(T_CURRENT|T_VOLTAGE)){
        values.update(T_POWER,v.current_a*v.voltage_v,now);v=values.snapshot(now);
    }
    // The cockpit follows the actual output. The menu shows pulsing
    // separately and never derives a switch command from a pulse.
    t.lamp_pulsing=s.pulsing;
    if(f.mode<=2){
        values.update(T_HEADLIGHT,(f.control_word&4)!=0,now);v=values.snapshot(now);
    }
#define MERGE(B,F) if(v.valid_mask&B){t.F=v.F;t.valid_mask|=B;}
    MERGE(T_BATTERY,battery_pct);MERGE(T_VOLTAGE,voltage_v);
    MERGE(T_CURRENT,current_a);MERGE(T_POWER,power_w);MERGE(T_TEMP,temp_c);
    MERGE(T_MOTOR_TEMP,motor_temp_c);MERGE(T_TRIP,trip_km);MERGE(T_ODO,odo_km);
    MERGE(T_MODE,mode);MERGE(T_CRUISE,cruise_enabled);MERGE(T_UNITS,imperial);
    MERGE(T_HEADLIGHT,headlight);
#undef MERGE
    if(v.valid_mask&T_BATTERY)t.battery_provisional=false;
    if(v.valid_mask&T_VOLTAGE)t.voltage_provisional=false;
    t.motion_detected=t.motion_detected||f.speed_word_a!=0||f.speed_word_b!=0;
}
inline void apply_config(const Sample& c,const Sample& l,Telemetry& t,uint32_t generation,uint32_t now){
    if(!t.connected||!fresh(c,generation,now)||c.frame.type!=zyd_candidate::Frame::Type::Configuration)return;
    t.configuration_valid=true;t.config_flags=c.frame.config_flags;
    t.config_limits[0]=c.frame.cruise_limit;
    for(unsigned i=0;i<3;i++)t.config_limits[i+1]=c.frame.mode_limits[i];
    // App uses max of the two speed words divided by 1000, or by 10 when
    // AB01 bit 12 is set. No moving F1 sample yet: mark fallback provisional.
    if(!(t.valid_mask&T_SPEED)&&fresh(l,generation,now)&&l.frame.type==zyd_candidate::Frame::Type::Live){
        const auto raw=l.frame.speed_word_a>l.frame.speed_word_b?l.frame.speed_word_a:l.frame.speed_word_b;
        const float speed=raw/((c.frame.config_flags&0x1000)?10.0f:1000.0f);
        if(speed<=150){t.valid_mask|=T_SPEED;t.speed_kmh=speed;t.speed_provisional=true;}
    }
}
} // namespace air6_f1f2
