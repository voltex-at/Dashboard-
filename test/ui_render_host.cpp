#include "lvgl.h"
#include "ui_kinetic.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <string>
LV_FONT_DECLARE(dash_text_12);
LV_FONT_DECLARE(dash_text_16);
LV_FONT_DECLARE(dash_speed_84);
static uint16_t screen[480*320], buffer[480*24];
static uint32_t tick=0;
static lv_point_t pointer{};
static bool pressed=false;
static uint32_t get_tick(){return tick;}
static void flush(lv_display_t*d,const lv_area_t*a,uint8_t*p){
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
int main(int argc,char**argv){
    const std::string out=argc==2?argv[1]:"/tmp";
    lv_init();lv_tick_set_cb(get_tick);
    auto*d=lv_display_create(480,320);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(d,flush);lv_display_set_buffers(d,buffer,nullptr,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
    auto* input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,touch);lv_indev_set_display(input,d);
    ui_init();ui_update(Telemetry{});frame(d);save(out+"/offline.ppm");
    Telemetry t;t.connected=true;t.valid_mask=T_ALL;t.speed_kmh=25;t.battery_pct=78;t.voltage_v=49.2;t.current_a=8.5f;t.power_w=t.voltage_v*t.current_a;t.range_km=32;t.trip_km=4.8;t.odo_km=182;t.avg_kmh=18.6;t.temp_c=38;t.mode=2;t.left=true;t.headlight=true;
    ui_set_demo(true);ui_update(t);frame(d);
    // Verify actual user taps on native settings, selection, cancel and apply.
    click(d,324,18);save(out+"/settings-en.ppm");
    click(d,383,112);click(d,388,207);click(d,91,280);UiPreferences result;assert(!ui_take_preferences_change(result));
    click(d,324,18);click(d,383,112);click(d,388,207);click(d,312,280);
    assert(ui_take_preferences_change(result));assert(result.theme==KineticTheme::Apex&&result.language==UiLanguage::Polish);
    ui_set_preferences(result);frame(d);save(out+"/apex-pl.ppm");
    click(d,324,18);save(out+"/settings-pl.ppm");click(d,440,24);
    // All three languages × three designs, including native font coverage.
    const char* names[]={"pro","sport","apex"};const char* langs[]={"en","de","pl"};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){ui_set_preferences(ui_preferences_decode(i,j));frame(d);save(out+"/"+names[i]+"-"+langs[j]+".ppm");}
    for(uint32_t c:{0x104u,0x105u,0x106u,0x107u,0x118u,0x119u,0x141u,0x142u,0x143u,0x144u,0x15au,0x15bu,0x179u,0x17au,0x17bu,0x17cu,0xc4u,0xd6u,0xdcu,0xdfu,0xe4u,0xf6u,0xfcu,0xd3u,0xf3u}){
      lv_font_glyph_dsc_t glyph;
      assert(lv_font_get_glyph_dsc(&dash_text_12,&glyph,c,0));
      assert(lv_font_get_glyph_dsc(&dash_text_16,&glyph,c,0));
    }
    // Guard: connected with no confirmed speed, and connected while moving.
    ui_set_demo(false);t.valid_mask=T_BATTERY;ui_update(t);frame(d);
    click(d,324,18);click(d,312,280);assert(!ui_take_preferences_change(result));
    t.valid_mask=T_ALL;t.speed_kmh=32;ui_update(t);frame(d);
    click(d,324,18);click(d,312,280);assert(!ui_take_preferences_change(result));
    t.speed_kmh=0;ui_update(t);frame(d);click(d,324,18);click(d,91,112);click(d,91,207);click(d,312,280);
    assert(ui_take_preferences_change(result));assert(result.theme==KineticTheme::Pro && result.language==UiLanguage::English);
    ui_set_preferences(result);t.speed_kmh=150;t.battery_pct=100;t.power_w=1200;t.avg_kmh=99.9f;ui_update(t);frame(d);save(out+"/extreme.ppm");
    puts("PASS: native LVGL all nine layouts, Polish/German glyphs, touch selection/cancel/apply, moving/unknown-speed guard, extreme readings");
}
