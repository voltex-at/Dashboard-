#include "air6_f1f2.h"
#include <cassert>
#include <cmath>
int main(){
    using namespace air6_f1f2;
    uint8_t data[25]={0xAB,0,25,0,1,79,0,0,0,0,1,255,0,6,15,14,0,0,0,0,127,0,0};
    auto crc=zyd_candidate::checksum(data,23);data[23]=uint8_t(crc);data[24]=uint8_t(crc>>8);
    Sample s{};assert(zyd_candidate::parse(data,25,s.frame));s.valid=true;s.generation=3;s.stamp=100;
    Telemetry t{};t.connected=true;t.valid_mask=T_SPEED|T_LEFT;t.speed_kmh=2;t.left=true;
    apply(s,t,3,200);
    assert(t.battery_pct==79&&t.voltage_v==51.1f&&t.current_a==0.1f);
    assert(std::fabs(t.power_w-5.11f)<0.001f&&t.temp_c==15&&t.motor_temp_c==14&&t.odo_km==12.7f);
    assert(t.mode==1&&!t.cruise_enabled&&t.speed_kmh==2&&t.left);
    Telemetry stale{};stale.connected=true;apply(s,stale,3,1700);assert(stale.valid_mask==0);
    apply(s,stale,4,200);assert(stale.valid_mask==0);
    Telemetry disconnected{};apply(s,disconnected,3,200);assert(disconnected.valid_mask==0);
    s.frame.control_word=0x0244;s.frame.mode=0;s.frame.speed_word_a=2;
    apply(s,stale,3,200);assert(stale.cruise_enabled&&stale.imperial&&stale.motion_detected&&(stale.valid_mask&T_HEADLIGHT)&&stale.headlight);
    Sample cfg{};cfg.valid=true;cfg.generation=3;cfg.stamp=100;cfg.frame.type=zyd_candidate::Frame::Type::Configuration;
    cfg.frame.cruise_limit=3;cfg.frame.mode_limits[2]=25;
    Telemetry fallback{};fallback.connected=true;s.frame.speed_word_a=3000;
    apply(s,fallback,3,200);apply_config(cfg,s,fallback,3,200);
    assert(fallback.configuration_valid&&fallback.config_limits[0]==3&&fallback.config_limits[3]==25&&fallback.speed_provisional&&fallback.speed_kmh==3);
    data[5]^=1;assert(!zyd_candidate::parse(data,25,s.frame));
}
