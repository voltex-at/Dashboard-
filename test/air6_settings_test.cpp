#include <cstdio>
#include <initializer_list>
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

    // Advanced writes preserve the complete captured configuration except
    // the selected byte or start flag. Treat factory values as data, not maxima.
    l.frame.control_word=0x0C01;c.frame.config_flags=0x0100;
    assert(encode(l,c,7,250,Field::Limit3,20,cmd));
    assert(cmd.bytes[3]==0x81&&cmd.bytes[4]==3&&cmd.bytes[5]==6&&cmd.bytes[6]==15&&cmd.bytes[7]==20);
    assert(zyd_candidate::checksum(cmd.bytes,8)==uint16_t(cmd.bytes[8]|(uint16_t(cmd.bytes[9])<<8)));
    assert(!confirmed(cmd,l,c,7,250,260,Field::Limit3));
    l.stamp=c.stamp=260;c.frame.mode_limits[2]=20;
    assert(confirmed(cmd,l,c,7,250,270,Field::Limit3));
    c.frame.mode_limits[1]=14;assert(!confirmed(cmd,l,c,7,250,270,Field::Limit3));
    c.frame.mode_limits[1]=15;c.frame.config_flags=0x0200;
    assert(!confirmed(cmd,l,c,7,250,270,Field::Limit3));
    assert(!encode(l,c,7,270,Field::Limit3,25,cmd));
    c.frame.config_flags=0x0100;
    assert(encode(l,c,7,270,Field::Limit3,30,cmd)&&cmd.bytes[7]==30);
    assert(encode(l,c,7,270,Field::Limit1,7,cmd)&&cmd.bytes[5]==7&&cmd.bytes[7]==20);
    assert(encode(l,c,7,270,Field::Limit3,255,cmd)&&cmd.bytes[7]==255);
    assert(!valid_limit_value(256)&&!valid_limit_value(0));
    c.frame.mode_limits[2]=30;
    assert(advanced_profile(c.frame,l.frame.control_word));
    assert(encode(l,c,7,270,Field::Limit3,25,cmd)&&cmd.bytes[7]==25);
    c.frame.mode_limits[2]=20;
    assert(!encode(l,c,7,270,Field::Limit2,0,cmd));
    assert(encode(l,c,7,270,Field::BootMode,1,cmd));
    assert(cmd.bytes[3]==0xA1&&cmd.bytes[4]==3&&cmd.bytes[5]==6&&cmd.bytes[6]==15&&cmd.bytes[7]==20);
    l.frame.control_word|=0x20;l.stamp=c.stamp=280;
    assert(confirmed(cmd,l,c,7,270,290,Field::BootMode));
    l.frame.control_word|=0x40;
    assert(encode(l,c,7,290,Field::Limit3,25,cmd)&&cmd.bytes[7]==25&&(cmd.bytes[3]&64));
    assert(encode(l,c,7,290,Field::BootMode,0,cmd)&&(cmd.bytes[3]&64));
    uint8_t wire=0;
    for(unsigned i=1;i<=255;++i){
        char input[32];unsigned v=mph10(i);
        snprintf(input,sizeof(input),"%u.%u",v/10,v%10);
        assert(parseLimit(input,true,false,wire)&&wire==i);
        assert(parseLimit(input,true,true,wire)==(i<=60));
        snprintf(input,sizeof(input),"%u",i);
        assert(parseLimit(input,false,false,wire)&&wire==i);
    }
    for(const char* x:{"","-1","1.","0","158.5","0.1","1..2","1.12","9999"," 1","1e2"})
        assert(!parseLimit(x,true,false,wire));
    assert(!parseLimit("37.4",true,true,wire)&&!parseLimit("12.4",false,false,wire));
    assert(parseLimit("12.4",true,false,wire)&&wire==20);
    assert(parseLimit("15",true,false,wire)&&wire==24);
    assert(parseLimit("18.6",true,false,wire)&&wire==30);
    puts("PASS: mph and km/h, 255 profile values, 60 ESC conversions, bounds and unit preservation");

    l.frame.control_word&=~0x40;l.frame.speed_word_b=1;
    assert(!encode(l,c,7,290,Field::Limit3,25,cmd));
    l.frame.speed_word_b=0;l.parked=l.stable_stop=true;l.stamp=c.stamp=300;
    l.frame.control_word=0x0C01;l.frame.mode=1;
    const uint8_t escExpected[]={1,0x17,0,0x20,0,1,0,0x20,0,1,2,0,0xC8,0x53,0x32};
    assert(encode(l,c,7,300,Field::EscLimit,20,cmd));
    assert(cmd.size==sizeof(escExpected)&&!memcmp(cmd.bytes,escExpected,sizeof(escExpected)));
    assert(!confirmed(cmd,l,c,7,280,300,Field::EscLimit));
    assert(escResponse(escExpected,sizeof(escExpected),200)==Result::Idle);
    for(unsigned i=1;i<=60;++i){
        assert(encode(l,c,7,300,Field::EscLimit,i,cmd));
        assert(cmd.size==15&&zyd_candidate::readBe16(cmd.bytes+11)==i*10);
    }
    assert(!valid_esc_value(0)&&!valid_esc_value(61)&&!valid_esc_value(256));
    assert(!encode(l,c,7,300,Field::EscLimit,61,cmd));
    assert(!encode(l,c,8,300,Field::EscLimit,20,cmd));
    assert(!encode(l,c,7,951,Field::EscLimit,20,cmd));
    assert(encode(l,c,7,300,Field::Limit3,25,cmd)&&cmd.size==10);
    l.stable_stop=false;assert(!encode(l,c,7,300,Field::EscLimit,20,cmd));l.stable_stop=true;
    l.frame.mode=0;l.frame.control_word=0x0C00;
    assert(!encode(l,c,7,300,Field::EscLimit,20,cmd));
    uint8_t err[]={1,0x97,2,0,0};
    assert(escResponse(err,5,200)==Result::Idle);
    auto check=zyd_candidate::checksum(err,3);err[3]=check;err[4]=check>>8;
    assert(escResponse(err,5,200)==Result::EscException);
}
