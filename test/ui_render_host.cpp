#include "lvgl.h"
#include "ui_kinetic.h"
#include "ota.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include "dashboard_lvgl_pool.h"
#include "air6_rx.h"
alignas(16) static unsigned char test_pool[LV_MEM_SIZE];
static unsigned pool_calls=0;
extern "C" void* dashboard_lvgl_pool_alloc(size_t bytes){assert(bytes==sizeof(test_pool));++pool_calls;return test_pool;}
LV_FONT_DECLARE(dash_text_12);
LV_FONT_DECLARE(dash_text_16);
LV_FONT_DECLARE(dash_speed_84);
LV_FONT_DECLARE(dash_v16);
LV_FONT_DECLARE(dash_v22);
static uint16_t screen[480*320], buffer[480*24];
static uint32_t tick=0;
static lv_point_t pointer{};
static bool pressed=false;
static uint32_t get_tick(){return tick;}
static uint64_t flushed=0;
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){
    flushed+=(a->x2-a->x1+1)*(a->y2-a->y1+1);
    assert(a->x1>=0&&a->x2<480&&a->y1>=0&&a->y2<320);
    for(int y=a->y1;y<=a->y2;y++)
      memcpy(screen+y*480+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*2,(a->x2-a->x1+1)*2);
    lv_display_flush_ready(d);
}
static void touch(lv_indev_t*,lv_indev_data_t* d){d->point=pointer;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static void frame(lv_display_t*d){tick+=50;lv_timer_handler();lv_refr_now(d);}
static void click(lv_display_t*d,int x,int y){pointer={x,y};pressed=true;frame(d);pressed=false;frame(d);}
static void save(const std::string& path){
    FILE*f=fopen(path.c_str(),"wb");assert(f);
    fprintf(f,"P6\n480 320\n255\n");
    for(auto p:screen){unsigned char rgb[3]={(unsigned char)(((p>>11)&31)*255/31),(unsigned char)(((p>>5)&63)*255/63),(unsigned char)((p&31)*255/31)};fwrite(rgb,1,3,f);}fclose(f);
}
static void collect_textareas(lv_obj_t* root,std::vector<lv_obj_t*>& result){
    if(lv_obj_check_type(root,&lv_textarea_class))result.push_back(root);
    for(uint32_t i=0;i<lv_obj_get_child_count(root);++i)collect_textareas(lv_obj_get_child(root,i),result);
}
static bool has_label(lv_obj_t* root,const char* text){
    if(lv_obj_check_type(root,&lv_label_class)&&strcmp(lv_label_get_text(root),text)==0)return true;
    for(uint32_t i=0;i<lv_obj_get_child_count(root);++i)if(has_label(lv_obj_get_child(root,i),text))return true;
    return false;
}
int main(int argc,char**argv){
    const std::string out=argc==2?argv[1]:"/tmp";
    lv_init();assert(pool_calls==1);lv_tick_set_cb(get_tick);
    auto*d=lv_display_create(480,320);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(d,flush);lv_display_set_buffers(d,buffer,nullptr,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
    auto* input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,touch);lv_indev_set_display(input,d);
    ui_init();ui_update(Telemetry{});frame(d);save(out+"/offline.ppm");
    // Synthetic CRC-checked A0, only confirmed fields. No speed/battery fill.
    uint8_t a0[25]{};a0[0]=0xAB;a0[1]=0xA0;a0[2]=25;a0[6]=0x72;
    uint16_t crc=zyd_candidate::checksum(a0,23);a0[23]=uint8_t(crc);a0[24]=uint8_t(crc>>8);
    air6_rx::Sample sample{};assert(air6_rx::parse(a0,sizeof(a0),sample,1,100));
    auto live=air6_rx::snapshot(sample,true,1,100);ui_update(live);frame(d);
    assert(has_label(lv_screen_active(),"CC ON"));
    assert(has_label(lv_screen_active(),"SPORT")&&has_label(lv_screen_active(),"--%")&&has_label(lv_screen_active(),"km/h*"));
    save(out+"/air6-live.ppm");
    // Verify rendered RGB565 pixels inside arrow shafts, not just model values.
    const auto leftOn=screen[22*480+165], rightOff=screen[22*480+190];
    tick+=500;ui_update(live);frame(d);
    const auto leftOff=screen[22*480+165];assert(leftOff!=leftOn);
    save(out+"/air6-left-dim.ppm");
    tick+=500;ui_update(live);frame(d);assert(screen[22*480+165]==leftOn);
    live.left=false;live.right=true;ui_update(live);frame(d);
    const auto rightOn=screen[22*480+190];assert(rightOn!=rightOff&&screen[22*480+165]==leftOff);
    save(out+"/air6-right-bright.ppm");
    tick+=500;ui_update(live);frame(d);assert(screen[22*480+190]==rightOff);
    live.left=true;ui_update(live);frame(d);
    assert(screen[22*480+165]==leftOn&&screen[22*480+190]==rightOn);
    uint8_t a1pkt[25]{};a1pkt[0]=0xAB;a1pkt[1]=0xA1;a1pkt[2]=25;a1pkt[9]=79;
    crc=zyd_candidate::checksum(a1pkt,23);a1pkt[23]=uint8_t(crc);a1pkt[24]=uint8_t(crc>>8);
    air6_rx::BatterySample soc{};assert(air6_rx::parse_battery(a1pkt,25,soc,1,100));
    air6_rx::apply_battery(soc,live,1,100);ui_update(live);frame(d);
    assert(has_label(lv_screen_active(),"79%")&&has_label(lv_screen_active(),"BATTERY*"));
    save(out+"/air6-battery.ppm");
    live.cruise_enabled=false;ui_update(live);frame(d);assert(has_label(lv_screen_active(),"CC OFF"));
    save(out+"/air6-cruise-off.ppm");
    live.left=live.right=false;ui_update(live);frame(d);
    assert(screen[22*480+165]==leftOff&&screen[22*480+190]==rightOff);
    ui_update(air6_rx::snapshot(sample,true,1,2000));frame(d);
    assert(has_label(lv_screen_active(),"NO DATA")&&has_label(lv_screen_active(),"CC --"));
    save(out+"/air6-stale.ppm");
    Telemetry t;t.connected=true;t.valid_mask=T_ALL;t.speed_kmh=25;t.battery_pct=78;t.voltage_v=49.2;t.current_a=8.5f;t.power_w=t.voltage_v*t.current_a;t.range_km=32;t.trip_km=4.8;t.odo_km=182;t.avg_kmh=18.6;t.temp_c=38;t.mode=2;t.left=true;t.headlight=true;
    ui_set_demo(true);ui_update(t);frame(d);
    auto back=[&](){click(d,32,28);};auto menu=[&](){click(d,452,21);};
    auto shot=[&](std::string name){frame(d);save(out+"/"+name+".ppm");};
    uint16_t trim[3]{};
    for(int mode=0;mode<3;++mode){
        t.mode=mode;ui_update(t);shot(std::string("ride-")+std::to_string(mode));
        trim[mode]=screen[43*480+200];
    }
    assert((trim[0]&31)>25 && (trim[0]>>11)<4);
    assert((trim[1]>>11)>28 && ((trim[1]>>5)&63)>24);
    assert((trim[2]>>11)>28 && ((trim[2]>>5)&63)<16);
    t.valid_mask&=~T_MODE;ui_update(t);frame(d);
    for(auto x:trim)assert(x!=screen[43*480+200]);
    t.valid_mask|=T_MODE;ui_update(t);frame(d);
    shot("velocity-en");menu();shot("hub-en");click(d,306,164);shot("settings-en");
    auto oldTheme=screen[101*480+260],oldLang=screen[198*480+350];
    click(d,280,112);click(d,397,205);frame(d);
    assert(screen[101*480+260]!=oldTheme&&screen[198*480+350]!=oldLang);
    click(d,91,290);UiPreferences result;assert(!ui_take_preferences_change(result));
    click(d,310,167);click(d,286,112);click(d,397,205);click(d,312,290);
    assert(ui_take_preferences_change(result));assert(result.theme==KineticTheme::Apex&&result.language==UiLanguage::Polish);
    ui_set_preferences(result);shot("apex-pl");
    const char* names[]={"pro","sport","apex","velocity"};const char* langs[]={"en","de","pl"};
    for(int i=0;i<4;i++)for(int j=0;j<3;j++){ui_set_preferences(ui_preferences_decode(i,j));frame(d);save(out+"/"+names[i]+"-"+langs[j]+".ppm");if(i==3){menu();shot(std::string("hub-")+langs[j]);click(d,345,180);shot(std::string("settings-")+langs[j]);back();click(d,340,270);shot(std::string("vehicle-demo-")+langs[j]);back();back();}}
    for(uint32_t c:{0x104u,0x105u,0x106u,0x107u,0x118u,0x119u,0x141u,0x142u,0x143u,0x144u,0x15au,0x15bu,0x179u,0x17au,0x17bu,0x17cu,0xc4u,0xd6u,0xdcu,0xdfu,0xe4u,0xf6u,0xfcu,0xd3u,0xf3u}){
      lv_font_glyph_dsc_t glyph;
      assert(lv_font_get_glyph_dsc(&dash_v16,&glyph,c,0));assert(lv_font_get_glyph_dsc(&dash_v22,&glyph,c,0));
      assert(lv_font_get_glyph_dsc(&dash_text_12,&glyph,c,0));
      assert(lv_font_get_glyph_dsc(&dash_text_16,&glyph,c,0));
    }
    // Guard: unknown speed opens the complete settings hub after parked acknowledgement.
    ui_set_demo(false);t.valid_mask=T_BATTERY;ui_update(t);frame(d);
    menu();shot("connections-confirm");click(d,230,191);assert(has_label(lv_screen_active(),"POJAZD"));back();
    t.valid_mask=T_ALL;t.speed_kmh=32;ui_update(t);frame(d);menu();assert(!has_label(lv_screen_active(),"POJAZD"));
    ui_set_preferences(ui_preferences_decode(3,0));t.speed_kmh=150;t.battery_pct=100;t.power_w=1200;t.avg_kmh=99.9f;t.odo_km=123456.7;t.temp_c=-10;ui_update(t);shot("extreme");
    // Active controls require fresh, stationary F1/F2 and FFF2 samples.
    UiBleSnapshot b{};UiWifiSnapshot w{};UiNetAction a{};
    t.speed_kmh=0;t.motion_detected=false;t.extended_live=true;t.speed_provisional=true;t.battery_pct=79;t.voltage_v=51.1f;t.current_a=0.1f;t.power_w=5.11f;t.temp_c=15;t.motor_temp_c=14;t.trip_km=0;t.odo_km=12.7f;t.mode=1;t.cruise_enabled=false;t.headlight=false;
    ui_update(t);b.connected=true;b.initial_limits=0x01060f19;b.basic=true;b.monitor_state=2;b.control_ready=true;b.advanced_ready=true;ui_set_networks(b,w);frame(d);
    menu();click(d,340,276);save(out+"/vehicle-live.ppm");
    t.configuration_valid=true;t.config_flags=0x0100;t.config_limits[0]=3;t.config_limits[1]=6;t.config_limits[2]=15;t.config_limits[3]=25;ui_update(t);
    click(d,378,281);save(out+"/advanced-live.ppm");assert(has_label(lv_screen_active(),"25"));
    t.imperial=true;ui_update(t);shot("mph-advanced");
    assert(has_label(lv_screen_active(),"15.5"));
    click(d,390,228);click(d,247,274);click(d,247,82);click(d,336,82);click(d,160,151);click(d,247,146);
    shot("mph-editor");click(d,100,239);shot("mph-review");
    assert(has_label(lv_screen_active(),"20 km/h"));
    click(d,340,286);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==7&&a.setting_value==20&&a.source_imperial);
    ui_set_networks(b,w);frame(d);
    click(d,390,228);t.imperial=false;ui_update(t);frame(d);
    assert(has_label(lv_screen_active(),"25")&&!ui_take_net_action(a));
    // Reproduce photographed state: extended live and config, no basic A0.
    b.basic=false;b.live=b.config=true;b.block=WriteBlock::MissingA0;b.control_ready=b.advanced_ready=false;
    ui_set_networks(b,w);shot("advanced-no-a0");
    assert(has_label(lv_screen_active(),"No fresh A0 · writes blocked"));
    for(int i=0;i<3;i++){
        click(d,80+154*i,235);assert(has_label(lv_screen_active(),"Review"));
        click(d,92,236);assert(has_label(lv_screen_active(),"Confirm"));
        click(d,320,281);assert(!ui_take_net_action(a));
        back();
    }
    for(int i=0;i<2;++i){
        click(d,305+i*100,102);assert(has_label(lv_screen_active(),"Confirm"));
        click(d,320,281);assert(!ui_take_net_action(a));back();
    }
    // Restoring telemetry while reviewing must never auto-send.
    click(d,405,102);assert(has_label(lv_screen_active(),"Confirm"));
    click(d,320,281);assert(!ui_take_net_action(a));
    click(d,350,170);assert(!ui_take_net_action(a));
    b.basic=true;b.block=WriteBlock::None;b.control_ready=b.advanced_ready=true;
    ui_set_networks(b,w);frame(d);
    click(d,350,170);assert(!ui_take_net_action(a));
    click(d,320,281);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==4&&a.setting_value==1);
    assert(!ui_take_net_action(a));
    ui_set_networks(b,w);frame(d);
    click(d,390,228);save(out+"/speed-limit-editor.ppm");
    click(d,247,274);click(d,425,82);click(d,336,274);click(d,100,249);
    assert(has_label(lv_screen_active(),"30 km/h")&&!ui_take_net_action(a));
    save(out+"/speed-limit-confirm.ppm");click(d,340,286);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==7&&a.setting_value==30);
    b.setting_result=2;b.control_ready=true;b.advanced_ready=true;t.config_limits[3]=30;
    ui_update(t);ui_set_networks(b,w);frame(d);
    assert(has_label(lv_screen_active(),"Confirmed by controller")&&has_label(lv_screen_active(),"30"));
    click(d,222,290);shot("restore-confirm");
    assert(has_label(lv_screen_active(),"6 / 15 / 25 km/h")&&!ui_take_net_action(a));
    click(d,90,286);assert(!ui_take_net_action(a));
    click(d,222,290);click(d,340,286);
    assert(ui_take_net_action(a)&&a.setting_field==9&&a.initial_limits==b.initial_limits);
    assert(!ui_take_net_action(a));ui_set_networks(b,w);frame(d);
    click(d,390,228);click(d,247,274);click(d,336,82);click(d,336,146);click(d,425,146);click(d,100,249);
    assert(has_label(lv_screen_active(),"Enter 1–255")&&!ui_take_net_action(a));
    click(d,100,294);click(d,407,100);click(d,340,286);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==4&&a.setting_value==1);
    b.setting_result=2;b.control_ready=true;b.advanced_ready=true;t.boot_flag=true;
    ui_update(t);ui_set_networks(b,w);frame(d);
    click(d,396,290);save(out+"/vehicle-parameters.ppm");assert(has_label(lv_screen_active(),"30"));
    back();back();
    click(d,420,144);save(out+"/vehicle-confirm.ppm");click(d,340,286);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==1&&a.setting_value==1);
    b.setting_result=2;b.control_ready=true;ui_set_networks(b,w);t.cruise_enabled=true;ui_update(t);frame(d);
    assert(has_label(lv_screen_active(),"Change confirmed by scooter"));
    // Each actuator dispatches its own field and requires confirmation.
    for(int field:{0,2,3}){
      int x=field==0?185:field==2?406:212;
      int y=field==0?145:field==2?218:282;
      click(d,x,y);assert(!ui_take_net_action(a));click(d,335,289);
      assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting&&a.setting_field==field&&a.setting_value==(field==2?2:1));
      ui_set_networks(b,w);frame(d);
    }
    // All user controls, including when FFF2 is unavailable. These are
    // simulated pointers and worker snapshots. No real BLE writes in CI.
    for(int from=0;from<3;++from)for(int basic=0;basic<2;++basic){
        t.mode=from;t.lamp_pulsing=from==0;t.headlight=from!=0;
        b.session=11;b.setting_result=0;b.basic=basic;b.control_ready=basic;b.advanced_ready=basic&&from;
        b.lamp_hint=from?2:0;b.block=!basic?WriteBlock::Basic:from?WriteBlock::None:WriteBlock::Mode;
        ui_update(t);ui_set_networks(b,w);frame(d);
        if(!from&&!basic){assert(has_label(lv_screen_active(),"Flashing"));shot("eco-pulse");}
        for(unsigned field=0;field<4;++field)for(int value=0;value<(field==2?3:2);++value){
            if(field==2&&value==from)continue;
            int x=field==3?138+83*value:field==2?222+93*value:70+230*field+108*value;
            click(d,x,field==3?280:field==2?216:154);
            if(!basic){
                assert(!has_label(lv_screen_active(),"Confirm")&&!ui_take_net_action(a));
                continue;
            }
            assert(has_label(lv_screen_active(),"Confirm")&&!ui_take_net_action(a));
            if(!from&&field){
                click(d,335,289);assert(!ui_take_net_action(a));
                click(d,279,154);
                if(field==2&&value==2&&basic)shot("eco-to-sport");
                if(field==3&&value==1&&basic)shot("eco-mph");
                assert(!ui_take_net_action(a));
            }
            click(d,335,289);
            assert(ui_take_net_action(a)&&a.kind==UiNetKind::VehicleSetting);
            assert(a.session==11&&a.source_mode==from&&a.setting_field==field&&a.setting_value==value);
            assert(a.lamp_choice==(!from&&field?1:0)&&!ui_take_net_action(a));
            ui_set_networks(b,w);frame(d);
        }
    }
    // Bench transaction, with current A0 and F1 present together.
    b.basic=true;b.advanced_ready=b.control_ready=true;b.block=WriteBlock::None;
    t.mode=1;t.imperial=false;t.config_limits[3]=25;t.boot_flag=false;
    ui_update(t);ui_set_networks(b,w);frame(d);click(d,378,281);
    click(d,405,102);shot("start-f1");click(d,340,286);
    assert(ui_take_net_action(a)&&a.setting_field==4&&a.setting_value==1&&a.session==11);
    ui_set_networks(b,w);frame(d);click(d,390,228);
    click(d,247,274);click(d,336,82);click(d,336,274);click(d,100,249);
    assert(has_label(lv_screen_active(),"20 km/h")&&!ui_take_net_action(a));
    shot("limit-f1");click(d,340,286);
    assert(ui_take_net_action(a)&&a.setting_field==7&&a.setting_value==20&&a.session==11);
    ui_set_networks(b,w);shot("esc-menu");click(d,100,290);
    assert(has_label(lv_screen_active(),"Current limit unknown"));
    click(d,100,239);assert(has_label(lv_screen_active(),"Enter 1–60"));
    click(d,425,146);click(d,247,82);click(d,100,239);
    assert(has_label(lv_screen_active(),"Enter 1–60")&&!ui_take_net_action(a));
    click(d,247,274);click(d,336,82);click(d,336,274);shot("esc-editor");
    click(d,100,239);assert(has_label(lv_screen_active(),"20 km/h")&&!ui_take_net_action(a));
    shot("esc-review");click(d,340,286);
    assert(ui_take_net_action(a)&&a.setting_field==8&&a.setting_value==20&&a.session==11&&!ui_take_net_action(a));

    b.setting_result=8;b.last_field=7;b.last_read=25;b.last_request=20;ui_set_networks(b,w);shot("limit-readback");
    assert(has_label(lv_screen_active(),"Speed limit 3 · requested 20 · read 25 km/h"));
    b.last_field=4;b.last_read=0;b.last_request=1;ui_set_networks(b,w);shot("start-readback");
    assert(has_label(lv_screen_active(),"Kickstart · requested 1 · read 0"));
    b.setting_result=13;b.connected=false;b.control_ready=b.advanced_ready=false;
    ui_set_networks(b,w);shot("unknown-after-disconnect");
    assert(has_label(lv_screen_active(),"BLE lost · write outcome unknown"));
    b.connected=true;b.control_ready=b.advanced_ready=true;
    b.setting_result=5;ui_set_networks(b,w);shot("esc-reply");
    assert(has_label(lv_screen_active(),"ESC reply matches · effect unverified"));
    b.setting_result=0;
    ui_set_networks(b,w);frame(d);back();
    t.mode=0;t.lamp_pulsing=true;b.lamp_hint=2;b.advanced_ready=false;b.block=WriteBlock::Mode;
    ui_update(t);ui_set_networks(b,w);frame(d);
    click(d,311,218);click(d,332,282);
    assert(ui_take_net_action(a)&&a.setting_field==2&&a.setting_value==1&&a.lamp_choice==2);
    ui_set_networks(b,w);frame(d);
    click(d,400,154);++b.session;ui_set_networks(b,w);frame(d);
    assert(!has_label(lv_screen_active(),"Confirm")&&!ui_take_net_action(a));
    click(d,400,154);t.mode=1;t.lamp_pulsing=false;ui_update(t);frame(d);
    assert(!has_label(lv_screen_active(),"Confirm")&&!ui_take_net_action(a));
    b.block=WriteBlock::None;b.advanced_ready=true;b.lamp_hint=0;ui_set_networks(b,w);frame(d);
    puts("PASS: ECO, Normal, Sport light/cruise ON/OFF, mode transitions gated on A0, stale review cancellation");
    back();click(d,125,265);ui_update(t);frame(d);save(out+"/details-live.ppm");
    assert(has_label(lv_screen_active(),"51.1 V")&&has_label(lv_screen_active(),"12.7 km")&&has_label(lv_screen_active(),"14 °C"));
    t.imperial=true;t.odo_km=7.8f;ui_update(t);frame(d);assert(has_label(lv_screen_active(),"7.8 mi"));save(out+"/details-imperial.ppm");
    t.imperial=false;t.odo_km=12.7f;ui_update(t);frame(d);
    back();click(d,104,181);shot("nfc-off");click(d,400,88);assert(ui_take_net_action(a)&&a.kind==UiNetKind::NfcOn);ui_set_nfc({3,0,false});shot("nfc-error");ui_set_nfc({2,2,false});shot("nfc-ready");
    click(d,110,282);assert(ui_take_net_action(a)&&a.kind==UiNetKind::NfcEnroll);ui_set_nfc({2,2,true});shot("nfc-enroll");
    click(d,110,282);assert(ui_take_net_action(a)&&a.kind==UiNetKind::NfcCancel);ui_set_nfc({2,2,false});frame(d);
    click(d,100,158);shot("nfc-delete");click(d,321,268);assert(ui_take_net_action(a)&&a.kind==UiNetKind::NfcDelete);
    back();back();ui_update(Telemetry{});frame(d);b=UiBleSnapshot{};ui_set_networks(b,w);menu();click(d,90,90);shot("ble-idle");
    click(d,100,283);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleScan);
    b.count=2;b.phase=UiRadioPhase::Ready;strcpy(b.devices[0].name,"ZYD_0085820");strcpy(b.devices[0].address,"02:01:02:03:04:05");b.devices[0].address_type=1;b.devices[0].rssi=-55;
    b.count=9;
    for(int i=1;i<9;i++){
        snprintf(b.devices[i].address,18,"02:01:02:03:04:%02d",10+i);
        b.devices[i].rssi=-40-i;
    }
    b.devices[3].address_type=2;
    std::swap(b.devices[0],b.devices[2]);
    strcpy(b.devices[1].name,"BLE device with very long name 123456789012345");ui_set_networks(b,w);shot("ble-scan");click(d,450,280);shot("ble-more");
    click(d,130,99);assert(ui_take_net_action(a)&&a.address_type==2&&strcmp(a.address,"02:01:02:03:04:13")==0);
    click(d,390,280);click(d,373,103);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleConnect&&a.address_type==1&&strcmp(a.address,"02:01:02:03:04:05")==0);
    b.connected=true;b.saved=true;b.monitor_state=3;ui_set_networks(b,w);t.valid_mask=0;t.extended_live=false;ui_update(t);shot("ble-linked");click(d,370,92);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleMonitorRetry);click(d,110,282);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleSignals);
    b.live=b.config=true;b.signal_trace=SignalTrace::BeforeF1;ui_set_networks(b,w);shot("ble-a0-before");
    assert(has_label(lv_screen_active(),"A0 stopped after F1"));
    b.signal_trace=SignalTrace::Silent;ui_set_networks(b,w);shot("ble-silent");
    assert(has_label(lv_screen_active(),"No FFF2 packets"));
    b.live=b.config=false;
    b.basic=true;ui_set_networks(b,w);shot("ble-basic");assert(has_label(lv_screen_active(),"Refresh signals"));
    click(d,110,282);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleSignals);
    b.basic=false;ui_set_networks(b,w);frame(d);
    click(d,350,285);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleDisconnect);
    b.connected=false;b.monitor_state=0;b.phase=UiRadioPhase::Idle;b.lost=true;
    ui_update(Telemetry{});ui_set_networks(b,w);shot("ble-lost");back();click(d,339,110);shot("wifi-idle");click(d,400,85);assert(ui_take_net_action(a)&&a.kind==UiNetKind::WifiScan);click(d,90,263);
    click(d,90,285);assert(ui_take_net_action(a)&&a.kind==UiNetKind::WifiScan);
    w.count=1;w.phase=UiRadioPhase::Ready;strcpy(w.networks[0].ssid,"Bench WiFi");w.networks[0].secured=true;w.networks[0].rssi=-44;
    ui_set_networks(b,w);frame(d);save(out+"/wifi-scan.ppm");click(d,200,110);frame(d);
    std::vector<lv_obj_t*> fields;collect_textareas(lv_screen_active(),fields);assert(fields.size()==2);assert(lv_textarea_get_password_mode(fields[1]));
    assert(strcmp(lv_textarea_get_text(fields[0]),"Bench WiFi")==0);click(d,360,25);assert(!ui_take_net_action(a));
    lv_textarea_set_text(fields[1],"bench-test-password");frame(d);save(out+"/wifi-keyboard.ppm");click(d,360,25);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::WifiConnect&&strcmp(a.ssid,"Bench WiFi")==0&&strcmp(a.password,"bench-test-password")==0);
    assert(!ui_take_net_action(a));w.connected=true;w.radio_on=true;strcpy(w.running_version,"0.4.6");w.ota_state=uint8_t(OtaState::Idle);w.rssi=-55;strcpy(w.ssid,"Bench WiFi");strcpy(w.ip,"192.168.1.23");strcpy(w.ota_message,"Check manually while stationary.");ui_set_networks(b,w);frame(d);shot("wifi-connected");click(d,350,259);shot("ota-connected");assert(has_label(lv_screen_active(),"OTA ready"));
    click(d,230,276);assert(ui_take_net_action(a)&&a.kind==UiNetKind::OtaCheck);
    w.ota_state=uint8_t(OtaState::Checking);ui_set_networks(b,w);shot("ota-checking");click(d,230,276);assert(!ui_take_net_action(a));
    w.ota_state=uint8_t(OtaState::UpToDate);ui_set_networks(b,w);shot("ota-current");
    w.ota_state=uint8_t(OtaState::Available);strcpy(w.ota_version,"0.4.7");ui_set_networks(b,w);shot("ota-available");click(d,230,276);frame(d);save(out+"/ota-confirm.ppm");
    click(d,230,195);assert(ui_take_net_action(a)&&a.kind==UiNetKind::OtaInstall);
    w.ota_state=uint8_t(OtaState::Downloading);w.ota_progress=55;strcpy(w.ota_message,"Downloading");ui_set_networks(b,w);shot("ota-progress");assert(has_label(lv_screen_active(),"55%"));click(d,230,276);assert(!ui_take_net_action(a));
    w.ota_state=uint8_t(OtaState::Error);w.connected=false;w.radio_on=false;strcpy(w.ota_message,"Connection lost");ui_set_networks(b,w);shot("ota-error");
    w.ota_state=uint8_t(OtaState::ReadyToReboot);ui_set_networks(b,w);shot("ota-restart");click(d,200,277);
    assert(ui_take_net_action(a)&&a.kind==UiNetKind::OtaReboot);
    back();back();back();
    w=UiWifiSnapshot{};b=UiBleSnapshot{};
    for(int j=0;j<3;j++){
      std::string lang=langs[j];ui_set_preferences(ui_preferences_decode(3,j));
      t.connected=true;t.speed_kmh=0;t.valid_mask=T_ALL&~(T_RANGE|T_AVG);t.extended_live=true;
      b.initial_limits=0x01060f19;b.connected=true;b.basic=b.live=b.config=true;b.control_ready=true;b.advanced_ready=true;b.monitor_state=2;
      ui_update(t);ui_set_networks(b,w);shot("stationary-"+lang);menu();
      click(d,100,260);shot("live-"+lang);
      t.valid_mask=0;t.extended_live=false;ui_update(t);shot("stale-"+lang);
      assert(!has_label(lv_screen_active(),"51.1 V"));
      t.valid_mask=T_ALL;t.extended_live=true;ui_update(t);back();
      click(d,345,260);
      t.mode=0;t.lamp_pulsing=true;b.lamp_hint=1;b.advanced_ready=false;b.block=WriteBlock::Mode;
      ui_update(t);ui_set_networks(b,w);shot("eco-"+lang);click(d,312,217);shot("eco-review-"+lang);back();
      t.mode=1;t.lamp_pulsing=false;b.advanced_ready=true;b.block=WriteBlock::None;
      ui_update(t);ui_set_networks(b,w);frame(d);
      click(d,347,274);shot("advanced-"+lang);
      b.block=WriteBlock::MissingA0;b.control_ready=b.advanced_ready=false;b.basic=false;
      ui_set_networks(b,w);shot("missing-a0-"+lang);
      b.block=WriteBlock::None;b.control_ready=b.advanced_ready=b.basic=true;
      t.config_limits[3]=20;ui_update(t);ui_set_networks(b,w);frame(d);
      click(d,222,290);shot("restore-"+lang);assert(has_label(lv_screen_active(),"6 / 15 / 25 km/h"));
      back();t.config_limits[3]=25;ui_update(t);frame(d);
      assert(!ui_take_net_action(a));
      click(d,370,230);shot("editor-"+lang);b.connected=false;b.control_ready=false;b.advanced_ready=false;
      ui_set_networks(b,w);frame(d);assert(!ui_take_net_action(a));back();back();
      ui_update(Telemetry{});b.saved=true;b.reconnect=true;b.phase=UiRadioPhase::Error;ui_set_networks(b,w);
      click(d,120,94);shot("ble-error-"+lang);
      click(d,112,224);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleAuto);
      click(d,365,225);assert(ui_take_net_action(a)&&a.kind==UiNetKind::BleForget);back();
      click(d,122,178);ui_set_nfc({2,4,false,2,4});shot("duplicate-"+lang);
      click(d,450,289);shot("tags-page2-"+lang);back();
      click(d,338,95);w.phase=UiRadioPhase::Error;ui_set_networks(b,w);shot("wifi-error-"+lang);
      click(d,115,270);w.phase=UiRadioPhase::Ready;w.count=4;
      for(int k=0;k<4;k++){strcpy(w.networks[k].ssid,"WLAN-ABCDEFGHIJKLMNOPQRSTUVWXYZ1");w.networks[k].ssid[0]='A'+k;w.networks[k].rssi=-60;}
      ui_set_networks(b,w);shot("wifi-long-"+lang);click(d,449,284);shot("wifi-page2-"+lang);
      click(d,240,280);shot("manual-"+lang);back();back();back();back();
      w=UiWifiSnapshot{};b=UiBleSnapshot{};ui_set_networks(b,w);
    }
    t.valid_mask=T_SPEED;t.speed_kmh=20;ui_update(t);frame(d);menu();click(d,80,95);assert(!ui_take_net_action(a));
    t.valid_mask=T_ALL;t.left=t.right=false;t.speed_provisional=false;t.speed_kmh=20;
    ui_update(t);frame(d);flushed=0;
    for(int k=0;k<20;k++){ui_update(t);frame(d);}
    printf("Static 20 ticks: %llu pixels flushed\n",(unsigned long long)flushed);
    flushed=0;t.speed_kmh=21;ui_update(t);frame(d);
    printf("Speed step 20 to 21: %llu pixels flushed\n",(unsigned long long)flushed);
    assert(flushed>0&&flushed<480*320);
    lv_mem_monitor_t mem{};lv_mem_monitor(&mem);printf("LVGL peak %zu bytes, free %zu bytes\n",mem.max_used,mem.free_size);puts("PASS: native LVGL layouts, glyphs, settings, BLE scan/select/disconnect, guarded connectivity, Wi-Fi scan/password, manual OTA controls");
}
