#include "air6_settings.h"
#include "air6_channels.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace air6_settings;
using namespace air6_f1f2;
using Type=zyd_candidate::Frame::Type;
static Sample sample(Type type){
    Sample s{};s.frame.type=type;s.valid=true;s.stamp=100;s.generation=7;
    return s;
}
static void combinations(){
    auto l=sample(Type::Live),c=sample(Type::Configuration);
    c.frame.cruise_limit=3;c.frame.config_flags=0x100;
    uint8_t expected[]={3,6,15,25};
    memcpy(c.frame.mode_limits,expected+1,3);
    Command cmd{};
    unsigned tests=0;
    for(int mode=0;mode<3;++mode)for(int lamp=0;lamp<2;++lamp)
    for(int cruise=0;cruise<2;++cruise)for(int choice=1;choice<=2;++choice){
        l.frame.mode=mode;l.frame.control_word=0x0C00|mode|(lamp<<2)|(cruise<<9);
        for(Field f:{Field::Light,Field::Cruise,Field::Mode}){
            for(int v=0;v<(f==Field::Mode?3:2);++v){
                if(f==Field::Mode&&mode==v)continue;
                assert(encode(l,c,7,150,f,v,cmd,choice));
                const int target=f==Field::Mode?v:mode;
                const int light=f==Field::Light?v:mode==0?choice-1:lamp;
                const int cc=f==Field::Cruise?v:cruise;
                const int gear=(f==Field::Mode&&!target)?3:target;
                assert(cmd.bytes[3]==(128|gear|(light<<2)|(cc<<4)));
                assert(!memcmp(expected,cmd.bytes+4,4));
                assert(zyd_candidate::checksum(cmd.bytes,8)==(cmd.bytes[8]|(cmd.bytes[9]<<8)));
                auto r=l,k=c;
                r.frame.mode=target;r.frame.control_word=0x0C00|target|(light<<2)|(cc<<9);
                assert(!confirmed(cmd,r,k,7,150,200,f));
                r.stamp=k.stamp=1450;
                if(target==0&&f==Field::Light){
                    assert(!confirmed(cmd,r,k,7,150,1450,f));
                    r.lamp_stable=true;
                    r.frame.control_word^=4;assert(!confirmed(cmd,r,k,7,150,1450,f));r.frame.control_word^=4;
                }
                assert(confirmed(cmd,r,k,7,150,1450,f));
                assert(!confirmed(cmd,r,k,8,150,1450,f));
                r.frame.mode=(target+1)%3;assert(!confirmed(cmd,r,k,7,150,1450,f));
                ++tests;
            }
        }
    }
    l.frame.mode=0;l.frame.control_word=0x0c04;
    assert(!encode(l,c,7,150,Field::Cruise,1,cmd));
    assert(!encode(l,c,7,150,Field::Mode,2,cmd));
    assert(!encode(l,c,7,150,Field::Units,1,cmd));
    for(auto f:{Field::BootMode,Field::Limit1,Field::Limit2,Field::Limit3})
        assert(!encode(l,c,7,150,f,1,cmd,1));
    for(int m=0;m<3;m++){
        l.frame.mode=m;l.frame.control_word=0x0C00|m;
        l.frame.speed_word_a=1;
        assert(!encode(l,c,7,150,Field::Light,0,cmd));
        l.frame.speed_word_a=0;l.frame.speed_word_b=1;
        assert(!encode(l,c,7,150,Field::Cruise,1,cmd,2));
        l.frame.speed_word_b=0;
        assert(!encode(l,c,7,1700,Field::Light,1,cmd));
    }
    printf("PASS: %u light, cruise and mode cases with CRC, preserved limits and fresh readback\n",tests);
}
static void history(){
    auto l=sample(Type::Live),c=sample(Type::Configuration);
    c.frame.config_flags=0x100;c.frame.cruise_limit=3;
    c.frame.mode_limits[0]=6;c.frame.mode_limits[1]=15;c.frame.mode_limits[2]=25;
    History h;
    for(int i=0;i<20;i++){
        c.stamp=l.stamp=100+i*200;
        l.frame.control_word=(i/2)%2?4:0;
        h.observe(l);
        assert(l.pulsing==(i>=4)&&!l.lamp_stable&&!l.lamp_hint);
        assert(parkedF1(l,c,7,l.stamp)==(i>=5));
    }
    assert(!parkedF1(l,c,8,l.stamp)&&!parkedF1(l,c,7,l.stamp+651));
    l.frame.speed_word_b=1;l.stamp+=200;h.observe(l);
    assert(!parkedF1(l,c,7,l.stamp));l.frame.speed_word_b=0;
    for(int i=0;i<=6;++i){l.stamp+=200;h.observe(l);}
    assert(l.parked&&l.lamp_stable&&!l.pulsing&&l.lamp_hint==2);
    ++l.generation;h.observe(l);
    assert(!l.parked&&!l.lamp_stable&&!l.lamp_hint&&!l.pulsing);
    l.frame.mode=1;l.frame.control_word=1;l.stamp+=200;h.observe(l);
    l.frame.mode=0;l.frame.control_word=4;l.stamp+=200;h.observe(l);
    assert(l.lamp_hint==1);
    l.stamp+=651;h.observe(l);assert(!l.parked&&!l.lamp_hint);
    puts("PASS: pulse recognition, no transient lamp latch, gaps, session, motion, F1 fallback");
}
// Optional local replay of the owner's filtered trace. No raw device log in git.
static void replay(const char* path){
    FILE* file=fopen(path,"rb");assert(file);
    Sample l{},c{};History h;Command command{};
    Field fields[]={Field::Light,Field::Light,Field::Cruise,Field::Cruise,
                    Field::Mode,Field::Mode,Field::Mode,Field::Units,Field::Units};
    int values[]={1,0,1,0,2,0,1,1,0};
    unsigned writes=0,replies=0,pulses=0,frames=0;
    uint32_t sent=0,now;uint8_t size,d[25];
    while(fread(&now,4,1,file)==1){
        assert(fread(&size,1,1,file)==1&&(size==10||size==25));
        assert(fread(d,1,size,file)==size);
        if(size==10){
            assert(writes<9&&writes==replies);
            assert(encode(l,c,7,now,fields[writes],values[writes],command,l.lamp_hint));
            assert(!memcmp(d,command.bytes,10));
            sent=now;++writes;
        }else{
            auto& s=d[1]==0?l:c;
            assert(zyd_candidate::parse(d,25,s.frame));s.stamp=now;s.valid=true;s.generation=7;
            if(d[1]==0){h.observe(s);if(s.pulsing)++pulses;}
            if(writes>replies&&confirmed(command,l,c,7,sent,now,fields[replies])){assert(now-sent<=3000);++replies;}
            ++frames;
        }
    }
    fclose(file);
    printf("Replay: %u frames, %u matching app writes, %u fresh replies, %u flashing samples\n",frames,writes,replies,pulses);
    assert(writes==replies&&pulses>0);
}
static void checks043(){
    using air6_channels::Recovery;
    Recovery r;r.reset(0xffffff00u);
    assert(!r.due(2243,false,false)&&r.due(2244,false,false));
    r.renewed(2244);
    assert(!r.due(7243,false,false)&&!r.due(7244,false,true)&&r.due(7244,false,false));
    assert(!r.due(8000,true,false)&&r.due(10500,false,false));
    assert(!Recovery::startExtended(399,true)&&Recovery::startExtended(400,true));
    assert(!Recovery::startExtended(1799,false)&&Recovery::startExtended(1800,false));
    auto l=sample(Type::Live),c=sample(Type::Configuration);
    c.frame.config_flags=0x100;c.frame.cruise_limit=3;
    c.frame.mode_limits[0]=6;c.frame.mode_limits[1]=15;c.frame.mode_limits[2]=25;
    History h;Command cmd{};
    for(int i=0;i<=25;++i){
        c.stamp=l.stamp=100+i*100;h.observe(l);
        for(Field f:{Field::Units,Field::BootMode,Field::Limit1,Field::Limit2,Field::Limit3}){
            assert(parkedFor(f,false,false,l,c,7,l.stamp)==(i>=(f==Field::Units?10:25)));
            assert(!parkedFor(f,true,true,l,c,7,l.stamp));
            assert(!parkedFor(f,false,true,l,c,7,l.stamp));
            assert(!parkedFor(f,false,false,l,c,8,l.stamp));
            assert(!parkedFor(f,false,false,l,c,7,l.stamp+651));
        }
    }
    for(int mode=0;mode<3;++mode)for(int units=0;units<2;++units)for(int lamp=0;lamp<2;++lamp){
        l.frame.mode=mode;l.frame.control_word=0xc00|mode|((1-units)<<6)|(lamp<<2);
        assert(encode(l,c,7,2600,Field::Units,units,cmd,1+lamp));
        assert(cmd.bytes[3]==(128|mode|(units<<6)|(lamp<<2)));
        auto k=c,v=l;k.stamp=v.stamp=2700;v.frame.control_word^=64;
        assert(confirmed(cmd,v,k,7,2600,2700,Field::Units));
    }
    l.frame.speed_word_a=1;l.stamp=2700;h.observe(l);
    assert(!parkedFor(Field::BootMode,false,false,l,c,7,2700));
    puts("PASS: FFF2 recovery, units in each mode, stationary fallback, motion and stale vetoes");
}
int main(int argc,char** argv){
    checks043();
    combinations();history();
    for(int i=1;i<argc;++i)replay(argv[i]);
}
