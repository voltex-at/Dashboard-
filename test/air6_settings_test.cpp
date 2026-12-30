#include "air6_settings.h"
#include <cassert>
int main(){
    using namespace air6_settings;
    using namespace air6_f1f2;
    Sample l{},c{};
    l.valid=c.valid=true;l.generation=c.generation=7;l.stamp=c.stamp=100;
    l.frame.type=zyd_candidate::Frame::Type::Live;l.frame.mode=1;l.frame.control_word=0x0C01;
    c.frame.type=zyd_candidate::Frame::Type::Configuration;c.frame.cruise_limit=3;
    c.frame.mode_limits[0]=6;c.frame.mode_limits[1]=15;c.frame.mode_limits[2]=25;
    Command cmd{};
    assert(encode(l,c,7,200,Field::Light,1,cmd));
    const uint8_t expected[]={0xAB,0,10,0x85,3,6,15,25};
    assert(std::memcmp(cmd.bytes,expected,8)==0);
    assert(zyd_candidate::checksum(cmd.bytes,8)==uint16_t(cmd.bytes[8]|(uint16_t(cmd.bytes[9])<<8)));
    assert(encode(l,c,7,200,Field::Cruise,1,cmd)&&cmd.bytes[3]==0x91);
    assert(encode(l,c,7,200,Field::Mode,2,cmd)&&cmd.bytes[3]==0x82);
    assert(encode(l,c,7,200,Field::Mode,0,cmd)&&cmd.bytes[3]==0x83);
    assert(encode(l,c,7,200,Field::Units,1,cmd)&&cmd.bytes[3]==0xC1);
    assert(!confirmed(cmd,l,c,7,200,250,Field::Units));
    l.stamp=c.stamp=240;l.frame.control_word|=0x40;
    assert(confirmed(cmd,l,c,7,200,250,Field::Units));
    c.frame.mode_limits[2]=24;assert(!confirmed(cmd,l,c,7,200,250,Field::Units));
    c.frame.mode_limits[2]=25;
    assert(!encode(l,c,8,250,Field::Cruise,1,cmd));
    assert(!encode(l,c,7,1800,Field::Cruise,1,cmd));
    l.frame.speed_word_a=1;assert(!encode(l,c,7,250,Field::Cruise,1,cmd));l.frame.speed_word_a=0;
    l.frame.mode=0;assert(!encode(l,c,7,250,Field::Mode,1,cmd));
    l.frame.mode=1;assert(!encode(l,c,7,250,Field::Mode,3,cmd));
    assert(!encode(l,c,7,250,static_cast<Field>(99),0,cmd));
    l.frame.control_word=0x8E65;assert(encode(l,c,7,250,Field::Cruise,0,cmd));
    assert(cmd.bytes[3]==(state_byte(0x8E65)&~16));
}
