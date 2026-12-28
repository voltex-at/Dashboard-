#include "ui_kinetic.h"
#include <lvgl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {
constexpr uint32_t BG = 0x091321;
constexpr uint32_t TEXT = 0xF5F8FF;
constexpr uint32_t MUTED = 0xADC3DE;
constexpr uint32_t UNAVAILABLE = 0x6E86A2;
constexpr uint32_t TRACK = 0x344961;
constexpr uint32_t GREEN = 0x58F1AF;
struct Palette { uint32_t ice, transition, warm; };
constexpr Palette PRO{0x55D7FF, 0x7C9DFB, 0xB477FF};
constexpr Palette SPORT{0x54DAF2, 0xA8D8CF, 0xF6AF6D};
Palette palette = PRO;
bool demo_enabled = false;

#if LV_FONT_MONTSERRAT_12
const lv_font_t* F12 = &lv_font_montserrat_12;
#else
const lv_font_t* F12 = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_14
const lv_font_t* F14 = &lv_font_montserrat_14;
#else
const lv_font_t* F14 = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_16
const lv_font_t* F16 = &lv_font_montserrat_16;
#else
const lv_font_t* F16 = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_18
const lv_font_t* F18 = &lv_font_montserrat_18;
#else
const lv_font_t* F18 = F16;
#endif
#if LV_FONT_MONTSERRAT_22
const lv_font_t* F22 = &lv_font_montserrat_22;
#else
const lv_font_t* F22 = F18;
#endif
#if LV_FONT_MONTSERRAT_28
const lv_font_t* F28 = &lv_font_montserrat_28;
#else
const lv_font_t* F28 = F22;
#endif
#if LV_FONT_MONTSERRAT_48
const lv_font_t* F48 = &lv_font_montserrat_48;
#else
const lv_font_t* F48 = F28;
#endif

struct P { int32_t x, y; };
struct Pen { lv_layer_t* layer; int32_t x, y; };
int32_t min_i(int32_t a,int32_t b) {return a<b?a:b;}
int32_t max_i(int32_t a,int32_t b) {return a>b?a:b;}
// Skip draw task allocation when a primitive is outside the current partial
// render buffer. This matters when only a small telemetry label is refreshed.
bool visible(Pen pen,int32_t x1,int32_t y1,int32_t x2,int32_t y2) {
    const lv_area_t& clip=pen.layer->buf_area;
    return pen.x+x1<=clip.x2 && pen.x+x2>=clip.x1 &&
           pen.y+y1<=clip.y2 && pen.y+y2>=clip.y1;
}

void line(Pen pen, P a, P b, uint32_t color, int width = 1) {
    if(!visible(pen,min_i(a.x,b.x)-width,min_i(a.y,b.y)-width,max_i(a.x,b.x)+width,max_i(a.y,b.y)+width)) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = width;
    d.opa = LV_OPA_COVER;
    d.p1.x = pen.x + a.x; d.p1.y = pen.y + a.y;
    d.p2.x = pen.x + b.x; d.p2.y = pen.y + b.y;
    lv_draw_line(pen.layer, &d);
}
void triangle(Pen pen, P a, P b, P c, uint32_t color) {
    if(!visible(pen,min_i(min_i(a.x,b.x),c.x)-1,min_i(min_i(a.y,b.y),c.y)-1,
                max_i(max_i(a.x,b.x),c.x)+1,max_i(max_i(a.y,b.y),c.y)+1)) return;
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.bg_opa = LV_OPA_COVER;
    d.p[0].x = pen.x + a.x; d.p[0].y = pen.y + a.y;
    d.p[1].x = pen.x + b.x; d.p[1].y = pen.y + b.y;
    d.p[2].x = pen.x + c.x; d.p[2].y = pen.y + c.y;
    lv_draw_triangle(pen.layer, &d);
}
// Convex polygons only: all vertices are in boundary order.
template<size_t N> void polygon(Pen pen, const P (&vertices)[N], uint32_t color) {
    for(size_t i=1; i+1<N; ++i) triangle(pen, vertices[0], vertices[i], vertices[i+1], color);
}
template<size_t N> void stroke(Pen pen, const P (&vertices)[N], uint32_t color, int width = 1, bool closed = true) {
    for(size_t i=1; i<N; ++i) line(pen,vertices[i-1],vertices[i],color,width);
    if(closed) line(pen,vertices[N-1],vertices[0],color,width);
}
void rect(Pen pen, int x, int y, int w, int h, uint32_t color, int radius=0, uint32_t border=0) {
    if(w<=0 || h<=0 || !visible(pen,x-1,y-1,x+w,y+h)) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    if(border) {
        d.border_color = lv_color_hex(border);
        d.border_width = 1;
        d.border_opa = LV_OPA_COVER;
        d.border_side = LV_BORDER_SIDE_FULL;
    }
    lv_area_t a{pen.x+x,pen.y+y,pen.x+x+w-1,pen.y+y+h-1};
    lv_draw_rect(pen.layer,&d,&a);
}
// Draw subtle diagonals clipped analytically to the convex instrument panel.
template<size_t N> void hatch(Pen pen,const P (&p)[N]) {
    int lo=p[0].x-p[0].y, hi=lo;
    for(size_t i=1;i<N;++i) {
        int v=p[i].x-p[i].y;
        if(v<lo) lo=v;
        if(v>hi) hi=v;
    }
    for(int k=lo+9;k<hi;k+=12) {
        P hit[2]; int n=0;
        for(size_t i=0;i<N && n<2;++i) {
            P a=p[i], b=p[(i+1)%N]; int va=a.x-a.y-k, vb=b.x-b.y-k;
            if((va<=0 && vb>0)||(vb<=0 && va>0)) {
                float f=static_cast<float>(va)/static_cast<float>(va-vb);
                hit[n++]={static_cast<int>(a.x+f*(b.x-a.x)),static_cast<int>(a.y+f*(b.y-a.y))};
            }
        }
        if(n==2) line(pen,hit[0],hit[1],0x293F5B);
    }
}
uint32_t mix(uint32_t a,uint32_t b,int k,int n) {
    if(n<=0) return a;
    uint32_t rgb=0;
    for(int shift=0;shift<=16;shift+=8) {
        int av=(a>>shift)&0xFF, bv=(b>>shift)&0xFF;
        rgb |= static_cast<uint32_t>(av+(bv-av)*k/n)<<shift;
    }
    return rgb;
}
Pen get_pen(lv_event_t* e) {
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(e), &a);
    return {lv_event_get_layer(e),a.x1,a.y1};
}
void backdrop(lv_event_t* e) {
    Pen p=get_pen(e);
    // Flat central sections and convex inset panels, all native LVGL draw tasks.
    rect(p,9,108,462,123,0x111F35);
    const P upper[]={{151,78},{329,78},{365,108},{115,108}};
    const P lower[]={{9,230},{471,230},{422,264},{61,264}};
    polygon(p,upper,0x111F35); polygon(p,lower,0x111F35);
    const P left[]={{8,110},{67,49},{126,49},{160,88},{137,233},{62,257},{8,231}};
    const P right[]={{472,110},{413,49},{354,49},{320,88},{343,233},{418,257},{472,231}};
    polygon(p,left,0x1B2C48); polygon(p,right,0x1B2C48);
    hatch(p,left); hatch(p,right);
    stroke(p,left,0x3B5272); stroke(p,right,0x3B5272);
    const P leftInner[]={{14,113},{70,55},{123,55},{153,89},{132,229},{64,250},{14,227}};
    const P rightInner[]={{466,113},{410,55},{357,55},{327,89},{348,229},{416,250},{466,227}};
    stroke(p,leftInner,0x2F425F); stroke(p,rightInner,0x2F425F);
    // Main faceted neon seam, carefully placed outside data text.
    const P topLeft[]={{5,106},{63,43},{130,43},{171,79},{240,79}};
    const P topRight[]={{240,79},{309,79},{350,43},{417,43},{475,106}};
    stroke(p,topLeft,palette.ice,2,false); stroke(p,topRight,palette.warm,2,false);
    line(p,{5,106},{5,226},0x213959,1); line(p,{475,106},{475,226},0x213959,1);
    const P bottomLeft[]={{5,225},{61,264},{240,264}};
    const P bottomRight[]={{240,264},{419,264},{475,225}};
    stroke(p,bottomLeft,palette.warm,2,false); stroke(p,bottomRight,palette.ice,2,false);
    // Decorative slanted insets on the shoulders.
    for(int i=0;i<3;++i) {
        const P stripeL[]={{73+i*8,49},{78+i*8,49},{88+i*8,62},{83+i*8,62}};
        const P stripeR[]={{402-i*8,49},{407-i*8,49},{397-i*8,62},{392-i*8,62}};
        polygon(p,stripeL,palette.transition); polygon(p,stripeR,palette.transition);
    }
    // Header mode carrier and separators.
    const P mode[]={{180,7},{286,7},{301,20},{286,32},{180,32},{165,20}};
    polygon(p,mode,0x192A40);
    line(p,{180,7},{286,7},palette.transition,1); line(p,{286,7},{301,20},palette.warm,1);
    line(p,{14,36},{151,36},0x2D415D); line(p,{328,36},{466,36},0x2D415D);
    // Range hexagon.
    const P range[]={{163,234},{317,234},{327,246},{317,256},{163,256},{153,246}};
    polygon(p,range,0x1B3150); stroke(p,range,0x49668A);
    // Bottom statistics strip, split by slanted hairlines.
    const P foot[]={{7,273},{473,273},{466,319},{14,319}};
    polygon(p,foot,0x111F32);
    line(p,{7,272},{473,272},0x344C67,2);
    line(p,{7,269},{239,269},palette.warm,1); line(p,{240,269},{473,269},palette.ice,1);
    for(int i=1;i<=3;++i) line(p,{i*120,279},{i*120-7,313},0x3F5877,1);
}

lv_obj_t* panel(lv_obj_t* parent, int x, int y, int w, int h) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj,w,h); lv_obj_set_pos(obj,x,y);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);
    return obj;
}
lv_obj_t* label(lv_obj_t* parent, int x,int y,int w,const lv_font_t* font,uint32_t color,
                const char* text,lv_text_align_t align=LV_TEXT_ALIGN_LEFT) {
    lv_obj_t* obj=lv_label_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj,x,y); lv_obj_set_width(obj,w);
    lv_obj_set_style_text_font(obj,font,LV_PART_MAIN);
    lv_obj_set_style_text_color(obj,lv_color_hex(color),LV_PART_MAIN);
    lv_obj_set_style_text_align(obj,align,LV_PART_MAIN);
    lv_label_set_long_mode(obj,LV_LABEL_LONG_CLIP);
    lv_label_set_text(obj,text);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);
    return obj;
}
void set_label(lv_obj_t* obj,const char* text,uint32_t color=TEXT) {
    if(std::strcmp(lv_label_get_text(obj),text)!=0) lv_label_set_text(obj,text);
    lv_color_t c=lv_color_hex(color);
    if(!lv_color_eq(lv_obj_get_style_text_color(obj,LV_PART_MAIN),c))
        lv_obj_set_style_text_color(obj,c,LV_PART_MAIN);
}
struct Gauge { lv_obj_t* obj=nullptr; int count=0; int kind=0; };
Gauge batteryGauge,motorGauge,speedGauge;
void draw_gauge(lv_event_t* e) {
    auto* g=static_cast<Gauge*>(lv_event_get_user_data(e));
    Pen p=get_pen(e);
    if(g->kind==2) {
        for(int i=0;i<20;++i) {
            int x=i*8;
            const P bar[]={{x+2,0},{x+7,0},{x+4,8},{x,8}};
            uint32_t col=i<g->count?mix(palette.ice,palette.warm,i,19):TRACK;
            polygon(p,bar,col);
        }
    } else {
        for(int i=0;i<10;++i) {
            int w=66-i*3, x=(76-w)/2, y=i*7;
            const P bar[]={{x,y},{x+w,y},{x+w-3,y+5},{x+3,y+5}};
            uint32_t col=TRACK;
            if(i>=10-g->count) col=g->kind==0?mix(palette.ice,palette.warm,i,9):mix(palette.transition,palette.ice,i,9);
            polygon(p,bar,col);
        }
    }
}
void create_gauge(Gauge& g,int kind,lv_obj_t* root,int x,int y,int w,int h) {
    g.kind=kind; g.count=0; g.obj=panel(root,x,y,w,h);
    lv_obj_add_event_cb(g.obj,draw_gauge,LV_EVENT_DRAW_MAIN,&g);
}
void update_gauge(Gauge& g,float frac,int total) {
    if(!std::isfinite(frac)) frac=0;
    frac=fmaxf(0,fminf(1,frac));
    const int count=static_cast<int>(frac*total+0.5f);
    if(count!=g.count) {g.count=count; lv_obj_invalidate(g.obj);}
}

enum IconKind { Left,Right,Ble,Lamp,Battery,Temp };
struct Icon { lv_obj_t* obj=nullptr; IconKind kind=Left; int state=-1; };
Icon icons[6];
void draw_icon(lv_event_t* e) {
    Icon* i=static_cast<Icon*>(lv_event_get_user_data(e));
    Pen p=get_pen(e);
    uint32_t color=i->state>0?GREEN:(i->state==0?0x40536F:0x7087A1);
    if(i->kind==Left || i->kind==Right) {
        const P arrowL[]={{2,10},{12,1},{12,6},{24,6},{24,14},{12,14},{12,19}};
        const P arrowR[]={{24,10},{14,1},{14,6},{2,6},{2,14},{14,14},{14,19}};
        // Arrow is concave, so fill its head and shaft as two primitives.
        if(i->kind==Left) {
            triangle(p,arrowL[0],arrowL[1],arrowL[6],color); rect(p,11,6,13,9,color);
        } else {
            triangle(p,arrowR[0],arrowR[1],arrowR[6],color); rect(p,2,6,13,9,color);
        }
    } else if(i->kind==Ble) {
        color=i->state>0?palette.ice:0x536780;
        line(p,{8,1},{8,22},color,2);
        const P a[]={{8,1},{14,7},{2,18}}; stroke(p,a,color,2,false);
        const P b[]={{2,5},{14,17},{8,22}}; stroke(p,b,color,2,false);
    } else if(i->kind==Lamp) {
        const P outline[]={{12,7},{18,2},{27,2},{27,20},{18,20},{12,15}};
        stroke(p,outline,color,2);
        for(int y=4;y<20;y+=7) line(p,{2,y},{8,y},color,2);
    } else if(i->kind==Battery) {
        rect(p,1,1,23,13,0x192A40,2,color); rect(p,25,5,3,5,color);
        if(i->state>=0) rect(p,4,4,(17*i->state+50)/100,7,GREEN,1);
    } else {
        rect(p,4,1,5,17,0x17263B,2,color); rect(p,5,6,3,14,color,1); rect(p,2,15,9,9,color,4);
    }
}
void create_icon(IconKind kind,lv_obj_t* parent,int x,int y,int w,int h) {
    Icon& i=icons[static_cast<int>(kind)];
    i.kind=kind; i.state=-1; i.obj=panel(parent,x,y,w,h);
    lv_obj_add_event_cb(i.obj,draw_icon,LV_EVENT_DRAW_MAIN,&i);
}
void icon_state(IconKind kind,int state) {
    Icon& i=icons[static_cast<int>(kind)];
    if(i.state!=state) {i.state=state; lv_obj_invalidate(i.obj);}
}
struct Ui {
    lv_obj_t* root=nullptr; lv_obj_t* background=nullptr;
    lv_obj_t* clock=nullptr; lv_obj_t* mode=nullptr; lv_obj_t* speed=nullptr;
    lv_obj_t* battery=nullptr; lv_obj_t* power=nullptr;
    lv_obj_t* volts=nullptr; lv_obj_t* amps=nullptr; lv_obj_t* range=nullptr;
    lv_obj_t* trip=nullptr; lv_obj_t* odo=nullptr; lv_obj_t* avg=nullptr; lv_obj_t* temp=nullptr;
} u;
bool available(const Telemetry& t,uint32_t bit,float v=0) {
    return t.connected && (t.valid_mask & bit)!=0 && std::isfinite(v);
}
void number(lv_obj_t* obj,float v,bool valid,const char* format,const char* unavailable="--") {
    if(!valid) {set_label(obj,unavailable,UNAVAILABLE); return;}
    char buf[40];
    std::snprintf(buf,sizeof(buf),format,static_cast<double>(v));
    set_label(obj,buf);
}
void clock_update() {
    const std::time_t now=std::time(nullptr);
    // Do not show the ESP32 epoch as a real clock before Wi-Fi/NTP sync.
    if(now<1704067200) {set_label(u.clock,"--:--",UNAVAILABLE); return;}
    std::tm tm{};
    if(!localtime_r(&now,&tm)) return;
    char buf[8];
    std::strftime(buf,sizeof(buf),"%H:%M",&tm);
    set_label(u.clock,buf);
}
}

void ui_init() {
    // Reinitialization is harmless; useful after display wake or profile reset.
    lv_obj_t* screen=lv_screen_active();
    if(u.root) lv_obj_delete(u.root);
    u=Ui{};
    lv_obj_set_style_bg_color(screen,lv_color_hex(BG),LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen,LV_OPA_COVER,LV_PART_MAIN);
    lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    u.root=panel(screen,0,0,480,320);
    lv_obj_set_style_bg_color(u.root,lv_color_hex(BG),LV_PART_MAIN);
    lv_obj_set_style_bg_opa(u.root,LV_OPA_COVER,LV_PART_MAIN);
    u.background=panel(u.root,0,0,480,320);
    lv_obj_add_event_cb(u.background,backdrop,LV_EVENT_DRAW_MAIN,nullptr);
    u.clock=label(u.root,14,9,75,F16,UNAVAILABLE,"--:--");
    u.mode=label(u.root,176,10,113,F16,demo_enabled?0xF6AF6D:UNAVAILABLE,demo_enabled?"DEMO":"OFFLINE",LV_TEXT_ALIGN_CENTER);
    create_icon(Left,u.root,94,9,26,21); create_icon(Right,u.root,355,9,26,21);
    create_icon(Ble,u.root,402,7,17,24); create_icon(Lamp,u.root,440,8,30,22);
    label(u.root,30,86,115,F12,MUTED,"BATTERY");
    u.battery=label(u.root,25,102,100,F28,UNAVAILABLE,"--%");
    create_icon(Battery,u.root,111,113,29,15);
    label(u.root,347,86,105,F12,MUTED,"MOTOR",LV_TEXT_ALIGN_RIGHT);
    u.power=label(u.root,340,104,121,F22,UNAVAILABLE,"-- W",LV_TEXT_ALIGN_RIGHT);
    create_gauge(speedGauge,2,u.root,160,91,160,10);
    label(u.root,153,102,19,F12,UNAVAILABLE,"0");
    label(u.root,302,102,25,F12,UNAVAILABLE,"40",LV_TEXT_ALIGN_RIGHT);
    label(u.root,179,119,122,F14,MUTED,"SPEED",LV_TEXT_ALIGN_CENTER);
    u.speed=label(u.root,169,137,142,F48,UNAVAILABLE,"--",LV_TEXT_ALIGN_CENTER);
    label(u.root,167,194,146,F16,MUTED,"km/h",LV_TEXT_ALIGN_CENTER);
    create_gauge(batteryGauge,0,u.root,20,145,78,70);
    create_gauge(motorGauge,1,u.root,382,145,78,70);
    label(u.root,107,144,31,F12,UNAVAILABLE,"100");
    label(u.root,107,207,31,F12,UNAVAILABLE,"0");
    label(u.root,343,144,37,F12,UNAVAILABLE,"1.2kW",LV_TEXT_ALIGN_RIGHT);
    label(u.root,343,207,37,F12,UNAVAILABLE,"0",LV_TEXT_ALIGN_RIGHT);
    u.volts=label(u.root,30,220,112,F22,UNAVAILABLE,"-- V",LV_TEXT_ALIGN_CENTER);
    u.amps=label(u.root,338,220,112,F22,UNAVAILABLE,"-- A",LV_TEXT_ALIGN_CENTER);
    label(u.root,168,239,58,F12,MUTED,"RANGE");
    u.range=label(u.root,222,235,86,F16,UNAVAILABLE,"-- km",LV_TEXT_ALIGN_RIGHT);
    label(u.root,16,277,95,F12,MUTED,"TRIP");
    label(u.root,130,277,95,F12,MUTED,"ODO");
    label(u.root,250,277,95,F12,MUTED,"AVG");
    label(u.root,370,277,80,F12,MUTED,"TEMP");
    u.trip=label(u.root,16,294,94,F18,UNAVAILABLE,"-- km");
    u.odo=label(u.root,130,294,103,F18,UNAVAILABLE,"-- km");
    u.avg=label(u.root,250,294,103,F18,UNAVAILABLE,"-- km/h");
    u.temp=label(u.root,370,294,80,F18,UNAVAILABLE,"--\xC2\xB0" "C");
    create_icon(Temp,u.root,453,283,14,25);
    clock_update();
}

void ui_update(const Telemetry& t) {
    if(!u.root) return;
    const bool speed=available(t,T_SPEED,t.speed_kmh), battery=available(t,T_BATTERY,t.battery_pct);
    const bool power=available(t,T_POWER,t.power_w), temp=available(t,T_TEMP,t.temp_c);
    number(u.speed,t.speed_kmh,speed,"%.0f");
    number(u.battery,t.battery_pct,battery,"%.0f%%","--%");
    number(u.power,t.power_w,power,"%.0f W","-- W");
    number(u.volts,t.voltage_v,available(t,T_VOLTAGE,t.voltage_v),"%.1f V","-- V");
    number(u.amps,t.current_a,available(t,T_CURRENT,t.current_a),"%.1f A","-- A");
    number(u.range,t.range_km,available(t,T_RANGE,t.range_km),"%.0f km","-- km");
    number(u.trip,t.trip_km,available(t,T_TRIP,t.trip_km),"%.1f km","-- km");
    number(u.odo,t.odo_km,available(t,T_ODO,t.odo_km),"%.0f km","-- km");
    number(u.avg,t.avg_kmh,available(t,T_AVG,t.avg_kmh),"%.1f km/h","-- km/h");
    number(u.temp,t.temp_c,temp,"%.0f\xC2\xB0" "C","--\xC2\xB0" "C");
    if(demo_enabled) set_label(u.mode,"DEMO",0xF6AF6D);
    else if(!t.connected) set_label(u.mode,"OFFLINE",UNAVAILABLE);
    else if(!t.valid_mask) set_label(u.mode,"NO DATA",UNAVAILABLE);
    else if(!available(t,T_MODE) || t.mode<0 || t.mode>2) set_label(u.mode,"MODE --",UNAVAILABLE);
    else {
        const char* modes[]={"ECO","NORMAL","SPORT"};
        set_label(u.mode,modes[t.mode]);
    }
    update_gauge(speedGauge,speed?t.speed_kmh/40.0f:0,20);
    update_gauge(batteryGauge,battery?t.battery_pct/100.0f:0,10);
    // 1.2 kW is a fixed visual scale based on the stated peak rating, not a claim about the controller limit.
    update_gauge(motorGauge,power?fabsf(t.power_w)/1200.0f:0,10);
    icon_state(Left,available(t,T_LEFT)?(t.left?1:0):-1);
    icon_state(Right,available(t,T_RIGHT)?(t.right?1:0):-1);
    icon_state(Ble,t.connected&&!demo_enabled?1:0);
    icon_state(Lamp,available(t,T_HEADLIGHT)?(t.headlight?1:0):-1);
    icon_state(Battery,battery?static_cast<int>(fmaxf(0,fminf(100,t.battery_pct))):-1);
    icon_state(Temp,temp?1:-1);
    clock_update();
}

void ui_set_theme(KineticTheme theme) {
    palette=theme==KineticTheme::Sport?SPORT:PRO;
    if(!u.root) return;
    lv_obj_invalidate(u.background);
    lv_obj_invalidate(speedGauge.obj); lv_obj_invalidate(batteryGauge.obj); lv_obj_invalidate(motorGauge.obj);
    lv_obj_invalidate(icons[Ble].obj);
}

void ui_set_demo(bool enabled) {
    if(demo_enabled==enabled) return;
    demo_enabled=enabled;
    if(u.root) {
        if(enabled) {set_label(u.mode,"DEMO",0xF6AF6D); icon_state(Ble,0);}
        else ui_update(Telemetry{});  // Clear simulated readings immediately.
    }
}
